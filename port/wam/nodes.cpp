// WAM graph node classes and handlers (wam_nodes.h, docs/re/wam.md). Runtime node objects keep MSM2's layout: +0x08
// the instance, +0x10 (here) the node's index, +0x18 the def, plug handles from +0x28 as each class's bind (vf1) puts
// them. Handlers read the WAM context (the data object's +0xa8) and the candidate list (+0xb0).
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>

#include "msm2/finisher.h"
#include "msm2/math.h"
#include "msm2/wam_picker.h"
#include "wam_nodes.h"

namespace msm2::wam {

namespace {

template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

constexpr float kNearGroundReach = 1.0f;  // .data 0x99c9b44

[[noreturn]] void NotPorted(const char* what) { throw std::logic_error(std::string("wam graph: ") + what + " is not ported"); }

const uint8_t* Def(const uint8_t* node) { return Get<const uint8_t*>(node, 0x18); }
int32_t Index(const uint8_t* node) { return Get<int32_t>(node, 0x10); }
uint32_t Slot(const uint8_t* node, size_t off) { return Get<uint32_t>(node, off); }
void FireSlot(Instance& in, const uint8_t* node, size_t off) { in.Fire(Slot(node, off)); }

// The handle of the node's plug whose object is at def + idOff - 8 (MSM2's instance map +0x10 by the plug's id at
// idOff, 0x3093c70: none for id 0, a plug the asset leaves out); element k of an array member at that offset.
uint32_t PlugHandle(Instance& in, int32_t index, uint32_t idOff, const std::vector<int32_t>& plugEntry, uint32_t k = 0) {
  const GraphNode& n = in.graph().nodes[index];
  uint32_t seen = 0;
  for (uint32_t i = 0; i < n.plugCount; ++i) {
    const GraphPlug& p = in.graph().plugs[n.firstPlug + i];
    if (p.defOff + 8 != idOff && !(p.element && p.defOff == idOff)) continue;
    if (seen++ == k) return p.id ? uint32_t(plugEntry[n.firstPlug + i] + 1) : 0u;
  }
  return 0;
}

// Binds of the classes whose slots are their output plugs in order (each `Slot(def id offset)`): an output's handle
// (MSM2 keeps it unless the signal's type is not a signal plug or it is a private signal; outputs never are).
template <uint32_t... Ids> void BindOutputs(Instance& in, uint8_t* node, int32_t index, const std::vector<int32_t>& pe) {
  constexpr uint32_t ids[] = {Ids...};
  for (size_t k = 0; k < sizeof...(Ids); ++k) Put<uint32_t>(node, 0x28 + 4 * k, PlugHandle(in, index, ids[k], pe));
}

// 0xfd0fd0 / 0xfd0be0 / 0xfd19b0 / 0xfd2670 / 0xfd27e0 / 0xfd2500: a data node's one output (def +0x30) into +0x28.
void BindData(Instance& in, uint8_t* node, int32_t index, const std::vector<int32_t>& pe) {
  Put<uint32_t>(node, 0x28, PlugHandle(in, index, 0x30, pe));
}

// A data producer's own output value object (0x2bc5ec0 + 0x2bc2430, no pull).
uint8_t* Value(Instance& in, uint8_t* node, size_t slot) {
  const uint32_t h = Slot(node, slot);
  if (!h) throw std::logic_error("wam graph: a data producer without its output");
  return in.ValueOf(h);
}

// ---- handlers -----------------------------------------------------------------------------------------------------

// 0xfd8170 WAMHeroMacroAttackTypeNode: the query's macro attack type (ctx +0x34).
void MacroAttackType(Instance& in, uint8_t* n) {
  size_t s;
  switch (in.ctx().at<int32_t>(0x34)) {
    case 1: s = 0x30; break;
    case 2: s = 0x2c; break;
    case 4: s = 0x3c; break;
    case 5: s = 0x38; break;
    case 6: s = 0x34; break;
    case 7: s = 0x40; break;
    case 8: s = 0x44; break;
    default: s = 0x28; break;
  }
  FireSlot(in, n, s);
}

// 0xfd7670 WAMButtonTypeNode: the query's button type (ctx +0x24).
void ButtonType(Instance& in, uint8_t* n) {
  size_t s;
  switch (in.ctx().at<int32_t>(0x24)) {
    case 1: s = 0x28; break;
    case 2: s = 0x30; break;
    case 3: s = 0x2c; break;
    case 4: s = 0x34; break;
    case 5: s = 0x38; break;
    case 6: s = 0x3c; break;
    default: return;
  }
  FireSlot(in, n, s);
}

// 0xfd80f0 WAMHeroLocationTypeNode: the WAMUser's (ctx +0x10) state +0xec.
void HeroLocationType(Instance& in, uint8_t* n) {
  const uint32_t f = Get<uint32_t>(in.ctx().at<const uint8_t*>(0x10), 0xec);
  size_t s;
  if (f >> 12 & 1)
    s = 0x34;
  else if (f & 0x600)
    s = 0x38;
  else if (f & 2)
    s = 0x28;
  else if (f & 4)
    s = 0x30;
  else if (f & 8)
    s = 0x2c;
  else
    return;
  FireSlot(in, n, s);
}

// 0x35745b0 OrSignalNode: its Out (def +0x40) for each input signal.
void OrSignal(Instance& in, uint8_t* n) {
  // The instance map lookup by the Out plug's id (none for id 0); Out is a signal output (kept).
  const int32_t index = Index(n);
  const GraphNode& g = in.graph().nodes[index];
  for (uint32_t i = 0; i < g.plugCount; ++i) {
    const GraphPlug& p = in.graph().plugs[g.firstPlug + i];
    if (p.output && p.defOff + 8 == 0x40) {
      in.Fire(p.id ? in.HandleOfPlug(g.firstPlug + i) : 0u);
      return;
    }
  }
  throw std::logic_error("wam graph: OrSignal without Out");
}

// 0x3573f80 CheckBoolNode (fn0, no runtime object): its Bool input (def +0x50) pulled; True (def +0x78) or False
// (def +0x98).
void CheckBool(Instance& in, const GraphNode& g, uint64_t) {
  uint32_t bool_ = 0, t = 0, f = 0;
  for (uint32_t i = 0; i < g.plugCount; ++i) {
    const GraphPlug& p = in.graph().plugs[g.firstPlug + i];
    const uint32_t h = p.id ? in.HandleOfPlug(g.firstPlug + i) : 0u;  // (the instance map has no id 0)
    if (p.defOff + 8 == 0x50) bool_ = h;
    if (p.defOff + 8 == 0x78) t = h;
    if (p.defOff + 8 == 0x98) f = h;
  }
  const uint8_t* v = in.Pull(bool_);
  in.Fire(v[8] ? t : f);
}

// 0xfd6f40 WAMActionNode: the action as a candidate (out +0x00.., max 16), with the context's target; on the
// multi-target pass (ctx +0x20 == 1) only actions needing more than one target whose shape list holds the target,
// and the pairwise distance limits of the shape (def +0x458 +0x28 / +0x2c). An action not in the list that cannot be
// added (a full list, or the multi-target pass) does nothing (0xfd6280).
void Action(Instance& in, uint8_t* n) {
  Context& ctx = in.ctx();
  uint8_t* out = reinterpret_cast<uint8_t*>(&in.out());
  const uint8_t* def = Def(n);
  const int32_t pass = ctx.at<int32_t>(0x20);
  if (pass == 1) {
    if (Get<uint32_t>(n, 0xc0) < 2) return;
    if (n[0xe0] & 0x10) return;
    const uint8_t* shape = Get<const uint8_t*>(def, 0x460);
    size_t list = 0xcc;
    if (shape) {
      const int32_t t = Get<int32_t>(shape, 8);
      if (t == 0x28328ab0)
        list = 0xd8;
      else if (t == int32_t(0x854215d0))
        list = 0xe4;
    }
    int32_t found = -1;
    for (int32_t i = 0; i < ctx.at<int32_t>(list + 8); ++i)
      if (ctx.at<int32_t>(list + 4 * i) == ctx.at<int32_t>(0x70)) {
        found = i;
        break;
      }
    if (found < 0) return;
  }
  const int32_t count = Get<int32_t>(out, 0x200);
  int32_t idx = -1;
  for (int32_t i = 0; i < count; ++i)
    if (Get<uint8_t*>(out, 0x20 * size_t(i)) == n) {
      idx = i;
      break;
    }
  if (idx < 0) {
    if (count >= 16 || pass == 1) return;
    idx = count;
    Put<int32_t>(out, 0x200, count + 1);
    Put<uint8_t*>(out, 0x20 * size_t(count), n);
    Put<uint32_t>(out, 0x20 * size_t(count) + 0x08, Get<uint32_t>(n, 0xc0));
    Put<int32_t>(out, 0x20 * size_t(count) + 0x18, pass);
    if (idx < 0) return;  // added at a negative count: nothing more (0xfd630d)
  }
  uint8_t* e = out + 0x20 * size_t(idx);
  const int32_t target = ctx.at<int32_t>(0x70);
  if (target != 0 && !(n[0xe0] & 0x10)) {
    const int32_t have = Get<int32_t>(e, 0x14);
    bool present = false;
    for (int32_t i = 0; i < have; ++i)
      if (Get<int32_t>(e, 0x0c + 4 * size_t(i)) == target) {
        present = true;
        break;
      }
    if (!present && have < 2) {
      Put<int32_t>(e, 0x0c + 4 * size_t(have), target);
      Put<int32_t>(e, 0x14, have + 1);
    }
  }
  if (pass != 1) return;
  const uint32_t required = Get<uint32_t>(n, 0xc0);
  if (Get<uint32_t>(e, 0x14) != required) return;
  if (required < 2) {
    Put<uint32_t>(e, 0x14, 0);
    return;
  }
  // The multi-target shape: every pair of targets within [min, max] (a bound of 0 or less is off; a NaN distance fails
  // the min bound: comiss / jb).
  const uint8_t* shapeObj = Get<const uint8_t*>(def, 0x458);
  const float mn = Get<float>(shapeObj, 0x28), mx = Get<float>(shapeObj, 0x2c);
  if (!(0.0f < mn) && !(0.0f < mx)) return;
  float pos[2][3];
  for (int i = 0; i < 2; ++i)
    if (!in.world().ActorPosition(in.world().ActorOf(Get<uint32_t>(e, 0x0c + 4 * size_t(i))), pos[i]))
      throw std::logic_error("wam graph: a multi-target candidate's target has no actor");
  const float dz = pos[0][2] - pos[1][2];
  const float d2 = (pos[0][0] - pos[1][0]) * (pos[0][0] - pos[1][0]) + (pos[0][1] - pos[1][1]) * (pos[0][1] - pos[1][1]) + dz * dz;
  if ((0.0f < mn && !(d2 >= mn * mn)) || (0.0f < mx && mx * mx < d2)) Put<uint32_t>(e, 0x14, 0);
}

// 0xfd89b0 WAMTargetLocationTypeNode: slot +0x28 without a target actor (ctx +0x78). With one, from its WAMTarget
// flags f (ctx +0xbc) and the hero's WAMUser flags (ctx +0x54: bit 1 kOnGround, bit 2 kInAir): slot +0x34 with f bit
// 14, else +0x2c with f & 0x3000, else +0x30 with f bit 11, else none; f bit 26 with f & 0x3000 and not bit 2 (unless
// the hero is on the ground and ctx +0xb0 is not below -1) takes +0x30 instead; f bit 29 with both: a hero in the air
// drops +0x2c unless f bit 13, or 0xfb5510(target, [0x99c9b44] 1.0) with f bit 6; a hero on the ground drops +0x30.
void TargetLocationType(Instance& in, uint8_t* n) {
  const Context& c = in.ctx();
  const uint64_t t = c.at<uint64_t>(0x78);
  if (!t) {
    FireSlot(in, n, 0x28);
    return;
  }
  const uint32_t f = c.at<uint32_t>(0xbc);
  const uint8_t hero = c.at<uint8_t>(0x54);
  bool b11 = (f >> 11) & 1, b12 = (f & 0x3000) != 0, b14 = (f >> 14) & 1;
  if (((f >> 26) & 1) && (f & 0x3000) && !(f & 4) && (!(hero & 2) || -1.0f > c.at<float>(0xb0))) {
    b12 = false;
    b11 = true;
    b14 = false;
  }
  if (((f >> 29) & 1) && b12 && b11) {
    if (hero & 4) {
      const bool low = in.world().TargetNearGround(t, kNearGroundReach);
      if (!((f >> 13) & 1) && (!low || !((c.at<uint32_t>(0xbc) >> 6) & 1))) b12 = false;
    }
    if (hero & 2) b11 = false;
  }
  if (b14) FireSlot(in, n, 0x34);
  else if (b12) FireSlot(in, n, 0x2c);
  else if (b11) FireSlot(in, n, 0x30);
}

// 0xfd8450 WAMIsTargetStealthableNode: Yes (+0x28) when the target is behind the hero (the facing angle ctx +0xb4 not
// within 180 - the config's +0x70c either way, as IsBehindTarget), not aware of him (WAMTarget flags ctx +0xbc bit 21)
// and ctx +0xc0 bit 0; else No (+0x2c). Not ported (throw): the hero invisible (ctx +0x54 kInvisible 0x2000: [cache
// +0x170] 0x10ae140) and character kind 4 (0x1069280([cache+0x78])) with ctx +0xc0 bit 0 (the combat action 0x115bac0
// and the target's AI state 0x3675a90).
void IsTargetStealthable(Instance& in, uint8_t* n) {
  const Context& c = in.ctx();
  const bool aware = (c.at<uint32_t>(0xbc) >> 21) & 1;
  const bool b = c.at<uint8_t>(0xc0) & 1;
  const bool kind4 = in.world().CharacterKind() == 4;
  if (c.at<uint32_t>(0x54) & 0x2000) NotPorted("WAMIsTargetStealthableNode 0xfd8450 with the hero invisible");
  if (kind4 && b) NotPorted("WAMIsTargetStealthableNode 0xfd8450 for character kind 4");
  const float a = c.at<float>(0xb4);
  const float lim = Get<float>(c.at<const uint8_t*>(0x18), 0x70c);
  const bool behind = 180.0f - lim <= a || !(a > lim - 180.0f);
  FireSlot(in, n, behind && !aware && b ? 0x28 : 0x2c);
}

// 0xfd7ab0 WAMDoesDriverExistNode: True (+0x2c) when the Actor input's (+0x28, value +8) actor has the DriverName
// input's (+0x34, value +0x14 its crc32) anim graph driver, else False (+0x30); no actor, or a 0 name, is False. Both
// inputs are pulled first. A plug the asset leaves out is the def's default plug (Actor +0x48, DriverName +0x70; the
// value object at the plug +0x20), as MSM2 binds it (WAMComboDepthNode's Name likewise).
void DoesDriverExist(Instance& in, uint8_t* n) {
  const uint8_t* av = Slot(n, 0x28) ? in.Pull(Slot(n, 0x28)) : Def(n) + 0x48 + 0x20;
  const uint64_t a = in.world().ActorOf(Get<uint32_t>(av, 8));
  const uint8_t* dv = Slot(n, 0x34) ? in.Pull(Slot(n, 0x34)) : Def(n) + 0x70 + 0x20;
  const uint32_t h = Get<uint32_t>(dv, 0x14);
  FireSlot(in, n, a && h && in.world().DriverExists(a, h) ? 0x2c : 0x30);
}

// 0xfd8050 WAMHeroHasUpgradeNode: Yes (+0x28) when the def's item config (+0x94, an asset id, negative as an int64)
// is in the hero's inventory, else No (+0x2c).
void HeroHasUpgrade(Instance& in, uint8_t* n) {
  int64_t item;
  std::memcpy(&item, Def(n) + 0x94, 8);
  FireSlot(in, n, item < 0 && in.world().HasItem(item) ? 0x28 : 0x2c);
}

// 0xfd9010 WAMSelfNode / 0xfd91e0 WAMTargetNode: the hero's (ctx +0x00) / the target's (ctx +0x78) actor handle.
void Self(Instance& in, uint8_t* n) { Put<uint32_t>(Value(in, n, 0x28), 8, in.world().HandleOf(in.ctx().at<uint64_t>(0x00))); }
void Target(Instance& in, uint8_t* n) {
  const uint64_t a = in.ctx().at<uint64_t>(0x78);
  Put<uint32_t>(Value(in, n, 0x28), 8, a ? in.world().HandleOf(a) : 0u);
}

// 0xfd7dd0 WAMHasComboTagNode: the Actor input's combo tags (the hero's ctx +0x28, the target's ctx +0x90) against the
// Tags inputs (+0x28.., count +0x68): AnyMatch +0x70, AllMatch +0x74, NoneMatch +0x78.
void HasComboTag(Instance& in, uint8_t* n) {
  Context& ctx = in.ctx();
  const uint32_t handle = Get<uint32_t>(in.Pull(Slot(n, 0x6c)), 8);
  const uint64_t actor = in.world().ActorOf(handle);
  if (actor) {
    size_t tags = 0;
    if (actor == ctx.at<uint64_t>(0x00))
      tags = 0x28;
    else if (actor == ctx.at<uint64_t>(0x78))
      tags = 0x90;
    if (tags && Get<int32_t>(n, 0x68) > 0) {
      bool any = false, all = true;
      for (int32_t i = 0; i < Get<int32_t>(n, 0x68); ++i) {
        const uint32_t tag = Get<uint32_t>(in.Pull(Slot(n, 0x28 + 4 * i)), 8);
        const bool bit = int32_t(tag) >= 0 && (ctx.at<uint64_t>(tags + (tag >> 6) * 8) >> (tag & 0x3f) & 1);
        any |= bit;
        all &= bit;
      }
      if (any) FireSlot(in, n, 0x70);
      if (all) FireSlot(in, n, 0x74);
      if (any || all) return;
      FireSlot(in, n, 0x78);
      return;
    }
  }
  FireSlot(in, n, 0x78);
}

// 0xfd77d0 WAMCheckNamedInsertNode: a named name in a graph the context runs (ctx +0xf8, count +0x118) queues the
// insert (out +0x208, count +0x248, max 8); otherwise Continue (+0x2c).
void CheckNamedInsert(Instance& in, uint8_t* n) {
  Context& ctx = in.ctx();
  const uint8_t* name = in.Pull(Slot(n, 0x28));
  if (Get<int32_t>(name, 0x14) != 0) {
    for (int32_t i = 0; i < ctx.at<int32_t>(0x118); ++i)
      if (ctx.at<uint64_t>(0xf8 + 8 * i) == in.graph().id) {
        Candidates& out = in.out();
        if (out.insertCount > 7) return;
        out.inserts[out.insertCount++] = n;
        return;
      }
  }
  FireSlot(in, n, 0x2c);
}

// 0x3578480 CompareFloatsNode: A (+0x28) against B (+0x2c): EqualTo +0x34 within 0.0001, GreaterThan +0x38 (B <= A),
// else LessThan +0x30.
void CompareFloats(Instance& in, uint8_t* n) {
  const float a = Get<float>(in.Pull(Slot(n, 0x28)), 8);
  const float b = Get<float>(in.Pull(Slot(n, 0x2c)), 8);
  size_t s;
  if (0.0001f < std::fabs(a - b))
    s = b <= a ? 0x38 : 0x30;
  else
    s = 0x34;
  FireSlot(in, n, s);
}

// Data producers: 0xfd6980 TargetDistanceXZ (ctx +0xac), 0xfd6ec0 TargetHeightAboveGround (ctx +0xb8), 0xfd6e70
// HeightAboveGround (ctx +0x58), 0xfd6e10 AttackDescentHeight (the WAMUser's +0x104).
void TargetDistanceXZ(Instance& in, uint8_t* n) { Put<float>(Value(in, n, 0x28), 8, in.ctx().at<float>(0xac)); }
void TargetHeightAboveGround(Instance& in, uint8_t* n) { Put<float>(Value(in, n, 0x28), 8, in.ctx().at<float>(0xb8)); }
void HeightAboveGround(Instance& in, uint8_t* n) { Put<float>(Value(in, n, 0x28), 8, in.ctx().at<float>(0x58)); }
void AttackDescentHeight(Instance& in, uint8_t* n) {
  Put<float>(Value(in, n, 0x28), 8, Get<float>(in.ctx().at<const uint8_t*>(0x10), 0x104));
}

// 0xfd78e0 WAMCollisionFeatureNode: marks the run (out +0x291) and switches on ctx +0x98.
void CollisionFeature(Instance& in, uint8_t* n) {
  in.out().collisionRan = 1;
  size_t s;
  switch (in.ctx().at<int32_t>(0x98)) {
    case 0: s = 0x28; break;
    case 1: s = 0x2c; break;
    case 2: s = 0x34; break;
    case 3: s = 0x30; break;
    default: return;
  }
  FireSlot(in, n, s);
}

// 0xfd79f0 WAMComboDepthNode: the current move's (ctx +0x3c) combo depth +0xd8 when its +0xdc is the Name input's
// crc32, else 0; the Depth output of that index (+0x28.., count +0x68), clamped. Without a Name input (Peter's graph
// leaves one out: slot 0) MSM2 reads the name only with a current move, from address 0x14 (a fault; here a throw).
void ComboDepth(Instance& in, uint8_t* n) {
  const uint8_t* move = in.world().Move(in.ctx().at<uint32_t>(0x3c));
  // A Name plug the asset leaves out is the def's default plug (+0x60); its value object (+0x18) is the private
  // signal's, as for an unconnected input.
  const uint8_t* name = Slot(n, 0x6c) ? in.Pull(Slot(n, 0x6c)) : Def(n) + 0x60 + 0x18;
  int32_t depth = 0;
  if (move && Get<int32_t>(move, 0xdc) == Get<int32_t>(name, 0x14)) depth = Get<int32_t>(move, 0xd8);
  int32_t i = Get<int32_t>(n, 0x68) - 1;
  if (depth < i) i = depth;
  if (i < 0) return;
  FireSlot(in, n, 0x28 + 4 * size_t(i));
}

// 0xfd8ba0 WAMTargetStateNode: the target's state flags (ctx +0xbc) against the def's (+0x48).
void TargetState(Instance& in, uint8_t* n) {
  const uint32_t flags = in.ctx().at<uint32_t>(0xbc);
  const uint32_t m = flags & Get<uint32_t>(Def(n), 0x48);
  if (m) FireSlot(in, n, 0x28);
  if (m == flags) FireSlot(in, n, 0x2c);
  if (m == 0 && flags != 0) FireSlot(in, n, 0x30);
}

// 0xfd8390 WAMIsBehindTargetNode: the facing angle (ctx +0xb4) beyond 180 - the config's +0x70c either way (a NaN
// angle is behind: comiss / ja).
void IsBehindTarget(Instance& in, uint8_t* n) {
  const float a = in.ctx().at<float>(0xb4);
  const float b = Get<float>(in.ctx().at<const uint8_t*>(0x18), 0x70c);
  FireSlot(in, n, (180.0f - b <= a || !(a > b - 180.0f)) ? 0x28 : 0x2c);
}

// ucomiss with jne / je: NaN compares equal.
bool ZeroOrNaN(float x) { return !(x < 0.0f) && !(x > 0.0f); }

// 0xfd88f0 WAMStickInputNode: Neutral (+0x28) without stick (ctx +0x68 == 0); TowardsTarget (+0x2c) when the stick
// direction (ctx +0x5c..) is within the config's +0x708 degrees of the target direction (ctx +0xa0..) (a NaN dot
// product is not: comiss / jb).
void StickInput(Instance& in, uint8_t* n) {
  Context& c = in.ctx();
  if (ZeroOrNaN(c.at<float>(0x68))) {
    FireSlot(in, n, 0x28);
    return;
  }
  if (ZeroOrNaN(c.at<float>(0x5c)) && ZeroOrNaN(c.at<float>(0x60)) && ZeroOrNaN(c.at<float>(0x64))) return;
  const float d = c.at<float>(0x60) * c.at<float>(0xa4) + c.at<float>(0x5c) * c.at<float>(0xa0) + c.at<float>(0x64) * c.at<float>(0xa8);
  const float lim = msm2::Cos(Get<float>(c.at<const uint8_t*>(0x18), 0x708) * 0.017453292f);
  if (!(d >= lim)) return;
  FireSlot(in, n, 0x2c);
}

// 0xfd7350 WAMAttackTimingNode (runs only inside 0xfcca00, the context bytes holding the AttackTimingRun): of the def's
// Timings (+0x40, 0x40 each, keyed by Distance +0x28) the one at or below and the one at or above the hero's anim
// parameter 0xe69327f1; with InterpolateTiming (+0x38) both blended (fields below 0 taken from the other), else the
// nearer (below unless the one above is nearer); the request filled (0x19597a0 when one).
void AttackTiming(Instance& in, uint8_t* n) {
  const AttackTimingRun& run = *reinterpret_cast<const AttackTimingRun*>(in.ctx().b);
  const uint8_t* def = Def(n);
  const uint64_t actor = in.world().ActorOf(run.who[0]);
  if (!in.world().Move(run.who[1])) return;
  const float t = run.engine->AnimParam(actor, 0xe69327f1);
  const uint8_t* timings = Get<const uint8_t*>(def, 0x40);
  const uint32_t count = Get<uint32_t>(def, 0x48);
  const uint8_t *below = nullptr, *above = nullptr;
  float bd = 1e30f, ad = 1e30f;
  for (uint32_t i = 0; i < count; ++i) {
    const float x = t - Get<float>(timings + 0x40 * i, 0x28);
    if (x >= 0.0f && !(x >= bd)) {
      below = timings + 0x40 * i;
      bd = x;
    }
  }
  for (uint32_t i = 0; i < count; ++i) {
    const float x = Get<float>(timings + 0x40 * i, 0x28) - t;
    if (x >= 0.0f && !(x >= ad)) {
      above = timings + 0x40 * i;
      ad = x;
    }
  }
  if (!def[0x38]) {
    if (bd > ad) below = nullptr;
    else above = nullptr;
  }
  uint8_t* req = Get<uint8_t*>(run.result, 8);
  const uint8_t* one = below ? (above ? nullptr : below) : above;
  if (!below && !above) return;
  if (one) {
    // 0x19597a0
    std::memcpy(req + 0x28, one + 0x28, 0x14);
    Put<uint64_t>(req, 8, Get<uint64_t>(req, 8) | 0x1f);
    Put<uint64_t>(req, 0x18, Get<uint64_t>(req, 0x18) | 0x1f);
  } else {
    const float d1 = Get<float>(below, 0x28), span = Get<float>(above, 0x28) - d1;
    float w;
    if (std::fabs(span) > 1e-4f) {
      const float x = (t - d1) / span;
      const float y = x > 0.0f ? x : 0.0f;
      w = y < 1.0f ? y : 1.0f;
    } else {
      w = t >= d1 ? (d1 < t ? 1.0f : 0.5f) : 0.0f;
    }
    for (uint32_t k = 0; k < 4; ++k) {
      const size_t f = 0x2c + 4 * k;
      const float a = Get<float>(below, f), b = Get<float>(above, f);
      const float v = !(a >= 0.0f) ? b : !(b >= 0.0f) ? a : (b - a) * w + a;
      Put<float>(req, f, v);
      Put<uint64_t>(req, 8, Get<uint64_t>(req, 8) | uint64_t(2) << k);
      Put<uint64_t>(req, 0x18, Get<uint64_t>(req, 0x18) | uint64_t(2) << k);
    }
  }
  run.result[0] = 1;
}


// ---- binds -------------------------------------------------------------------------------------------------------

// 0xfce830 WAMActionNode: NextAction +0x28 (def +0xb8), KillingBlow +0x2c (def +0xd8), AttackTiming +0x30 (def +0x98),
// priority +0xbc (def +0x1d4), required targets +0xc0 (def +0x454 unless Targetless def +0x451), flags +0xe0 (bit 4
// Targetless, bit 2 / 3 NextAction / KillingBlow connected), the connected AnimVariety inputs +0x34.. (count +0xb4),
// the selector tag mask or'ed into +0xd8 (0xfdec50 over def +0x200), and the node in the data object's action list
// (+0x148).
void BindAction(Instance& in, uint8_t* n, int32_t index, const std::vector<int32_t>& pe) {
  const uint8_t* def = Def(n);
  Put<uint32_t>(n, 0x28, PlugHandle(in, index, 0xb8, pe));
  Put<uint32_t>(n, 0x2c, PlugHandle(in, index, 0xd8, pe));
  Put<uint32_t>(n, 0x30, PlugHandle(in, index, 0x98, pe));
  uint8_t fl = n[0xe0] & 0xfc;
  Put<uint32_t>(n, 0xb8, 0);
  Put<uint32_t>(n, 0xbc, Get<uint32_t>(def, 0x1d4));
  const uint8_t targetless = def[0x451];
  fl = uint8_t(((targetless << 4) ^ fl) & 0x10 ^ fl);
  Put<uint32_t>(n, 0xc0, (targetless & 1) ? 0u : Get<uint32_t>(def, 0x454));
  fl = uint8_t((fl & 0xfb) | (in.Connected(Slot(n, 0x28), true) ? 4 : 0));
  fl = uint8_t((fl & 0xf7) | (in.Connected(Slot(n, 0x2c), true) ? 8 : 0));
  n[0xe0] = fl;
  const uint32_t varieties = Get<uint32_t>(def, 0x68);
  for (uint32_t k = 0; k < varieties; ++k) {
    const uint32_t h = PlugHandle(in, index, 0x60, pe, k);
    if (!in.Connected(h, false)) continue;
    if (Get<uint32_t>(n, 0xb4) > 0x1f) break;
    Put<uint32_t>(n, 0x34 + 4 * Get<uint32_t>(n, 0xb4), h);
    Put<uint32_t>(n, 0xb4, Get<uint32_t>(n, 0xb4) + 1);
  }
  Put<uint64_t>(n, 0xd8, Get<uint64_t>(n, 0xd8) | SelectorTagMask(def + 0x200));
  in.AddAction(n);
}

// 0xfd46c0 WAMHasComboTagNode: AnyMatch +0x70 (def +0x88), AllMatch +0x74 (def +0xa8), NoneMatch +0x78 (def +0xc8),
// Actor +0x6c (def +0x50), the connected Tags inputs +0x28.. (count +0x68, max 16).
void BindHasComboTag(Instance& in, uint8_t* n, int32_t index, const std::vector<int32_t>& pe) {
  const uint8_t* def = Def(n);
  Put<uint32_t>(n, 0x70, PlugHandle(in, index, 0x88, pe));
  Put<uint32_t>(n, 0x74, PlugHandle(in, index, 0xa8, pe));
  Put<uint32_t>(n, 0x78, PlugHandle(in, index, 0xc8, pe));
  Put<uint32_t>(n, 0x6c, PlugHandle(in, index, 0x50, pe));
  const uint32_t tags = Get<uint32_t>(def, 0x78);
  for (uint32_t k = 0; k < tags; ++k) {
    const uint32_t h = PlugHandle(in, index, 0x70, pe, k);
    if (!in.Connected(h, false)) continue;
    if (Get<uint32_t>(n, 0x68) > 0xf) return;
    Put<uint32_t>(n, 0x28 + 4 * Get<uint32_t>(n, 0x68), h);
    Put<uint32_t>(n, 0x68, Get<uint32_t>(n, 0x68) + 1);
  }
}

// 0xfcd650 WAMComboDepthNode: the Depth outputs +0x28.. (count +0x68, max 16; def array +0x48, count +0x50), Name +0x6c
// (def +0x60).
void BindComboDepth(Instance& in, uint8_t* n, int32_t index, const std::vector<int32_t>& pe) {
  const uint32_t depths = Get<uint32_t>(Def(n), 0x50);
  for (uint32_t k = 0; k < depths && Get<uint32_t>(n, 0x68) <= 0xf; ++k) {
    Put<uint32_t>(n, 0x28 + 4 * Get<uint32_t>(n, 0x68), PlugHandle(in, index, 0x48, pe, k));
    Put<uint32_t>(n, 0x68, Get<uint32_t>(n, 0x68) + 1);
  }
  Put<uint32_t>(n, 0x6c, PlugHandle(in, index, 0x60, pe));
}

// 0xfce330 WAMCheckNamedInsertNode: Continue +0x2c (def +0x90), Name +0x28 (def +0x50).
void BindCheckNamedInsert(Instance& in, uint8_t* n, int32_t index, const std::vector<int32_t>& pe) {
  Put<uint32_t>(n, 0x2c, PlugHandle(in, index, 0x90, pe));
  Put<uint32_t>(n, 0x28, PlugHandle(in, index, 0x50, pe));
}

// 0xfcfcb0 WAMDoesDriverExistNode: True +0x2c (def +0xb8), False +0x30 (def +0xd8), Actor +0x28 (def +0x50),
// DriverName +0x34 (def +0x78).
void BindDoesDriverExist(Instance& in, uint8_t* n, int32_t index, const std::vector<int32_t>& pe) {
  Put<uint32_t>(n, 0x2c, PlugHandle(in, index, 0xb8, pe));
  Put<uint32_t>(n, 0x30, PlugHandle(in, index, 0xd8, pe));
  Put<uint32_t>(n, 0x28, PlugHandle(in, index, 0x50, pe));
  Put<uint32_t>(n, 0x34, PlugHandle(in, index, 0x78, pe));
}

// 0xfd0460 WAMStartSelectionNode: its StartSelection output (def +0x30) is the run's start signal (0xfcc260).
void BindStartSelection(Instance& in, uint8_t*, int32_t index, const std::vector<int32_t>& pe) {
  in.SetStart(PlugHandle(in, index, 0x30, pe));
}

// 0xfd0610 WAMComboTagOutNode / 0xfcda70 WAMAnimVarietyOutputNode: unless Disabled (def +0x19), the Out signal's value
// (+8) is the def's (+0x48 the tag; +0x40 the WAMAnimVarietyPlug, 0x435eb30 assigns it).
void BindComboTagOut(Instance& in, uint8_t* n, int32_t index, const std::vector<int32_t>& pe) {
  if (Def(n)[0x19]) return;
  Put<uint32_t>(in.ValueOf(PlugHandle(in, index, 0x30, pe)), 8, Get<uint32_t>(Def(n), 0x48));
}
void BindAnimVarietyOutput(Instance& in, uint8_t* n, int32_t index, const std::vector<int32_t>& pe) {
  if (Def(n)[0x19]) return;
  AnimVarietyCopy(in.ValueOf(PlugHandle(in, index, 0x30, pe)), Def(n) + 0x40);
}

constexpr uint32_t C(const char* s) { return Crc32Name(s); }
const uint32_t kIn = Crc32Name("In");

const NodeClass kClasses[] = {
    {C("WAMActionNodeDef"), 0xe8, BindAction},
    {C("WAMAnimVarietyOutputNodeDef"), 0x28, BindAnimVarietyOutput},
    {C("WAMComboTagOutNodeDef"), 0x28, BindComboTagOut},
    {C("OrSignalNodeDef"), 0x28, nullptr},
    {C("WAMHasComboTagNodeDef"), 0x80, BindHasComboTag},
    {C("WAMTargetNodeDef"), 0x30, BindData},
    {C("WAMAttackTimingNodeDef"), 0x28, nullptr},
    {C("WAMTargetLocationTypeNodeDef"), 0x38, BindOutputs<0x50, 0x70, 0x90, 0xb0>},
    {C("WAMSelfNodeDef"), 0x30, BindData},
    {C("WAMTargetStateNodeDef"), 0x38, BindOutputs<0x58, 0x78, 0x98>},
    {C("WAMHeroLocationTypeNodeDef"), 0x40, BindOutputs<0x50, 0x70, 0x90, 0xb0, 0xd0>},
    {C("CompareFloatsNodeDef"), 0x40, BindOutputs<0x50, 0x78, 0xa0, 0xc0, 0xe0>},
    {C("WAMButtonTypeNodeDef"), 0x40, BindOutputs<0x50, 0x70, 0x90, 0xb0, 0xd0, 0xf0>},
    {C("WAMCanFinisherKillTargetNodeDef"), 0x30, BindOutputs<0x50, 0x70>},
    {C("WAMHeroHasUpgradeNodeDef"), 0x30, BindOutputs<0x50, 0x70>},
    {C("WAMComboDepthNodeDef"), 0x70, BindComboDepth},
    {C("WAMTargetDistanceXZNodeDef"), 0x30, BindData},
    {C("WAMIsBehindTargetNodeDef"), 0x30, BindOutputs<0x50, 0x70>},
    {C("WAMCheckNamedInsertNodeDef"), 0x30, BindCheckNamedInsert},
    {C("WAMCollisionFeatureNodeDef"), 0x38, BindOutputs<0x50, 0x70, 0x90, 0xb0>},
    {C("WAMDoesDriverExistNodeDef"), 0x38, BindDoesDriverExist},
    {C("WAMIsTargetStealthableNodeDef"), 0x30, BindOutputs<0x50, 0x70>},
    {C("WAMFindPerchNodeDef"), 0x38, nullptr},
    {C("WAMCanDoFinisherOnTargetNodeDef"), 0x30, BindOutputs<0x50, 0x70>},
    {C("WAMTargetHeightAboveGroundNodeDef"), 0x30, BindData},
    {C("WAMParryPowerSetTypeNodeDef"), 0x40, BindOutputs<0x50, 0x70, 0x90, 0xb0, 0xd0>},
    {C("WAMStartSelectionNodeDef"), 0x28, BindStartSelection},
    {C("WAMHeroMacroAttackTypeNodeDef"), 0x48, BindOutputs<0x50, 0x70, 0x90, 0xb0, 0xd0, 0xf0, 0x110, 0x130>},
    {C("WAMStickInputNodeDef"), 0x30, BindOutputs<0x50, 0x70>},
    {C("WAMAttackDescentHeightNodeDef"), 0x30, BindData},
    {C("WAMHeightAboveGroundNodeDef"), 0x30, BindData},
};

// 0xfd7700 WAMCanDoFinisherOnTargetNode / 0xfd7770 WAMCanFinisherKillTargetNode: the context's target WAMTarget (+0x80)
// names the tracker (+0x6c); True (+0x28) when the tracker passes (CanFinish with the context's bars +0x50 / CanKill), else
// False (+0x2c; Peter's graph connects it to nothing). The decisions: msm2/finisher.h.
finisher::TrackerEnv& FinisherEnvOf(Instance& in) {
  finisher::TrackerEnv* e = in.world().FinisherEnv();
  if (!e) NotPorted("a finisher node in a world without finishers (World::FinisherEnv)");
  return *e;
}
void CanDoFinisherOnTarget(Instance& in, uint8_t* n) {
  const Context& c = in.ctx();
  FireSlot(in, n, finisher::NodeCanDo(c.at<const uint8_t*>(0x80), c.at<uint32_t>(0x50), FinisherEnvOf(in)) ? 0x28 : 0x2c);
}
void CanFinisherKillTarget(Instance& in, uint8_t* n) {
  FireSlot(in, n, finisher::NodeCanKill(in.ctx().at<const uint8_t*>(0x80), FinisherEnvOf(in)) ? 0x28 : 0x2c);
}

template <const char* What> void Throw1(Instance&, uint8_t*) { NotPorted(What); }

constexpr char kPerch[] = "WAMFindPerchNode 0xfd7b90",
               kParry[] = "WAMParryPowerSetTypeNode 0xfd8870";

const HandlerInfo kHandlers[] = {
    {C("WAMActionNodeDef"), kIn, 0xfd6f40, nullptr, Action},
    {C("OrSignalNodeDef"), C("Signals"), 0x35745b0, nullptr, OrSignal},
    {C("CheckBoolNodeDef"), C("Check"), 0x3573f80, CheckBool, nullptr},
    {C("WAMHasComboTagNodeDef"), kIn, 0xfd7dd0, nullptr, HasComboTag},
    {C("WAMTargetNodeDef"), C("Target"), 0xfd91e0, nullptr, Target},
    {C("WAMSelfNodeDef"), C("Self"), 0xfd9010, nullptr, Self},
    {C("WAMAttackTimingNodeDef"), kIn, 0xfd7350, nullptr, AttackTiming},
    {C("WAMTargetLocationTypeNodeDef"), kIn, 0xfd89b0, nullptr, TargetLocationType},
    {C("WAMTargetStateNodeDef"), kIn, 0xfd8ba0, nullptr, TargetState},
    {C("WAMHeroLocationTypeNodeDef"), kIn, 0xfd80f0, nullptr, HeroLocationType},
    {C("CompareFloatsNodeDef"), C("Compare"), 0x3578480, nullptr, CompareFloats},
    {C("WAMButtonTypeNodeDef"), kIn, 0xfd7670, nullptr, ButtonType},
    {C("WAMCanFinisherKillTargetNodeDef"), kIn, 0xfd7770, nullptr, CanFinisherKillTarget},
    {C("WAMHeroHasUpgradeNodeDef"), kIn, 0xfd8050, nullptr, HeroHasUpgrade},
    {C("WAMComboDepthNodeDef"), kIn, 0xfd79f0, nullptr, ComboDepth},
    {C("WAMTargetDistanceXZNodeDef"), C("Distance"), 0xfd6980, nullptr, TargetDistanceXZ},
    {C("WAMIsBehindTargetNodeDef"), kIn, 0xfd8390, nullptr, IsBehindTarget},
    {C("WAMCheckNamedInsertNodeDef"), kIn, 0xfd77d0, nullptr, CheckNamedInsert},
    {C("WAMCollisionFeatureNodeDef"), kIn, 0xfd78e0, nullptr, CollisionFeature},
    {C("WAMDoesDriverExistNodeDef"), kIn, 0xfd7ab0, nullptr, DoesDriverExist},
    {C("WAMIsTargetStealthableNodeDef"), kIn, 0xfd8450, nullptr, IsTargetStealthable},
    {C("WAMFindPerchNodeDef"), kIn, 0xfd7b90, nullptr, Throw1<kPerch>},
    {C("WAMCanDoFinisherOnTargetNodeDef"), kIn, 0xfd7700, nullptr, CanDoFinisherOnTarget},
    {C("WAMTargetHeightAboveGroundNodeDef"), C("Height"), 0xfd6ec0, nullptr, TargetHeightAboveGround},
    {C("WAMParryPowerSetTypeNodeDef"), kIn, 0xfd8870, nullptr, Throw1<kParry>},
    {C("WAMHeroMacroAttackTypeNodeDef"), kIn, 0xfd8170, nullptr, MacroAttackType},
    {C("WAMStickInputNodeDef"), kIn, 0xfd88f0, nullptr, StickInput},
    {C("WAMAttackDescentHeightNodeDef"), C("Height"), 0xfd6e10, nullptr, AttackDescentHeight},
    {C("WAMHeightAboveGroundNodeDef"), C("Height"), 0xfd6e70, nullptr, HeightAboveGround},
};

}  // namespace

const HandlerInfo* FindHandler(uint32_t cls, uint32_t field) {
  for (const HandlerInfo& h : kHandlers)
    if (h.cls == cls && h.field == field) return &h;
  return nullptr;
}

const NodeClass* FindClass(uint32_t cls) {
  for (const NodeClass& c : kClasses)
    if (c.cls == cls) return &c;
  return nullptr;
}

const Registry& WamRegistry() {
  static const Registry r{FindHandler, FindClass};
  return r;
}

uint32_t InsertName(Instance& in, uint8_t* insert) { return Get<uint32_t>(in.Pull(Slot(insert, 0x28)), 0x14); }

void InitOutputValue(uint8_t* value, const uint8_t* plug, uint32_t valueSize) {
  std::memcpy(value, plug + 0x18, valueSize);
}

uint64_t SelectorTagMask(const uint8_t* list) {
  uint64_t m = 0;
  const uint32_t* tags = Get<const uint32_t*>(list, 0x20);
  for (uint32_t i = 0; i < Get<uint32_t>(list, 0x28); ++i)
    if (int32_t(tags[i]) >= 0) {
      if (tags[i] >= 64) throw std::logic_error("wam graph: a selector tag past the node's 64-bit mask");
      m |= uint64_t(1) << tags[i];
    }
  return m;
}

void AnimVarietyCopy(uint8_t* value, const uint8_t* plug) {
  if (Get<uint64_t>(plug, 0x08)) std::memcpy(value + 0x08, plug + 0x08, 0x10);
  if (Get<uint64_t>(plug, 0x18)) std::memcpy(value + 0x18, plug + 0x18, 0x10);
  std::memcpy(value + 0x28, plug + 0x28, 9);
  std::memcpy(value + 0x40, plug + 0x40, 9);
  std::memcpy(value + 0x4c, plug + 0x4c, 5);
}

}  // namespace msm2::wam
