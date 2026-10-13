// Replay of the status tracker adds (port/status/status_tracker.cpp) on the take data/recordings/dev/webshot-3 (re/specs/gadgets/shot_target.spec): the 13 StatusEffectTrackerWebbed vf11 0x16e5d60 calls and
// the 3 StatusEffectTrackerBase vf11 0x16ae270 calls (hooks webbed_add, tracker_add). Per call the recorded tracker image (0x500 bytes before), the amount (xmm1) and the source id (r8d) go to the port;
// afterwards the fields the port owns (flags +0x40, the effect +0x48 / +0x4c, amount +0x54, limit +0x58, idle +0x5c, front +0x40c, back +0x410, attacker +0x41c, overflow +0x440) must equal the recorded
// image after the call, and the events the port posts (the buildup event, the re-webbed event) must be the ones the bus recorded in that frame (hook shot_post: hash and sender).
// Answers the take does not record, so supplied: the game time (large), the threshold query (the identity: the recorded limit then equals the config's threshold +0x350), the component flag word the wake
// calls OR into (+0x40, read back), the positions (placed to give the recorded front / back share), the effect object (its source matches the tracker's), the new effect's handle (the recorded +0x48), the
// shell and duration calls (counted). Usage: status_tracker_replay <recordings dir> <test set file> [session, default dev/webshot-3]
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/status_tracker.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::status;
using shot::DamageEvent;

