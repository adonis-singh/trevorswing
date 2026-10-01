// Differential test of the engine's game clock (engine/src/ambient/clock.cpp) against GTA5_Enhanced's CClock code,
// mapped from the runtime dump and called in-process (tests/math/pe.h). Random clock states (dates around leap years
// and month ends, out-of-range days and hours, many elapsed game minutes, every pause flag) are written into the
// exe's globals, the original runs, and the whole block 0x4712860..0x47128a8 plus 0x4712788/0x471278c is compared
// with the port. The calls into other systems (0x9b8160, 0x981750) and the re-key of the obfuscated value at
// 0x47128b0 (0x122e100) are stubbed.
//   tse_clock_oracle <GTA5_Enhanced.dump.exe> [cases]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>

#include "../../tests/math/pe.h"
#include "tse/clock.h"

using namespace tse::ambient;

namespace {

#define MS __attribute__((ms_abi))
using VoidFn = void(MS*)();
using HmsFn = void(MS*)(int, int, int);
using AddHmsFn = int(MS*)(int32_t*, int, int, int);
using AddMinFn = int(MS*)(int32_t*, int);
using AddDaysFn = void(MS*)(int32_t*, int);

MS void stub_void() {}

void patchJump(uint64_t at, const void* target) {
    uint8_t* p = reinterpret_cast<uint8_t*>(at);
    p[0] = 0x48, p[1] = 0xb8;
    std::memcpy(p + 2, &target, 8);
    p[10] = 0xff, p[11] = 0xe0;
}

[[noreturn]] void fatal(const std::string& m) {
    std::fprintf(stderr, "tse_clock_oracle: %s\n", m.c_str());
    std::exit(2);
}

struct Rng {
    std::mt19937_64 g;
    explicit Rng(uint64_t s) : g(s) {}
    uint32_t u32() { return static_cast<uint32_t>(g()); }
    int range(int lo, int hi) { return lo + static_cast<int>(g() % static_cast<uint64_t>(hi - lo + 1)); }
    bool chance(int pct) { return static_cast<int>(g() % 100) < pct; }
};

struct Count {
    const char* name;
    uint64_t checks = 0, bad = 0;
    void check(bool ok, const char* what, uint64_t i) {
        checks++;
        if (!ok && bad++ < 10) std::printf("MISMATCH %s case %llu: %s\n", name, static_cast<unsigned long long>(i), what);
    }
};

uint8_t* G(const pe::Image& e, uint64_t rva) { return reinterpret_cast<uint8_t*>(e.va(rva)); }

// The exe's clock globals <-> the port's struct.
void store(const pe::Image& e, const Clock& c) {
    std::memcpy(G(e, 0x4712860), &c.msPerMinute, 4);
    std::memcpy(G(e, 0x4712870), &c.weekday, 28);
    std::memcpy(G(e, 0x4712890), &c.lastMinuteMs, 4);
    std::memcpy(G(e, 0x4712894), &c.msInMinute, 4);
    *G(e, 0x471289c) = c.stopped;
    *G(e, 0x471289d) = c.paused;
    std::memcpy(G(e, 0x47128a0), &c.totalSeconds, 4);
    std::memcpy(G(e, 0x47128a4), &c.msAdvanced, 4);
    *G(e, 0x4712788) = c.timeSet;
    std::memcpy(G(e, 0x471278c), &c.mode, 4);
}
Clock load(const pe::Image& e) {
    Clock c;
    std::memcpy(&c.msPerMinute, G(e, 0x4712860), 4);
    std::memcpy(&c.weekday, G(e, 0x4712870), 28);
    std::memcpy(&c.lastMinuteMs, G(e, 0x4712890), 4);
    std::memcpy(&c.msInMinute, G(e, 0x4712894), 4);
    c.stopped = *G(e, 0x471289c);
    c.paused = *G(e, 0x471289d);
    std::memcpy(&c.totalSeconds, G(e, 0x47128a0), 4);
    std::memcpy(&c.msAdvanced, G(e, 0x47128a4), 4);
    c.timeSet = *G(e, 0x4712788);
    std::memcpy(&c.mode, G(e, 0x471278c), 4);
    return c;
}
bool same(const Clock& a, const Clock& b) {
    return std::memcmp(&a.msPerMinute, &b.msPerMinute, 4) == 0 && std::memcmp(&a.weekday, &b.weekday, 28) == 0 &&
           a.lastMinuteMs == b.lastMinuteMs && a.msInMinute == b.msInMinute && a.stopped == b.stopped &&
           a.paused == b.paused && a.totalSeconds == b.totalSeconds &&
           std::memcmp(&a.msAdvanced, &b.msAdvanced, 4) == 0 && a.timeSet == b.timeSet && a.mode == b.mode;
}
std::string show(const Clock& c) {
    char b[256];
    std::snprintf(b, sizeof b, "wd %d %04d-%02d-%02d %02d:%02d:%02d per %d last %u in %u st %d pa %d tot %d adv %a set %d mode %d",
                  c.weekday, c.year, c.month, c.day, c.hour, c.minute, c.second, c.msPerMinute, c.lastMinuteMs,
                  c.msInMinute, c.stopped, c.paused, c.totalSeconds, c.msAdvanced, c.timeSet, c.mode);
    return b;
}

int daysOf(int m, int y) {
    static const int d[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    bool leap = y % 400 == 0 || (y % 100 != 0 && y % 4 == 0);
    return m == 1 && leap ? 29 : d[m];
}

Clock randomClock(Rng& r) {
    Clock c;
    static const int perMinute[] = {2000, 1000, 1, 7, 60, 33333, 60000};
    c.msPerMinute = r.chance(70) ? perMinute[r.range(0, 6)] : r.range(1, 120000);
    static const int years[] = {1900, 1901, 1999, 2000, 2004, 2011, 2012, 2013, 2100, 2400};
    c.year = r.chance(60) ? years[r.range(0, 9)] : r.range(1850, 2500);
    c.month = r.range(0, 11);
    int dim = daysOf(c.month, c.year);
    c.day = r.chance(80) ? (r.chance(50) ? r.range(dim - 1, dim) : r.range(1, dim)) : r.range(-40, 70);
    c.weekday = r.range(-3, 9);
    c.hour = r.chance(85) ? (r.chance(40) ? 23 : r.range(0, 23)) : r.range(-30, 60);
    c.minute = r.chance(85) ? (r.chance(40) ? 59 : r.range(0, 59)) : r.range(-150, 200);
    c.second = r.chance(85) ? r.range(0, 59) : r.range(-150, 200);
    c.lastMinuteMs = r.u32();
    c.msInMinute = r.chance(80) ? static_cast<uint32_t>(r.range(0, c.msPerMinute)) : r.u32();
    c.stopped = r.chance(10);
    c.paused = r.chance(10) ? static_cast<uint8_t>(r.range(1, 255)) : (r.chance(5) ? 2 : 0);
    c.totalSeconds = static_cast<int32_t>(r.u32());
    uint32_t bits = r.u32();
    std::memcpy(&c.msAdvanced, &bits, 4);
    c.timeSet = r.chance(50);
    c.mode = r.chance(10) ? 1 : r.range(-2, 3);
    return c;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) fatal("usage: tse_clock_oracle <GTA5_Enhanced.dump.exe> [cases]");
    const uint64_t cases = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 300000;
    pe::Image exe = pe::map(argv[1]);
    pe::bind_imports(exe, [](const std::string&, const std::string&) -> uint64_t { return 0; });
    patchJump(exe.va(0x9b8160), reinterpret_cast<const void*>(&stub_void));
    patchJump(exe.va(0x981750), reinterpret_cast<const void*>(&stub_void));
    patchJump(exe.va(0x122e100), reinterpret_cast<const void*>(&stub_void));  // re-key of the value at 0x47128b0
    alignas(16) static uint8_t fakePlayerInfo[16] = {};  // [0x434a958]: player info, +8 player ped (none)
    uint64_t pinfo = reinterpret_cast<uint64_t>(fakePlayerInfo);
    std::memcpy(G(exe, 0x434a958), &pinfo, 8);

    auto update = reinterpret_cast<VoidFn>(exe.va(0x12b9010));
    auto setTime = reinterpret_cast<HmsFn>(exe.va(0x12b9830));
    auto addTime = reinterpret_cast<HmsFn>(exe.va(0x12b98c0));
    auto advanceTo = reinterpret_cast<HmsFn>(exe.va(0x12b9a30));
    auto addHms = reinterpret_cast<AddHmsFn>(exe.va(0x12b7b10));
    auto addMin = reinterpret_cast<AddMinFn>(exe.va(0x12b7c20));
    auto addDays = reinterpret_cast<AddDaysFn>(exe.va(0x12b7ea0));
    uint8_t* gTimer = G(exe, 0x2e97268);
    uint8_t* gPause = G(exe, 0x2e97414);
    uint8_t* gReplay = G(exe, 0x3e31acc);
    uint8_t* gNear = G(exe, 0x4712864);  // 0x4712864..0x471286f: not CClock's, must stay unchanged

    Rng r(20261001);
    Count cUpd{"clock_update"}, cSet{"set_clock_time"}, cAdd{"add_to_clock_time"}, cAdv{"advance_clock_time_to"},
        cHms{"add_hms"}, cMin{"add_minutes"}, cDays{"add_days"}, cOther{"untouched_bytes"};
    uint64_t minutesRun = 0, dayCarries = 0, pausedCases = 0, yearWraps = 0;

    for (uint64_t i = 0; i < cases; ++i) {
        Clock c = randomClock(r);
        uint8_t near[12];
        for (auto& b : near) b = static_cast<uint8_t>(r.u32());
        std::memcpy(gNear, near, 12);
        const int kind = static_cast<int>(i % 7);
        if (kind == 0) {
            ClockFrame f;
            f.gamePaused = r.chance(5);
            f.replayMode = r.chance(5) ? 2 : r.range(0, 3) == 2 ? 0 : r.range(0, 1);
            uint32_t span = static_cast<uint32_t>(c.msPerMinute) * static_cast<uint32_t>(r.chance(70) ? r.range(0, 3) : r.range(0, 3000));
            f.timerMs = c.lastMinuteMs + span + static_cast<uint32_t>(r.range(0, c.msPerMinute));
            if (r.chance(5)) f.timerMs = c.lastMinuteMs - static_cast<uint32_t>(r.range(1, 1000000));  // timer behind
            if (r.chance(3)) f.timerMs = c.lastMinuteMs + 0x80000000u + r.u32() % 0x7fffffffu;   // elapsed < 0 as int
            const bool held = f.gamePaused || f.replayMode == 2 || c.stopped || (c.paused & 1) || c.mode == 1;
            pausedCases += held;
            std::memcpy(gTimer, &f.timerMs, 4);
            for (int k = 0; k < 4; k++) gPause[k] = 0;
            if (f.gamePaused) gPause[r.range(0, 3)] = static_cast<uint8_t>(r.range(1, 255));
            std::memcpy(gReplay, &f.replayMode, 4);
            store(exe, c);
            Clock before = c;
            update();
            clockUpdate(c, f);
            Clock e = load(exe);
            if (e.year != before.year) yearWraps++;
            if (e.day != before.day) dayCarries++;
            if (!held && e.lastMinuteMs > before.lastMinuteMs && f.timerMs >= before.lastMinuteMs)
                minutesRun += (e.lastMinuteMs - before.lastMinuteMs) / static_cast<uint32_t>(c.msPerMinute);
            bool ok = same(e, c);
            cUpd.check(ok, ok ? "" : ("\n  before " + show(before) + "\n  exe    " + show(e) + "\n  port   " + show(c)).c_str(), i);
        } else if (kind <= 3) {
            int h = r.chance(80) ? r.range(0, 23) : r.range(-50, 80), m = r.chance(80) ? r.range(0, 59) : r.range(-200, 300),
                s = r.chance(80) ? r.range(0, 59) : r.range(-200, 300);
            uint32_t timer = r.u32();
            std::memcpy(gTimer, &timer, 4);
            store(exe, c);
            Clock before = c;
            Count* cnt = kind == 1 ? &cSet : kind == 2 ? &cAdd : &cAdv;
            if (kind == 1) setTime(h, m, s), clockSetTime(c, h, m, s, timer);
            if (kind == 2) addTime(h, m, s), clockAddTime(c, h, m, s);
            if (kind == 3) advanceTo(h, m, s), clockAdvanceTo(c, h, m, s, timer);
            Clock e = load(exe);
            bool ok = same(e, c);
            char args[64];
            std::snprintf(args, sizeof args, "(%d, %d, %d)", h, m, s);
            cnt->check(ok, ok ? "" : (std::string(args) + "\n  before " + show(before) + "\n  exe    " + show(e) + "\n  port   " + show(c)).c_str(), i);
        } else {
            int32_t a[4] = {c.hour, c.minute, c.second, 0}, b[4];
            int32_t d[4] = {c.weekday, c.day, c.month, c.year}, dd[4];
            std::memcpy(b, a, 16), std::memcpy(dd, d, 16);
            int h = r.range(-60, 60), m = r.chance(70) ? r.range(-90, 90) : r.range(-5000, 5000), s = r.range(-500, 500);
            if (kind == 4) {
                int re = addHms(a, h, m, s), rp = clockAddHms(b, h, m, s);
                cHms.check(re == rp && std::memcmp(a, b, 16) == 0, "add_hms", i);
            } else if (kind == 5) {
                int re = addMin(a, m), rp = clockAddMinutes(b, m);
                cMin.check(re == rp && std::memcmp(a, b, 16) == 0, "add_minutes", i);
            } else {
                int n = r.chance(70) ? r.range(-3, 3) : r.range(-800, 800);
                addDays(d, n), clockAddDays(dd, n);
                char w[160];
                std::snprintf(w, sizeof w, "add_days %d: exe %d-%d-%d port %d-%d-%d", n, d[3], d[2], d[1], dd[3], dd[2], dd[1]);
                cDays.check(std::memcmp(d, dd, 16) == 0, w, i);
            }
        }
        cOther.check(std::memcmp(gNear, near, 12) == 0, "0x4712864..0x471286f changed", i);
    }
    uint64_t bad = 0;
    for (Count* c : {&cUpd, &cSet, &cAdd, &cAdv, &cHms, &cMin, &cDays, &cOther}) {
        std::printf("%-22s %10llu checks %6llu mismatches\n", c->name, static_cast<unsigned long long>(c->checks),
                    static_cast<unsigned long long>(c->bad));
        bad += c->bad;
    }
    std::printf("coverage: %llu game minutes run, %llu day changes, %llu year changes, %llu held/paused updates\n",
                static_cast<unsigned long long>(minutesRun), static_cast<unsigned long long>(dayCarries),
                static_cast<unsigned long long>(yearWraps), static_cast<unsigned long long>(pausedCases));
    std::printf("%s\n", bad ? "FAIL" : "PASS");
    return bad ? 1 : 0;
}
