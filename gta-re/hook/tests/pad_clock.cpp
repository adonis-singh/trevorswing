// Actual production control/XInput entries, using the spec's frame_count watch on changing native memory.
#include "common.h"
#include "MinHook.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

uintptr_t g_image_base;
uint64_t g_image_size;
std::string g_repo, g_dir;
void log(const char*, ...) {}
[[noreturn]] void fatal(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    std::exit(1);
}

#include "../src/pad.cpp"
#include "../src/ctl.cpp"

static unsigned checks;
static void check(bool ok, const char* why) {
    ++checks;
    if (!ok) fatal("check %u: %s\n", checks, why);
}
static DWORD WINAPI real_get_state(DWORD, XState*) { return ERROR_DEVICE_NOT_CONNECTED; }
static uint32_t* native_frame;
static XState poll() {
    XState out{};
    const PadState previous = g_last_returned;
    const DWORD packet = g_packet;
    check(hk_get_state(0, &out) == ERROR_SUCCESS, "injected pad disconnected");
    check(out.packet == packet + (memcmp(&previous, &out.pad, sizeof previous) != 0), "packet change differs from pad change");
    return out;
}
static std::string arm(const std::string& path, uint32_t n) {
    return handle("script_at_game_frame " + path + " \t " + std::to_string(n) + " \t");
}
static void rejected(const std::string& command) {
    const auto start = g_script_start, end = g_script_end;
    const auto rows = g_script;
    check(handle(command).starts_with("err "), "invalid command accepted");
    check(start == g_script_start && end == g_script_end && rows.size() == g_script.size() &&
          !memcmp(rows.data(), g_script.data(), rows.size() * sizeof(PadState)), "rejected command replaced script");
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    g_repo = argv[1];
    g_image_base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
    const auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(g_image_base);
    g_image_size = reinterpret_cast<IMAGE_NT_HEADERS64*>(g_image_base + dos->e_lfanew)->OptionalHeader.SizeOfImage;
    check(MH_Initialize() == MH_OK, "MinHook initialization");
    hooks_init();
    InitializeCriticalSection(&g_cs);
    g_real = real_get_state;
    g_enabled = true;
    const std::string script = g_repo + "\\script rows.pad";
    const std::string empty = g_repo + "\\empty.pad";
    check(arm(script, 1000).starts_with("err no frame source"), "missing frame source accepted");
    g_frame_from_xinput = true;
    check(arm(script, 1000) == "err native frame_count unreadable", "missing watch accepted");
    native_frame = static_cast<uint32_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    check(native_frame != nullptr, "native counter allocation");
    *native_frame = 990;
    const std::string spec = g_repo + "\\clock.spec";
    FILE* f = fopen(spec.c_str(), "w");
    check(f != nullptr, "spec file");
    fprintf(f, "frame_source xinput\nwatch frame_count 0x%llx 4\n", reinterpret_cast<uint64_t>(native_frame));
    fclose(f);
    load_spec(spec);
    check(arm(script, 1000) == "ok 160 1000", "future script rejected or rows misparsed");
    for (const char* bad : {"", "-1", "+1000", "1000x", "4294967296", "9999999999999999999999"})
        rejected("script_at_game_frame " + script + " " + bad);
    rejected("script_at_game_frame");
    rejected("script_at_game_frame " + script + " 990");
    rejected("script_at_game_frame " + script + " 989");
    rejected("script_at_game_frame " + script + " 4294967290");
    rejected("script_at_game_frame " + empty + " 1000");
    pad_set_enabled(false);
    rejected("script_at_game_frame " + script + " 1000");
    pad_set_enabled(true);

    // Arbitrary poll duplication/gaps; Python checks recorded native counts against independently expanded file rows.
    rec_start("scheduled");
    FILE* returned = fopen((g_repo + "\\returns.csv").c_str(), "w");
    check(returned != nullptr, "return log");
    fprintf(returned, "poll_frame,native_frame,packet,buttons,lt,rt,lx,ly,rx,ry\n");
    unsigned duplicate_polls = 0, skipped_native = 0;
    for (uint32_t n = 998; n <= 1160; ++n) {
        if (n > 1000 && n < 1159 && n % 17 == 0) { ++skipped_native; continue; }
        *native_frame = n;
        for (unsigned j = 0; j < 1 + n % 3; ++j) {
            auto out = poll();
            if (j) ++duplicate_polls;
            fprintf(returned, "%lld,%u,%lu,%u,%u,%u,%d,%d,%d,%d\n", static_cast<long long>(g_frame), n,
                    static_cast<unsigned long>(out.packet), out.pad.buttons, out.pad.lt, out.pad.rt,
                    out.pad.lx, out.pad.ly, out.pad.rx, out.pad.ry);
            const auto frame = g_frame;
            check(hk_get_state(1, &out) == ERROR_DEVICE_NOT_CONNECTED && g_frame == frame, "pad1 changed pad0 clock");
        }
    }
    fclose(returned);
    rec_stop();
    uint64_t end;
    check(!pad_script_running(&end) && end == 1160 && pad_script_error().empty(), "completion window/error");
    check(pad_status().find("script_clock=game script_start=1000 script_end=1160 native_frame=1160 script_error=none") != std::string::npos,
          "native clock status/provenance absent");
    check(handle("wait_script").starts_with("done "), "completed script did not report success");
    check(duplicate_polls && skipped_native, "duplicate/gap fixture not exercised");

    // Abort safely and surface the error through wait_script; a new valid arm clears it.
    *native_frame = 2000;
    check(arm(script, 2010) == "ok 160 2010", "rearm");
    DWORD old;
    check(VirtualProtect(native_frame, 0x1000, PAGE_NOACCESS, &old), "protect native count");
    auto out = poll();
    check(!g_script_on && !g_source && handle("wait_script") == "err native frame_count unreadable", "unreadable count not aborted");
    check(!memcmp(&out.pad, &g_live, sizeof(PadState)), "unreadable count replayed stale pad");
    check(arm(script, 2010) == "err native frame_count unreadable", "unreadable count armed");
    check(VirtualProtect(native_frame, 0x1000, PAGE_READWRITE, &old), "restore native count");
    check(arm(script, 2010) == "ok 160 2010" && pad_script_error().empty(), "rearm did not clear error");
    check(VirtualProtect(native_frame, 0x1000, PAGE_READWRITE | PAGE_GUARD, &old), "guard native count");
    poll();
    MEMORY_BASIC_INFORMATION mbi{};
    VirtualQuery(native_frame, &mbi, sizeof mbi);
    check((mbi.Protect & PAGE_GUARD) && handle("wait_script") == "err native frame_count unreadable", "guard consumed or script survived");
    check(VirtualProtect(native_frame, 0x1000, PAGE_READWRITE, &old), "restore guarded count");
    check(arm(script, 2010) == "ok 160 2010", "backwards rearm");
    *native_frame = 1999;
    poll();
    check(handle("wait_script") == "err native frame_count moved backwards", "counter regression accepted");
    *native_frame = 2000;
    check(arm(script, 2010) == "ok 160 2010", "disabled rearm");
    pad_set_enabled(false);
    XState ignored{};
    check(hk_get_state(0, &ignored) == ERROR_DEVICE_NOT_CONNECTED && handle("wait_script") == "err pad injection disabled",
          "disabled script silently continued");
    pad_set_enabled(true);
    check(arm(script, 2010) == "ok 160 2010", "freed rearm");
    check(VirtualFree(native_frame, 0, MEM_RELEASE), "free count page");
    poll();
    check(handle("wait_script") == "err native frame_count unreadable", "freed count survived");

    // Existing poll-frame mode still runs without any readable native counter.
    // Reserve the freed address as unreadable: later recorder allocations may otherwise reuse it.
    check(VirtualAlloc(native_frame, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_NOACCESS) == native_frame, "reserve unreadable counter address");
    const auto legacy_start = static_cast<uint64_t>(g_frame) + 1;
    check(handle("script " + script) == "ok 160 " + std::to_string(legacy_start), "legacy start changed");
    check(!g_script_game_frame && pad_script_error().empty() && pad_status().find("script_clock") == std::string::npos,
          "legacy mode/status changed");
    rec_start("legacy");
    for (unsigned i = 0; i <= 160; ++i) poll();
    rec_stop();
    check(!pad_script_running(&end) && end == legacy_start + 160 && handle("wait_script").starts_with("done "), "legacy completion changed");
    printf("PASS %u production checks; %u duplicate polls, %u native gaps; protected/guarded/freed/backwards/disabled aborts, legacy unchanged\n",
           checks, duplicate_polls, skipped_native);
    return 0;
}
