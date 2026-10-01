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

// CalcDesiredVelocity replay: answers of the calls it makes, recorded inside the same pp_desvel call.
namespace {

struct Queue {
    std::vector<const ts::Call*> calls;
    size_t next = 0;
    const ts::Call* take(const char* what) {
        if (next >= calls.size()) {
            std::printf("frame %llu: translation calls %s more often than the game\n", (unsigned long long)g_frame, what);
            return nullptr;
        }
        return calls[next++];
    }
};

Queue g_head, g_pitch, g_mode, g_control;
bool g_probe = false;  // recording without the pp_q* hooks: those answers are 0 and the results are not counted
uint64_t g_unanswered = 0;

__m128 xmm0Of(const ts::Call* c) {
    __m128 v;
    std::memcpy(&v, c->post_regs().xmm[0], 16);
    return v;
}

}  // namespace

uint64_t liftImageBase = 0;

namespace tse::pedphys {

__m128 cameraHeading(uint64_t) {
    const ts::Call* c = g_head.take("cameraHeading");
    return c ? xmm0Of(c) : _mm_setzero_ps();
}
__m128 cameraPitch(uint64_t) {
    const ts::Call* c = g_pitch.take("cameraPitch");
    return c ? xmm0Of(c) : _mm_setzero_ps();
}
uint64_t cameraModeQuery(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t) {
    if (g_probe) {
        g_unanswered++;
        return 0;
    }
    const ts::Call* c = g_mode.take("cameraModeQuery");
    return c ? c->post_regs().rax : 0;
}
uint64_t playerControl(uint64_t) {
    if (g_probe) {
        g_unanswered++;
        return 0;
    }
    const ts::Call* c = g_control.take("playerControl");
    return c ? c->post_regs().rax : 0;
}

}  // namespace tse::pedphys

int main(int argc, char** argv) {
    using namespace tse;
    std::map<uint32_t, uint64_t> diffOffsets;
    uint64_t calls = 0, skipped = 0;
    struct TaskReplay {
        const char* hook;
        void (*fn)(uint64_t, uint64_t, uint64_t, float);
        ts::Checker check;
        uint64_t calls = 0, probed = 0, probeSame = 0;
        std::map<uint64_t, uint64_t> misses;
    };
    TaskReplay tasks[] = {{"pp_desvel", pedphys::desiredVelocity, {"ped_desired_velocity"}},
                          {"pp_angvel", pedphys::desiredAngularVelocity, {"ped_desired_angular_velocity"}}};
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

        liftImageBase = rec.image_base;
        tse::replay::setImage(rec.image_base);
        g_probe = !rec.hook_by_name("pp_q1b5f3d0");
        std::map<std::string, std::vector<ts::Call>> answers;
        for (const char* h : {"pp_camheading", "pp_camheading2", "pp_q1b5f3d0", "pp_q1b806f0"})
            if (rec.hook_by_name(h)) answers[h] = rec.calls(h);
        auto within = [&](const char* hook, const ts::Call& outer) {
            std::vector<const ts::Call*> v;
            for (const ts::Call& c : answers[hook])
                if (c.pre->tid == outer.pre->tid && idx(c.pre) > idx(outer.pre) && idx(c.post) < idx(outer.post))
                    v.push_back(&c);
            return v;
        };
        for (TaskReplay& t : tasks)
            for (const ts::Call& c : rec.calls(t.hook)) {
                g_frame = c.frame;
                replay::clearMemory();
                replay::addDumps(*c.pre);
                const ts::Regs& r = c.pre_regs();
                std::vector<uint8_t> zero(0x10);
                replay::addRegion(r.rdx, zero);
                g_head = {within("pp_camheading", c)};
                g_pitch = {within("pp_camheading2", c)};
                g_mode = {within("pp_q1b5f3d0", c)};
                g_control = {within("pp_q1b806f0", c)};
                uint64_t before = g_unanswered;
                t.fn(r.rcx, r.rdx, r.r8, r.xmm_f(3));
                t.calls++;
                for (Queue* q : {&g_head, &g_pitch, &g_mode, &g_control})
                    if (q->next != q->calls.size())
                        std::printf("frame %llu %s: the game made %zu %s calls, the translation %zu\n",
                                    (unsigned long long)g_frame, t.hook, q->calls.size(),
                                    q->calls[0]->hook->name.c_str(), q->next);
                for (auto& [addr, n] : replay::misses()) t.misses[addr] += n;
                auto want = c.post_dump("out");
                if (g_unanswered != before) {
                    t.probed++;
                    if (std::memcmp(replay::region(r.rdx, 0x10), want.data(), 0x10) == 0) t.probeSame++;
                    continue;
                }
                t.check.eq_bytes({replay::region(r.rdx, 0x10), 0x10}, want, "out", g_frame);
                t.check.eq_bytes({replay::region(r.rcx, 0x400), 0x400}, c.post_dump("task"), "task after", g_frame);
            }
    }
    std::printf("pre-steps %llu (%llu without velocity calls)\n", (unsigned long long)calls, (unsigned long long)skipped);
    for (auto& [o, n] : diffOffsets) std::printf("  ped +0x%x differs after the pre-step in %llu calls\n", o, (unsigned long long)n);
    int rc = g_check.report();
    for (TaskReplay& t : tasks) {
        std::printf("%s: %llu calls (%llu need answers the recording lacks, not compared; with 0 for those answers "
                    "the output equals the game's in %llu)\n",
                    t.hook, (unsigned long long)t.calls, (unsigned long long)t.probed, (unsigned long long)t.probeSame);
        for (auto& [addr, n] : t.misses) {
            uint64_t rel = addr - liftImageBase;
            if (rel < 0x6000000)
                std::printf("  read outside the recorded memory: img+0x%llx (%llu times)\n", (unsigned long long)rel,
                            (unsigned long long)n);
            else
                std::printf("  read outside the recorded memory: 0x%llx (%llu times)\n", (unsigned long long)addr,
                            (unsigned long long)n);
        }
        rc |= t.check.report() | (t.misses.empty() && t.probed == 0 ? 0 : 1);
    }
    return rc;
}
