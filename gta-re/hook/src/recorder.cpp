// Binary recorder. Format: harness/RECORDING_FORMAT.md
#include <cstdio>
#include <cstring>
#include <array>
#include <unordered_set>

#include "common.h"

enum : uint32_t { kHookDef = 1, kFrame = 2, kCall = 3, kPad = 4 };

static CRITICAL_SECTION g_cs;
static FILE* g_f;
static volatile LONG g_active;
static uint64_t g_frames;
static std::vector<uint8_t> g_buf;
static std::vector<uint8_t> g_read_buf;  // reused under g_cs; never copy unchecked live game pointers

bool rec_active() { return g_active != 0; }

template <class T>
static void put(const T& v) {
    auto* p = (const uint8_t*)&v;
    g_buf.insert(g_buf.end(), p, p + sizeof(T));
}
static void put_bytes(const void* p, size_t n) {
    g_buf.insert(g_buf.end(), (const uint8_t*)p, (const uint8_t*)p + n);
}
static void put_str(const std::string& s) {
    put((uint16_t)s.size());
    put_bytes(s.data(), s.size());
}
static void begin(uint32_t type) {
    g_buf.clear();
    put(type);
    put((uint32_t)0);
}
static void end() {
    uint32_t len = (uint32_t)(g_buf.size() - 8);
    memcpy(g_buf.data() + 4, &len, 4);
    fwrite(g_buf.data(), 1, g_buf.size(), g_f);
}

static uint64_t qpc() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (uint64_t)t.QuadPart;
}

static void write_hookdef(const Hook& h) {
    begin(kHookDef);
    put(h.id);
    put(h.rva);
    put((uint8_t)h.frame);
    put_str(h.name);
    put((uint16_t)h.dumps.size());
    for (const Dump& d : h.dumps) {
        put(d.id);
        put(d.phase);
        put(d.kind);
        put(d.size);
        put_str(d.label);
        put_str(d.expr_text);
    }
    end();
}

void rec_start(const std::string& session) {
    static bool inited = false;
    if (!inited) {
        InitializeCriticalSection(&g_cs);
        inited = true;
    }
    if (g_active) fatal("rec_start while recording");
    std::string root = g_repo + "\\data\\recordings";
    CreateDirectoryA(root.c_str(), nullptr);
    root += "\\gta";
    CreateDirectoryA(root.c_str(), nullptr);
    std::string dir = root + "\\" + session;
    CreateDirectoryA(dir.c_str(), nullptr);
    g_f = fopen((dir + "\\rec.bin").c_str(), "wb");
    if (!g_f) fatal("cannot create %s\\rec.bin", dir.c_str());
    setvbuf(g_f, nullptr, _IOFBF, 1 << 22);
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    EnterCriticalSection(&g_cs);
    fwrite("TSREC001", 1, 8, g_f);
    uint64_t base = g_image_base, fq = (uint64_t)freq.QuadPart, start = qpc();
    fwrite(&base, 8, 1, g_f);
    fwrite(&fq, 8, 1, g_f);
    fwrite(&start, 8, 1, g_f);
    for (Hook* h : hooks_snapshot()) write_hookdef(*h);
    g_frames = 0;
    InterlockedExchange(&g_active, 1);
    LeaveCriticalSection(&g_cs);
    log("recording started: %s", dir.c_str());
}

uint64_t rec_stop() {
    EnterCriticalSection(&g_cs);
    InterlockedExchange(&g_active, 0);
    fclose(g_f);
    g_f = nullptr;
    uint64_t n = g_frames;
    LeaveCriticalSection(&g_cs);
    log("recording stopped after %llu frames", n);
    return n;
}

void rec_hookdef(const Hook& h) {
    EnterCriticalSection(&g_cs);
    if (g_active) write_hookdef(h);
    LeaveCriticalSection(&g_cs);
}

void rec_frame(uint64_t frame, const uint8_t* dt, uint32_t dt_len) {
    EnterCriticalSection(&g_cs);
    if (g_active) {
        begin(kFrame);
        put(frame);
        put(qpc());
        put(dt_len);
        put_bytes(dt, dt_len);
        end();
        g_frames++;
        fflush(g_f);
    }
    LeaveCriticalSection(&g_cs);
}

// Writable sections of the image (.data/.bss): pointers into them are followed by graph dumps.
static std::vector<std::pair<uint64_t, uint64_t>> writable_image() {
    std::vector<std::pair<uint64_t, uint64_t>> v;
    auto* dos = (const IMAGE_DOS_HEADER*)g_image_base;
    auto* nt = (const IMAGE_NT_HEADERS64*)(g_image_base + dos->e_lfanew);
    auto* sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
        if (sec[i].Characteristics & IMAGE_SCN_MEM_WRITE)
            v.push_back({g_image_base + sec[i].VirtualAddress, g_image_base + sec[i].VirtualAddress + sec[i].Misc.VirtualSize});
    return v;
}

