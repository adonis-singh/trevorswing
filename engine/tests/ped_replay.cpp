// Replays GTA's ped physics pre-step 0x1b62070 (engine/src/physics/ped, translated by lift.py) on recordings
// made with gta-re/hook/specs/pedphys.spec: for every recorded pp_prestep call, the recorded ped, its matrix,
// its motion task and the two mode globals go into replay memory, the translation runs with the motion task
// velocity calls answered by the pp_angvel / pp_desvel calls recorded inside the same pre-step, and the test
// compares (1) the matrix the translation passes to those calls with the recorded one, (2) which of them it makes,
// (3) the ped bytes after the pre-step with the recorded post dump.
//
//   tse_ped_replay <recording dir> [...]
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../../tests/common/recording.h"
#include "../src/physics/ped/pedphys.h"
#include "lift_replay.h"

namespace {

struct Answer {
    const ts::Call* call = nullptr;
    bool used = false;
};

Answer g_ang, g_des;
ts::Checker g_check{"ped_prestep"};
uint64_t g_frame = 0;

void answer(Answer& a, const char* what, uint64_t out, uint64_t matrix) {
    if (!a.call) {
        std::printf("frame %llu: translation calls %s, the game did not\n", (unsigned long long)g_frame, what);
        g_check.failed++;
        g_check.checked++;
        return;
    }
    a.used = true;
    auto want = a.call->pre_dump("matrix");
    g_check.eq_bytes({reinterpret_cast<const uint8_t*>(matrix), 0x40}, want, what, g_frame);
    auto o = a.call->post_dump("out");
    std::memcpy(reinterpret_cast<void*>(out), o.data(), 0x10);
}

}  // namespace

namespace tse::pedphys {

uint64_t motionTask(uint64_t ped) {
    uint8_t* p = replay::region(ped, 0x1a00);
    uint64_t task;
    std::memcpy(&task, p + 0x1898, 8);
    if ((p[0x1092] & 4) || !task) {
        std::fprintf(stderr, "0x1b38e00: ped +0x1092 bit 2 set or no motion task at +0x1898 (not ported)\n");
        std::abort();
    }
    return task;
}

void angVel(uint64_t, uint64_t out, uint64_t matrix, float) { answer(g_ang, "angvel", out, matrix); }
void desVel(uint64_t, uint64_t out, uint64_t matrix, float) { answer(g_des, "desvel", out, matrix); }

uint64_t platformVf398(uint64_t) {
    std::fprintf(stderr, "ped on a moving platform: vf +0x398 not ported\n");
    std::abort();
}

}  // namespace tse::pedphys

int main(int argc, char** argv) {
    using namespace tse;
    std::map<uint32_t, uint64_t> diffOffsets;
    uint64_t calls = 0, skipped = 0;
    for (int a = 1; a < argc; a++) {
        auto rec = ts::Recording::load(argv[a]);
        auto pre = rec.calls("pp_prestep");
        auto ang = rec.calls("pp_angvel");
        auto des = rec.calls("pp_desvel");
        auto idx = [&](const ts::CallRecord* r) { return static_cast<size_t>(r - rec.records.data()); };
        auto inside = [&](const std::vector<ts::Call>& v, const ts::Call& outer) -> const ts::Call* {
            const ts::Call* hit = nullptr;
            for (auto& c : v)
                if (c.pre->tid == outer.pre->tid && idx(c.pre) > idx(outer.pre) && idx(c.post) < idx(outer.post)) {
                    if (hit) {
                        std::fprintf(stderr, "two %s calls inside one pre-step\n", c.hook->name.c_str());
                        std::abort();
                    }
                    hit = &c;
                }
            return hit;
        };
        for (const ts::Call& c : pre) {
            g_frame = c.frame;
            replay::clearMemory();
            replay::addDumps(*c.pre);
            pedphys::g_3e31acc = ts::at<uint32_t>(c.pre_dump("mode"), 0);
            pedphys::g_3e31b2e = ts::at<uint8_t>(c.pre_dump("skip"), 0);
            const ts::Regs& r = c.pre_regs();
            g_ang = {inside(ang, c)};
            g_des = {inside(des, c)};
            pedphys::preStep(reinterpret_cast<uint8_t*>(r.rcx), r.xmm_f(1), (r.r8 & 0xff) != 0, (r.r9 & 0xff) != 0);
            calls++;
            if (!g_ang.call && !g_des.call) skipped++;
            for (Answer* x : {&g_ang, &g_des})
                if (x->call && !x->used) {
                    std::printf("frame %llu: the game called %s, the translation did not\n",
                                (unsigned long long)g_frame, x->call->hook->name.c_str());
                    g_check.failed++;
                    g_check.checked++;
                }
            const uint8_t* got = replay::region(r.rcx, 0x1a00);
            auto want = c.post_dump("ped");
            g_check.checked++;
            bool same = true;
            for (uint32_t o = 0; o < 0x1a00; o += 4)
                if (std::memcmp(got + o, want.data() + o, 4) != 0) {
                    diffOffsets[o]++;
                    same = false;
                }
            if (!same) g_check.failed++;
            for (auto& [addr, n] : replay::misses())
                std::printf("frame %llu: read outside the recorded memory at 0x%llx (%llu times)\n",
                            (unsigned long long)g_frame, (unsigned long long)addr, (unsigned long long)n);
        }
    }
    std::printf("pre-steps %llu (%llu without velocity calls)\n", (unsigned long long)calls, (unsigned long long)skipped);
    for (auto& [o, n] : diffOffsets) std::printf("  ped +0x%x differs after the pre-step in %llu calls\n", o, (unsigned long long)n);
    return g_check.report();
}
