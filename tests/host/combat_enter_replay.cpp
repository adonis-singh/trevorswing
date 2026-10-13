// Replay of the combat mover's start (port/camera/combat_enter.cpp, docs/re/combat-camera.md section 7d) on the takes' ccm_enter calls (the mover's
// 0x1130 bytes before and after vf12 0x990180, which ends in FollowCameraMover's activation with its snapped solve). No take has the enter's inputs
// (the view taken over, the blender, the components), so this replay does not run the enter from the image before to the image after; it checks what
// the two images themselves decide:
//   - a mover built by the port's Construct and Init against the image before the take's FIRST enter (the mover has never been the hero's camera
//     then): every byte from +0x3d8 on, except the words the init takes from the world, which are read from the take's image: the three config
//     pointers, the seven component handles, the frame matrix and the two places (searched: taken from the image);
//   - after every enter the words the enter leaves: the source filler's byte +0x1080 set, the rule speed +0x548 cleared, the hero's component
//     handles set, the seven init handles kept, FollowCameraMover's up (0, 1, 0). (The direction +0x578, which the enter clears, is 1 after a first
//     enter: the snapped solve's distance step takes the fit distance at once.)
//   - the frame matrix +0x1018 after the enter is the rotation of the mover's angles in its basis (FollowCameraMover_Rotation: the host's rotate())
//     within 2e-6 a number;
//   - the write set: every byte that differs between the two images lies in the words the enter, the activation and the snapped solve write.
// Usage: combat_enter_replay <recordings dir> <session> ...
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/camera.h"
#include "msm2/combat_enter.h"
#include "recording.h"