// Pages of a graph dump, breadth first from the root range.
struct GraphPage { uint64_t address; std::array<uint64_t, 512> words; };
static std::vector<GraphPage> graph_pages(uint64_t root, const Dump& d) {
    static const auto writable = writable_image();
    auto followed = [&](uint64_t p) {
        if (p >= g_image_base && p < g_image_base + g_image_size) {
            for (auto [lo, hi] : writable)
                if (p >= lo && p < hi) return true;
            return false;
        }
        return p >= 0x10000 && p < 0x7fffffff0000ull;
    };
    std::vector<GraphPage> order;
    std::unordered_set<uint64_t> seen;
    std::vector<size_t> level;
    auto add = [&](uint64_t page, std::vector<size_t>& to) {
        if (order.size() >= d.max_pages || seen.count(page)) return;
        GraphPage copy{page, {}};
        if (!read_memory(page, copy.words.data(), 0x1000)) return;
        seen.insert(page);
        to.push_back(order.size());
        order.push_back(copy);
    };
    for (uint64_t p = root & ~0xfffull; p < root + d.size; p += 0x1000) add(p, level);
    for (uint32_t hop = 0; hop < d.depth && !level.empty(); hop++) {
        std::vector<size_t> next;
        for (size_t page : level) {
            for (int k = 0; k < 512; k++) {
                uint64_t v = order[page].words[k];
                if (!followed(v)) continue;
                add(v & ~0xfffull, next);
                add((v & ~0xfffull) + 0x1000, next);
            }
        }
        level.swap(next);
    }
    return order;
}

void rec_call(const Hook& h, uint8_t phase, uint64_t seq, const Ctx& cur, const Ctx& entry) {
    EnterCriticalSection(&g_cs);
    if (g_active) {
        begin(kCall);
        put(h.id);
        put(phase);
        put((uint8_t)0);
        put((uint16_t)0);
        put((uint32_t)GetCurrentThreadId());
        put(seq);
        put((uint64_t)g_frame);
        put(qpc());
        auto wanted = [&](size_t i) { return h.dumps[i].phase == phase && (int)i != h.dt_dump; };
        std::vector<std::vector<GraphPage>> graphs(h.dumps.size());
        uint32_t n = 0;
        for (size_t i = 0; i < h.dumps.size(); i++) {
            if (!wanted(i)) continue;
            if (h.dumps[i].kind != 2) {
                n++;
                continue;
            }
            uint64_t a = 0;
            if ((!h.graph_sample || seq % h.graph_sample == 0) && eval_expr(*h.dumps[i].expr, cur, entry, &a))
                graphs[i] = graph_pages(a, h.dumps[i]);
            n += (uint32_t)graphs[i].size();
        }
        if (n > 0xffff) fatal("hook %s: %u dumps in one call", h.name.c_str(), n);
        put((uint16_t)n);
        for (size_t i = 0; i < h.dumps.size(); i++) {
            if (!wanted(i)) continue;
            const Dump& d = h.dumps[i];
            if (d.kind == 2) {
                for (const GraphPage& page : graphs[i]) {
                    put(d.id);
                    put((uint8_t)1);
                    put((uint8_t)0);
                    put((uint32_t)0x1000);
                    put(page.address);
                    put_bytes(page.words.data(), 0x1000);
                }
                continue;
            }
            put(d.id);
            if (d.kind == 1) {
                put((uint8_t)1);
                put((uint8_t)1);
                put(d.size);
                put((uint64_t)0);
                put_bytes(&cur, sizeof(Ctx));
                continue;
            }
            uint64_t a = 0;
            g_read_buf.resize(d.size);
            bool ok = eval_expr(*d.expr, cur, entry, &a) && read_memory(a, g_read_buf.data(), d.size);
            put((uint8_t)ok);
            put((uint8_t)0);
            put(ok ? d.size : 0u);
            put(a);
            if (ok) put_bytes(g_read_buf.data(), d.size);
        }
        end();
    }
    LeaveCriticalSection(&g_cs);
}

void rec_pad(uint64_t frame, uint32_t source, const PadState& p, uint32_t polls) {
    EnterCriticalSection(&g_cs);
    if (g_active) {
        begin(kPad);
        put(frame);
        put(source);
        put(p);
        put(polls);
        end();
    }
    LeaveCriticalSection(&g_cs);
}
