// scan_dt: find frame-delta-time candidates in the exe's writable data.
// First frame tick: collect every 4-aligned float and 8-aligned double in [0.004, 0.2] in the exe's
// .data section. Next <frames> ticks: store the candidates' current values and the tick's QPC.
// With stall_ms > 0 the game thread sleeps stall_ms on every 10th scanned frame (controlled long frames).
// Output data\hook\scan_dt.bin: u32 nf, u32 nd, u32 frames, u32 rva[nf], u32 rva[nd],
// then per frame: u64 qpc, f32 vals[nf], f64 vals[nd].
#include <cstdio>
#include <cstring>

#include "common.h"

static volatile LONG g_req;  // frames requested
static int g_left;
static std::vector<uint32_t> g_f, g_d;
static std::vector<uint8_t> g_out;
static volatile LONG g_done;
static int g_stall_ms, g_tick;

static void data_section(uint8_t** p, size_t* n) {
    auto* nt = (IMAGE_NT_HEADERS64*)(g_image_base + ((IMAGE_DOS_HEADER*)g_image_base)->e_lfanew);
    auto* s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, s++)
        if (memcmp(s->Name, ".data", 6) == 0) {
            *p = (uint8_t*)(g_image_base + s->VirtualAddress);
            *n = s->Misc.VirtualSize;
            return;
        }
    fatal("no .data section");
}

template <class T>
static void put(const T& v) {
    auto* b = (const uint8_t*)&v;
    g_out.insert(g_out.end(), b, b + sizeof(T));
}

void scan_on_frame() {
    if (!g_req) return;
    uint8_t* base;
    size_t n;
    data_section(&base, &n);
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    if (g_left == 0) {
        g_f.clear();
        g_d.clear();
        g_out.clear();
        for (size_t o = 0; o + 4 <= n; o += 4) {
            float v;
            memcpy(&v, base + o, 4);
            if (v >= 0.004f && v <= 0.2f) g_f.push_back((uint32_t)(base + o - (uint8_t*)g_image_base));
            if (o % 8 == 0 && o + 8 <= n) {
                double d;
                memcpy(&d, base + o, 8);
                if (d >= 0.004 && d <= 0.2) g_d.push_back((uint32_t)(base + o - (uint8_t*)g_image_base));
            }
        }
        g_left = g_req;
        put((uint32_t)g_f.size());
        put((uint32_t)g_d.size());
        put((uint32_t)g_left);
        for (uint32_t r : g_f) put(r);
        for (uint32_t r : g_d) put(r);
        log("scan_dt: %zu float and %zu double candidates", g_f.size(), g_d.size());
        return;
    }
    put((uint64_t)t.QuadPart);
    for (uint32_t r : g_f) put(*(float*)(g_image_base + r));
    for (uint32_t r : g_d) put(*(double*)(g_image_base + r));
    if (g_stall_ms && ++g_tick % 10 == 5) Sleep(g_stall_ms);
    if (--g_left == 0) {
        FILE* f = fopen((g_repo + "\\data\\hook\\scan_dt.bin").c_str(), "wb");
        fwrite(g_out.data(), 1, g_out.size(), f);
        fclose(f);
        InterlockedExchange(&g_req, 0);
        InterlockedExchange(&g_done, 1);
        log("scan_dt: wrote %zu bytes", g_out.size());
    }
}

// Scheduled hitches: on every frame tick whose index is a multiple of `period`, the game thread sleeps the
// next duration from `ms` (cycling).
struct Stall {
    uint64_t period;
    std::vector<int> ms;
    size_t k;
};
static Stall* volatile g_stall;

void stall_set(uint64_t period, const std::vector<int>& ms) {
    Stall* s = period ? new Stall{period, ms, 0} : nullptr;
    InterlockedExchangePointer((void* volatile*)&g_stall, s);
    log("stall: period %llu, %zu durations", period, ms.size());
}

void stall_on_frame(uint64_t frame) {
    Stall* s = g_stall;
    if (s && frame % s->period == 0) Sleep(s->ms[s->k++ % s->ms.size()]);
}

void scan_dt(int frames, int stall_ms) {
    g_stall_ms = stall_ms;
    g_tick = 0;
    InterlockedExchange(&g_done, 0);
    InterlockedExchange(&g_req, frames);
    while (!g_done) Sleep(10);
}
