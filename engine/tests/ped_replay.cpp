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
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "../../tests/common/recording.h"
#include "../src/physics/ped/pedphys.h"
#include "lift_replay.h"

uint64_t liftImageBase = 0;

namespace {

struct Answer {
    const ts::Call* call = nullptr;
    bool used = false;
};

Answer g_ang, g_des;
ts::Checker g_check{"ped_prestep"};
uint64_t g_frame = 0;
uint64_t g_rootDesVel = 0;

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
void desVel(uint64_t task, uint64_t out, uint64_t matrix, float dt) {
    uint64_t vtable;
    std::memcpy(&vtable, replay::region(task, 8), 8);
    if (vtable - liftImageBase == kRootMotionTaskVtable) {
        g_rootDesVel++;
        rootDesiredVelocity(task, out, matrix, dt);
        return;
    }
    answer(g_des, "desvel", out, matrix);
}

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
    const ts::Call* take() {
        if (next >= calls.size()) return nullptr;
        return calls[next++];
    }
};

Queue g_head, g_pitch, g_mode, g_control;
// Calls the recording has no answer for (no pp_q* hooks, or the hook's per-frame cap dropped it) get 0; the
// results of a task call that needed one are not counted.
bool g_probe = false;

// tse_ped_dump_trace --job output: the collider after the original job, per pj_vel call (TSE_JOB_ORACLE=file).
struct JobOracle {
    std::vector<uint8_t> bytes;
    static constexpr size_t kRecord = 4 + 0x320;
    bool ok(size_t i) const { return (i + 1) * kRecord <= bytes.size() && bytes[i * kRecord] == 1; }
    const uint8_t* col(size_t i) const { return bytes.data() + i * kRecord + 4; }
};
JobOracle* g_jobOracle = nullptr;
uint64_t g_unanswered = 0;

bool hasDump(const ts::Call& c, uint8_t phase, const char* label) {
    for (const ts::DumpDef& d : c.hook->dumps)
        if (d.phase == phase && d.label == label) return true;
    return false;
}

__m128 xmm0Of(const ts::Call* c) {
    __m128 v;
    std::memcpy(&v, c->post_regs().xmm[0], 16);
    return v;
}

}  // namespace

namespace tse::pedphys {

const ts::Call* recorded(Queue& q) {
    const ts::Call* c = g_probe ? nullptr : q.take();
    if (!c) g_unanswered++;
    return c;
}

__m128 cameraHeading(uint64_t) {
    const ts::Call* c = recorded(g_head);
    return c ? xmm0Of(c) : _mm_setzero_ps();
}
__m128 cameraPitch(uint64_t) {
    const ts::Call* c = recorded(g_pitch);
    return c ? xmm0Of(c) : _mm_setzero_ps();
}
uint64_t cameraModeQuery(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t) {
    const ts::Call* c = recorded(g_mode);
    return c ? c->post_regs().rax : 0;
}
uint64_t playerControl(uint64_t) {
    const ts::Call* c = recorded(g_control);
    return c ? c->post_regs().rax : 0;
}

}  // namespace tse::pedphys

