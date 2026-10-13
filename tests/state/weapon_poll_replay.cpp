// The web shooter's triggers on a take (default dev/webtap-1; hooks of re/specs/gadgets/weapon_input.spec): the ported trigger loop (WeaponGameTryFireAll, msm2/weapon_poll.h)
// and try-fire (WebShooterTryFire, msm2/weapon_web_shooter.h) replayed frame by frame on the install's trigger definitions (msm2/web_shooter_config.h).
// - Every recorded mode definition of the weapon (the 0x40 bytes the input read's hook dumps) equals the install's trigger image from +8 to +0x34.
// - Per frame the port gets the weapon's recorded bytes (the slot states), the recorded four input bytes of each trigger read and the recorded can-fire and charge
//   test answers; it must ask exactly the recorded reads, can-fire calls and charge tests, in their order, for one of the hands (the hand pick 0x115bae0 is not
//   recorded). A frame that fits no hand fails.
// - The trigger the port answers with has the emitter the next fire (WeaponWebShooter vf43 0x1886dd0, r8) uses.
// - Reported: the "Weapon" settings block's TapMaxHoldTime (0xc27a008), and the frames with RB down on which the weapon was read (MSM2 polls the gadget slots then).
// Needs the game files. Usage: state_weapon_poll_replay <recordings dir> <test set file> [session]
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "msm2/weapon_poll.h"
#include "msm2/weapon_web_shooter.h"
#include "msm2/web_shooter_config.h"
#include "recording.h"

using namespace msm2::weapon;

namespace {

struct Event {
  enum Kind { kRead, kCanFire, kCharge } kind;
  uint64_t time;  // the call's entry (qpc): the hooks' sequence numbers are per hook
  uint32_t index;
  uint8_t bytes[4];  // kRead: the four input bytes; else [0] the answer
};
struct FrameData {
  std::vector<Event> events;
  std::vector<uint8_t> weapon;  // the weapon's 0x700 bytes before the frame's first read
};

uint64_t DumpAddr(const ts::Call& c, std::span<const uint8_t> data) {
  for (const ts::Dump& d : c.pre->dumps)
    if (d.data.data() == data.data()) return d.addr;
  std::abort();
}

struct Replay final : FireAllEnv, TryFireEnv {
  const std::vector<std::array<uint8_t, 0xa8>>& modes;
  const std::vector<Event>& events;
  uint8_t* w;
  uint32_t hand;
  size_t next = 0;
  bool ok = true;
  Replay(const std::vector<std::array<uint8_t, 0xa8>>& m, const std::vector<Event>& e, uint8_t* weapon, uint32_t h) : modes(m), events(e), w(weapon), hand(h) {}
  const Event* Take(Event::Kind kind, uint32_t index) {
    if (next < events.size() && events[next].kind == kind && events[next].index == index) return &events[next++];
    ok = false;
    return nullptr;
  }
  uint32_t IndexOf(const uint8_t* mode) {
    for (uint32_t i = 0; i < modes.size(); ++i)
      if (mode == modes[i].data()) return i;
    std::abort();
  }
  // FireAllEnv
  bool HasManager() override { return true; }
  uint32_t Hand() override { return hand; }
  bool HasConfig() override { return true; }
  uint32_t ModeCount() override { return uint32_t(modes.size()); }
  uint8_t ConfigF140() override { return 0; }  // not recorded; read only for a slot state that is neither 1 nor 3 (checked by the caller)
  uint32_t TriggerKind(uint32_t index) override { return ts::at<uint32_t>(modes[index], 0xc); }
  const uint8_t* ModeDef(uint32_t index) override { return modes[index].data(); }
  bool TryFire(uint64_t input, float f, uint32_t index, uint32_t out[2]) override { return WebShooterTryFire(w, input, f, index, out, *this); }
  uint32_t ModeTotal() override { return uint32_t(modes.size()); }
  const uint8_t* Mode(uint32_t index) override { return modes[index].data(); }
  int32_t ChargedIndex(bool, uint32_t) override { std::abort(); }
  void ChargedEvent(int32_t) override { std::abort(); }
  // TryFireEnv
  void ReadInputs(uint8_t out[4], uint64_t, float, const uint8_t* mode) override {
    const Event* e = Take(Event::kRead, IndexOf(mode));
    std::memset(out, 0, 4);
    if (e) std::memcpy(out, e->bytes, 4);
  }
  bool CanFire(const uint8_t* mode) override {
    const Event* e = Take(Event::kCanFire, IndexOf(mode));
    return e && e->bytes[0];
  }
  void Refused(const uint8_t*) override {}
  bool ChargeTest(float, uint32_t index) override {
    const Event* e = Take(Event::kCharge, index);
    return e && e->bytes[0];
  }
  void ChargeRefused(uint32_t) override {}
  void Cancel(uint32_t) override {}
  bool Vf76(bool) override { std::abort(); }
  bool Vf77() override { std::abort(); }
  bool Vf79(uint8_t) override { std::abort(); }
  bool Vf80(uint8_t, uint8_t, uint8_t) override { std::abort(); }
  bool Vf81(uint8_t, uint8_t) override { std::abort(); }
  bool FireDisabled() override { return false; }
  void SetSlotState(uint32_t, uint8_t) override { std::abort(); }
};

}  // namespace