namespace {
struct Replay final : TrackerEnv {
  alignas(16) uint8_t actor[0x100] = {}, object[0x100] = {}, srcComp[0x100] = {}, srcActor[0x100] = {}, effect[0x100] = {}, created[0x100] = {}, event[0x4d0] = {}, event2[0x4d0] = {}, root[0x100] = {};
  Vec3 posSelf{0, 0, 0}, posSrc{0, 0, 0};
  std::vector<uint32_t> posted;
  int shells = 0, durations = 0, notFull = 0, flagsSet = 0;
  bool effectKnown = false;
  const uint32_t* effectHandle = nullptr;  // the tracker's +0x48: the lookup of the effect, any other handle is the source's
  double GameTime() override { return 1e6; }
  void SetFlag(Tracker& t, uint32_t f) override { t.at<uint32_t>(0x40) |= f, ++flagsSet; }
  void ClearFlag(Tracker& t, uint32_t f) override { t.at<uint32_t>(0x40) &= ~f; }
  uint8_t* PostEvent(uint32_t hash, uint32_t sender) override { return posted.push_back(hash), posted.push_back(sender), event; }
  const uint8_t* LookupComponent(const uint32_t* handle) override {
    if (handle != effectHandle) return srcComp;
    return *handle == 0 || !effectKnown ? nullptr : effect;
  }
  const uint8_t* ResolveActor32(const uint32_t*) override { return nullptr; }
  void* FindComponentTable(const uint8_t*, uint32_t) override { return nullptr; }
  void* FindComponentList(const uint8_t*, uint32_t) override { return nullptr; }
  void* FindComponentLoose(const uint8_t*, uint32_t) override { return nullptr; }
  const uint8_t* ParentActor(const uint8_t*) override { return nullptr; }
  const uint8_t* RootOfActor(const uint8_t*) override { return root; }
  const Vec3* ActorPosition(const void* obj) override { return obj == nullptr ? &posSelf : (obj == srcComp ? &posSrc : &posSelf); }
  bool IsBlocked(Tracker&) override { return false; }
  uint32_t RemapType(uint32_t t) override { return t; }
  const uint8_t* StatusEntryAt(const DamageEvent&, uint32_t) override { return nullptr; }
  void CopyEvent(Tracker&, const DamageEvent&) override {}
  void AddStatus(Tracker&, float, uint32_t) override {}
  const uint8_t* CreateEffect(Tracker&, uint32_t) override { return created; }
  void RefreshEffect(Tracker&) override {}
  void EffectEnded(Tracker&) override {}
  float DurationFactor(Tracker&) override { return 1.0f; }
  void NotFull(Tracker&) override { ++notFull; }
  float ResolveThreshold(float threshold, const uint8_t*) override { return threshold; }
  const void* ShellName(const void* p) override { return p; }
  const uint8_t* BotShellConfig(void*) override { return nullptr; }
  void CreateShell(Tracker&, const char*, uint64_t, const void*) override { ++shells; }
  void ShellDone(Tracker&) override {}
  void ShellUpdate(Tracker&) override {}
  void ShellFull(Tracker&) override {}
  void ShellReset(Tracker&) override {}
  void SetEffectDuration(const uint8_t*, float) override { ++durations; }
  uint8_t* PostReWebbed(Tracker&) override { return posted.push_back(0xb9164c8), posted.push_back(0), event2; }
  uint32_t Random24() override { return 0; }
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const std::string dir = std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + (argc > 3 ? argv[3] : "dev/webshot-3");
  ts::Checker k{"status_tracker_replay"};
  const ts::Recording rec = ts::Recording::load(dir, {"webbed_add", "tracker_add", "shot_post"});
  const auto posts = rec.calls("shot_post");
  size_t adds = 0, bases = 0, reWebbed = 0;
  for (const char* hook : {"webbed_add", "tracker_add"}) {
    const bool webbed = std::string(hook) == "webbed_add";
    for (const auto& c : rec.calls(hook)) {
      Replay r;
      alignas(16) Tracker t;
      const auto pre = c.pre_dump("self"), post = c.post_dump("self");
      std::memcpy(t.b, pre.data(), sizeof t.b);
      // the bus posts of the call's frame by the tracker's code (the buildup event, the re-webbed event)
      std::vector<uint32_t> want;
      uint32_t sender = 0;
      for (const auto& p : posts) {
        const uint32_t hash = uint32_t(p.pre_regs().rdx);
        if (p.frame != c.frame || p.pre->tid != c.pre->tid || p.pre->qpc < c.pre->qpc || p.pre->qpc > c.post->qpc) continue;
        want.push_back(hash);
        if (hash == kEventBuildup) sender = uint32_t(p.pre_regs().r8);
      }
      // the tracker's actor: its handle is the buildup event's sender
      const uint16_t hi16 = uint16_t((sender >> 20) & 0x7ff);
      std::memcpy(r.actor + 8, &hi16, 2), std::memcpy(r.actor + 0xc, &sender, 4);
      r.actor[0x88] = 1;
      const float forward = 1.0f;
      std::memcpy(r.object + 0x28, &forward, 4);  // the actor's facing: +z
      const uint8_t* object = r.object;
      std::memcpy(r.actor, &object, 8);
      const uint8_t* actorPtr = r.actor;
      std::memcpy(t.b + Tracker::kActor, &actorPtr, 8);
      // the new effect: the handle the recorded call stored; an existing effect belongs to the tracker's source
      std::memcpy(r.created + 0x1c, post.data() + Tracker::kEffect, 4);
      std::memcpy(r.effect + 0x48, t.b + Tracker::kSource, 4);
      r.effectKnown = ts::at<uint32_t>(pre, Tracker::kEffect) != 0;
      r.effectHandle = &t.at<uint32_t>(Tracker::kEffect);
      const uint8_t* srcActor = r.srcActor;
      std::memcpy(r.srcComp + 0x10, &srcActor, 8);
      const uint32_t attacker = ts::at<uint32_t>(post, Tracker::kAttacker);
      const uint16_t ahi = uint16_t((attacker >> 20) & 0x7ff);
      std::memcpy(r.srcActor + 8, &ahi, 2), std::memcpy(r.srcActor + 0xc, &attacker, 4);
      // positions: the source behind or in front of the actor's facing (the identity basis: +z), as the recorded share says
      const bool frontChanged = ts::at<float>(post, Tracker::kFront) != ts::at<float>(pre, Tracker::kFront);
      const bool backChanged = ts::at<float>(post, Tracker::kBack) != ts::at<float>(pre, Tracker::kBack);
      // an add that changed neither went to the share already at the limit
      const bool back = backChanged || (!frontChanged && ts::at<float>(post, Tracker::kBack) >= ts::at<float>(post, Tracker::kLimit));
      r.posSrc = back ? Vec3{0, 0, -1} : Vec3{0, 0, 1};
      const float amount = c.pre_regs().xmm_f(1);
      const uint32_t source = uint32_t(c.pre_regs().r8);
      if (webbed)
        AddStatusWebbed(t, amount, source, r);
      else
        AddStatusBase(t, amount, source, r);
      for (size_t off : {size_t(0x40), size_t(0x48), size_t(0x4c), size_t(0x54), size_t(0x58), size_t(0x5c)})
        k.eq_u32(t.at<uint32_t>(off), ts::at<uint32_t>(post, off), "tracker field after the add", c.frame);
      if (webbed)
        for (size_t off : {size_t(0x40c), size_t(0x410), size_t(0x41c), size_t(0x440)}) k.eq_u32(t.at<uint32_t>(off), ts::at<uint32_t>(post, off), "tracker (Webbed) field after the add", c.frame);
      std::vector<uint32_t> got;
      for (size_t i = 0; i < r.posted.size(); i += 2) got.push_back(r.posted[i]);
      k.eq_u32(got == want, 1, "events posted (buildup, re-webbed) as the bus recorded", c.frame);
      for (size_t i = 0; i + 1 < r.posted.size(); i += 2)
        if (r.posted[i] == kEventBuildup) k.eq_u32(r.posted[i + 1], sender, "buildup event's sender", c.frame);
      reWebbed += std::count(got.begin(), got.end(), 0xb9164c8u);
      (webbed ? adds : bases) += 1;
    }
  }
  std::fprintf(stderr, "%zu Webbed adds (%zu re-webbed) and %zu base adds replayed\n", adds, reWebbed, bases);
  return k.report();
}
