// Recorded check of the wall run steering assistant (port/wallrun/assist.cpp) on harness/hook/specs/testset/
// wallrun.spec sessions. The wall run reads the component (0xb1f4dc0) through the component lookups wrx_comp_a20 /
// wrx_comp_860, which dump all of it. Each read sees what the frame's phase 0 left (MSM2 runs phase 0 before the hero
// states and phase 3 after them): nothing issued, and either the collect's sweep records with the pull computed
// from them (0xf65b80: f35c, f360, f364, f36c) or, after a frame without an issue, the cleared block. The copy
// 0xf66080 made at the previous phase 3 (flat normal and pull direction from the normal) is recomputed from the
// copied values and compared; where the wall run's batch 0x1423230 ran the frame before, the copied normal and
// direction of travel are its driver's after it (wr_batch post +0x350 / +0x240), the host's frame order.
// Usage: wallrun_assist_replay <recordings> <test set>
#include <cstdio>
#include <cstring>
#include <map>

#include "msm2/wallrun_assist.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;

namespace {

constexpr uint64_t kAssist = 0xb1f4dc0;

// AssistCopyState on the copied values themselves.
struct Recopy final : AssistCalls {
  Vec3 vel, normal;
  const Mat4* m;
  bool WallState() override { __builtin_trap(); }
  void Unschedule(uint16_t) override { __builtin_trap(); }
  void Schedule(uint16_t) override { __builtin_trap(); }
  bool MoveState(Vec3* v, Vec3* n) override {
    *v = vel;
    *n = normal;
    return true;
  }
  const Mat4* ActorMatrix() override { return m; }
  Vec3 ActorPosition() override { __builtin_trap(); }
  int Boxes(const Vec3&, float, const AssistBox**) override { __builtin_trap(); }
  bool TmAssistLocked() override { __builtin_trap(); }
  float MoverHeight() override { __builtin_trap(); }
  float MoverHeightB() override { __builtin_trap(); }
  Vec3 ManagerCapsuleLift() override { __builtin_trap(); }
  float ManagerRadius() override { __builtin_trap(); }
  uint32_t IssueSweep(const Vec3&, const Vec3&, float) override { __builtin_trap(); }
  bool SweepResult(uint32_t, Vec3*, Vec3*) override { __builtin_trap(); }
};

std::span<const uint8_t> bytes(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallrun_assist_replay"};
  uint64_t total = 0;
  for (const std::string& dir : ts::testset(argv[1], argv[2])) {
    const ts::Recording rec = ts::Recording::load(dir, {"wrx_comp_a20", "wrx_comp_860", "wr_batch"});
    if (!rec.hook_by_name("wrx_comp_a20")) {
      std::printf("%s: no wall run component lookups\n", dir.c_str());
      continue;
    }
    std::map<uint64_t, const ts::Call*> batch;
    const std::vector<ts::Call> batches = rec.calls("wr_batch");
    for (const ts::Call& b : batches) batch[b.frame] = &b;
    const uint64_t before = k.checked;
    uint64_t reads = 0, collected = 0, cleared = 0, pulls = 0, copies = 0, drivers = 0, cands = 0;
    for (const char* hook : {"wrx_comp_a20", "wrx_comp_860"}) {
      for (const ts::Call& c : rec.calls(hook)) {
        if (c.pre_regs().rdx != rec.image_base + kAssist || !c.post_regs().rax) continue;
        alignas(16) WallRunSteeringAssistant a;
        std::memcpy(&a, c.post_dump("comp").data(), sizeof a);
        ++reads;
        cands += a.cand_count != 0;
        k.eq_u32(a.issued, 0, "nothing issued at the read", c.frame);
        if (!a.up.handle) {
          // The collect found nothing issued: 0x1bc..0x367 cleared.
          static const uint8_t zero[0x1ac] = {};
          k.eq_bytes(bytes(&a.up, 0x1ac), bytes(zero, 0x1ac), "cleared block", c.frame);
          ++cleared;
        } else {
          alignas(16) WallRunSteeringAssistant p = a;
          p.f36c = FloatFromBits(0x7149f2ca);
          AssistPull(p);
          k.eq_f32(p.f35c, a.f35c, "f35c", c.frame);
          k.eq_f32(p.f360, a.f360, "f360", c.frame);
          k.eq_f32(p.f364, a.f364, "f364", c.frame);
          k.eq_f32(p.f36c, a.f36c, "f36c", c.frame);
          ++collected;
          pulls += !(a.f364 == 0.0f);
        }
        if (!(a.normal.x == 0.0f && a.normal.y == 0.0f && a.normal.z == 1.0f && a.dir.x == 1.0f)) {
          alignas(16) WallRunSteeringAssistant p = a;
          Recopy r;
          r.vel = a.vel_dir, r.normal = a.normal, r.m = &a.actor_xf;
          AssistCopyState(p, r);
          k.eq_bytes(bytes(&p.actor_xf, 0x70), bytes(&a.actor_xf, 0x70), "copied state", c.frame);
          ++copies;
        }
        // The previous frame's phase 3 copied the wall run driver after its batch 0x1423230 (wr_batch post): the
        // lookup's +0x24c / +0x35c are the hooked driver's +0x240 / +0x350 (l_vel_dir, l_normal).
        auto m = batch.find(c.frame - 1);
        if (m != batch.end()) {
          const std::span<const uint8_t> was = m->second->post_dump("this");
          k.eq_bytes(bytes(&a.vel_dir, 12), was.subspan(0x240, 12), "vel_dir = driver l_vel_dir", c.frame);
          k.eq_bytes(bytes(&a.normal, 12), was.subspan(0x350, 12), "normal = driver l_normal", c.frame);
          ++drivers;
        }
      }
    }
    total += k.checked - before;
    std::printf("%s: %llu reads (%llu collected, %llu pulls, %llu cleared), %llu copies, %llu after a wall run batch, "
                "%llu with candidates, %llu checks\n",
                dir.c_str(), (unsigned long long)reads, (unsigned long long)collected, (unsigned long long)pulls,
                (unsigned long long)cleared, (unsigned long long)copies, (unsigned long long)drivers,
                (unsigned long long)cands, (unsigned long long)(k.checked - before));
  }
  if (!total) std::printf("no steering assistant reads\n");
  return k.report();
}
