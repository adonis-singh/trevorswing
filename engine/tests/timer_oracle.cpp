// Differential test of the translated GTA timers (engine/src/ambient/gta_timer.cpp: the static initialiser 0x158bf0
// and the per-frame update 0x158d20) against GTA5_Enhanced's own code, mapped from the runtime dump and called
// in-process (tests/math/pe.h). Both sides run the initialiser on the same globals, then every case sets the
// configuration 0x286ba50..0x286ba64, the seconds per tick 0x2e1dab8 and the pause flags 0x2e97414..0x2e97425 at
// random and runs frames whose two counter reads (QueryPerformanceCounter 0x12c8a0, one fake for both sides) step
// by 60 Hz frames with jitter, stalls and hitches. Each frame: globals are saved, the exe runs, the result is kept,
// they are restored and the translation runs on the same memory; globals and counter reads must be equal.
//   tse_timer_oracle <GTA5_Enhanced.dump.exe> [cases]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include "ambient_fake_host.h"
#include "tse/gta_timer.h"

using namespace ambient_oracle;

namespace {

// the globals the timer code reads or writes; 0x47669a2 (0x1411bc0's flag) stays 0 as in the dump
constexpr struct {
    uint64_t rva, size;
    const char* label;
} kTimerRegions[] = {
    {0x286ba40, 0x30, "config"}, {0x2e1da40, 0x80, "stats"}, {0x2e97200, 0x240, "timers"},
    {0x47669a0, 0x60, "1411bc0"}, {0x4819930, 0x10, "1c12480"},
};

std::vector<uint8_t> regionsOut(const Exe& e) {
    std::vector<uint8_t> out;
    for (auto& r : kTimerRegions) {
        auto p = reinterpret_cast<const uint8_t*>(e.at(r.rva));
        out.insert(out.end(), p, p + r.size);
    }
    return out;
}
void regionsIn(const Exe& e, const std::vector<uint8_t>& in) {
    size_t at = 0;
    for (auto& r : kTimerRegions) std::memcpy(reinterpret_cast<void*>(e.at(r.rva)), in.data() + at, r.size), at += r.size;
}
// prints the first difference, false when equal
bool report(const std::string& what, const std::vector<uint8_t>& exe, const std::vector<uint8_t>& port) {
    if (exe == port) return false;
    std::printf("MISMATCH %s", what.c_str());
    size_t at = 0;
    for (auto& r : kTimerRegions) {
        for (size_t k = 0; k < r.size; k++)
            if (exe[at + k] != port[at + k]) {
                std::printf(", %s +%#zx exe %02x port %02x", r.label, k, exe[at + k], port[at + k]);
                break;
            }
        at += r.size;
    }
    std::printf("\n");
    return true;
}

// the frame's counter values, handed out in order
uint64_t g_counter[2];
int g_reads = 0;
uint64_t nextCounter() {
    if (g_reads >= 2) fatal(std::string(g_phase) + ": more than two counter reads");
    return g_counter[g_reads++];
}
MS uint64_t exe_counter() { return nextCounter(); }
struct OracleTimerHost final : tse::timer::TimerHost {
    uint64_t counter() override { return nextCounter(); }
} g_timerHost;

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) fatal("usage: tse_timer_oracle <GTA5_Enhanced.dump.exe> [cases]");
    const uint64_t cases = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 2000;

    Exe ex = mapExe(argv[1]);
    auto at = [&](uint64_t rva) { return ex.at(rva); };
    patchJump(at(0x12c8a0), (const void*)&exe_counter);
    auto exeInit = reinterpret_cast<void(MS*)()>(at(0x158bf0));
    auto exeUpdate = reinterpret_cast<void(MS*)()>(at(0x158d20));

    std::mt19937_64 rng(7121);
    auto coin = [&](int pct) { return int(rng() % 100) < pct; };
    auto uni = [&](float lo, float hi) { return lo + (hi - lo) * float((rng() >> 40) * (1.0 / (1ull << 24))); };

    uint64_t mismatches = 0, frames = 0, changed = 0;
    std::vector<uint8_t> saved = regionsOut(ex);
    g_phase = "exe init";
    exeInit();
    put<float>(at(0x2e1dab8), 1.0f / float(int64_t(10000000)));
    std::vector<uint8_t> exeOut = regionsOut(ex);
    regionsIn(ex, saved);
    g_phase = "translation init";
    tse::timer::timerInit(10000000);
    if (report("init", exeOut, regionsOut(ex))) mismatches++, regionsIn(ex, exeOut);

    uint64_t now = 0x4ee3ec5925ull;
    for (uint64_t c = 0; c < cases && mismatches < 10; c++) {
        if (coin(30)) {
            for (uint64_t a = 0x286ba50; a < 0x286ba60; a += 4) put<float>(at(a), coin(60) ? 1.0f : uni(0, 3));
            put<float>(at(0x286ba60), coin(50) ? 0.00033333333f : uni(0, 0.02f));
            put<float>(at(0x286ba64), coin(50) ? 0.06666667f : uni(0.01f, 0.5f));
        }
        if (coin(20)) put<float>(at(0x2e1dab8), 1.0f / float(int64_t(coin(50) ? 10000000 : 1000000 + rng() % 30000000)));
        for (uint64_t a = 0x2e97414; a <= 0x2e97425; a++) put<uint8_t>(at(a), coin(85) ? 0 : 1);
        for (int f = 0; f < 50 && mismatches < 10; f++) {
            if (coin(3)) put<uint8_t>(at(0x2e97414 + rng() % 0x12), uint8_t(coin(50)));
            const uint64_t step = coin(4) ? 0 : coin(4) ? rng() % 100000000 : 166667 + rng() % 20000 - 10000;
            now += step;
            g_counter[0] = now, g_counter[1] = now + rng() % 400;
            saved = regionsOut(ex);
            g_reads = 0, g_phase = "exe";
            exeUpdate();
            const int exeReads = g_reads;
            exeOut = regionsOut(ex);
            regionsIn(ex, saved);
            g_reads = 0, g_phase = "translation";
            tse::timer::timerUpdate(g_timerHost);
            const std::vector<uint8_t> portOut = regionsOut(ex);
            frames++;
            for (size_t k = 0; k < saved.size(); k++) changed += saved[k] != exeOut[k];
            const std::string what = "case " + std::to_string(c) + " frame " + std::to_string(f);
            if (exeReads != g_reads)
                std::printf("MISMATCH %s: counter reads exe %d port %d\n", what.c_str(), exeReads, g_reads), mismatches++;
            if (report(what, exeOut, portOut)) mismatches++, regionsIn(ex, exeOut);
        }
    }
    std::printf("timer oracle: %llu cases, %llu timer updates, %llu bytes written by the exe; %llu mismatches\n",
                (unsigned long long)cases, (unsigned long long)frames, (unsigned long long)changed,
                (unsigned long long)mismatches);
    return mismatches != 0;
}
