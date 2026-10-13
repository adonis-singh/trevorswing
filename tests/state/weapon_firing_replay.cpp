// HeroWeaponStateFiring on the takes (hooks firing_enter 0x146ec80, firing_exit 0x146ea70 and weapon_vf43 0x1886dd0 of re/specs/gadgets/shot.spec and
// air_fire.spec's sessions): the port (msm2/weapon_firing.h) with the install's HeroGadgetConfig and trigger definitions.
// - Every firing_exit dumps the state its entry left: the port's init and OnEnter, given the dump's trigger and stance, must leave the same trigger, kind, hand,
//   fire animation, flags and timers (+0x160 the fire time, +0x164 / +0x168, +0x16c the length, +0x170, +0x17c the firing-over time, +0x180). Not compared: +0x128,
//   1 at every exit and 0 after 0x146f900: something of the state's animation code, which is not ported, sets it.
// - On the ground takes the hero actor's clock is the simulation's (the frame records' dt): from each entry the port's update is run frame by frame on that clock;
//   the shot must leave on the take's frame, and the state of a last entry must reach phase 4 one frame before the take's exit (CheckTransitions comes before the
//   batch); a last entry that ends before its length (the manager's stance changed: not recorded) is counted, not checked. An entry is not checked when a frame's time is within 2e-5 s of the fire time or of the length (the clock's f32 rounding at the entry is not recorded).
// - dev/airfire-1: the timers only (its clock is the hero's own under the shot's slow motion, which the frame records do not have).
// The answers MSM2's engine gives the entry are the host's (webshooter.cpp FiringEnvImpl): the weapon has no fire time of its own, the fire animation exists, its
// fire event's time is not read (the animation's rate is not compared). Needs the game files.
// Usage: state_weapon_firing_replay <recordings dir> [<test set file>, unused]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/weapon_firing.h"
#include "msm2/web_shooter_config.h"
#include "recording.h"

using namespace msm2::weapon;

namespace {

struct Env final : FiringEnv {
  const WebShooterConfig& cfg;
  const std::vector<std::array<uint8_t, 0xa8>>& modes;
  uint8_t* s;
  alignas(8) uint8_t weapon[0x700]{}, entity[0x440]{};
  double clock = 0;
  uint32_t trigger = 0;
  int fired = 0;
  Env(const WebShooterConfig& c, const std::vector<std::array<uint8_t, 0xa8>>& m, uint8_t* state) : cfg(c), modes(m), s(state) {
    const float none = -1.0f;
    std::memcpy(weapon + 0x6bc, &none, 4);
  }
  [[noreturn]] static void no(const char* what) {
    std::fprintf(stderr, "state_weapon_firing_replay: %s was asked\n", what);
    std::exit(1);
  }
  float Clock2() override { no("the clock 0x34588b0"); }
  double InputTime() override { no("the input clock"); }
  bool ObjectTime(uint32_t, double* t) override { return *t = clock, true; }
  double GameTime() override { return clock; }
  uint8_t* Weapon(uint32_t) override { return weapon; }
  const uint8_t* Config() override { return cfg.heroGadget.data(); }
  void BaseEnter(const uint8_t*) override {}
  void ActorFlagSet() override {}
  const uint8_t* Mode(uint8_t*, uint32_t index) override { return modes.at(index).data(); }
  void WeaponEntered(uint8_t*, uint32_t) override {}
  float RoundsPerSecond(uint8_t*) override { return ts::at<float>(modes.at(trigger), 0x30); }
  void WeaponVf23(uint8_t*, uint32_t) override { no("a prefire"); }
  uint32_t ModeClass(const uint8_t*) override { return kModeClass; }
  void ManagerF8f0Cleared() override {}
  void SelectSlot(bool, uint32_t) override {}
  void EnterTail(uint8_t*) override {}
  uint32_t AimType() override { return 0; }
  bool WeaponCfg221(uint8_t*) override { return false; }
  bool AnimFlag(uint32_t) override { return false; }
  uint32_t StanceAnim() override { return 0; }
  bool ActorFlag8000() override { return false; }
  bool Hero1453e20() override { return false; }
  float PlayingEventTime() override { no("stance 2"); }
  bool HipFire() override { return false; }
  float AnimEventTime(uint32_t) override { return -1.0f; }
  uint32_t GraphWord() override { return 0; }
  uint32_t WeaponVf14(uint8_t*) override { return 0; }
  uint32_t PlayingHandle() override { no("stance 2"); }
  void WamPrepare() override {}
  void FireAnim() override {
    const uint32_t handle = 1;
    std::memcpy(s + 0x114, &handle, 4);
  }
  void AdditiveAnim() override {}
  uint8_t* AnimEntity(uint32_t handle) override { return handle == 1 ? entity : nullptr; }
  void EntityPrepare(uint8_t*) override {}
  void AnimBatches() override {}
  void GraphClear(uint32_t) override {}
  uint64_t GraphMask(int) override { no("phase 1"); }
  bool GraphDone(uint8_t) override { no("phase 2"); }
  uint32_t FireHandle(uint32_t handle) override { return handle; }
  bool AimComponent() override { return false; }
  uint8_t* AltWeapon() override { no("the other weapon"); }
  bool AltA(uint8_t*) override { no("the other weapon"); }
  bool AltB(uint8_t*) override { no("the other weapon"); }
  uint32_t AimComponentType() override { no("the other weapon"); }
  bool AimTarget() override { no("the other weapon"); }
  const uint8_t* TargetComponent() override { no("the other weapon"); }
  bool TargetTest() override { no("the other weapon"); }
  bool EntityInt(uint8_t*, uint32_t, int32_t*) override { no("the animation's trigger variable"); }
  uint32_t OtherTrigger(uint32_t, uint32_t) override { no("the animation's trigger variable"); }
  void WeaponFire(uint8_t*, uint32_t) override { ++fired; }
};

}  // namespace

