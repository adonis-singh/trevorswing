// Replay of HeroStateMeleeAirLocal's vf56 0x1245250 (port/state/melee_air.cpp, MeleeAirVf56) on takes recorded with
// re/specs/enemyreact/air_melee_target.spec (the ma_* hooks): the air combo on a launched enemy, every frame of it in the synced damage
// application's branch (+0x480 bit 2). Per frame READ: the driver's 0x488 bytes before, dt (the stack dump) and the magnitude (xmm3), the
// manager's motion (0x369f210's answer: the frame's first call of the two, vf56's and vf57's). Compared: the answer (ma_vf56's post out), bit for bit, and the tail after.
//  - A frame without a manager call inside vf56 and a zero answer is the hit pause (replayed: zero, the driver unchanged); one with an answer is a
//    move without a manager (no target), not replayed.
//  - NOT in the take: the manager's rate 0x36a0970, the hero participant's time and the clip's time (the scale of the manager's motion before
//    the hit). A frame is first replayed with no scale (the port's path once the participant's time is past); when that is not the take's
//    answer the scale that explains it is SOLVED from the largest component and the frame counted as "scaled" when that one scale gives the
//    other two components within 2e-6 m (not a bit for bit check).
//  - Not replayed: 0x12462d0's push (it returns its input in every frame of the takes: no TargetSpaceChecker entry asks for one; checked on
//    ma_space's dumps), the branches without bit 2, the base displacement 0x12ed990 (not hooked; unused in this branch), 0x1246ca0, 0x1246980.
// Usage: state_melee_air_replay <recordings dir> [session ...]
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/state_air_motion.h"
#include "msm2/state_melee_air.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

namespace {
[[noreturn]] void Die(const char* what) {
  std::fprintf(stderr, "state_melee_air_replay: %s\n", what);
  std::exit(2);
}
struct Env final : MeleeAirVf56Calls, MeleeAirManagerCalls {
  bool paused = false;
  Vec3 motion{};
  float scale = 1.0f;  // 1: the participant's time is past
  bool Paused() override { return paused; }
  Vec3 Base(const Vec3&, float) override { return {0.0f, 0.0f, 0.0f}; }  // 0x12ed990: not in the take, not used by this branch
  bool ProcessorStop() override { return false; }
  bool VerticalOffset(float*) override { Die("the vertical offset (not this branch)"); }
  bool Cushion(float, Vec3*) override { Die("the cushioner (not this branch)"); }
  bool Manager() override { return true; }
  bool MoveSpaced() override { return false; }
  bool Aligned() override { return false; }
  bool Target(Vec3*) override { Die("the target (not this branch)"); }
  bool Checker() override { return false; }  // 0x12462d0 returns its input in the takes
  const uint8_t* SpaceEntry() override { Die("SpaceEntry"); }
  bool ManagerF10() override { Die("ManagerF10"); }
  int32_t ManagerMode() override { Die("ManagerMode"); }
  Vec3 Locator() override { Die("Locator"); }
  Vec3 HeroPosition() override { Die("HeroPosition"); }
  bool TargetLocation(Vec3*) override { Die("TargetLocation"); }
  void SpaceMark() override { Die("SpaceMark"); }
  Vec3 ManagerMotion(Vec3*) override { return motion; }
  // The scale: the rate with the participant's time far ahead (k = 1), or no participant time.
  float ManagerRate() override { return scale; }
  bool ParticipantTime(float* t) override { return *t = 1.0f, scale != 1.0f; }
  float LayerTime() override { return 0.0f; }
  float TimeBetween(float, float) override { return 1.0f; }
  const MeleeAirStateType* SnapType() override { Die("SnapType (not this branch)"); }
};
}  // namespace

