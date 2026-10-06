// GTA host HeroStateParkourPivotToDismountJump (gta/plugin/src/msm2host/pivot_dismount.{h,cpp}) on Linux.
// Runs: every pivot request of the test set (SSM_RequestState of ClassInfo 0xb247bb0, its data), on the hero graph of
// GraphSwingAnim(data/anim/graph) after HeroStateSprintMount's clip Sprint_Mount_LR 0xfe51892e has played to its end
// (the processor's clip rate is the part of the frame past the previous clip's end). The hero starts at the origin
// facing the request's direction turned back by its pivot (pivot = turn / pi).
// Frames at 30 Hz: enter() on the first, then frame() (its graph advance through the host) until the state leaves or 6 s pass. The
// hero moves by the motion's displacement and turns to its facing. The host's jumpDown takes the transition.
// Checked: every run leaves through jumpDown before 6 s with the request's direction, distance, run and mount and
// force set; the hero then faces within 10 deg of the request's direction; the camera modes and the free run enter
// are set once on entry; the mover flags (+0x154 bit 0, +0x77c 0xa0) are on while the state runs and off after it.
// Printed: per request the clip, frames, the hero's travel (about 0: the Sprint_Vault_Plant / Pivot clips are in place)
// and the facing error.
// Usage: pivot_host <recordings> <test set> <data/anim/graph>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "pivot_dismount.h"
#include "recording.h"
#include "swing_anim_graph.h"

using namespace msm2host;
namespace st = msm2::state;

namespace {

constexpr uint64_t kPivotClass = 0xb247bb0;
constexpr uint32_t kMountClass = 0xfe51892e;  // Sprint_Mount_LR, a one-shot
constexpr float kDt = 1.0f / 30.0f;

struct Host final : PivotDismountHost {
    // The test set has no water (record_testset.py fails a session whose hero swims).
    bool swim(uint32_t, bool, const uint8_t*) override { return false; }
    GraphSwingAnim* anim = nullptr;
    void animAdvance() override { anim->frameStart(kDt); }
    int camera = 0, freeRun = 0, jumps = 0;
    st::JumpDownParams p{};
    void cameraModes() override { ++camera; }
    void freeRunEnter() override { ++freeRun; }
    bool jumpDown(const st::JumpDownParams& q) override {
        ++jumps;
        p = q;
        return true;
    }
};

Mat4 heroAt(const Vec3& pos, const Vec3& fwd) {
    const float l = std::sqrt(fwd.x * fwd.x + fwd.z * fwd.z);
    const Vec3 f{fwd.x / l, 0.0f, fwd.z / l};
    return {{{f.z, 0, -f.x, 0}, {0, 1, 0, 0}, {f.x, 0, f.z, 0}, {pos.x, pos.y, pos.z, 1}}};
}

bool flagsOn(const uint8_t* mover) {
    uint32_t a, b;
    std::memcpy(&a, mover + 0x154, 4);
    std::memcpy(&b, mover + 0x77c, 4);
    return (a & 1) && (b & 0xa0) == 0xa0;
}

bool flagsOff(const uint8_t* mover) {
    uint32_t a, b;
    std::memcpy(&a, mover + 0x154, 4);
    std::memcpy(&b, mover + 0x77c, 4);
    return !(a & 1) && !(b & 0xa0);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: pivot_host <recordings> <test set> <data/anim/graph>\n");
        return 2;
    }
    int runs = 0, failures = 0;
    auto fail = [&](const char* what, uint32_t anim) {
        std::printf("FAIL %s (clip %#x)\n", what, anim);
        ++failures;
    };
    for (const std::string& dir : ts::testset(argv[1], argv[2])) {
        const ts::Recording rec = ts::Recording::load(dir, {"SSM_RequestState"});
        for (const ts::Call& c : rec.calls("SSM_RequestState")) {
            if (c.pre_regs().rdx - rec.image_base != kPivotClass) continue;
            st::PivotDismountRequest r;
            const auto data = c.pre_dump("data");
            std::memcpy(&r, data.data(), sizeof r);
            ++runs;

            GraphSwingAnim anim(argv[3], std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
            anim.heroGraph().Request(kMountClass, 0.0f);
            for (int i = 0; i < 30 && !anim.heroGraph().NearEnd(0.0f, 0); ++i) anim.frameStart(kDt);
            if (!anim.heroGraph().NearEnd(0.0f, 0)) fail("the mount clip did not end within 1 s", kMountClass);
            const float turn = r.pivot * 3.14159265f;
            const float cs = std::cos(-turn), sn = std::sin(-turn);
            Vec3 fwd{r.dir.x * cs + r.dir.z * sn, 0.0f, r.dir.z * cs - r.dir.x * sn};
            Vec3 pos{0, 0, 0};
            uint8_t mover[0x800] = {};
            Host h;
            h.anim = &anim;
            PivotDismountFrame f{heroAt(pos, fwd), {0, 0, 0}, kDt, kDt, mover};

            HostPivotDismount pivot(anim);
            HostPivotDismount::Motion m = pivot.enter(r, f, h);
            if (!flagsOn(mover)) fail("mover flags not set on entry", r.anim);
            int frames = 1;
            for (;;) {
                pos = {pos.x + m.disp.x, pos.y + m.disp.y, pos.z + m.disp.z};
                if (m.facing.x != 0.0f || m.facing.z != 0.0f) fwd = m.facing;
                f.hero = heroAt(pos, fwd);
                if (frames * kDt > 6.0f) break;
                ++frames;
                if (!pivot.frame(f, h, &m)) break;
                if (!flagsOn(mover)) fail("mover flags cleared while running", r.anim);
            }
            const float err = std::acos(std::fmin(1.0f, (fwd.x * r.dir.x + fwd.z * r.dir.z) /
                                                            std::sqrt(fwd.x * fwd.x + fwd.z * fwd.z) /
                                                            std::sqrt(r.dir.x * r.dir.x + r.dir.z * r.dir.z))) *
                              57.29578f;
            std::printf("%s clip %#x pivot %.3f: %d frames, jumps %d, travel %.2f m, facing error %.1f deg\n",
                        dir.c_str(), r.anim, r.pivot, frames, h.jumps, std::sqrt(pos.x * pos.x + pos.z * pos.z), err);
            if (pivot.active() || h.jumps != 1) {
                fail("did not leave through jumpDown within 6 s", r.anim);
                continue;
            }
            if (h.p.dir.x != r.dir.x || h.p.dir.y != r.dir.y || h.p.dir.z != r.dir.z || h.p.dist != r.dist ||
                h.p.run != r.run || h.p.mount != r.mount || h.p.force != 1)
                fail("jumpDown parameters differ from the request", r.anim);
            if (!(err < 10.0f)) fail("facing at the exit off the request's direction", r.anim);
            if (h.camera != 1 || h.freeRun != 1) fail("camera modes / free run enter not set once", r.anim);
            if (!flagsOff(mover)) fail("mover flags left on after the exit", r.anim);
        }
    }
    std::printf("pivot_host: %d runs, %d failures\n", runs, failures);
    if (runs == 0) {
        std::printf("FAIL no pivot request in the test set\n");
        return 1;
    }
    return failures ? 1 : 0;
}