int main(int argc, char** argv) {
  const std::string root = argc > 1 ? argv[1] : "data/recordings";
  const char* game = std::getenv("MSM2_DIR");
  const msm2::assets::Archives archives(game ? std::string(game) : std::string(std::getenv("HOME")) + "/Games/MSM2");
  const WebShooterConfig cfg = LoadWebShooterConfig(archives);
  std::vector<std::array<uint8_t, 0xa8>> modes;
  for (const WebShooterTrigger& t : cfg.triggers) modes.push_back(t.Image());
  ts::Checker k{"state_weapon_firing_replay"};
  const struct {
    const char* name;
    bool frames;
  } sessions[] = {{"dev/webshot-5", true}, {"dev/webshot-4", true}, {"dev/airfire-1", false}};
  for (const auto& session : sessions) {
    const ts::Recording rec = ts::Recording::load(root + "/" + session.name, {"firing_enter", "firing_exit", "weapon_vf43"});
    const auto enters = rec.calls("firing_enter"), exits = rec.calls("firing_exit"), fires = rec.calls("weapon_vf43");
    size_t timers = 0, shots = 0, ends = 0, near = 0, two = 0, three = 0, early = 0;
    size_t never = 0, handled = 0;  // exit dumps whose fire animation's AllowEarlyTransition time +0x184 is 1e30 (the clip has none), and whose handle +0x114 is set
    std::string hands;  // the fire animation of each entry in the take's order: R Dual_Fire_Right, L Dual_Fire_Left
    for (size_t e = 0; e < enters.size() && e < exits.size(); ++e) {
      const uint64_t entry = enters[e].frame, exit = exits[e].frame;
      const auto want = exits[e].pre_dump("this");
      // the entry, as 0x146e350 asks for it
      alignas(8) uint8_t s[kFiringSize]{};
      WeaponManager m{};
      Env env(cfg, modes, s);
      s[0x108] = s[0x109] = 0xff;
      env.trigger = ts::at<uint32_t>(want, 0x120);
      env.clock = 100.0;
      m.state = want[0x18c];
      uint8_t request[0x30]{};
      const uint16_t handle = 1;
      const uint32_t one = 1;
      std::memcpy(request + 0x23, &handle, 2), std::memcpy(request + 0x26, &one, 4);
      request[0x2a] = uint8_t(env.trigger);
      FiringInit(s, 1, env);
      FiringEnter(s, m, request, env);
      for (const size_t off : {0x120, 0x124, 0x138, 0x13c, 0x190}) k.eq_u32(ts::at<uint32_t>(std::span<const uint8_t>(s), off), ts::at<uint32_t>(want, off), "the entry's words (+0x120, +0x124, +0x138, +0x13c, +0x190)", entry);
      for (const size_t off : {0x160, 0x164, 0x168, 0x16c, 0x170, 0x17c, 0x180})
        k.eq_f32(ts::at<float>(std::span<const uint8_t>(s), off), ts::at<float>(want, off), "the entry's timers (+0x160 .. +0x180)", entry);
      k.eq_u32(s[0x129], want[0x129], "the entry's +0x129", entry), k.eq_u32(s[0x18c], want[0x18c], "the entry's stance +0x18c", entry);
      k.eq_u32(s[0x195], want[0x195], "the entry's +0x195", entry), k.eq_u32(s[0x196], want[0x196], "the entry's +0x196", entry);
      hands += (want[0x138] == 0xea ? "R" : "L") + std::to_string(entry) + " ";
      never += ts::at<uint32_t>(want, 0x184) == 0x7149f2ca, handled += ts::at<uint32_t>(want, 0x114) != 0;
      ++timers;
      if (!session.frames) continue;
      // the frames on the simulation's clock
      const bool last = want[0x108] == 4;
      const float fireTime = ts::at<float>(want, 0x160), length = ts::at<float>(want, 0x16c);
      uint64_t take = 0;
      for (const ts::Call& f : fires)
        if (f.frame >= entry && f.frame < exit && !take) take = f.frame;
      double t = 0;
      uint64_t fired = 0, over = 0;
      bool close = false;
      for (uint64_t frame = entry; frame < exit; ++frame) {
        if (frame > entry) t += rec.frame(frame).dt_f64();
        close |= std::fabs(t - double(fireTime)) < 2e-5 || std::fabs(t - double(length)) < 2e-5;
        env.clock = 100.0 + t;
        FiringUpdate(s, m, env);
        if (env.fired && !fired) fired = frame;
        if (s[0x108] == 4 && !over) over = frame;
      }
      if (close) {
        ++near;
        continue;
      }
      k.eq_u32(uint32_t(fired - entry), uint32_t(take - entry), "the frames from the entry to the shot", entry);
      ++shots, two += take - entry == 2, three += take - entry == 3;
      if (last && !over) ++early;  // phase 4 before the length: the manager's stance changed (0x1470ff0's other ends), which the takes do not record
      else if (last) k.eq_u32(uint32_t(over - entry), uint32_t(exit - 1 - entry), "the frames from a last entry to phase 4 (the exit is the next frame's)", entry), ++ends;
      else k.eq_u32(uint32_t(over), 0, "a re-entered state has not reached phase 4", entry);
    }
    std::printf("%s: %zu entries' words and timers; %zu shots on the take's frame (%zu two frames after the entry, %zu three), %zu last entries end at their length, %zu end earlier (not "
                "checked), %zu entries too near a threshold; the hands in order: %s; +0x184 is 1e30 in %zu, +0x114 set in %zu\n", session.name, timers, shots, two, three, ends, early, near, hands.c_str(), never, handled);
  }
  return k.report();
}
