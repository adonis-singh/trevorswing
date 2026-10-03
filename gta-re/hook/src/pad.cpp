// Controller injection. GTA5_Enhanced.exe imports XInputGetState from xinput1_4.dll; in the game folder that name is
// the Enhanced ASI loader (a proxy that forwards to C:\windows\system32\xinput1_4.dll). We hook the system export,
// so every call passes through us, and own pad index 0 when injection is on.
//
// Script file: one line per step, '#' comments:
//   <frames> <buttons> <lt> <rt> <lx> <ly> <rx> <ry>
// buttons: '-' | hex (0x1000) | names joined with '+': UP DOWN LEFT RIGHT START BACK LS RS LB RB A B X Y
// A script starts on the frame tick after it is loaded and holds each line's state for <frames> frames.
// Scheduled scripts instead index the same rows by the native frame_count watch, not by XInput poll count.
#include <cstring>
#include <fstream>
#include <sstream>

#include "MinHook.h"
#include "common.h"

struct XState {
    DWORD packet;
    PadState pad;
};
using GetStateFn = DWORD(WINAPI*)(DWORD, XState*);

static GetStateFn g_real;
static CRITICAL_SECTION g_cs;
static bool g_enabled;
static PadState g_live, g_cur, g_last_returned;
static uint32_t g_source;  // 0 live, 1 script
static DWORD g_packet;
static std::vector<PadState> g_script;
static uint64_t g_script_start, g_script_end;  // frames [start, end)
static bool g_script_on;
static bool g_script_game_frame;
static uint32_t g_last_game_frame;
static bool g_have_game_frame;
static std::string g_script_error;
static uint32_t g_polls;
static uint64_t g_total_polls;

static uint16_t parse_buttons(const std::string& s) {
    if (s == "-") return 0;
    if (s.rfind("0x", 0) == 0) return (uint16_t)strtoul(s.c_str(), nullptr, 16);
    static const struct { const char* n; uint16_t v; } kNames[] = {
        {"UP", 0x0001}, {"DOWN", 0x0002}, {"LEFT", 0x0004}, {"RIGHT", 0x0008}, {"START", 0x0010},
        {"BACK", 0x0020}, {"LS", 0x0040}, {"RS", 0x0080}, {"LB", 0x0100}, {"RB", 0x0200},
        {"A", 0x1000}, {"B", 0x2000}, {"X", 0x4000}, {"Y", 0x8000}};
    uint16_t v = 0;
    std::stringstream ss(s);
    for (std::string part; std::getline(ss, part, '+');) {
        bool found = false;
        for (auto& k : kNames)
            if (part == k.n) { v |= k.v; found = true; }
        if (!found) fatal("unknown button name %s", part.c_str());
    }
    return v;
}

static volatile LONG64 g_idx_polls[4];
static constexpr int kCallers = 16;
static volatile LONG64 g_caller_rva[kCallers], g_caller_n[kCallers];
static volatile DWORD g_poll_tid;

// First return address inside the game image (the proxy and Wine frames sit in between).
static uint64_t game_caller() {
    void* bt[8];
    USHORT n = RtlCaptureStackBackTrace(1, 8, bt, nullptr);
    for (USHORT i = 0; i < n; i++) {
        uint64_t a = (uint64_t)bt[i];
        if (a >= g_image_base && a < g_image_base + g_image_size) return a - g_image_base;
    }
    return 0;
}

static void count_caller(uint64_t rva) {
    for (int i = 0; i < kCallers; i++) {
        if ((uint64_t)g_caller_rva[i] == rva) { InterlockedIncrement64(&g_caller_n[i]); return; }
        if (g_caller_rva[i] == 0 && InterlockedCompareExchange64(&g_caller_rva[i], (LONG64)rva, 0) == 0) {
            InterlockedIncrement64(&g_caller_n[i]);
            return;
        }
        if ((uint64_t)g_caller_rva[i] == rva) { InterlockedIncrement64(&g_caller_n[i]); return; }
    }
}