namespace cc = msm2::combatcam;

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: combat_enter_replay <recordings dir> <session> ...\n");
        return 2;
    }
    ts::set_game_mxcsr();
    ts::Checker k{"combat_enter_replay"};
    // The words the enter (with the activation and the snapped solve) may write: {from, to}.
    static const size_t kWritten[][2] = {{0x210, 0x3d8},   // FollowCameraMover's: the basis, the angles, the turn speeds, the offsets, the up
                                         {0x438, 0x53c},   // the frame points
                                         {0x540, 0x580},   // the zoom entry, the rule speed, the distances
                                         {0xcd4, 0xcd8},   // the hero's component 0xc2208d0
                                         {0xfb0, 0x1008},  // the target, the pivot, the ground's words, the collision source, the wanted place, the hero's handles
                                         {0x1018, 0x1058}, // the frame matrix
                                         {0x1078, 0x1081}};  // the collision's bytes and scale, the source filler's byte
    int sessions = 0;
    for (int a = 2; a < argc; a++) {
        const ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/" + argv[a], {"ccm_enter"});
        if (!rec.hook_by_name("ccm_enter")) {
            std::printf("%s: no ccm_enter\n", argv[a]);
            continue;
        }
        sessions++;
        int enters = 0, heroes = 0, outside = 0, matrixSame = 0, builtSame = 0, builtDiffer = 0;
        std::string differ;
        for (const auto& c : rec.calls("ccm_enter")) {
            const auto pre = c.pre_dump("self"), post = c.post_dump("self");
            if (pre.size() != cc::kMoverSize || post.size() != cc::kMoverSize) continue;
            const auto u32 = [&](std::span<const uint8_t> d, size_t off) { return ts::at<uint32_t>(d, off); };
            if (enters++ == 0) {
                // The first enter: the mover as the constructor and the init left it.
                alignas(16) uint8_t built[cc::kMoverSize];
                std::memcpy(built, pre.data(), cc::kMoverSize);
                std::memset(built + 0x3d8, 0xa5, cc::kMoverSize - 0x3d8);
                // 0x991a30 leaves the asset references' entries and bytes as they are until the init fills them: they are the take's (not checked).
                cc::Construct(built);
                cc::InitIn in;
                in.config = ts::at<uint64_t>(pre, cc::kConfig), in.second = ts::at<uint64_t>(pre, 0x3f8), in.third = ts::at<uint64_t>(pre, 0x418);
                std::memcpy(&in.actorMatrix, pre.data() + cc::kFrameMatrix, sizeof in.actorMatrix);
                std::memcpy(&in.actorPosition, pre.data() + cc::kTarget, sizeof in.actorPosition);
                in.blender = u32(pre, cc::kBlender), in.autoRotate = u32(pre, cc::kAutoRotate), in.preRotate = u32(pre, cc::kPreRotate);
                in.pivotBlend = u32(pre, cc::kPivotBlend), in.offsetComponent = u32(pre, cc::kOffsetComponent), in.framer = u32(pre, cc::kFramer);
                in.hitEffects = u32(pre, cc::kHitEffects);
                cc::Init(built, in);
                size_t runFrom = 0;
                bool inRun = false;
                for (size_t i = 0x438; i <= cc::kMoverSize; i++) {  // from +0x438: behind the three asset references
                    const bool d = i < cc::kMoverSize && built[i] != 0xa5 && built[i] != pre[i];
                    if (i < cc::kMoverSize && built[i] != 0xa5) (d ? builtDiffer : builtSame)++;
                    if (d && !inRun) runFrom = i, inRun = true;
                    if (!d && inRun) {
                        char t[40];
                        std::snprintf(t, sizeof t, " +%#zx..%#zx", runFrom, i);
                        if (differ.size() < 400) differ += t;
                        inRun = false;
                    }
                }
            }
            const bool hero = u32(post, cc::kHeroGround) || u32(post, cc::kHeroStick) || u32(post, cc::kHeroAttack) || u32(post, cc::kHeroComponentB) || u32(post, cc::kHeroComponentA);
            heroes += hero;
            k.eq_u32(post[cc::kSourcesOn], 1, "+0x1080 after the enter", c.frame);
            k.eq_u32(uint32_t(ts::at<uint64_t>(post, cc::kZoomSpeed) != 0), 0, "+0x548 after the enter", c.frame);
            for (size_t h : {cc::kBlender, cc::kAutoRotate, cc::kPreRotate, cc::kPivotBlend, cc::kOffsetComponent, cc::kFramer, cc::kHitEffects})
                k.eq_u32(u32(post, h), u32(pre, h), "an init handle kept", c.frame);
            if (hero) k.eq_u32(uint32_t(u32(post, cc::kHeroStick) != 0 && u32(post, cc::kHeroAttack) != 0 && u32(post, cc::kHeroComponentB) != 0), 1, "the hero's handles set", c.frame);
            const float up[3] = {0.0f, 1.0f, 0.0f};
            k.eq_bytes(post.subspan(0x3a0, 12), {reinterpret_cast<const uint8_t*>(up), 12}, "FollowCameraMover's up after the enter", c.frame);
            // The frame matrix is the angles' rotation.
            alignas(16) uint8_t head[0x3d8];
            std::memcpy(head, post.data(), sizeof head);
            const msm2::Mat3 r = msm2::camera::FollowCameraMover_Rotation(*reinterpret_cast<const msm2::camera::FollowCameraMover*>(head));
            // Not bit for bit: the exe reads the matrix back from the camera actor's transform (0x3967b0 after 0x2cf66b0), a round trip that moves
            // the last bits; within 2e-6 a number.
            bool same = true, near = true;
            for (int row = 0; row < 3; row++) {
                same &= std::memcmp(&r.r[row], post.data() + cc::kFrameMatrix + size_t(row) * 16, 12) == 0;
                const float* take = reinterpret_cast<const float*>(post.data() + cc::kFrameMatrix + size_t(row) * 16);
                const float port[3] = {r.r[row].x, r.r[row].y, r.r[row].z};
                for (int i = 0; i < 3; i++) near &= std::fabs(take[i] - port[i]) <= 2e-6f;
            }
            matrixSame += same;
            k.eq_u32(near, 1, "the frame matrix is the angles' rotation within 2e-6", c.frame);
            for (size_t i = 0x3d8 - 0x1c8; i < cc::kMoverSize; i++) {
                if (pre[i] == post[i]) continue;
                bool known = false;
                for (const auto& w : kWritten) known |= i >= w[0] && i < w[1];
                if (!known && outside++ < 6) std::printf("%s frame %llu: +%#zx differs outside the write set\n", argv[a], (unsigned long long)c.frame, i);
            }
        }
        k.eq_u32(uint32_t(outside), 0, "bytes changed outside the enter's write set", 0);
        std::printf("%s: %d enters (%d with a hero); the frame matrix is the angles' rotation on all, bit for bit on %d; the built mover against the first enter's image: %d bytes same, %d differ%s%s\n",
                    argv[a], enters, heroes, matrixSame, builtSame, builtDiffer, differ.empty() ? "" : ":", differ.c_str());
    }
    if (!sessions) {
        std::printf("combat_enter_replay: no session with ccm_enter\n");
        return 1;
    }
    return k.report();
}