int main(int argc, char** argv) {
  ts::Checker k{"state_melee_air_replay"};
  std::vector<std::string> sessions;
  for (int i = 2; i < argc; i++) sessions.push_back(argv[i]);
  if (sessions.empty()) sessions = {"dev/jumptoair-1"};
  size_t frames = 0, pauses = 0, plain = 0, scaled = 0, unexplained = 0, other = 0, pushes = 0;
  for (const auto& name : sessions) {
    const ts::Recording rec = ts::Recording::load(std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + name, {"ma_vf56", "ma_motion", "ma_space"});
    const auto calls = rec.calls("ma_vf56"), motions = rec.calls("ma_motion"), spaces = rec.calls("ma_space");
    for (const ts::Call& s : spaces) {
      if (!s.post) continue;
      pushes += std::memcmp(s.pre_dump("disp").data(), s.post_dump("out").data(), 12) != 0;
    }
    size_t mi = 0;
    for (size_t ci = 0; ci < calls.size(); ++ci) {
      const ts::Call& u = calls[ci];
      if (!u.post) Die("a vf56 without its post record");
      alignas(16) uint8_t drv[0x488 + 0x40] = {};
      if (u.pre_dump("drv").size() != 0x488) Die("the driver's dump is not 0x488 bytes");
      std::memcpy(drv, u.pre_dump("drv").data(), 0x488);
      auto& d = *reinterpret_cast<AirMotionDriver*>(drv);
      auto& t = *reinterpret_cast<MeleeAirTail*>(drv + 0x3a0);
      if (!(t.flags & 4)) {
        ++other;
        continue;
      }
      // the manager's call of this frame (a hook's calls are numbered by themselves: paired by the frame; vf56's is the frame's first, vf57's the second)
      while (mi < motions.size() && motions[mi].frame < u.frame) ++mi;
      const bool inside = mi < motions.size() && motions[mi].post && motions[mi].frame == u.frame;
      const Vec3 want = ts::at<Vec3>(u.post_dump("out"), 0);
      // No manager call: the hit pause (the answer is zero), or a move without a manager (no target: the last branch, not replayed).
      if (!inside && (want.x != 0.0f || want.y != 0.0f || want.z != 0.0f)) {
        ++other;
        continue;
      }
      Env e;
      e.paused = !inside;
      if (inside) e.motion = ts::at<Vec3>(motions[mi].post_dump("disp"), 0);
      const float dt = ts::at<float>(u.pre_dump("stk"), 0x18), mag = u.pre_regs().xmm_f(3);
      Vec3 got = MeleeAirVf56(d, t, mag, dt, e, e);
      ++frames;
      if (!inside) {
        ++pauses;
      } else if (std::memcmp(&got, &want, 12) == 0) {
        ++plain;
      } else {
        // the scale that explains the largest component of the manager's motion
        const sf rx = sf(t.vert.disp.x) + t.horiz.disp.x, ry = sf(t.vert.disp.y) + t.horiz.disp.y, rz = sf(t.vert.disp.z) + t.horiz.disp.z;
        const float m[3] = {e.motion.x, e.motion.y, e.motion.z}, w[3] = {float(want.x - rx), float(want.y - ry), float(want.z - rz)};
        int big = 0;
        for (int a = 1; a < 3; ++a) big = std::fabs(m[a]) > std::fabs(m[big]) ? a : big;
        const float f = m[big] != 0.0f ? w[big] / m[big] : 1.0f;
        // (a scale of 1 is the unscaled answer, which this frame's is not: that is a mismatch, counted below)
        bool ok = f >= 0.0f && std::fabs(f - 1.0f) > 1e-3f;
        for (int a = 0; a < 3; ++a) ok = ok && std::fabs(m[a] * f - w[a]) < 2e-6f;
        if (ok) {
          ++scaled;
          continue;  // the driver after depends on the scale: not compared
        }
        ++unexplained;
      }
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 12}, {reinterpret_cast<const uint8_t*>(&want), 12}, "vf56's answer", u.frame);
      k.eq_bytes({drv + 0x3a0, 0x488 - 0x3a0}, u.post_dump("drv").subspan(0x3a0), "the driver's tail after vf56", u.frame);
      k.eq_f32(d.vy, ts::at<float>(u.post_dump("drv"), 0x25c), "the vertical velocity after vf56", u.frame);
    }
  }
  std::fprintf(stderr, "%zu frames in the synced branch: %zu hit-paused, %zu the manager's motion as it is, %zu scaled (one scale explains all three components), "
                       "%zu not explained; %zu frames of other branches not replayed; 0x12462d0 changed its input in %zu calls\n",
               frames, pauses, plain, scaled, unexplained, other, pushes);
  if (!frames) Die("no vf56 frame in the takes");
  k.eq_u32(uint32_t(unexplained), 0, "frames no scale explains", 0);
  k.eq_u32(uint32_t(pushes), 0, "0x12462d0 calls that changed their input", 0);
  return k.report();
}