static DWORD WINAPI hk_get_state(DWORD idx, XState* st) {
    if (idx < 4) InterlockedIncrement64(&g_idx_polls[idx]);
    count_caller(game_caller());
    if (idx != 0) return g_real(idx, st);
    g_poll_tid = GetCurrentThreadId();
    if (g_frame_from_xinput) xinput_frame_tick();
    if (!g_enabled) return g_real(idx, st);
    EnterCriticalSection(&g_cs);
    g_polls++;
    g_total_polls++;
    if (memcmp(&g_cur, &g_last_returned, sizeof(PadState)) != 0) {
        g_packet++;
        g_last_returned = g_cur;
    }
    st->packet = g_packet;
    st->pad = g_cur;
    LeaveCriticalSection(&g_cs);
    return ERROR_SUCCESS;
}

void pad_on_frame(uint64_t frame) {
    EnterCriticalSection(&g_cs);
    uint32_t polls = g_polls;
    g_polls = 0;
    uint64_t script_frame = frame;
    if (g_script_on && g_script_game_frame) {
        uint32_t native_frame;
        if (!g_enabled) {
            g_script_error = "pad injection disabled";
            g_script_on = false;
        } else if (!game_frame_count(&native_frame)) {
            g_script_error = "native frame_count unreadable";
            g_script_on = false;
        } else if (g_have_game_frame && native_frame < g_last_game_frame) {
            g_script_error = "native frame_count moved backwards";
            g_script_on = false;
        } else {
            g_last_game_frame = native_frame;
            g_have_game_frame = true;
            script_frame = native_frame;
        }
    }
    if (g_script_on && script_frame >= g_script_end) {
        g_script_on = false;
        log("pad script finished at %s frame %llu", g_script_game_frame ? "game" : "poll", script_frame);
    }
    if (g_script_on && script_frame >= g_script_start) {
        g_cur = g_script[script_frame - g_script_start];
        g_source = 1;
    } else {
        g_cur = g_live;
        g_source = 0;
    }
    PadState cur = g_cur;
    uint32_t src = g_source;
    LeaveCriticalSection(&g_cs);
    if (rec_active()) rec_pad(frame, src, cur, polls);
}

void pad_install() {
    InitializeCriticalSection(&g_cs);
    // GTA stops polling a pad index that reported "not connected" at startup, so pad 0 is ours (neutral) from the
    // first poll; 'pad off' passes through to Wine's XInput.
    g_enabled = true;
    HMODULE x = GetModuleHandleW(L"C:\\windows\\system32\\xinput1_4.dll");
    if (!x) fatal("system xinput1_4.dll is not loaded");
    void* target = (void*)GetProcAddress(x, "XInputGetState");
    if (!target) fatal("xinput1_4.dll lacks XInputGetState");
    if (MH_CreateHook(target, (void*)&hk_get_state, (void**)&g_real) != MH_OK ||
        MH_EnableHook(target) != MH_OK)
        fatal("cannot hook XInputGetState");
    log("hooked xinput1_4!XInputGetState at %p, pad injection %s", target, g_enabled ? "on" : "off");
}

void pad_set_live(const PadState& p) {
    EnterCriticalSection(&g_cs);
    g_live = p;
    LeaveCriticalSection(&g_cs);
}

void pad_set_enabled(bool on) {
    g_enabled = on;
    log("pad injection %s", on ? "on" : "off");
}

static std::vector<PadState> script_rows(const std::string& path) {
    std::ifstream f(path);
    if (!f) fatal("cannot open pad script %s", path.c_str());
    std::vector<PadState> s;
    std::string line;
    int lineno = 0;
    while (std::getline(f, line)) {
        lineno++;
        if (auto k = line.find('#'); k != std::string::npos) line.resize(k);
        std::istringstream ls(line);
        long n, lt, rt, lx, ly, rx, ry;
        std::string b;
        if (!(ls >> n)) continue;
        if (!(ls >> b >> lt >> rt >> lx >> ly >> rx >> ry)) fatal("%s:%d: bad pad line", path.c_str(), lineno);
        PadState p{parse_buttons(b), (uint8_t)lt, (uint8_t)rt, (int16_t)lx, (int16_t)ly, (int16_t)rx, (int16_t)ry};
        s.insert(s.end(), (size_t)n, p);
    }
    return s;
}

