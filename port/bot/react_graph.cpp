// The bot react graph (msm2/bot_react.h, docs/re/enemy-react.md): the BotReact node classes' binds and handlers on the
// generic NodeGraph runtime (port/wam/graph.cpp), the DamageImpact / DamageIncoming runs and the candidate selection.
#include "msm2/bot_react.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "../wam/wam_nodes.h"

namespace msm2::bot {

namespace {

using wam::Crc32Name;
using wam::GraphNode;
using wam::HandlerInfo;
using wam::Instance;
using wam::NodeClass;

template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
uint32_t Slot(const uint8_t* node, size_t off) { return Get<uint32_t>(node, off); }
const uint8_t* Def(const uint8_t* node) { return Get<const uint8_t*>(node, 0x18); }
// 0x3098730: an array's elements (a negative word is an offset from the array, the asset's self-relative form).
const uint8_t* Elements(const uint8_t* array) {
  const int64_t p = Get<int64_t>(array, 0);
  return p < 0 ? array + int32_t(p) : reinterpret_cast<const uint8_t*>(p);
}

// The data a run's handlers read (Instance::user): 0x2bbecd0's data object, the context.
struct Run {
  ReactContext* ctx;
  ReactWorld* world;
};
Run& R(Instance& in) { return *static_cast<Run*>(in.user); }
}  // namespace
bool ReactDefIsA(uint32_t cls, uint32_t base);
namespace {
ReactContext& C(Instance& in) { return *R(in).ctx; }

const uint8_t* PacketMove(Instance& in) { return R(in).world->PacketMove(C(in)); }

// 0xfbd800(move, attack): a WAMAttack's (+0x2c character, 0 any; +0x30 match mode; +0x38 its selector tag list, +0x60
// the tag count, 0: any move) test of the move (+0x90 -> +0x34 its character, +0xd0 its selector tag mask). Modes: 0
// any tag, 1 all tags, 2 none, 3 not all.
bool AttackMatches(const uint8_t* move, const uint8_t* attack) {
  const int32_t who = Get<int32_t>(attack, 0x2c);
  if (who != 0 && who != Get<int32_t>(Get<const uint8_t*>(move, 0x90), 0x34)) return false;
  const uint64_t mask = wam::SelectorTagMask(attack + 0x38), have = Get<uint64_t>(move, 0xd0) & mask;
  if (Get<int32_t>(attack, 0x60) == 0) return true;
  switch (Get<int32_t>(attack, 0x30)) {
    case 0: return have != 0;
    case 1: return have == mask;
    case 2: return have == 0;
    case 3: return have != mask;
    default: return false;
  }
}
// 0x3f8a10(special, list): the special react's presence in the list (+0x28 ids, +0x30 count; 0x18d7f40) equals its
// +0x20 flag; false without a list.
bool SpecialMatches(int32_t special, const uint8_t* list) {
  if (!list) return false;
  bool found = false;
  const uint32_t* ids = reinterpret_cast<const uint32_t*>(Elements(list + 0x28));
  for (uint32_t i = 0; i < Get<uint32_t>(list, 0x30) && !found; ++i) found = int32_t(ids[i]) == special;
  return found == (list[0x20] != 0);
}
// 0xfbd650(move, attacks, count): any of `count` WAMAttacks (0x78 bytes each) matches.
bool MoveHasTags(const uint8_t* move, const uint8_t* attacks, uint32_t count) {
  for (uint32_t i = 0; i < count; ++i)
    if (AttackMatches(move, attacks + size_t(i) * 0x78)) return true;
  return false;
}

// ---- handlers (0x2bc5ec0 + 0x2bc5dd0 inlined as Fire; 0x2bc5ec0 + 0x2bc23d0 + 0x2bc2430 as Pull) ----------------
void Choose(Instance& in, const uint8_t* n, bool first, size_t a, size_t b) { in.Fire(Slot(n, first ? a : b)); }

void CheckAir(Instance& in, uint8_t* n) { Choose(in, n, C(in).at<int32_t>(ReactContext::kPose) == 3, 0x28, 0x2c); }      // 0x4d92d0
void CheckGroundBack(Instance& in, uint8_t* n) { Choose(in, n, C(in).at<int32_t>(ReactContext::kPose) == 1, 0x28, 0x2c); }  // 0x4d9860
void CheckProne(Instance& in, uint8_t* n) { Choose(in, n, C(in).at<int32_t>(ReactContext::kPose) == 2, 0x28, 0x2c); }    // 0x4da660
void CheckAlreadyReacting(Instance& in, uint8_t* n) {  // 0x4d9310
  Choose(in, n, C(in).at<uint32_t>(ReactContext::kReactName) != 0, 0x28, 0x2c);
}
template <int Bit> void CheckFlag(Instance& in, uint8_t* n) {  // 0x4d93a0 (2), 0x4d9b90 (4), 0x4d9350 (5), 0x4db850 (6), 0x4db4d0 (7)
  Choose(in, n, (C(in).at<uint32_t>(ReactContext::kFlags2c0) >> Bit) & 1, 0x28, 0x2c);
}
void CheckMovementState(Instance& in, uint8_t* n) {  // 0x4da450
  const uint32_t f = C(in).at<uint32_t>(ReactContext::kFlags2c0);
  in.Fire(Slot(n, (f >> 1) & 1 ? 0x2c : (f & 1) ? 0x28 : 0x30));
}
void CheckMovePhase(Instance& in, uint8_t* n) {  // 0x4da3f0
  const int32_t p = C(in).at<int32_t>(ReactContext::kMovePhase);
  in.Fire(Slot(n, p == 1 ? 0x2c : p == 2 ? 0x30 : p == 3 ? 0x34 : 0x28));
}
// A string input's crc (its value object +0x14) against a context word: 0x4da740 (react name), 0x4d93f0 (combo name),
// 0x4da140 (last combo name), 0x4d95a0 (damage hash).
template <size_t Off> void CheckName(Instance& in, uint8_t* n) {
  const uint8_t* v = in.Pull(Slot(n, 0x28));
  Choose(in, n, Get<uint32_t>(v, 0x14) == C(in).at<uint32_t>(Off), 0x2c, 0x30);
}
void CheckCustomDamageDataExists(Instance& in, uint8_t* n) {  // 0x4d9510
  const uint8_t* v = in.Pull(Slot(n, 0x28));
  Choose(in, n, R(in).world->CustomData(C(in), Get<uint32_t>(v, 0x14)), 0x2c, 0x30);
}
// A flags input (+8) against a context word: all set fires All (+0x2c) and Any (+0x30), some Any, none None (+0x34):
// 0x4d9770 (the damager's WAM state), 0x4db750 (the WAM target flags).
template <size_t Off> void CheckBits(Instance& in, uint8_t* n) {
  const uint32_t want = Get<uint32_t>(in.Pull(Slot(n, 0x28)), 8);
  const uint32_t m = C(in).at<uint32_t>(Off) & want;
  if (m == want) {
    in.Fire(Slot(n, 0x2c));
    in.Fire(Slot(n, 0x30));
  } else {
    in.Fire(Slot(n, m == 0 ? 0x34 : 0x30));
  }
}
void CheckMaxAngle(Instance& in, uint8_t* n) {  // 0x4da2c0
  const float limit = Get<float>(in.Pull(Slot(n, 0x28)), 8);
  Choose(in, n, std::fabs(C(in).at<float>(ReactContext::kAngle)) <= limit, 0x30, 0x2c);
}
void CheckKnockbackLevels(Instance& in, uint8_t* n) {  // 0x4da050
  const uint8_t* v = in.Pull(Slot(n, 0x28));
  uint64_t mask = 0;
  const int32_t* levels = reinterpret_cast<const int32_t*>(Elements(v + 8));
  for (uint32_t i = 0; i < Get<uint32_t>(v, 0x10); ++i)
    if (levels[i] >= 0) mask |= uint64_t(1) << (levels[i] & 63);
  const uint32_t kb = C(in).at<uint32_t>(ReactContext::kKnockback);
  Choose(in, n, kb <= 10 && ((mask >> kb) & 1), 0x2c, 0x30);
}
void CheckWAMComboTag(Instance& in, uint8_t* n) {  // 0x4db6f0
  const int32_t tag = Get<int32_t>(Def(n), 0x48);
  const bool set = tag >= 0 && ((C(in).at<uint64_t>(ReactContext::kComboTags + (uint32_t(tag) >> 6) * 8) >> (tag & 63)) & 1);
  Choose(in, n, set, 0x28, 0x2c);
}
void CheckSpecialReact(Instance& in, uint8_t* n) {  // 0x4dae60
  const int32_t s = R(in).world->SpecialReact(C(in));
  Choose(in, n, s != -1 && s == Get<int32_t>(Def(n), 0x48), 0x28, 0x2c);
}
void CheckStaggerMeterFull(Instance& in, uint8_t* n) {  // 0x4db0f0
  const uint32_t name = Get<uint32_t>(in.Pull(Slot(n, 0x28)), 0x14);
  const ReactContext& c = C(in);
  bool full = false;
  for (uint32_t i = 0; i < c.at<uint32_t>(ReactContext::kMeterCount) && !full; ++i)
    full = c.at<uint32_t>(ReactContext::kMeters + i * 8) == name && c.b[ReactContext::kMeters + i * 8 + 4] != 0;
  Choose(in, n, full, 0x2c, 0x30);
}
// The switch nodes' entries (def +0x78 array, count +0x80): an entry whose condition holds fires its own output plug
// (entry +8 the plug id, through the instance's plug map; an unconnected Signal plug fires nothing); then Any (+0x2c)
// when one held, else Failed (+0x28).
bool FireEntry(Instance& in, const uint8_t* e) {
  const uint32_t h = in.HandleOfPlugId(Get<uint64_t>(e, 8));
  if (h && in.Connected(h, true)) in.Fire(h);
  return true;
}
void CheckSpecialReactSwitch(Instance& in, uint8_t* n) {  // 0x4dafb0 (entries 0x40 bytes, +0x20 the special react)
  const int32_t s = R(in).world->SpecialReact(C(in));
  bool any = false;
  if (s != -1) {
    const uint8_t* d = Def(n);
    for (uint32_t i = 0; i < Get<uint32_t>(d, 0x80); ++i) {
      const uint8_t* e = Elements(d + 0x78) + size_t(i) * 0x40;
      if (Get<int32_t>(e, 0x20) == s) any = FireEntry(in, e);
    }
  }
  in.Fire(Slot(n, any ? 0x2c : 0x28));
}
void CheckWAMAction(Instance& in, uint8_t* n) {  // 0x4db520: the packet's move against the def's WAMAttack (+0x48)
  const uint8_t* move = PacketMove(in);
  Choose(in, n, move && AttackMatches(move, Def(n) + 0x48), 0x28, 0x2c);
}
// 0x480800 BotReactOfferInterceptShotJobNode's Offer: an AI job offer to the bot's squad (intercept a shot); GTA's AI
// has no such jobs: nothing.
void OfferInterceptShotJob(Instance&, uint8_t*) {}
void CheckWAMActionSwitch(Instance& in, uint8_t* n) {  // 0x4db5a0 (entries 0xb0 bytes, +0x20 the WAMAttack)
  const uint8_t* move = PacketMove(in);
  bool any = false;
  if (move) {
    const uint8_t* d = Def(n);
    for (uint32_t i = 0; i < Get<uint32_t>(d, 0x80); ++i) {
      const uint8_t* e = Elements(d + 0x78) + size_t(i) * 0xb0;
      if (AttackMatches(move, e + 0x20)) any = FireEntry(in, e);
    }
  }
  in.Fire(Slot(n, any ? 0x2c : 0x28));
}
// 0x4da920 / 0x4da7d0: the move's selector tags (the first input: +0x30 inverted, +0x38 / +0x40 the tags) or, without a
// move, the special react against the second input's list (+0x30 inverted, +0x38 the ids via 0x18d4eb0, count +0x40):
// Passed +0x30 / Failed +0x34 (inverted swaps them).
// special: the special react, asked only without a move (0xbe08d0 for CheckSelector, the context's for CheckReactingTo).
template <class Special> void SelectorCheck(Instance& in, uint8_t* n, const uint8_t* move, Special special) {
  const uint8_t* tags = in.Pull(Slot(n, 0x28));
  const uint8_t* bar = in.Pull(Slot(n, 0x2c));
  size_t out = 0x34;
  if (move) {
    const bool has = MoveHasTags(move, Elements(tags + 0x38), Get<uint32_t>(tags, 0x40));
    if (has != (Get<int32_t>(tags, 0x30) == 0)) out = 0x30;
  } else if (const int32_t sp = special(); sp != 0) {
    bool found = false;
    const uint32_t* ids = reinterpret_cast<const uint32_t*>(Elements(bar + 0x38));
    for (uint32_t i = 0; i < Get<uint32_t>(bar, 0x40) && !found; ++i) found = int32_t(ids[i]) == sp;
    if (found == (Get<int32_t>(bar, 0x30) != 0)) out = 0x30;
  }
  in.Fire(Slot(n, out));
}
void CheckSelector(Instance& in, uint8_t* n) {
  SelectorCheck(in, n, PacketMove(in), [&] { return R(in).world->SpecialReact(C(in)); });
}
void CheckReactingTo(Instance& in, uint8_t* n) {
  ReactContext& c = C(in);
  SelectorCheck(in, n, R(in).world->Move(c.at<uint32_t>(ReactContext::kReactingToMove)),
                [&] { return c.at<int32_t>(ReactContext::kReactingToName); });
}
// 0x692ab0 / 0x692b60: the history's 8 records {id, f32 time} (0x692b60: {id, time, u32}) of the last `window`
// seconds (the game clock 0xc10e6e0 as a float) matching, at least `count` of them.
bool History(const ReactContext& c, size_t at, size_t stride, int32_t count, float window, ReactWorld& w,
             const uint8_t* attack, bool byMove) {
  const float now = w.Now();
  int32_t hits = 0;
  for (int i = 0; i < 8; ++i) {
    const uint8_t* r = c.b + at + size_t(i) * stride;
    if (window < now - Get<float>(r, 4)) continue;
    const bool match = byMove ? (w.Move(Get<uint32_t>(r, 0)) && AttackMatches(w.Move(Get<uint32_t>(r, 0)), attack))
                              : SpecialMatches(Get<int32_t>(r, 0), attack);
    if (match && ++hits >= count) return true;
  }
  return false;
}
template <bool ByMove> void CheckRepeatedly(Instance& in, uint8_t* n) {  // 0x4d9be0 (moves), 0x4daeb0 (special reacts)
  const int32_t count = Get<int32_t>(in.Pull(Slot(n, 0x28)), 8);
  const float window = Get<float>(in.Pull(Slot(n, 0x2c)), 8);
  const bool r = History(C(in), ByMove ? ReactContext::kHitHistory : ReactContext::kSpecialHistory, ByMove ? 8 : 12,
                         count, window, *R(in).world, Def(n) + 0x98, ByMove);
  Choose(in, n, r, 0x30, 0x34);
}
void CheckSkillEquipped(Instance& in, uint8_t* n) {  // 0x4daca0
  const bool has = (C(in).b[ReactContext::kFlags8d4] & 1) && R(in).world->HeroHasItem(Get<int64_t>(Def(n), 0x54));
  Choose(in, n, has, 0x28, 0x2c);
}
void CheckWantsSyncedReact(Instance& in, uint8_t* n) {  // 0x4db8a0
  ReactContext& c = C(in);
  Choose(in, n, R(in).world->GuestWaiting(c) || (c.b[ReactContext::kFlags8d4] & 4) != 0, 0x28, 0x2c);
}
void CheckHeightOffGround(Instance& in, uint8_t* n) {  // 0x4d9940: MinHeight / MaxHeight, a negative one unbounded
  const float lo = Get<float>(in.Pull(Slot(n, 0x28)), 8), hi = Get<float>(in.Pull(Slot(n, 0x2c)), 8);
  const float h = C(in).at<float>(ReactContext::kHeight);
  Choose(in, n, (lo < 0 || h < 0 || lo <= h) && (hi < 0 || h <= hi), 0x30, 0x34);
}
void ResetWAMHitCount(Instance& in, uint8_t* n) {  // 0x4dc090
  R(in).world->ResetHitCount(C(in));
  in.Fire(Slot(n, 0x28));
}
// 0x4dc2c0 (every reaction node's Queue): the node's id (def +8) and the handler's data (the Queue plug's id) into the
// context's candidates (at most 32). (Run as fn0 here: it reads only the def and the data.)
void Queue(Instance& in, const GraphNode& g, uint64_t plug) {
  ReactContext& c = C(in);
  const int32_t k = c.at<int32_t>(ReactContext::kCandidateCount);
  if (k >= 0x20) return;
  c.at<int32_t>(ReactContext::kCandidateCount) = k + 1;
  uint8_t* e = c.b + ReactContext::kCandidates + size_t(k) * 0x18;
  Put<uint64_t>(e, 0, Get<uint64_t>(g.def, 8));
  Put<uint64_t>(e, 8, plug);
  Put<int32_t>(e, 0x10, -1);
  Put<int32_t>(e, 0x14, 0);
}

// ---- binds (vf1: the def's plug ids to the runtime node's handle slots +0x28..) --------------------------------
template <uint32_t... Offs> void Bind(Instance& in, uint8_t* node, int32_t index, const std::vector<int32_t>& pe) {
  const GraphNode& g = in.graph().nodes[size_t(index)];
  size_t slot = 0x28;
  for (uint32_t off : {Offs...}) {
    uint32_t h = 0;
    for (uint32_t k = 0; k < g.plugCount; ++k)
      // The plug id word (plug +8). A plug the asset leaves out has its signal too (MSM2's loader gives it an id no
      // connection names, which the bind finds): a switch's unconnected Any still runs its signal's primary entry.
      if (in.graph().plugs[g.firstPlug + k].defOff + 8 == off) h = uint32_t(pe[g.firstPlug + k] + 1);
    Put<uint32_t>(node, slot, h);
    slot += 4;
  }
}

constexpr uint32_t K(const char* s) { return Crc32Name(s); }

const NodeClass kClasses[] = {
    {K("BotReactCheckAirNodeDef"), 0x30, Bind<0x50, 0x70>},
    {K("BotReactCheckAlreadyReactingNodeDef"), 0x30, Bind<0x50, 0x70>},
    {K("BotReactCheckAttackResponseNodeDef"), 0x30, Bind<0x50, 0x70>},
    {K("BotReactCheckAwarenessNodeDef"), 0x30, Bind<0x50, 0x70>},
    {K("BotReactCheckComboNameNodeDef"), 0x38, Bind<0x50, 0x90, 0xb0>},
    {K("BotReactCheckCustomDamageDataExistsNodeDef"), 0x38, Bind<0x50, 0x90, 0xb0>},
    {K("BotReactCheckDamageHashNodeDef"), 0x38, Bind<0x50, 0x90, 0xb0>},
    {K("BotReactCheckDamagerWAMStateNodeDef"), 0x38, Bind<0x50, 0x78, 0x98, 0xb8>},
    {K("BotReactCheckGroundBackNodeDef"), 0x30, Bind<0x50, 0x70>},
    {K("BotReactCheckHeightOffGroundNodeDef"), 0x38, Bind<0x50, 0x78, 0xa0, 0xc0>},
    {K("BotReactCheckHitReactingNodeDef"), 0x30, Bind<0x50, 0x70>},
    {K("BotReactCheckHitRepeatedlyByWAMNodeDef"), 0x38, Bind<0x50, 0x78, 0x118, 0x138>},
    {K("BotReactCheckKnockbackLevelsNodeDef"), 0x38, Bind<0x50, 0x90, 0xb0>},
    {K("BotReactCheckLastComboNameNodeDef"), 0x38, Bind<0x50, 0x90, 0xb0>},
    {K("BotReactCheckMaxAngleNodeDef"), 0x38, Bind<0x50, 0x98, 0x78>},
    {K("BotReactCheckMovePhaseNodeDef"), 0x38, Bind<0x50, 0x70, 0x90, 0xb0>},
    {K("BotReactCheckMovementStateNodeDef"), 0x38, Bind<0x50, 0x70, 0x90>},
    {K("BotReactCheckProneNodeDef"), 0x30, Bind<0x50, 0x70>},
    {K("BotReactCheckReactNameNodeDef"), 0x38, Bind<0x50, 0x90, 0xb0>},
    {K("BotReactCheckReactingToNodeDef"), 0x38, Bind<0x50, 0xc8, 0x140, 0x160>},
    {K("BotReactCheckSelectorNodeDef"), 0x38, Bind<0x50, 0xc8, 0x140, 0x160>},
    {K("BotReactCheckSkillEquippedNodeDef"), 0x30, Bind<0x68, 0x88>},
    {K("BotReactCheckSpecialReactNodeDef"), 0x30, Bind<0x68, 0x88>},
    {K("BotReactCheckSpecialReactRepeatedlyNodeDef"), 0x38, Bind<0x50, 0x78, 0xe0, 0x100>},
    {K("BotReactCheckSpecialReactSwitchNodeDef"), 0x30, Bind<0x90, 0x60>},
    {K("BotReactCheckStaggerMeterFullNodeDef"), 0x38, Bind<0x50, 0x90, 0xb0>},
    {K("BotReactCheckVaultingNodeDef"), 0x30, Bind<0x50, 0x70>},
    {K("BotReactCheckWAMActionNodeDef"), 0x30, Bind<0xd8, 0xf8>},
    {K("BotReactCheckWAMActionSwitchNodeDef"), 0x30, Bind<0x90, 0x60>},
    {K("BotReactOfferInterceptShotJobNodeDef"), 0x28, nullptr},
    {K("BotReactCheckWAMComboTagNodeDef"), 0x30, Bind<0x58, 0x78>},
    {K("BotReactCheckWAMTargetFlagsNodeDef"), 0x38, Bind<0x50, 0x78, 0x98, 0xb8>},
    {K("BotReactCheckWantsPanicFromTargetNodeDef"), 0x30, Bind<0x50, 0x70>},
    {K("BotReactCheckWantsSyncedReactNodeDef"), 0x30, Bind<0x50, 0x70>},
    {K("BotReactResetWAMHitCountNodeDef"), 0x30, Bind<0x50>},
};


const HandlerInfo kHandlers[] = {
    {K("BotReactCheckAirNodeDef"), K("Check"), 0x4d92d0, nullptr, CheckAir},
    {K("BotReactCheckAlreadyReactingNodeDef"), K("Check"), 0x4d9310, nullptr, CheckAlreadyReacting},
    {K("BotReactCheckAttackResponseNodeDef"), K("Check"), 0x4d9350, nullptr, CheckFlag<5>},
    {K("BotReactCheckAwarenessNodeDef"), K("Check"), 0x4d93a0, nullptr, CheckFlag<2>},
    {K("BotReactCheckComboNameNodeDef"), K("Check"), 0x4d93f0, nullptr, CheckName<ReactContext::kComboName>},
    {K("BotReactCheckCustomDamageDataExistsNodeDef"), K("Check"), 0x4d9510, nullptr, CheckCustomDamageDataExists},
    {K("BotReactCheckDamageHashNodeDef"), K("Check"), 0x4d95a0, nullptr, CheckName<ReactContext::kDamageHash>},
    {K("BotReactCheckDamagerWAMStateNodeDef"), K("Check"), 0x4d9770, nullptr, CheckBits<ReactContext::kDamagerState>},
    {K("BotReactCheckGroundBackNodeDef"), K("Check"), 0x4d9860, nullptr, CheckGroundBack},
    {K("BotReactCheckHeightOffGroundNodeDef"), K("Check"), 0x4d9940, nullptr, CheckHeightOffGround},
    {K("BotReactCheckHitReactingNodeDef"), K("Check"), 0x4d9b90, nullptr, CheckFlag<4>},
    {K("BotReactCheckHitRepeatedlyByWAMNodeDef"), K("Check"), 0x4d9be0, nullptr, CheckRepeatedly<true>},
    {K("BotReactCheckKnockbackLevelsNodeDef"), K("Check"), 0x4da050, nullptr, CheckKnockbackLevels},
    {K("BotReactCheckLastComboNameNodeDef"), K("Check"), 0x4da140, nullptr, CheckName<ReactContext::kLastComboName>},
    {K("BotReactCheckMaxAngleNodeDef"), K("Check"), 0x4da2c0, nullptr, CheckMaxAngle},
    {K("BotReactCheckMovePhaseNodeDef"), K("Check"), 0x4da3f0, nullptr, CheckMovePhase},
    {K("BotReactCheckMovementStateNodeDef"), K("Check"), 0x4da450, nullptr, CheckMovementState},
    {K("BotReactCheckProneNodeDef"), K("Check"), 0x4da660, nullptr, CheckProne},
    {K("BotReactCheckReactNameNodeDef"), K("Check"), 0x4da740, nullptr, CheckName<ReactContext::kReactName>},
    {K("BotReactCheckReactingToNodeDef"), K("Check"), 0x4da7d0, nullptr, CheckReactingTo},
    {K("BotReactCheckSelectorNodeDef"), K("Check"), 0x4da920, nullptr, CheckSelector},
    {K("BotReactCheckSkillEquippedNodeDef"), K("Check"), 0x4daca0, nullptr, CheckSkillEquipped},
    {K("BotReactCheckSpecialReactNodeDef"), K("Check"), 0x4dae60, nullptr, CheckSpecialReact},
    {K("BotReactCheckSpecialReactRepeatedlyNodeDef"), K("Check"), 0x4daeb0, nullptr, CheckRepeatedly<false>},
    {K("BotReactCheckSpecialReactSwitchNodeDef"), K("Check"), 0x4dafb0, nullptr, CheckSpecialReactSwitch},
    {K("BotReactCheckStaggerMeterFullNodeDef"), K("Check"), 0x4db0f0, nullptr, CheckStaggerMeterFull},
    {K("BotReactCheckVaultingNodeDef"), K("Check"), 0x4db4d0, nullptr, CheckFlag<7>},
    {K("BotReactCheckWAMActionNodeDef"), K("Check"), 0x4db520, nullptr, CheckWAMAction},
    {K("BotReactOfferInterceptShotJobNodeDef"), K("Offer"), 0x480800, nullptr, OfferInterceptShotJob},
    {K("BotReactCheckWAMActionSwitchNodeDef"), K("Check"), 0x4db5a0, nullptr, CheckWAMActionSwitch},
    {K("BotReactCheckWAMComboTagNodeDef"), K("Check"), 0x4db6f0, nullptr, CheckWAMComboTag},
    {K("BotReactCheckWAMTargetFlagsNodeDef"), K("Check"), 0x4db750, nullptr, CheckBits<ReactContext::kTargetFlags>},
    {K("BotReactCheckWantsPanicFromTargetNodeDef"), K("Check"), 0x4db850, nullptr, CheckFlag<6>},
    {K("BotReactCheckWantsSyncedReactNodeDef"), K("Check"), 0x4db8a0, nullptr, CheckWantsSyncedReact},
    {K("BotReactResetWAMHitCountNodeDef"), K("Reset"), 0x4dc090, nullptr, ResetWAMHitCount},
};

// The react node defs' bases (reflect descriptor +0x10), for 0x4c9c90's IsA and the Queue handler's classes.
constexpr struct {
  uint32_t cls, base;
} kBases[] = {
    {0x945ca7c8u, 0x050973c3u},  // BotReactAirKnockDownNodeDef : BotReactFullBodyNodeBaseDef
    {0x1111a067u, 0x050973c3u},  // BotReactAttachedToWebNodeDef : BotReactFullBodyNodeBaseDef
    {0xce972d0au, 0xaade28b0u},  // BotReactAttackResponseNodeBaseDef : BotReactGraphBaseNode
    {0x9605b017u, 0xeaf39ce8u},  // BotReactBlockDamageNodeDef : BotReactDamageModNodeBaseDef
    {0x835072d4u, 0xeaf39ce8u},  // BotReactBlockNodeDef : BotReactDamageModNodeBaseDef
    {0x3d9ca0dau, 0x4ef46b72u},  // BotReactChangeBreakoutHitCountNodeDef : LogicNodeBaseDef
    {0xfb29bc6au, 0x4ef46b72u},  // BotReactCheckAlreadyReactingNodeDef : LogicNodeBaseDef
    {0x7c8834bfu, 0x4ef46b72u},  // BotReactCheckAttackResponseNodeDef : LogicNodeBaseDef
    {0x1efc5980u, 0x4ef46b72u},  // BotReactCheckAwarenessNodeDef : LogicNodeBaseDef
    {0x31958c7fu, 0xc9034d4eu},  // BotReactCheckBossPhaseNodeDef : BotComboCheckBossPhaseNodeDef
    {0xe23fa3f4u, 0x4ef46b72u},  // BotReactCheckComboMovesDoneNodeDef : LogicNodeBaseDef
    {0x37d37e5fu, 0x4ef46b72u},  // BotReactCheckComboNameNodeDef : LogicNodeBaseDef
    {0x09100c76u, 0x4ef46b72u},  // BotReactCheckConsecutiveStaggersNodeDef : LogicNodeBaseDef
    {0x0199083cu, 0x4ef46b72u},  // BotReactCheckCustomDamageDataExistsNodeDef : LogicNodeBaseDef
    {0x238c0534u, 0x4ef46b72u},  // BotReactCheckDamageHashNodeDef : LogicNodeBaseDef
    {0x0cff4d40u, 0x4ef46b72u},  // BotReactCheckDamagerWAMStateNodeDef : LogicNodeBaseDef
    {0xe77f7e62u, 0x4ef46b72u},  // BotReactCheckDefensiveAnchorNodeDef : LogicNodeBaseDef
    {0x679bbbccu, 0x4ef46b72u},  // BotReactCheckElevatedCombatNodeDef : LogicNodeBaseDef
    {0x1bd4be18u, 0xd2e03117u},  // BotReactCheckExposableHoldingNodeDef : BotComboCheckExposableHoldingNodeDef
    {0xb4b18dabu, 0x4ef46b72u},  // BotReactCheckGroundBackNodeDef : LogicNodeBaseDef
    {0xa1942055u, 0x4ef46b72u},  // BotReactCheckGroundFrontNodeDef : LogicNodeBaseDef
    {0x84e71ea1u, 0x4ef46b72u},  // BotReactCheckHeightOffGroundNodeDef : LogicNodeBaseDef
    {0x53146071u, 0x4ef46b72u},  // BotReactCheckHitCountNodeDef : LogicNodeBaseDef
    {0x9f128527u, 0x4ef46b72u},  // BotReactCheckHitReactingNodeDef : LogicNodeBaseDef
    {0xbd8d0bebu, 0x4ef46b72u},  // BotReactCheckHitRepeatedlyByWAMNodeDef : LogicNodeBaseDef
    {0x047d03dfu, 0x4ef46b72u},  // BotReactCheckIgnoredHitCountNodeDef : LogicNodeBaseDef
    {0xbaa6d6f8u, 0x4ef46b72u},  // BotReactCheckImpactPitchAngleNodeDef : LogicNodeBaseDef
    {0xd9a08130u, 0x4ef46b72u},  // BotReactCheckIsMovingNodeDef : LogicNodeBaseDef
    {0x574bc5ddu, 0x4ef46b72u},  // BotReactCheckJumpingNodeDef : LogicNodeBaseDef
    {0x52cfc890u, 0x4ef46b72u},  // BotReactCheckKnockbackLevelsNodeDef : LogicNodeBaseDef
    {0x6aa81cbfu, 0x4ef46b72u},  // BotReactCheckKravenHasObscuredRepositionLocationNodeDef : LogicNodeBaseDef
    {0x3bf08c9du, 0x4ef46b72u},  // BotReactCheckKravenOnPlatformNodeDef : LogicNodeBaseDef
    {0xfc01879du, 0x4ef46b72u},  // BotReactCheckKravenOnTowerNodeDef : LogicNodeBaseDef
    {0x7a20c60bu, 0x4ef46b72u},  // BotReactCheckKravenOutOfBoundsNodeDef : LogicNodeBaseDef
    {0xf407da1fu, 0x4ef46b72u},  // BotReactCheckKravenSniperVulnerableNodeDef : LogicNodeBaseDef
    {0x4c340131u, 0x4ef46b72u},  // BotReactCheckKravenTowerBreakReactCountNodeDef : LogicNodeBaseDef
    {0xdc405e96u, 0x4ef46b72u},  // BotReactCheckLastComboNameNodeDef : LogicNodeBaseDef
    {0x72dcd42fu, 0x4ef46b72u},  // BotReactCheckLastMoveNameNodeDef : LogicNodeBaseDef
    {0x043812e1u, 0x4ef46b72u},  // BotReactCheckLastValidMovePhaseNodeDef : LogicNodeBaseDef
    {0x9a6a24d9u, 0x4ef46b72u},  // BotReactCheckLizardOnGroundNodeDef : LogicNodeBaseDef
    {0x8aeb86a3u, 0x4ef46b72u},  // BotReactCheckLizardSewerWallCrawlBreakoutRepeatedlyNodeDef : LogicNodeBaseDef
    {0x9eca8d4bu, 0x4ef46b72u},  // BotReactCheckLizardStageNodeDef : LogicNodeBaseDef
    {0x616e047cu, 0x4ef46b72u},  // BotReactCheckLizardTankDamageNodeDef : LogicNodeBaseDef
    {0x5979708eu, 0x4ef46b72u},  // BotReactCheckMaxAngleNodeDef : LogicNodeBaseDef
    {0xefca22eau, 0x4ef46b72u},  // BotReactCheckMoveNameNodeDef : LogicNodeBaseDef
    {0x2f3efc2fu, 0x4ef46b72u},  // BotReactCheckMovePhaseNodeDef : LogicNodeBaseDef
    {0xbae370b4u, 0x4ef46b72u},  // BotReactCheckMovementStateNodeDef : LogicNodeBaseDef
    {0xce0052a1u, 0x4ef46b72u},  // BotReactCheckNavRadiusNodeDef : LogicNodeBaseDef
    {0x4b4a0c92u, 0x4ef46b72u},  // BotReactCheckPersonalCooldownNodeDef : LogicNodeBaseDef
    {0x61682278u, 0x4ef46b72u},  // BotReactCheckPointLaunchIdleTimeNodeDef : LogicNodeBaseDef
    {0x7bdc8a29u, 0x4ef46b72u},  // BotReactCheckProneNodeDef : LogicNodeBaseDef
    {0x7f52123cu, 0x4ef46b72u},  // BotReactCheckRandomChanceNodeDef : LogicNodeBaseDef
    {0x927aad1cu, 0x4ef46b72u},  // BotReactCheckReactNameNodeDef : LogicNodeBaseDef
    {0x9325e001u, 0x4ef46b72u},  // BotReactCheckReactRepeatedlyNodeDef : LogicNodeBaseDef
    {0x60e65ebau, 0x4ef46b72u},  // BotReactCheckReactingToNodeDef : LogicNodeBaseDef
    {0xceb3277fu, 0x4ef46b72u},  // BotReactCheckSelectorNodeDef : LogicNodeBaseDef
    {0x1057cb14u, 0x4ef46b72u},  // BotReactCheckSelfHealthPercentNodeDef : LogicNodeBaseDef
    {0xbb32b44eu, 0x4ef46b72u},  // BotReactCheckSelfHealthPercentRemainingForPhaseNodeDef : LogicNodeBaseDef
    {0x95f66eb9u, 0x4ef46b72u},  // BotReactCheckSelfHealthRemainingForPhaseNodeDef : LogicNodeBaseDef
    {0xab45286au, 0x4ef46b72u},  // BotReactCheckSelfIsTargetNodeDef : LogicNodeBaseDef
    {0x29780e34u, 0x4ef46b72u},  // BotReactCheckSkillEquippedNodeDef : LogicNodeBaseDef
    {0xbfe8a4eau, 0x4ef46b72u},  // BotReactCheckSpecialReactDuringMovePhaseNodeDef : LogicNodeBaseDef
    {0xb2ee8832u, 0x4ef46b72u},  // BotReactCheckSpecialReactNodeDef : LogicNodeBaseDef
    {0x1f815055u, 0x4ef46b72u},  // BotReactCheckSpecialReactRepeatedlyNodeDef : LogicNodeBaseDef
    {0x117e2317u, 0x4ef46b72u},  // BotReactCheckSpecialReactSwitchNodeDef : LogicNodeBaseDef
    {0xca44c46cu, 0x4ef46b72u},  // BotReactCheckStaggerMeterFullNodeDef : LogicNodeBaseDef
    {0x6119a69au, 0x4ef46b72u},  // BotReactCheckStaleWAMOrSRNodeDef : LogicNodeBaseDef
    {0x1cc02dcau, 0x4ef46b72u},  // BotReactCheckSymbioteBossIsNoReactTankingNodeDef : LogicNodeBaseDef
    {0x0dad62bfu, 0x4ef46b72u},  // BotReactCheckSymbioteBossIsOnNavNodeDef : LogicNodeBaseDef
    {0x3f310ea4u, 0x4ef46b72u},  // BotReactCheckSymbioteBossIsTankingNodeDef : LogicNodeBaseDef
    {0xb86e10bbu, 0x4ef46b72u},  // BotReactCheckSymbioteBossPowerNodeDef : LogicNodeBaseDef
    {0x6d57a3e2u, 0x4ef46b72u},  // BotReactCheckTeamUpNodeDef : LogicNodeBaseDef
    {0x3c618dacu, 0x4ef46b72u},  // BotReactCheckTimeSinceBreakoutNodeDef : LogicNodeBaseDef
    {0xff049b86u, 0x4ef46b72u},  // BotReactCheckTimeSinceComboCompletedNodeDef : LogicNodeBaseDef
    {0xb0cb52d3u, 0x4ef46b72u},  // BotReactCheckTimeSinceComboMoveNodeDef : LogicNodeBaseDef
    {0x3c1e7050u, 0x4ef46b72u},  // BotReactCheckVaultingNodeDef : LogicNodeBaseDef
    {0xa1c0cd92u, 0x4ef46b72u},  // BotReactCheckVenomBerserkNodeDef : LogicNodeBaseDef
    {0x894cb8e1u, 0x4ef46b72u},  // BotReactCheckVenomBerserkRequestedNodeDef : LogicNodeBaseDef
    {0xfefb576eu, 0x4ef46b72u},  // BotReactCheckVenomBossStateNodeDef : LogicNodeBaseDef
    {0x5aa77a4cu, 0x4ef46b72u},  // BotReactCheckVenomFlightRequestedNodeDef : LogicNodeBaseDef
    {0x0db44fdeu, 0x4ef46b72u},  // BotReactCheckVenomFlyingHitCountNodeDef : LogicNodeBaseDef
    {0x5bed7565u, 0x4ef46b72u},  // BotReactCheckVenomFlyingNodeDef : LogicNodeBaseDef
    {0x2e3e2b57u, 0x4ef46b72u},  // BotReactCheckVenomInsideFlightExclusionVolumeNodeDef : LogicNodeBaseDef
    {0x0c275f73u, 0x4ef46b72u},  // BotReactCheckWAMActionNodeDef : LogicNodeBaseDef
    {0x2a2a2b01u, 0x4ef46b72u},  // BotReactCheckWAMActionSwitchNodeDef : LogicNodeBaseDef
    {0x42cca570u, 0x4ef46b72u},  // BotReactCheckWAMComboTagNodeDef : LogicNodeBaseDef
    {0xd94d6194u, 0x4ef46b72u},  // BotReactCheckWAMTargetFlagsNodeDef : LogicNodeBaseDef
    {0x31041af4u, 0x4ef46b72u},  // BotReactCheckWantsPanicFromTargetNodeDef : LogicNodeBaseDef
    {0x7aee22f1u, 0x4ef46b72u},  // BotReactCheckWantsSyncedReactNodeDef : LogicNodeBaseDef
    {0x58422582u, 0x4ef46b72u},  // BotReactCheckWeaponMacroTypeNodeDef : LogicNodeBaseDef
    {0x1ff47d21u, 0x4ef46b72u},  // BotReactCheckXZDistanceNodeDef : LogicNodeBaseDef
    {0x526c2035u, 0x4ef46b72u},  // BotReactCheckYDistanceNodeDef : LogicNodeBaseDef
    {0x16d3923eu, 0xce972d0au},  // BotReactComboNodeDef : BotReactAttackResponseNodeBaseDef
    {0x6fabb956u, 0x4ef46b72u},  // BotReactDamageAmountNodeDef : LogicNodeBaseDef
    {0xd7ac9cf3u, 0x4ef46b72u},  // BotReactDamageImpactNodeDef : LogicNodeBaseDef
    {0x07829d95u, 0x4ef46b72u},  // BotReactDamageIncomingNodeDef : LogicNodeBaseDef
    {0x4eb69c99u, 0xeaf39ce8u},  // BotReactDamageModForceKillNodeDef : BotReactDamageModNodeBaseDef
    {0xeaf39ce8u, 0xaade28b0u},  // BotReactDamageModNodeBaseDef : BotReactGraphBaseNode
    {0xab1bbfb1u, 0xeaf39ce8u},  // BotReactDamageMultNodeDef : BotReactDamageModNodeBaseDef
    {0x865071b7u, 0x050973c3u},  // BotReactDeathAnimNodeDef : BotReactFullBodyNodeBaseDef
    {0x8d0b3354u, 0x050973c3u},  // BotReactFaceWebNodeDef : BotReactFullBodyNodeBaseDef
    {0x8a175c3du, 0x050973c3u},  // BotReactFlyBackNodeDef : BotReactFullBodyNodeBaseDef
    {0xf1c83d9au, 0x8a175c3du},  // BotReactFlyBackOverRailingNodeDef : BotReactFlyBackNodeDef
    {0x050973c3u, 0xaade28b0u},  // BotReactFullBodyNodeBaseDef : BotReactGraphBaseNode
    {0xcdf88244u, 0x050973c3u},  // BotReactGenericNodeDef : BotReactFullBodyNodeBaseDef
    {0xbeccf265u, 0x4ef46b72u},  // BotReactGetBreakoutHitCountNodeDef : LogicNodeBaseDef
    {0x591970a2u, 0x050973c3u},  // BotReactGrabbedAndHeldNodeDef : BotReactFullBodyNodeBaseDef
    {0x5740500fu, 0xcc4b8cb5u},  // BotReactGraphDebugDataDef : ?
    {0x7e4ac898u, 0x2f2afbc2u},  // BotReactGraphDef : BotGameNodesGraphDef
    {0x863768a1u, 0x050973c3u},  // BotReactGroundBounceNodeDef : BotReactFullBodyNodeBaseDef
    {0xb99b3561u, 0x050973c3u},  // BotReactGroundFlopNodeDef : BotReactFullBodyNodeBaseDef
    {0x925e85cau, 0x050973c3u},  // BotReactKnockUpNodeDef : BotReactFullBodyNodeBaseDef
    {0x1e0ba6c3u, 0x050973c3u},  // BotReactKnockbackNodeDef : BotReactFullBodyNodeBaseDef
    {0x4037bbf9u, 0x050973c3u},  // BotReactKnockdownWebbedNodeDef : BotReactFullBodyNodeBaseDef
    {0x708e0ed5u, 0xeaf39ce8u},  // BotReactLimitKnockbackNodeDef : BotReactDamageModNodeBaseDef
    {0x94dfa713u, 0x050973c3u},  // BotReactLizardSewerWallCrawlVaultNodeDef : BotReactFullBodyNodeBaseDef
    {0x103b9074u, 0x050973c3u},  // BotReactMeleeWallFlopNodeDef : BotReactFullBodyNodeBaseDef
    {0x7def53b5u, 0x34ef2791u},  // BotReactOfferInterceptShotJobNodeDef : NodeBaseDef
    {0x5902509fu, 0xaade28b0u},  // BotReactPartialNodeBaseDef : BotReactGraphBaseNode
    {0xd5e20fa3u, 0x5902509fu},  // BotReactPartialNodeDef : BotReactPartialNodeBaseDef
    {0x033d0b1cu, 0x4ef46b72u},  // BotReactResetParryMeterHitCountNodeDef : LogicNodeBaseDef
    {0x7ad764f9u, 0x4ef46b72u},  // BotReactResetSRHitCountNodeDef : LogicNodeBaseDef
    {0x7a859d2cu, 0x4ef46b72u},  // BotReactResetStaggerMeterNodeDef : LogicNodeBaseDef
    {0x58027809u, 0x4ef46b72u},  // BotReactResetWAMHitCountNodeDef : LogicNodeBaseDef
    {0x9a5712acu, 0x925e85cau},  // BotReactScreamKnockUpNodeDef : BotReactKnockUpNodeDef
    {0xe5797a58u, 0x050973c3u},  // BotReactStealthKillNodeDef : BotReactFullBodyNodeBaseDef
    {0x03171c36u, 0x050973c3u},  // BotReactStruggleWithHeroNodeDef : BotReactFullBodyNodeBaseDef
    {0x84552ef5u, 0x050973c3u},  // BotReactStuckToAttackerNodeDef : BotReactFullBodyNodeBaseDef
    {0x54bf1bb1u, 0x050973c3u},  // BotReactStunnedNodeDef : BotReactFullBodyNodeBaseDef
    {0x8fcb08bdu, 0xaade28b0u},  // BotReactSyncedNodeBaseDef : BotReactGraphBaseNode
    {0x8d7d41b9u, 0x8fcb08bdu},  // BotReactSyncedNodeDef : BotReactSyncedNodeBaseDef
    {0xd684e308u, 0x8d7d41b9u},  // BotReactSyncedThrowNodeDef : BotReactSyncedNodeDef
    {0x30a12468u, 0xeaf39ce8u},  // BotReactTankFullBodyReactNodeDef : BotReactDamageModNodeBaseDef
    {0xa1a167ebu, 0xeaf39ce8u},  // BotReactTankPartialReactNodeDef : BotReactDamageModNodeBaseDef
    {0x37360fa0u, 0x8a175c3du},  // BotReactTentaclePunchImpactNodeDef : BotReactFlyBackNodeDef
    {0xb019c55bu, 0x050973c3u},  // BotReactWebBlanketNodeDef : BotReactFullBodyNodeBaseDef
    {0xd9374815u, 0x050973c3u},  // BotReactWebFaceStruggleNodeDef : BotReactFullBodyNodeBaseDef
    {0x0d473048u, 0x050973c3u},  // BotReactWebStruggleNodeDef : BotReactFullBodyNodeBaseDef
    {0x34eae0d6u, 0x050973c3u},  // BotReactYankFlyNodeDef : BotReactFullBodyNodeBaseDef
    {0x7da82756u, 0x050973c3u},  // BotReactYankedByGadgetNodeDef : BotReactFullBodyNodeBaseDef
};
constexpr uint32_t kSynced = 0x8fcb08bdu, kFullBody = 0x050973c3u, kResponse = 0xce972d0au;
constexpr uint32_t kImpactStart = K("BotReactDamageImpactNodeDef"), kIncomingStart = K("BotReactDamageIncomingNodeDef");

uint32_t BaseOf(uint32_t cls) {
  for (const auto& b : kBases)
    if (b.cls == cls) return b.base;
  return 0;
}

// The react graph's handlers: the BotReact checks, the reaction nodes' Queue (0x4dc2c0, kQueueFields), and the generic
// nodes' (OrSignal, CheckBool) from the WAM registry.
// 0x4dc2c0's registrations (type, field): every reaction node's Queue, and ContinueSyncedReact of the follow-ups a
// synced reaction's OnRelease / OnDone continue into.
constexpr struct {
  uint32_t cls, field;
} kQueueFields[] = {
    {0x945ca7c8u, K("Queue")},  // BotReactAirKnockDownNodeDef
    {0x1111a067u, K("Queue")},  // BotReactAttachedToWebNodeDef
    {0x9605b017u, K("Queue")},  // BotReactBlockDamageNodeDef
    {0x835072d4u, K("Queue")},  // BotReactBlockNodeDef
    {0x38b50049u, K("Queue")},  // BotReactBlockStatusNodeDef
    {0x16d3923eu, K("Queue")},  // BotReactComboNodeDef
    {0x4eb69c99u, K("Queue")},  // BotReactDamageModForceKillNodeDef
    {0xab1bbfb1u, K("Queue")},  // BotReactDamageMultNodeDef
    {0x865071b7u, K("Queue")},  // BotReactDeathAnimNodeDef
    {0x8d0b3354u, K("Queue")},  // BotReactFaceWebNodeDef
    {0x8a175c3du, K("ContinueSyncedReact")},  // BotReactFlyBackNodeDef
    {0x8a175c3du, K("Queue")},  // BotReactFlyBackNodeDef
    {0xf1c83d9au, K("Queue")},  // BotReactFlyBackOverRailingNodeDef
    {0xcdf88244u, K("Queue")},  // BotReactGenericNodeDef
    {0x591970a2u, K("Queue")},  // BotReactGrabbedAndHeldNodeDef
    {0x863768a1u, K("Queue")},  // BotReactGroundBounceNodeDef
    {0xb99b3561u, K("Queue")},  // BotReactGroundFlopNodeDef
    {0x925e85cau, K("ContinueSyncedReact")},  // BotReactKnockUpNodeDef
    {0x925e85cau, K("Queue")},  // BotReactKnockUpNodeDef
    {0x1e0ba6c3u, K("ContinueSyncedReact")},  // BotReactKnockbackNodeDef
    {0x1e0ba6c3u, K("Queue")},  // BotReactKnockbackNodeDef
    {0x4037bbf9u, K("Queue")},  // BotReactKnockdownWebbedNodeDef
    {0x708e0ed5u, K("Queue")},  // BotReactLimitKnockbackNodeDef
    {0x103b9074u, K("Queue")},  // BotReactMeleeWallFlopNodeDef
    {0xd5e20fa3u, K("Queue")},  // BotReactPartialNodeDef
    {0xe5797a58u, K("Queue")},  // BotReactStealthKillNodeDef
    {0x03171c36u, K("Queue")},  // BotReactStruggleWithHeroNodeDef
    {0x84552ef5u, K("Queue")},  // BotReactStuckToAttackerNodeDef
    {0x54bf1bb1u, K("Queue")},  // BotReactStunnedNodeDef
    {0x8d7d41b9u, K("Queue")},  // BotReactSyncedNodeDef
    {0xd684e308u, K("Queue")},  // BotReactSyncedThrowNodeDef
    {0x30a12468u, K("Queue")},  // BotReactTankFullBodyReactNodeDef
    {0xa1a167ebu, K("Queue")},  // BotReactTankPartialReactNodeDef
    {0x37360fa0u, K("ContinueSyncedReact")},  // BotReactTentaclePunchImpactNodeDef
    {0x37360fa0u, K("Queue")},  // BotReactTentaclePunchImpactNodeDef
    {0xb019c55bu, K("Queue")},  // BotReactWebBlanketNodeDef
    {0xd9374815u, K("Queue")},  // BotReactWebFaceStruggleNodeDef
    {0x0d473048u, K("Queue")},  // BotReactWebStruggleNodeDef
    {0x34eae0d6u, K("Queue")},  // BotReactYankFlyNodeDef
    {0x7da82756u, K("Queue")},  // BotReactYankedByGadgetNodeDef
    {0x94dfa713u, K("Queue")},  // BotReactLizardSewerWallCrawlVaultNodeDef
    {0x9a5712acu, K("ContinueSyncedReact")},  // BotReactScreamKnockUpNodeDef
    {0x9a5712acu, K("Queue")},  // BotReactScreamKnockUpNodeDef
};
const HandlerInfo kQueue{0, 0, 0x4dc2c0, Queue, nullptr};
const HandlerInfo* FindReactHandler(uint32_t cls, uint32_t field) {
  for (const HandlerInfo& h : kHandlers)
    if (h.cls == cls && h.field == field) return &h;
  for (const auto& q : kQueueFields)
    if (q.cls == cls && q.field == field) return &kQueue;
  return wam::WamRegistry().handler(cls, field);
}
const NodeClass* FindReactClass(uint32_t cls) {
  for (const NodeClass& c : kClasses)
    if (c.cls == cls) return &c;
  return wam::WamRegistry().nodeClass(cls);
}
const wam::Registry kRegistry{FindReactHandler, FindReactClass};

// The react graph runs need no WAM world (the handlers ask the ReactWorld).
struct NoWamWorld final : wam::World {
  [[noreturn]] static void no() { throw std::logic_error("react graph: a WAM world call"); }
  uint64_t ActorOf(uint32_t) override { no(); }
  uint32_t HandleOf(uint64_t) override { no(); }
  bool ActorPosition(uint64_t, float*) override { no(); }
  const uint8_t* Move(uint32_t) override { no(); }
  bool TargetNearGround(uint64_t, float) override { no(); }
  int32_t CharacterKind() override { no(); }
  bool HasItem(int64_t) override { no(); }
  bool DriverExists(uint64_t, uint32_t) override { no(); }
};

}  // namespace

bool ReactDefIsA(uint32_t cls, uint32_t base) {
  for (uint32_t c = cls; c; c = BaseOf(c))
    if (c == base) return true;
  return false;
}

struct ReactGraph::Impl {
  const wam::Graph& g;
  NoWamWorld noWorld;
  Instance in;
  // A start node's pass (its Pass input, def +0x28: the priority level) and its signal (its Impact / Incoming output,
  // def +0x50), in node order (the binds' order, 0x4cfe30 / 0x4cfa60).
  struct Start {
    uint32_t pass, signal;
  };
  std::vector<Start> impact, incoming;
  explicit Impl(const wam::Graph& graph) : g(graph), in(graph, noWorld, kRegistry) {
    for (const GraphNode& n : g.nodes) {
      if (n.cls != kImpactStart && n.cls != kIncomingStart) continue;
      Start s{0, 0};
      for (uint32_t k = 0; k < n.plugCount; ++k) {
        const uint32_t field = g.plugs[n.firstPlug + k].field;
        if (field == K("Pass")) s.pass = in.HandleOfPlug(n.firstPlug + k);
        if (field == K("Impact") || field == K("Incoming")) s.signal = in.HandleOfPlug(n.firstPlug + k);
      }
      if (!s.pass || !s.signal) throw std::logic_error("react graph: a start node without Pass or its signal");
      (n.cls == kImpactStart ? impact : incoming).push_back(s);
    }
  }
  // 0x4c76e0 / 0x4c7390: the passes 0 .. the highest start pass, each firing its starts' signals in node order and
  // running the queue; the candidates a pass added get the pass (+0x10). Then 0x4c9c90 (last argument 0).
  ReactResult Run(const std::vector<Start>& starts, ReactContext& ctx, ReactWorld& w, std::vector<wam::Instance::Step>& trace) {
    struct Run r{&ctx, &w};
    in.user = &r;
    trace.clear();
    in.trace = &trace;
    ctx.at<int32_t>(ReactContext::kCandidateCount) = 0;
    uint32_t top = 0;
    for (const Start& s : starts) top = std::max(top, Get<uint32_t>(in.Pull(s.pass), 8));
    int32_t done = 0;
    for (uint32_t pass = 0; pass <= top; ++pass) {
      for (const Start& s : starts) {
        if (Get<uint32_t>(in.Pull(s.pass), 8) != pass) continue;
        in.RunSignal(s.signal);
        const int32_t k = ctx.at<int32_t>(ReactContext::kCandidateCount);
        for (; done < k; ++done) Put<uint32_t>(ctx.b + ReactContext::kCandidates + size_t(done) * 0x18, 0x10, pass);
      }
    }
    in.trace = nullptr;
    in.user = nullptr;
    return Select(ctx, false);
  }
  // 0x4c88f0(manager, handle, graph): one output signal of a reaction node fired (a synced reaction's OnRelease at its
  // SyncedAnimReleaseEvent, its OnDone at its end, by the reaction states' callbacks), the queue run on the context
  // vf12 rebuilt, then 0x4c9c90 with its last argument 1 (a later candidate replaces an earlier one).
  ReactResult Output(uint64_t plugId, ReactContext& ctx, ReactWorld& w, std::vector<wam::Instance::Step>& trace) {
    struct Run r{&ctx, &w};
    in.user = &r;
    trace.clear();
    in.trace = &trace;
    ctx.at<int32_t>(ReactContext::kCandidateCount) = 0;
    in.RunSignal(in.HandleOfPlugId(plugId));
    in.trace = nullptr;
    in.user = nullptr;
    return Select(ctx, true);
  }
  // 0x4c8b60: the synced node's two output signals queued (0x2bc5dd0 each), one run of the queue, 0x4c9c90 with 1.
  ReactResult Unsynced(const GraphNode& synced, ReactContext& ctx, ReactWorld& w, std::vector<wam::Instance::Step>& trace) {
    struct Run r{&ctx, &w};
    in.user = &r;
    trace.clear();
    in.trace = &trace;
    ctx.at<int32_t>(ReactContext::kCandidateCount) = 0;
    const uint32_t release = in.HandleOfPlugId(Get<uint64_t>(synced.def, ReactGraph::kSyncedOnRelease + 8));
    const uint32_t done = in.HandleOfPlugId(Get<uint64_t>(synced.def, ReactGraph::kSyncedOnDone + 8));
    in.Fire(release);
    in.RunSignal(done);
    in.trace = nullptr;
    in.user = nullptr;
    return Select(ctx, true);
  }
  // 0x4c9c90: each candidate into its kind's slot; last false keeps the first of a kind, true the last.
  ReactResult Select(const ReactContext& ctx, bool last) {
    ReactResult out;
    for (int32_t i = 0; i < ctx.at<int32_t>(ReactContext::kCandidateCount); ++i) {
      const uint64_t id = Get<uint64_t>(ctx.b + ReactContext::kCandidates + size_t(i) * 0x18, 0);
      const GraphNode* n = nullptr;
      for (const GraphNode& x : g.nodes)
        if (x.id == id) n = &x;
      if (!n) continue;
      if (ReactDefIsA(n->cls, kSynced)) {
        if (last || !out.synced) out.synced = n;
      } else if (ReactDefIsA(n->cls, kFullBody)) {
        if (last || !out.attack) out.attack = n;
      } else if (ReactDefIsA(n->cls, kResponse)) {
        // (A BotReactComboNode's special path in 0x4c9c90, the bot's combo graph, is the host's: the response node.)
        if (last || !out.response) out.response = n;
      }
    }
    return out;
  }
};

ReactGraph::ReactGraph(const wam::Graph& g) : m_(new Impl(g)) {}
ReactGraph::~ReactGraph() { delete m_; }
ReactResult ReactGraph::Impact(ReactContext& ctx, ReactWorld& w) { return m_->Run(m_->impact, ctx, w, trace); }
ReactResult ReactGraph::Incoming(ReactContext& ctx, ReactWorld& w) { return m_->Run(m_->incoming, ctx, w, trace); }
ReactResult ReactGraph::Output(uint64_t plugId, ReactContext& ctx, ReactWorld& w) { return m_->Output(plugId, ctx, w, trace); }
ReactResult ReactGraph::Unsynced(const wam::GraphNode& synced, ReactContext& ctx, ReactWorld& w) { return m_->Unsynced(synced, ctx, w, trace); }

bool Unsynced(const UnsyncedIn& in) {
  if (!in.move || !in.synced) return false;
  const uint8_t* def = Get<const uint8_t*>(in.move, 0x90);
  // The move's own copies (+0x195 ..) of the def's WAMDamageProperties flags (+0x2c5 ..) with +0x1b8 bit 2.
  const bool own = (in.move[0x1b8] & 4) != 0;
  const auto flag = [&](size_t off) { return (own ? in.move[off - 0x130] : def[off]) != 0; };
  if (flag(0x2c5) || def[0x1f2]) return false;
  const uint32_t state = in.target ? Get<uint32_t>(in.target, 0x108) | Get<uint32_t>(in.target, 0x10c) : 0;
  if (in.target && (state & 4) && !flag(0x2c7)) return true;
  if (in.synced[0x28] && in.dead) return true;
  if (!flag(0x2c8) && in.target && !(state & 0x1000)) return true;
  return in.manager && in.guest && Get<int32_t>(in.manager, 0xbc0) == 1 && in.guestFlag20;
}

bool GenericDeathLaunch(int32_t knockback, float groundDistance, bool blocked, const Vec3& hitDirection, uint32_t (*draw)(void*), void* rng, Vec3* velocity) {
  if (!(0.1f > groundDistance) || blocked || knockback < 2) return false;  // vcomiss 0.1, [+0x6dc]; jbe: a NaN goes without
  const float lo = knockback <= 3 ? 3.0f : 12.0f, hi = knockback <= 3 ? 6.0f : 16.0f;  // 0x52f7e00 / 0x5308310, 0x5319ccc / 0x530c29c
  // 0x38b4f0 (.rdata 0x52f8504: 0x33800001): vmulss, vmulss, vaddss (the sum is its own statement: no fused multiply-add).
  const float span = (float(draw(rng) >> 8) * __builtin_bit_cast(float, 0x33800001u)) * (hi - lo);
  const float speed = span + lo;
  *velocity = {speed * hitDirection.x, speed * hitDirection.y, speed * hitDirection.z};
  return true;
}

}  // namespace msm2::bot
