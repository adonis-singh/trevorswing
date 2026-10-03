// Binary recorder. Format: harness/RECORDING_FORMAT.md
#include <cstdio>
#include <cstring>

#include "common.h"

enum : uint32_t { kHookDef = 1, kFrame = 2, kCall = 3, kPad = 4 };

static CRITICAL_SECTION g_cs;
static const bool g_cs_ready = [] {
    InitializeCriticalSection(&g_cs);
    return true;
}();
static FILE* g_f;
static volatile LONG g_active;
static bool g_pending;  // started; calls are recorded from the first FRAME record on (a frame boundary)
static uint64_t g_frames;
static std::vector<uint8_t> g_buf;
static std::vector<uint8_t> g_read_buf;  // reused under g_cs; serialized only after an entire checked read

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
    if (g_active || g_pending) fatal("rec_start while recording");
    hooks_reset_owners();
    std::string root = g_repo + "\\data\\recordings";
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
    g_pending = true;
    LeaveCriticalSection(&g_cs);
    log("recording started: %s", dir.c_str());
}

uint64_t rec_stop() {
    EnterCriticalSection(&g_cs);
    InterlockedExchange(&g_active, 0);
    g_pending = false;
    fclose(g_f);
    g_f = nullptr;
    uint64_t n = g_frames;
    LeaveCriticalSection(&g_cs);
    log("recording stopped after %llu frames", n);
    return n;
}

void rec_hookdef(const Hook& h) {
    EnterCriticalSection(&g_cs);
    if (g_active || g_pending) write_hookdef(h);
    LeaveCriticalSection(&g_cs);
}

void rec_frame(uint64_t frame, const uint8_t* dt, uint32_t dt_len) {
    EnterCriticalSection(&g_cs);
    if (g_pending) {
        g_pending = false;
        InterlockedExchange(&g_active, 1);
    }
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

void rec_call(const Hook& h, uint8_t phase, uint64_t seq, const Ctx& cur, const Ctx& entry,
              const std::vector<SavedAddress>* saved) {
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
        uint16_t n = 0;
        for (size_t i = 0; i < h.dumps.size(); i++) n += wanted(i);
        put(n);
        for (size_t i = 0; i < h.dumps.size(); i++) {
            if (!wanted(i)) continue;
            const Dump& d = h.dumps[i];
            put(d.id);
            if (d.kind == 1) {
                put((uint8_t)1);
                put((uint8_t)1);
                put(d.size);
                put((uint64_t)0);
                put_bytes(&cur, sizeof(Ctx));
                continue;
            }
            if (d.kind == 2) {
                put((uint8_t)1);
                put((uint8_t)2);
                put(d.size);
                put((uint64_t)0);
                for (auto& r : d.regs) put_bytes((const uint8_t*)&cur + r.first, r.second);
                continue;
            }
            uint64_t a = 0;
            bool ok = false;
            if (d.entry_addr) {
                if (saved)
                    for (const SavedAddress& s : *saved)
                        if (s.id == d.id) { a = s.addr; ok = s.ok; break; }
            } else {
                ok = eval_expr(*d.expr, cur, entry, &a);
            }
            uint32_t size = 0;
            ok = ok && dump_size(d, cur, entry, &size);
            g_read_buf.resize(size);
            ok = ok && (!size || read_memory(a, g_read_buf.data(), size));
            put((uint8_t)ok);
            put((uint8_t)0);
            put(ok ? size : 0u);
            put(a);
            if (ok) put_bytes(g_read_buf.data(), size);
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
