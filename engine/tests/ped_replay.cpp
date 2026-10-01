// Replays the rage collider job 0x1077ec0 (engine/src/physics/ped, translated by lift.py) on the player's collider
// alone, on recordings made with gta-re/hook/specs/pedphys.spec: the recorded job (mode, dt, globals) with its work
// list replaced by the one collider, the collider and its instance as 0x10768f0 (pj_vel) saw them; expected is
// the collider as 0x1076ce0 (pj_mat) left it, with +0x265 |= 4 (the job marks it after the matrix).
// TSE_JOB_ORACLE=file (tse_ped_dump_trace --job output) also compares with the original job code on the same inputs.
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
#include "tse/gta_image.h"

uint64_t liftImageBase = 0;

namespace {

// tse_ped_dump_trace --job output: the collider after the original job, per pj_vel call.
struct JobOracle {
    std::vector<uint8_t> bytes;
    static constexpr size_t kRecord = 4 + 0x320;
    bool ok(size_t i) const { return (i + 1) * kRecord <= bytes.size() && bytes[i * kRecord] == 1; }
    const uint8_t* col(size_t i) const { return bytes.data() + i * kRecord + 4; }
};

bool hasDump(const ts::Call& c, uint8_t phase, const char* label) {
    for (const ts::DumpDef& d : c.hook->dumps)
        if (d.phase == phase && d.label == label) return true;
    return false;
}

}  // namespace

int main(int argc, char** argv) {
    using namespace tse;
    simd::setcsr(tse::kGtaMxcsr);
    JobOracle* oracle = nullptr;
    if (const char* o = std::getenv("TSE_JOB_ORACLE")) {
        std::ifstream in(o, std::ios::binary);
        oracle = new JobOracle{{std::istreambuf_iterator<char>(in), {}}};
    }
    ts::Checker jobCheck{"collider_job"};
    uint64_t jobRuns = 0, jobOutside = 0, jobNoMatrix = 0, jobOracleMissing = 0, jobRenorm = 0, jobConcurrent = 0;
    std::map<uint32_t, uint64_t> jobOracleDiffs, jobModes, jobDiffs;
    std::map<uint64_t, uint64_t> jobMisses;
    for (int a = 1; a < argc; a++) {
        auto rec = ts::Recording::load(argv[a]);
        auto idx = [&](const ts::CallRecord* r) { return static_cast<size_t>(r - rec.records.data()); };
        liftImageBase = rec.image_base;
        tse::replay::setImage(rec.image_base);
        auto jobCalls = rec.calls("pj_job");
        auto matCalls = rec.calls("pj_mat");
        size_t velIndex = 0;
        for (const ts::Call& v : rec.calls("pj_vel")) {
            uint64_t frame = v.frame;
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
            if (oracle) {
                if (!oracle->ok(vi)) {
                    jobOracleMissing++;
                } else {
                    const uint8_t* o = oracle->col(vi);
                    const uint8_t* t = replay::region(col, 0x320);
                    for (uint32_t w = 0; w < 0x320; w += 4)
                        if (std::memcmp(t + w, o + w, 4) != 0 && jobOracleDiffs[w]++ < 3) {
                            uint32_t x, y;
                            std::memcpy(&x, t + w, 4);
                            std::memcpy(&y, o + w, 4);
                            std::printf("  oracle: collider +0x%x translation %08x original code %08x\n", w, x, y);
                        }
                }
            }
            jobModes[ts::at<uint32_t>(jb, 0x88)]++;
            for (auto& [addr, n] : replay::misses()) jobMisses[addr] += n;
            if (!mat) {
                jobNoMatrix++;
                continue;
            }
            // After the matrix the job sets +0x265 bit 2 and increments +0x264; at 0x21 it re-orthonormalises the
            // orientation (0x1077c20) and resets the counter, which pj_mat's post state cannot show (pj_job's post
            // dumps can).
            if (v.pre_dump("col")[0x264] == 0x20) {
                jobRenorm++;
                continue;
            }
            std::vector<uint8_t> want(mat->post_dump("col").begin(), mat->post_dump("col").end());
            want[0x264]++;
            want[0x265] |= 4;
            const uint8_t* got = replay::region(col, 0x320);
            // +0x2b0..+0x30c (a world matrix and a vector) is written by another thread during the job: no store of
            // the mode 1 path addresses it, and where it differs the game's value is already in pj_mat's pre dump.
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
                        std::memcpy(&pre, velPre.data() + w, 4);
                        auto vp = v.post_dump("col");
                        std::printf("  frame %llu collider +0x%x: before %08x, translation %08x, game %08x (angular "
                                    "velocity %g %g %g, dt %g, mat pre %08x)\n",
                                    (unsigned long long)frame, w, pre, g, e, ts::at<float>(vp, 0x90),
                                    ts::at<float>(vp, 0x94), ts::at<float>(vp, 0x98), ts::at<float>(jb, 0xb0),
                                    ts::at<uint32_t>(mat->pre_dump("col"), w));
                    }
                    same = false;
                }
            if (!same) jobCheck.failed++;
        }
    }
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
    int rc = jobCheck.report() | (jobMisses.empty() ? 0 : 1);
    if (oracle) {
        std::printf("oracle (original job code on the same inputs): %llu runs without an oracle result\n",
                    (unsigned long long)jobOracleMissing);
        for (auto& [o, n] : jobOracleDiffs)
            std::printf("  oracle: collider +0x%x differs in %llu runs\n", o, (unsigned long long)n);
        rc |= jobOracleDiffs.empty() ? 0 : 1;
    }
    return rc;
}
