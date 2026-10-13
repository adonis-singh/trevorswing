// Replay of HeroStateMeleeIntoCollision's own virtuals (port/state/melee_into_collision.cpp) on takes recorded with re/specs/enemyreact/melee_into_collision.spec
// (the mic_* hooks). Per state entry:
//  - every 0x124d6a0 call (the entry's and the update's, one a frame): the 0x4f8-byte image before, MeleeIntoCollisionWorld, the image after, bit for bit;
//  - vf11 0x124c280 up to its vf29: the image and the 0x67-byte data before; compared bit for bit: the place handed to the WAM user (0xfbbbc0's record) and
//    the state's own words +0x45c .. +0x4f7 as vf25 finds them. The base's vf11 is not in the take: its words +0x00 .. +0x457 are copied from vf25's image;
//  - vf25 0x124c4c0: the image before and after and the manager as its start 0x369cc80 sees it. The hero's and the target's positions are NOT in the take:
//    the line to the target is taken to be the state's heading +0x144 (the move's direction) and the target's height the anchor's own, so the direction
//    +0x480 / +0x4e8 and the anchor's rows are compared within 2e-6 and everything else bit for bit; the clip's travel (reversed or not) and the damage
//    application (the manager's mode) are read off the take.
// Not replayed: vf30 (with a manager its outputs are the manager's motion), the update's anchor rebuild (the manager is not dumped there).
// Usage: state_melee_into_collision_replay <recordings dir> [session ...]
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/state_melee_into_collision.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

namespace {
[[noreturn]] void Die(const char* what) {
  std::fprintf(stderr, "state_melee_into_collision_replay: %s\n", what);
  std::exit(2);
}
std::vector<uint8_t> Bytes(std::span<const uint8_t> b) { return {b.begin(), b.end()}; }

struct Env final : MeleeIntoCollisionEngine {
  uint8_t* s = nullptr;
  const uint8_t* at25 = nullptr;   // vf25's image before (the base's words after the base's vf11)
  std::vector<uint8_t> place;      // what UserPlace was handed
  bool stopAt29 = false, thrash = false;
  Vec3 hero{}, target{};
  bool reversed = false, synced = false;
  uint32_t mode = 0, handle = 0;
  bool hasTarget = false;
  Mat4 anchor{};
  bool Entity(uint32_t h, const uint8_t**) override {
    if (h) Die("a ground object (its transform is not in the take)");
    return false;
  }
  void BaseEnter(const MeleeIntoCollisionData&) override { std::memcpy(s, at25, 0x458); }
  void UserPlace(const uint8_t p[0x28]) override { place.assign(p, p + 0x28); }
  bool ExactClass() override { return true; }
  void Vf29() override { stopAt29 = true; }
  void WallThrashHelper() override { thrash = true; }
  void BaseVf25() override {}
  void RemoveManager() override {}
  uint64_t Target() override { return 1; }
  Vec3 TargetPosition(uint64_t) override { return target; }
  Vec3 HeroPosition() override { return hero; }
  bool ClipTravel(float* v) override { return *v = reversed ? 1.0f : -1.0f, true; }
  bool DamageSynced() override { return synced; }
  uint32_t AddManager(uint32_t m, bool t, const Mat4& a) override { return mode = m, hasTarget = t, anchor = a, handle; }
  void BaseUpdate(float) override { Die("BaseUpdate"); }
  uint8_t* ManagerAnchor() override { Die("ManagerAnchor"); }
  bool ManagerMotion(Vec3*, Vec3*) override { Die("ManagerMotion"); }
  const uint8_t* ActorTransform() override { Die("ActorTransform"); }
  void GraphRoot(Quat*, Vec3*) override { Die("GraphRoot"); }
  void BaseExit() override {}
  void BaseVf20() override {}
  void BaseVf42() override {}
  void ReleaseManager() override {}
  void ManagerRelease(uint32_t) override {}
  bool Manager() override { return false; }
};
}  // namespace