int main(int argc, char** argv) {
    using namespace tse;
    _mm_setcsr(pedphys::kGtaMxcsr);
    std::map<uint32_t, uint64_t> diffOffsets;
    uint64_t concurrent380 = 0;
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
    ts::Checker applyCheck{"ped_apply_velocity"};
    uint64_t applyCalls = 0, applyNoLevel = 0;
    std::map<uint64_t, uint64_t> applyMisses;
    std::map<std::string, std::map<uint32_t, uint64_t>> applyDiffs;
    ts::Checker jobCheck{"collider_job"};
    uint64_t jobRuns = 0, jobOutside = 0, jobNoMatrix = 0, jobOracleMissing = 0, jobRenorm = 0, jobConcurrent = 0;
    std::map<uint32_t, uint64_t> jobOracleDiffs;
    if (const char* o = std::getenv("TSE_JOB_ORACLE")) {
        std::ifstream in(o, std::ios::binary);
        g_jobOracle = new JobOracle{{std::istreambuf_iterator<char>(in), {}}};
    }
    std::map<uint32_t, uint64_t> jobModes, jobDiffs;
    std::map<uint64_t, uint64_t> jobMisses;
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
        liftImageBase = rec.image_base;
        tse::replay::setImage(rec.image_base);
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
            // ped +0x380..+0x38c (a world position) is written by another thread; 0x1b62070 never addresses it.
            if (std::memcmp(c.pre_dump("ped").data() + 0x380, want.data() + 0x380, 0x10) != 0) concurrent380++;
            for (uint32_t o = 0; o < 0x1a00; o += 4)
                if (o >= 0x380 && o < 0x390) {
                    continue;
                } else if (std::memcmp(got + o, want.data() + o, 4) != 0) {
                    if (diffOffsets[o]++ < 3)
                        std::printf("frame %llu: ped +0x%x before %08x, translation %08x, game %08x\n",
                                    (unsigned long long)g_frame, o, ts::at<uint32_t>(c.pre_dump("ped"), o),
                                    ts::at<uint32_t>({got, 0x1a00}, o), ts::at<uint32_t>(want, o));
                    same = false;
                }
            if (!same) g_check.failed++;
            for (auto& [addr, n] : replay::misses())
                std::printf("frame %llu: read outside the recorded memory at 0x%llx (%llu times)\n",
                            (unsigned long long)g_frame, (unsigned long long)addr, (unsigned long long)n);
        }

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

        // 0x1b610b0: the physics level entry of the ped's instance (level [img+0x44696b8], entries at its +0x50,
        // 0x30 bytes each, index u16 at instance +0x18) is not recordable with the spec grammar; the replay
        // gives it state 2 (active), so the activation branch (state 1, 0x107d180) is not tested.
        for (const ts::Call& c : rec.calls("pp_apply")) {
            g_frame = c.frame;
            replay::clearMemory();
            replay::addDumps(*c.pre);
            const ts::Regs& r = c.pre_regs();
            if (hasDump(c, 0, "phlevel")) {
                uint64_t entries = ts::at<uint64_t>(c.pre_dump("phlevel"), 0x50);
                uint64_t inst = ts::at<uint64_t>(c.pre_dump("ped"), 0x30);
                uint16_t index = ts::at<uint16_t>(c.pre_dump("ped_inst"), 0x18);
                std::vector<uint8_t> entry(0x30);
                uint64_t word = inst | 2;
                std::memcpy(entry.data() + 0x20, &word, 8);
                replay::addRegion(entries + uint64_t(index) * 0x30, entry);
            } else {
                applyNoLevel++;
            }
            pedphys::applyVelocity(r.rcx, r.xmm_f(1), r.r8);
            applyCalls++;
            for (auto& [addr, n] : replay::misses()) applyMisses[addr] += n;
            struct Obj {
                const char* label;
                uint64_t addr;
                size_t size;
            };
            for (Obj o : {Obj{"ped", r.rcx, 0x1a00}, Obj{"collider", r.r8, 0x400},
                          Obj{"motion_task", ts::at<uint64_t>(c.pre_dump("ped"), 0x1898), 0x400}}) {
                if (!hasDump(c, 1, o.label)) continue;
                auto want = c.post_dump(o.label);
                const uint8_t* got = replay::region(o.addr, o.size);
                applyCheck.checked++;
                bool same = true;
                for (uint32_t w = 0; w < o.size; w += 4)
                    if (std::memcmp(got + w, want.data() + w, 4) != 0) {
                        applyDiffs[o.label][w]++;
                        same = false;
                    }
                if (!same) applyCheck.failed++;
            }
        }

        // Collider job 0x1077ec0 on the player's collider alone: the recorded job (mode, dt, globals) with its work
        // list replaced by the one collider, the collider and its instance as 0x10768f0 (pj_vel) saw them; expected
        // is the collider as 0x1076ce0 (pj_mat) left it, with +0x265 |= 4 (the job marks it after the matrix).
        bool jobHooks = rec.hook_by_name("pj_vel") != nullptr;
        auto jobCalls = jobHooks ? rec.calls("pj_job") : std::vector<ts::Call>{};
        auto matCalls = jobHooks ? rec.calls("pj_mat") : std::vector<ts::Call>{};
        size_t velIndex = 0;
        for (const ts::Call& v : jobHooks ? rec.calls("pj_vel") : std::vector<ts::Call>{}) {
            g_frame = v.frame;
            size_t vi = velIndex++;
            const ts::Call* job = nullptr;
            for (const ts::Call& j : jobCalls)
                if (j.pre->tid == v.pre->tid && idx(j.pre) < idx(v.pre) && idx(v.post) < idx(j.post)) job = &j;
            if (!job) {
                jobOutside++;
                continue;
            }
            const ts::Call* mat = nullptr;
            for (const ts::Call& m : matCalls)
                if (m.pre->tid == v.pre->tid && idx(m.pre) > idx(v.post) && idx(m.post) < idx(job->post)) {
                    mat = &m;
                    break;
                }
            replay::clearMemory();
            replay::addDumps(*job->pre);
            replay::addDumps(*v.pre);
            uint64_t col = v.pre_regs().rcx;
            static uint32_t counter;
            static uint16_t index;
            static uint64_t array;
            static uint8_t outFlag;
            static uint8_t jobCopy[0x110];
            counter = 0;
            index = 0;
            array = col;
            outFlag = 0;
            auto jb = job->pre_dump("job");
            std::memcpy(jobCopy, jb.data(), sizeof jobCopy);
            auto put = [](size_t o, uint64_t val, size_t n) { std::memcpy(jobCopy + o, &val, n); };
            put(0x90, reinterpret_cast<uint64_t>(&counter), 8);
            put(0x98, 1, 4);
            put(0xa0, reinterpret_cast<uint64_t>(&index), 8);
            put(0xa8, reinterpret_cast<uint64_t>(&array), 8);
            put(0xe0, reinterpret_cast<uint64_t>(&outFlag), 8);
            if (!hasDump(v, 0, "sleep")) put(0xd0, 0, 1);  // the sleep tracker update 0x1076270 needs [collider+0x20]
            for (auto [p, n] : {std::pair<const void*, size_t>{&counter, 4}, {&index, 2}, {&array, 8}, {&outFlag, 1},
                                {jobCopy, sizeof jobCopy}})
                liftHostRange(p, n);
            pedphys::colliderJob(reinterpret_cast<uint64_t>(jobCopy));
            jobRuns++;
            if (g_jobOracle) {
                if (!g_jobOracle->ok(vi)) {
                    jobOracleMissing++;
                } else {
                    const uint8_t* o = g_jobOracle->col(vi);
                    const uint8_t* t = replay::region(col, 0x320);
                    for (uint32_t w = 0; w < 0x320; w += 4)
                        if (std::memcmp(t + w, o + w, 4) != 0 && jobOracleDiffs[w]++ < 3) {
                            uint32_t a, b;
                            std::memcpy(&a, t + w, 4);
                            std::memcpy(&b, o + w, 4);
                            std::printf("  oracle: collider +0x%x translation %08x original code %08x\n", w, a, b);
                        }
                }
            }
            jobModes[ts::at<uint32_t>(jb, 0x88)]++;
            for (auto& [addr, n] : replay::misses()) jobMisses[addr] += n;
            if (!mat) {
                jobNoMatrix++;
                continue;
            }
            // After the matrix the job sets +0x265 bit 2 and increments +0x264; at 0x21 it re-orthonormalises the orientation (0x1077c20)
            // and resets the counter, which pj_mat's post state cannot show (pj_job's post dumps can).
            if (v.pre_dump("col")[0x264] == 0x20) {
                jobRenorm++;
                continue;
            }
            std::vector<uint8_t> want(mat->post_dump("col").begin(), mat->post_dump("col").end());
            want[0x264]++;
            want[0x265] |= 4;
            const uint8_t* got = replay::region(col, 0x320);
            // +0x2b0..+0x30c (a world matrix and a vector) is written by another thread during the job: no store of the
            // mode 1 path addresses it, and where it differs the game's value is already in pj_mat's pre dump.
            auto velPre = v.pre_dump("col");
            if (std::memcmp(velPre.data() + 0x2b0, want.data() + 0x2b0, 0x60) != 0) {
                jobConcurrent++;
                std::memcpy(want.data() + 0x2b0, velPre.data() + 0x2b0, 0x60);
            }
            jobCheck.checked++;
            bool same = true;
            for (uint32_t w = 0; w < 0x320; w += 4)
                if (std::memcmp(got + w, want.data() + w, 4) != 0) {
                    if (jobDiffs[w]++ < 3) {
                        uint32_t g, e, pre;
                        std::memcpy(&g, got + w, 4);
                        std::memcpy(&e, want.data() + w, 4);
                        std::memcpy(&pre, v.pre_dump("col").data() + w, 4);
                        auto vp = v.post_dump("col");
                        std::printf("  collider +0x%x: before %08x, translation %08x, game %08x (angular velocity "
                                    "%g %g %g, dt %g, mat pre %08x)\n",
                                    w, pre, g, e, ts::at<float>(vp, 0x90), ts::at<float>(vp, 0x94),
                                    ts::at<float>(vp, 0x98), ts::at<float>(jb, 0xb0),
                                    ts::at<uint32_t>(mat->pre_dump("col"), w));
                    }
                    same = false;
                }
            if (!same) jobCheck.failed++;
        }
    }
    std::printf("pre-steps %llu (%llu without velocity calls)\n", (unsigned long long)calls, (unsigned long long)skipped);
    for (auto& [o, n] : diffOffsets) std::printf("  ped +0x%x differs after the pre-step in %llu calls\n", o, (unsigned long long)n);
    std::printf("  root motion task (0x1910bc0) desired velocity in %llu pre-steps\n", (unsigned long long)g_rootDesVel);
    std::printf("  ped +0x380 changed by another thread during %llu pre-steps (not compared)\n",
                (unsigned long long)concurrent380);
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
    std::printf("pp_apply: %llu calls (%llu recorded without the physics level)\n", (unsigned long long)applyCalls,
                (unsigned long long)applyNoLevel);
    for (auto& [label, offs] : applyDiffs)
        for (auto& [o, n] : offs)
            std::printf("  %s +0x%x differs in %llu calls\n", label.c_str(), o, (unsigned long long)n);
    for (auto& [addr, n] : applyMisses) {
        uint64_t rel = addr - liftImageBase;
        if (rel < 0x6000000)
            std::printf("  read outside the recorded memory: img+0x%llx (%llu times)\n", (unsigned long long)rel,
                        (unsigned long long)n);
        else
            std::printf("  read outside the recorded memory: 0x%llx (%llu times)\n", (unsigned long long)addr,
                        (unsigned long long)n);
    }
    rc |= applyCheck.report() | (applyMisses.empty() && applyNoLevel == 0 ? 0 : 1);
    std::printf("pj_vel: %llu job runs (%llu velocity updates outside a recorded job, %llu without a matrix call, %llu "
                "re-orthonormalising, not compared)\n",
                (unsigned long long)jobRuns, (unsigned long long)jobOutside, (unsigned long long)jobNoMatrix,
                (unsigned long long)jobRenorm);
    for (auto& [m, n] : jobModes) std::printf("  job mode %u: %llu\n", m, (unsigned long long)n);
    std::printf("  collider +0x2b0..+0x30c written by another thread during %llu runs (expected unchanged by the job)\n",
                (unsigned long long)jobConcurrent);
    for (auto& [o, n] : jobDiffs) std::printf("  collider +0x%x differs in %llu runs\n", o, (unsigned long long)n);
    for (auto& [addr, n] : jobMisses) {
        uint64_t rel = addr - liftImageBase;
        if (rel < 0x6000000)
            std::printf("  read outside the recorded memory: img+0x%llx (%llu times)\n", (unsigned long long)rel,
                        (unsigned long long)n);
        else
            std::printf("  read outside the recorded memory: 0x%llx (%llu times)\n", (unsigned long long)addr,
                        (unsigned long long)n);
    }
    if (g_jobOracle) {
        std::printf("oracle (original job code on the same inputs): %llu runs without an oracle result\n",
                    (unsigned long long)jobOracleMissing);
        for (auto& [o, n] : jobOracleDiffs)
            std::printf("  oracle: collider +0x%x differs in %llu runs\n", o, (unsigned long long)n);
        rc |= jobOracleDiffs.empty() ? 0 : 1;
    }
    if (jobRuns) rc |= jobCheck.report() | (jobMisses.empty() ? 0 : 1);
    return rc;
}
