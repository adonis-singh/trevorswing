// Controller injection: the game loads xinput1_4.dll with LoadLibrary and polls XInputGetState through
// GetProcAddress pointers (nx::Input::GamepadXInput). We hook the export itself and own pad index 0.
//
// Script file: the line 'ms' first (a pad file of <frames> lines fails), then one line per step, '#' comments:
//   <ms> <buttons> <lt> <rt> <lx> <ly> <rx> <ry>
// buttons: '-' | hex (0x1000) | names joined with '+': UP DOWN LEFT RIGHT START BACK LS RS LB RB A B X Y
// A script starts on the frame tick after it is loaded and holds each line's state for <ms> of game time: a
// frame plays the line its start time (the sum of the frame dts before it, from frame_dt) falls in, so the
// inputs keep their game time whatever the frame rate. A frame never skips a line (a line shorter than a frame
// still gets one frame); the script ends at the first frame starting after the last line.
#include <algorithm>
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
static uint32_t g_source;  // 0 live, 1 + line index while a script plays
static DWORD g_packet;
struct ScriptLine {
    PadState pad;
    double end_s;  // game seconds from the script start
};
static std::vector<ScriptLine> g_script;
static uint64_t g_script_start;  // first frame of the script
static int g_line;               // line played on the previous frame, -1 before the first
static double g_elapsed;         // game seconds of the script frames so far
static bool g_script_on;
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

static DWORD WINAPI hk_get_state(DWORD idx, XState* st) {
    if (idx != 0 || !g_enabled) return g_real(idx, st);
    if (g_frame_from_xinput) xinput_frame_tick();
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

void pad_on_frame(uint64_t frame, const uint8_t* dt, uint32_t dt_len) {
    EnterCriticalSection(&g_cs);
    uint32_t polls = g_polls;
    g_polls = 0;
    if (g_script_on && frame >= g_script_start) {
        if (dt_len != 8) fatal("pad scripts play by game time: the spec needs 'frame_dt <expr> 8' (f64 seconds)");
        int n = (int)g_script.size(), target = 0;
        while (target < n && g_script[target].end_s <= g_elapsed) target++;
        if (target == n && g_line == n - 1) {
            g_script_on = false;
            log("pad script finished at frame %llu, %.3f s game time", frame, g_elapsed);
        } else {
            g_line = std::min(target, g_line + 1);
            double d;
            memcpy(&d, dt, 8);
            g_elapsed += d;
        }
    }
    if (g_script_on && frame >= g_script_start) {
        g_cur = g_script[g_line].pad;
        g_source = 1 + g_line;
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
    g_enabled = env("TS_PAD") == "on";
    HMODULE x = LoadLibraryW(L"xinput1_4.dll");
    if (!x) fatal("cannot load xinput1_4.dll");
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

int pad_load_script(const std::string& path) {
    std::ifstream f(path);
    if (!f) fatal("cannot open pad script %s", path.c_str());
    std::vector<ScriptLine> s;
    std::string line;
    int lineno = 0;
    long total_ms = 0;
    bool header = false;
    while (std::getline(f, line)) {
        lineno++;
        if (auto k = line.find('#'); k != std::string::npos) line.resize(k);
        std::istringstream ls(line);
        if (!header) {
            std::string w;
            if (!(ls >> w)) continue;
            if (w != "ms") fatal("%s: not a game-time pad script (first line 'ms'; harness/msm2.py timed_script)", path.c_str());
            header = true;
            continue;
        }
        long ms, lt, rt, lx, ly, rx, ry;
        std::string b;
        if (!(ls >> ms)) continue;
        if (!(ls >> b >> lt >> rt >> lx >> ly >> rx >> ry) || ms <= 0) fatal("%s:%d: bad pad line", path.c_str(), lineno);
        total_ms += ms;
        s.push_back({{parse_buttons(b), (uint8_t)lt, (uint8_t)rt, (int16_t)lx, (int16_t)ly, (int16_t)rx, (int16_t)ry},
                     total_ms / 1000.0});
    }
    if (s.empty()) fatal("%s: empty pad script", path.c_str());
    EnterCriticalSection(&g_cs);
    g_script = std::move(s);
    g_script_start = (uint64_t)g_frame + 1;
    g_line = -1;
    g_elapsed = 0;
    g_script_on = true;
    int n = (int)g_script.size();
    LeaveCriticalSection(&g_cs);
    log("pad script %s: %d lines, %ld ms game time from frame %llu", path.c_str(), n, total_ms, g_script_start);
    return n;
}

bool pad_script_running(uint64_t* start_frame) {
    EnterCriticalSection(&g_cs);
    bool on = g_script_on;
    *start_frame = g_script_start;
    LeaveCriticalSection(&g_cs);
    return on;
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
    LeaveCriticalSection(&g_cs);
    return buf;
}