int pad_load_script(const std::string& path) {
    auto s = script_rows(path);
    EnterCriticalSection(&g_cs);
    g_script = std::move(s);
    g_script_start = (uint64_t)g_frame + 1;
    g_script_end = g_script_start + g_script.size();
    g_script_on = true;
    g_script_game_frame = false;
    g_have_game_frame = false;
    g_script_error.clear();
    int n = (int)g_script.size();
    LeaveCriticalSection(&g_cs);
    log("pad script %s: %d frames, frames [%llu, %llu)", path.c_str(), n, g_script_start, g_script_end);
    return n;
}

std::string pad_load_script_at_game_frame(const std::string& path, uint32_t start) {
    uint32_t now;
    if (!game_frame_count(&now)) return "err native frame_count unreadable";
    if (start <= now) return "err game-frame start is not in the future";
    auto rows = script_rows(path);
    if (rows.empty()) return "err empty pad script";
    if (rows.size() > uint64_t(UINT32_MAX) - start) return "err game-frame window wraps";
    EnterCriticalSection(&g_cs);
    std::string error;
    if (!g_enabled) error = "err pad injection disabled";
    else if (!game_frame_count(&now)) error = "err native frame_count unreadable";
    else if (start <= now) error = "err game-frame start is not in the future";
    if (error.empty()) {
        g_script = std::move(rows);
        g_script_start = start;
        g_script_end = start + g_script.size();
        g_script_on = true;
        g_script_game_frame = true;
        g_last_game_frame = now;
        g_have_game_frame = true;
        g_script_error.clear();
    }
    const auto count = g_script.size();
    LeaveCriticalSection(&g_cs);
    if (!error.empty()) return error;
    log("pad script %s: %llu rows, game frames [%u, %llu)", path.c_str(), count, start, start + count);
    return "ok " + std::to_string(count) + " " + std::to_string(start);
}

bool pad_script_running(uint64_t* end_frame) {
    EnterCriticalSection(&g_cs);
    bool on = g_script_on;
    *end_frame = g_script_end;
    LeaveCriticalSection(&g_cs);
    return on;
}

std::string pad_script_error() {
    EnterCriticalSection(&g_cs);
    auto error = g_script_error;
    LeaveCriticalSection(&g_cs);
    return error;
}

std::string pad_probe() {
    std::string r;
    for (DWORD i = 0; i < 4; i++) {
        XState st{};
        DWORD rc = g_real(i, &st);
        char buf[128];
        snprintf(buf, sizeof buf, "%s%lu:rc=%lu,pkt=%lu,btn=%04x,lx=%d,ly=%d,rx=%d,ry=%d", i ? " " : "", i, rc, st.packet,
                 st.pad.buttons, st.pad.lx, st.pad.ly, st.pad.rx, st.pad.ry);
        r += buf;
    }
    return r;
}

std::string pad_status() {
    EnterCriticalSection(&g_cs);
    char buf[256];
    snprintf(buf, sizeof buf, "enabled=%d source=%s frame=%lld total_polls=%llu cur=%04x,%u,%u,%d,%d,%d,%d",
             g_enabled, g_source ? "script" : "live", (long long)g_frame, g_total_polls, g_cur.buttons, g_cur.lt,
             g_cur.rt, g_cur.lx, g_cur.ly, g_cur.rx, g_cur.ry);
    std::string r = buf;
    if (g_script_game_frame) {
        std::string error = g_script_error.empty() ? "none" : g_script_error;
        for (char& c : error) if (c == ' ') c = '_';
        r += " script_clock=game script_start=" + std::to_string(g_script_start) +
             " script_end=" + std::to_string(g_script_end) + " native_frame=" +
             std::to_string(g_last_game_frame) + " script_error=" + error;
    }
    LeaveCriticalSection(&g_cs);
    return r;
}

std::string pad_poll_stats() {
    char buf[128];
    snprintf(buf, sizeof buf, "frame=%lld tid=%lu polls=%lld,%lld,%lld,%lld callers=", (long long)g_frame, g_poll_tid,
             (long long)g_idx_polls[0], (long long)g_idx_polls[1], (long long)g_idx_polls[2], (long long)g_idx_polls[3]);
    std::string r = buf;
    for (int i = 0; i < kCallers && g_caller_rva[i]; i++) {
        snprintf(buf, sizeof buf, "%s%llx:%lld", i ? "," : "", (unsigned long long)g_caller_rva[i], (long long)g_caller_n[i]);
        r += buf;
    }
    return r;
}