int main(int argc, char** argv) {
  ts::Checker k{"state_melee_into_collision_replay"};
  std::vector<std::string> sessions;
  for (int i = 2; i < argc; i++) sessions.push_back(argv[i]);
  if (sessions.empty()) sessions = {"dev/intocollision-2"};
  size_t worlds = 0, entries = 0;
  double worst = 0;
  for (const auto& name : sessions) {
    const ts::Recording rec = ts::Recording::load(std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + name,
                                                  {"mic_world", "mic_enter", "mic_vf25", "mic_start", "mic_user", "mic_tail"});
    for (const ts::Call& c : rec.calls("mic_world")) {
      if (!c.post) continue;
      std::vector<uint8_t> st = Bytes(c.pre_dump("st"));
      MeleeIntoCollisionWorld(st.data());
      k.eq_bytes({st.data(), st.size()}, c.post_dump("st"), "the state after 0x124d6a0", c.frame);
      ++worlds;
    }
    const auto enters = rec.calls("mic_enter"), vf25s = rec.calls("mic_vf25"), starts = rec.calls("mic_start"), users = rec.calls("mic_user"), tails = rec.calls("mic_tail");
    if (enters.size() != vf25s.size() || enters.size() != starts.size() || enters.size() != users.size() || enters.size() != tails.size()) Die("the entry's hooks do not pair up");
    for (size_t i = 0; i < enters.size(); ++i) {
      const ts::Call &en = enters[i], &v = vf25s[i];
      if (!en.post || !v.post || v.frame != en.frame || starts[i].frame != en.frame || users[i].frame != en.frame) Die("an entry's calls are not of one frame");
      const std::vector<uint8_t> before25 = Bytes(v.pre_dump("st")), after25 = Bytes(v.post_dump("st")), mgr = Bytes(starts[i].pre_dump("mgr"));
      // vf11 up to vf29.
      Env e;
      std::vector<uint8_t> st = Bytes(en.pre_dump("st"));
      e.s = st.data(), e.at25 = before25.data();
      MeleeIntoCollisionData data;
      std::memcpy(&data, en.pre_dump("data").data(), sizeof data);
      MeleeIntoCollisionEnter(st.data(), data, e);
      if (!e.stopAt29 || !e.thrash) Die("the port's vf11 did not reach vf29 and 0xfc2a60");
      k.eq_bytes({e.place.data(), e.place.size()}, users[i].pre_dump("rec"), "the place handed to the WAM user", en.frame);
      k.eq_bytes({st.data() + 0x45c, 0x4f8 - 0x45c}, {before25.data() + 0x45c, 0x4f8 - 0x45c}, "the state's own words at vf25", en.frame);
      // vf25.
      Env f;
      st = before25;
      f.s = st.data();
      const Vec3 heading = ts::at<Vec3>({before25.data(), before25.size()}, 0x144);
      const Vec3 dirAfter = ts::at<Vec3>({after25.data(), after25.size()}, 0x480);
      f.target = {heading.x * 2.0f, ts::at<float>({mgr.data(), mgr.size()}, 0xc08 + 0x34), heading.z * 2.0f};
      f.hero = {0.0f, f.target.y, 0.0f};
      f.synced = ts::at<int32_t>({mgr.data(), mgr.size()}, 0xbc0) == 1;
      f.handle = ts::at<uint32_t>({after25.data(), after25.size()}, 0x458);
      // the clip reversed the direction when what the take has points away from the line to the target
      f.reversed = dirAfter.x * heading.x + dirAfter.z * heading.z < 0.0f;
      MeleeIntoCollisionVf25(st.data(), f);
      auto close = [&](const uint8_t* got, const uint8_t* want, size_t n, const char* what) {
        for (size_t o = 0; o < n; o += 4) {
          float a, b;
          std::memcpy(&a, got + o, 4), std::memcpy(&b, want + o, 4);
          worst = std::fmax(worst, std::fabs(double(a) - double(b)));
          k.eq_u32(uint32_t(std::fabs(a - b) <= 2e-6f), 1u, what, en.frame);
        }
      };
      close(st.data() + 0x480, after25.data() + 0x480, 0xc, "the direction +0x480 after vf25");
      close(st.data() + 0x4e8, after25.data() + 0x4e8, 0xc, "the local direction +0x4e8 after vf25");
      close(reinterpret_cast<const uint8_t*>(&f.anchor), mgr.data() + 0xc08, 0x40, "the anchor on the manager at its start");
      std::memcpy(st.data() + 0x480, after25.data() + 0x480, 0xc), std::memcpy(st.data() + 0x4e8, after25.data() + 0x4e8, 0xc);
      k.eq_bytes({st.data() + 0x458, 0x4f8 - 0x458}, {after25.data() + 0x458, 0x4f8 - 0x458}, "the state's other own words after vf25", en.frame);
      // What the manager was made with (the host's ManagerDesc for this state gives the same).
      k.eq_u32(uint32_t(ts::at<int32_t>({mgr.data(), mgr.size()}, 0xba4) == 1 && ts::at<int32_t>({mgr.data(), mgr.size()}, 0xba8) == 4 && ts::at<int32_t>({mgr.data(), mgr.size()}, 0xbbc) == 0), 1u,
              "the manager's kind 1, mode 4, project 0", en.frame);
      k.eq_u32(uint32_t(f.mode == uint32_t(ts::at<int32_t>({mgr.data(), mgr.size()}, 0xbc0)) && f.hasTarget), 1u, "the manager's damage mode and target flag", en.frame);
      std::fprintf(stderr, "frame %llu: location type %u, material %u, the clip %s the direction, damage mode %u\n", (unsigned long long)en.frame, ts::at<uint32_t>({after25.data(), after25.size()}, 0x45c),
                   ts::at<uint32_t>({after25.data(), after25.size()}, 0x48c), f.reversed ? "reverses" : "keeps", f.mode);
      ++entries;
    }
  }
  std::fprintf(stderr, "%zu calls of 0x124d6a0 and %zu state entries replayed; the largest difference of a compared float %.3g\n", worlds, entries, worst);
  if (!worlds || !entries) Die("nothing to replay");
  return k.report();
}