int main(int argc, char** argv) {
  const std::string dir = std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + (argc > 3 ? argv[3] : "dev/webtap-1");
  const char* game = std::getenv("MSM2_DIR");
  const msm2::assets::Archives archives(game ? std::string(game) : std::string(std::getenv("HOME")) + "/Games/MSM2");
  const WebShooterConfig cfg = LoadWebShooterConfig(archives);
  std::vector<std::array<uint8_t, 0xa8>> modes;
  for (const WebShooterTrigger& t : cfg.triggers) modes.push_back(t.Image());
  ts::Checker k{"state_weapon_poll_replay"};
  const ts::Recording rec = ts::Recording::load(dir, {"weapon_input", "websh_input", "weapon_canfire", "weapon_chargetest", "weapon_fire"});
  const auto own = rec.calls("websh_input");
  if (own.empty()) {
    std::fprintf(stderr, "%s has no websh_input calls\n", dir.c_str());
    return 1;
  }
  const uint64_t weapon = own.front().pre_regs().rcx;

  // The weapon's reads with their mode definitions.
  const auto reads = rec.calls("weapon_input");
  uint64_t base = ~0ull;
  std::set<uint32_t> holds;
  for (const ts::Call& c : reads) {
    holds.insert(ts::at<uint32_t>(c.pre_dump("weapondbg"), 8));
    if (c.pre_regs().rcx == weapon) base = std::min(base, DumpAddr(c, c.pre_dump("mode")));
  }
  std::map<uint64_t, FrameData> frames;
  size_t modeChecks = 0;
  for (const ts::Call& c : reads) {
    if (c.pre_regs().rcx != weapon) continue;
    const auto mode = c.pre_dump("mode");
    const uint64_t at = DumpAddr(c, mode) - base;
    if (at % 0xc0 != 0 || at / 0xc0 >= modes.size()) {
      k.eq_u32(uint32_t(at), 0, "a mode definition outside the six", c.frame);
      continue;
    }
    const uint32_t index = uint32_t(at / 0xc0);
    k.eq_bytes(std::span<const uint8_t>(modes[index]).subspan(8, 0x2c), mode.subspan(8, 0x2c), "the trigger's definition +8 .. +0x34 against the install's", c.frame);
    ++modeChecks;
    FrameData& f = frames[c.frame];
    if (f.weapon.empty()) f.weapon.assign(c.pre_dump("whole").begin(), c.pre_dump("whole").end());
    Event e{Event::kRead, c.pre->qpc, index, {}};
    std::memcpy(e.bytes, c.post_dump("out").data(), 4);
    f.events.push_back(e);
  }
  for (const ts::Call& c : rec.calls("weapon_canfire")) {
    if (c.pre_regs().rcx != weapon) continue;
    const uint64_t at = c.pre_regs().rdx - base;
    if (at % 0xc0 != 0 || at / 0xc0 >= modes.size() || !frames.count(c.frame)) continue;
    frames[c.frame].events.push_back({Event::kCanFire, c.pre->qpc, uint32_t(at / 0xc0), {uint8_t(c.post_regs().rax & 0xff)}});
  }
  for (const ts::Call& c : rec.calls("weapon_chargetest")) {
    if (c.pre_regs().rcx != weapon || !frames.count(c.frame)) continue;
    // The try-fire's charge test still has the trigger's definition in rdx; the fire's own (the ammo it takes, after the frame's reads) has not.
    const uint64_t at = c.pre_regs().rdx - base;
    if (at % 0xc0 != 0 || at / 0xc0 != uint32_t(c.pre_regs().r8)) continue;
    frames[c.frame].events.push_back({Event::kCharge, c.pre->qpc, uint32_t(c.pre_regs().r8), {uint8_t(c.post_regs().rax & 0xff)}});
  }
  // The fires: frame -> the emitter (r8).
  std::map<uint64_t, uint32_t> fires;
  for (const ts::Call& c : rec.calls("weapon_fire"))
    if (c.pre_regs().rcx == weapon) fires[c.frame] = uint32_t(c.pre_regs().r8);

  size_t anyHand = 0, right = 0, left = 0, answers = 0, fireChecks = 0, busy = 0;
  std::vector<std::pair<uint64_t, uint32_t>> answered;  // frame, trigger
  for (auto& [frame, f] : frames) {
    std::stable_sort(f.events.begin(), f.events.end(), [](const Event& a, const Event& b) { return a.time != b.time ? a.time < b.time : a.kind < b.kind; });
    for (size_t i = 0; i < modes.size(); ++i) busy += f.weapon[0x188 + i * 0x38] != 1;
    bool fits[3] = {};
    uint32_t out[3][2] = {};
    for (uint32_t hand = 0; hand < 3; ++hand) {
      std::vector<uint8_t> w = f.weapon;
      Replay r(modes, f.events, w.data(), hand);
      WeaponGameTryFireAll(w.data(), 0, 0.2f, out[hand], r);
      fits[hand] = r.ok && r.next == f.events.size();
    }
    const int count = fits[0] + fits[1] + fits[2];
    k.eq_u32(count > 0, 1, "the frame's reads, can-fire calls and charge tests are the port's for one of the hands", frame);
    if (count == 3) ++anyHand;
    else if (fits[0] && !fits[1]) ++right;
    else if (fits[1] && !fits[0]) ++left;
    const int hand = fits[0] ? 0 : fits[1] ? 1 : 2;
    if (count > 0 && out[hand][1] != 0) {
      ++answers;
      k.eq_u32(out[hand][1], 1, "the answer's fire result (kFire)", frame);
      if (answered.empty() || answered.back().first + 1 != frame || answered.back().second != out[hand][0]) answered.push_back({frame, out[hand][0]});
      else answered.back().first = frame;  // the same tap answered again on the next frame: keep its last frame
    }
  }
  // Each fire has the emitter of the last answer before it.
  for (const auto& [frame, emitter] : fires) {
    const std::pair<uint64_t, uint32_t>* last = nullptr;
    for (const auto& a : answered)
      if (a.first < frame) last = &a;
    if (!last) continue;
    k.eq_u32(ts::at<uint32_t>(modes[last->second], 0x18), emitter, "the fire's emitter is the answered trigger's EmitterIndex", frame);
    ++fireChecks;
  }
  size_t rbDown = 0, rbRead = 0;
  for (const ts::Pad& p : rec.pads)
    if (p.buttons & 0x200) ++rbDown, rbRead += frames.count(p.frame);
  std::printf("%s: %zu reads of the web shooter's triggers on %zu frames; %zu mode definitions equal the install's\n", dir.c_str(), modeChecks, frames.size(), modeChecks - size_t(k.failed));
  std::printf("  frames that fit any hand (no trigger answered) %zu, only the right hand %zu, only the left %zu; frames with an answer %zu in %zu taps; %zu fires checked against the answered "
              "trigger's emitter; slot states other than 1 at a read %zu\n", anyHand, right, left, answers, answered.size(), fireChecks, busy);
  std::printf("  TapMaxHoldTime (0xc27a008):");
  for (uint32_t h : holds) std::printf(" %g", double(__builtin_bit_cast(float, h)));
  // The take's value is the install's: the exe's embedded settings text (msm2/web_shooter_config.h).
  for (uint32_t h : holds) k.eq_u32(__builtin_bit_cast(uint32_t, cfg.tapMaxHoldTime), h, "WeaponSettings.TapMaxHoldTime from the install", 0);
  std::printf("; pad frames with RB down %zu, of them with a read of the web shooter %zu\n", rbDown, rbRead);
  return k.report();
}
