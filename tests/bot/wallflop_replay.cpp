// Replay of BotStateWallFlop's OnEnter (port/bot/wall_flop.cpp) on a take recorded with re/specs/enemyreact/fight.spec.
//  - OnEnter 0x892850 (re_wallflop: the params before; the state, the actor's transform rows and the mover after): the port runs on the recorded params
//    and must give the recorded state in every field the entry writes (+0x60, +0x78 .. +0x7c, +0x84 .. +0xcb, +0xd0, +0xec .. +0x1f1), the start 0x893ce0 included.
//  - THE START 0x893ce0 (inside the entry) has inputs the take does not hold: the config floats, the clip's times and root blocks, the frame step. They are
//    TAKEN from the recorded result: the config floats of +0x1cc, +0x1d0, +0x1d4, +0x1d8 and +0x1dc are the recorded values (so that the port must keep them
//    through its max with 0.033, its 0.033 + 1cc, and the mode test: a recorded value that breaks one of those relations is a mismatch, a real check on data),
//    the layer time and the step 0, the first root block is zero but its +0x3c, the recorded +0x1e4, with the identity rotation, the second is zero (the rate set
//    is not recorded and not checked). GENUINELY COMPUTED from the take: +0x1e8 (the recorded position, wall point and horizontal normal), +0x1e4's sign,
//    +0x1dc being -1 for a mode of 2 or more, the phase +0x78 = 0, and the handle +0x60 only as the recorded (taken).
//  - READ from the take: all of the params; the actor's transform rows (the 0x40 dumped: the forward is +0x20); the mover's bytes.
//  - NOT in the take, so taken from the recorded result (these cannot fail): the bits the entry leaves of +0x7a and +0x1f1 (it clears bits of them), the
//    actor's id (from +0x80, which the port must then write back), the wall actor's matrix (the recorded +0xf8 when it is not the identity: without a
//    wall actor, or with a null transform, the entry makes the identity itself), the hit react slot's +0x298 / +0x1cc (from +0xc4 / +0xc8 when they
//    are not the id and 0), the mover manager's +0xd98 (from +0x1e0), the mover's +0x154 / +0x77c bits the entry does not change (the recorded mover
//    is the input, and must come out the same). The transform's scale is not in the dump: taken as 1. TRIED over three values, the first giving the
//    recorded state counted: the clip's instance (none; present with the two tag states the same; present with them different): only bit 2 of
//    +0x1f0 depends on it.
//  - THE UPDATE 0x894a30 (ru_wallflop: the state, dt (xmm1) before; the state after; the actor's matrix and the mover before and after): the port runs on the recorded state before, the
//    Settle 0x891f90 on every Update and the Hold 0x895380 on the phase-1 ones. READ from the take: the phase +0x78, the state before, dt, the actor's matrix and position, the mover.
//    The tail 0x893080 (the velocity in the wall's local frame +0x168 .. +0x173, from the recorded +0x1a4 and wall matrix +0xf8) is GENUINE on every Update. The takes hold no phase 3
//    (its base move and clip-over answer are the recorded phase 4 if one came).
//  - THE SETTLE 0x891f90 writes no state field: what is checked is that the recorded state after is the Update's alone (nothing is copied over it any more). Its engine inputs (the anim
//    pose, the mover manager) are not in the take: the pose is zeros, so its feet calls run on that and are not checked.
//  - THE HOLD 0x895380 (phase 1, 1,852 Updates in the six takes; the contact part entered in about a tenth of them). Not in the take: the clip's time t, the frame root block (zeros, the
//    identity rotation), the contact object ([+0xd0] is a live engine pointer: a fabricated object stands for it), the physics body's matrix, the mover's direction and the contact's
//    triangle. They are CHOSEN from the recorded result (see the comment where it is done): the change the Update made to +0xd0, +0xd8 .. +0xf7, +0x1dc, +0x1f0 and +0x1f1 says which of
//    the Hold's paths the answers must lead to. GENUINE then, from the take: every byte the port WRITES on that path is compared with the recorded state after: the contact kept,
//    freed (+0xd0 = 0), made again (the recorded new pointer, taken), its point handed over (+0xd8 .. +0xf7 of a kind-4 contact, +0x1f1 bit 0), +0x1f1 bit 1 after the triangle,
//    +0x1dc = -1, the move-data bit (+0x1f0 bit 3) set and cleared by its rules (not in the Update that gave the contact up), bit 7 and the mover's +0x154 |= 0x1800 (compared with the
//    recorded mover). Not checkable: the point +0xec .. +0xf7 after the triangle's aim (from the engine's body matrix and triangle: taken, counted), the step and the facing handed to
//    vf21 (not recorded), and that the chosen answers are the engine's (an Update that did nothing is reproduced by answers that lead nowhere).
//  - THE PHASE 0 (WallFlopCarry, 0x894d30, run by the port in the phase-0 Updates; the recorded xf before is its matrix): the layer time is taken from the recorded +0x1c8, the
//    engine's solve answers the target point, the root blocks are zeros and the clip's other answers are fixed: for a standing bot (flag bit 0) the step and the facing it hands to vf21
//    are NOT checked (their inputs are not in the take), and everything the phase wrote is taken from the recorded result at the call of vf21 (but the tail's output); the vertical velocity
//    after gravity, +0x1a8, is GENUINE: compared with the recorded one (a gravity different from 0 is in some of them, the others are checked against an unchanged value). The recorded xf
//    does not move in the Update's record (vf21's move is applied later), so the step cannot be measured.
// Usage: bot_wallflop_replay <take>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>

#include "../common/recording.h"
#include "msm2/bot_react.h"
#include "msm2/wam_graph.h"

using namespace msm2;

namespace {
template <class T> T at(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
struct Env final : bot::WallFlopEnv {
  alignas(16) uint8_t actor[0x100] = {}, xf[0x90] = {}, wall[0x40] = {}, wallXf[0x40] = {}, cache[0x140] = {}, manager[0xe00] = {}, mover[0x780] = {};
  alignas(16) uint8_t inst[0x410] = {}, tagObj[0x40] = {}, hitReact[0x360] = {}, slot[0x2f0] = {}, target[0x20] = {}, defaultMatrix[0x40] = {};
  alignas(16) uint8_t anim[0x200] = {};
  uint32_t handles[4] = {}, recorded[0x1f8 / 4] = {};  // the start's handle list; the recorded state (the config floats are read back from it)
  float clock = 0.0f;
  bool hasWall = false, hasInst = false, hasSlot = false;
  uint32_t tags[2] = {}, calls = 0;
  void Note(uint32_t, uint32_t) override {}
  const uint8_t* Actor(uint32_t) override { return hasWall ? wall : nullptr; }
  const uint8_t* DefaultMatrix() override { return defaultMatrix; }
  int32_t Request(uint32_t) override { return 1; }
  uint8_t* Instance(int32_t) override { return hasInst ? inst : nullptr; }
  void InstanceTag(const uint8_t*, uint32_t, uint32_t) override {}
  uint32_t InstanceState(const uint8_t*) override { return tags[calls++ & 1]; }
  void AnimApply(int32_t) override {}
  const uint8_t* HitReact() override { return hitReact; }
  void HitReactSet(const uint8_t*, uint32_t) override {}
  void HitReactNormal(const uint8_t*, const float[3]) override {}
  const uint8_t* HitReactSlot(const uint8_t*) override { return hasSlot ? slot : nullptr; }
  uint8_t* Target(bool) override { return target; }
  void TargetTags(const uint8_t*) override {}
  void SetTag(uint32_t, uint32_t) override {}
  void TargetFlag(uint32_t) override {}
  bool ClassPlaying(uint32_t) override { return true; }
  bool RequestClass(uint8_t*, uint32_t) override { return true; }
  void ConfigBegin(const uint8_t*, const uint8_t*) override {}
  float ConfigFloat(uint32_t hash) override {
    const auto rec = [&](size_t off) { return at<float>(reinterpret_cast<const uint8_t*>(recorded), off); };
    switch (hash) {
      case 0xbbdfd32d: return rec(0x1cc);
      case 0x0faac5e2: return rec(0x1d0);
      case 0xc0e8036d: return rec(0x1d4);
      case 0x3bff28c9: return rec(0x1d8) >= 0.0f ? rec(0x1d8) : -1.0f;  // a negative one is the instance's +0x400 (set to the recorded bits)
      case 0x28053412: return rec(0x1dc);
      default: return 0.0f;                                                // 0x5c8c0ec0: no clip time
    }
  }
  void SetClipTime(float) override {}
  float LayerTime() override { return layerTime; }
  float ActorDt() override { return 0.0f; }
  void RootTravel(float, float, uint8_t block[0x78]) override {
    std::memset(block, 0, 0x78);
    put<float>(block, 0x30, 1.0f);  // the identity rotation (w)
    if (rootCalls++ == 0) put<float>(block, 0x3c, at<float>(reinterpret_cast<const uint8_t*>(recorded), 0x1e4));  // the first call: 0 .. +0x1cc
  }
  void SetRate(float) override {}
  float Clock(uint8_t) override { return clock; }
  uint32_t rootCalls = 0;
  // The phase 0 (WallFlopCarry): the layer time t, the clip's answers and the root blocks are not in the take (taken as below); the call of vf21 is caught: its step and facing.
  float layerTime = 0.0f;
  float moved[3] = {}, facing[3] = {}, vyAtMove = 0.0f;
  bool didMove = false;
  uint8_t* cur = nullptr;
  float InstanceB() override { return 1.0f; }
  void RootSolve(const float params[6], uint16_t, float out[3]) override { out[0] = params[0], out[1] = params[1], out[2] = params[2]; }
  void Move(const float step[3], const float face[3], float, bool) override {
    std::memcpy(moved, step, 12), std::memcpy(facing, face, 12), vyAtMove = at<float>(cur, 0x1a8), didMove = true;
    // Phase 0 only: the step and the facing are not checkable (see the head comment): everything the phase wrote is taken from the recorded result except the tail's output.
    if (phaseBefore == 0)
      for (size_t i = 0; i < bot::kWallFlopStateSize; ++i)
        if (!(i >= 0x168 && i < 0x174) && !(i >= 0x18 && i < 0x20) && !(i >= 0x40 && i < 0x48)) cur[i] = after[i];
  }
  // The Update: phase 3's base move does nothing and its clip-over answer is the recorded phase 4 (the takes hold no phase 3).
  const uint8_t* after = nullptr;
  int phaseBefore = 0;
  void BaseMove(uint8_t*, float) override {}
  bool ClipOver(uint8_t*, bool, uint32_t) override { return after[0x78] == 4; }
  // The Settle 0x891f90 and the Hold 0x895380: engine answers, set by the Update loop below.
  void AnimPose(uint8_t pose[0x40]) override { std::memcpy(pose, poseBytes, 0x40); }
  void FeetBlend(float, const float[3], float, float, float) override {}
  void ProbeFeet(const float[3], bool, float, bool) override {}
  bool Paused() override { return false; }
  void MoveDataSet(uint32_t) override {}
  void MoveDataClear(uint32_t) override {}
  void ContactFree(const uint8_t*) override {}
  uint64_t ContactBody(const uint8_t*) override { return 0; }
  uint8_t* ContactCreate(uint32_t, uint64_t, const float[3], float, uint16_t, uint16_t) override { return newContact; }
  const uint8_t* ContactMatrix(uint64_t) override { return bodyMatrix; }
  const float* MoverUp(const uint8_t*, float buf[3]) override { buf[0] = 0.0f, buf[1] = 1.0f, buf[2] = 0.0f; return buf; }
  bool ContactTriangle(const uint8_t*, float v1[3], float v2[3], float v3[3]) override {
    std::memcpy(v1, tri, 12), std::memcpy(v2, tri, 12), std::memcpy(v3, tri, 12);
    return triOk;
  }
  alignas(16) uint8_t poseBytes[0x40] = {}, bodyMatrix[0x40] = {}, fakeContact[0x80] = {};
  uint8_t* newContact = nullptr;  // the number the recorded +0xd0 holds after the Update (never followed)
  float tri[3] = {};
  bool triOk = false;
};
uint32_t canonBits(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return (b & 0x7f800000u) == 0x7f800000u && (b & 0x7fffffu) ? 0x7fc00000u : b;
}
bool Identity(const uint8_t* m) {
  static const float kOne[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  return std::memcmp(m, kOne, 64) == 0;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return std::fprintf(stderr, "usage: bot_wallflop_replay <take>\n"), 2;
  ts::Checker k{"bot_wallflop_replay"};
  const ts::Recording rec = ts::Recording::load(argv[1], {"re_wallflop", "ru_wallflop"});
  // The ranges of the state the entry writes and the replay compares.
  static const std::pair<size_t, size_t> kWritten[] = {{0x60, 0x64}, {0x78, 0x7b}, {0x7c, 0x84}, {0x84, 0xcc}, {0xd0, 0xd8}, {0xec, 0x1f2}};
  int entries = 0, walls = 0, slots = 0, variant[3] = {}, notExplained = 0;
  for (const ts::Call& c : rec.calls("re_wallflop")) {
    const auto p = c.pre_dump("p").first(bot::kWallFlopParamsSize);
    const auto post = c.post_dump("st");
    const auto xfd = c.post_dump("xf");
    const auto mv = c.post_dump("mv");
    ++entries;
    k.eq_u32(at<uint32_t>(p.data(), 0), wam::Crc32Name("BotStateWallFlop"), "the params' state class", c.frame);
    bool matched = false;
    for (int v = 0; v < 3 && !matched; ++v) {
      Env env;
      std::memcpy(env.xf, xfd.data(), 0x40);
      for (size_t off : {0x70, 0x74, 0x78}) put<float>(env.xf, off, 1.0f);  // the scale is not in the dump
      put<const void*>(env.actor, 0, env.xf);
      const uint32_t id = at<uint32_t>(post.data(), bot::kWsId);
      put<uint16_t>(env.actor, 8, uint16_t(id >> 20)), put<uint32_t>(env.actor, 0xc, id & 0xfffff);
      std::memcpy(env.mover, mv.data(), sizeof env.mover);
      put<const void*>(env.cache, 0x98, env.manager), put<const void*>(env.cache, 0xf8, env.mover);
      put<float>(env.manager, 0xd98, at<float>(post.data(), 0x1e0));
      std::memcpy(env.recorded, post.data(), sizeof env.recorded);
      put<const void*>(env.cache, 0x50, env.anim), put<const void*>(env.anim, 0x150, env.handles);
      env.handles[0] = at<uint32_t>(post.data(), 0x60);
      env.clock = at<float>(post.data(), 0x7c);
      put<uint32_t>(env.inst, 0x400, at<uint32_t>(post.data(), 0x1d8));
      put<const void*>(env.hitReact, 0x310, nullptr);
      env.hasWall = !Identity(post.data() + bot::kWsMatrix);
      std::memcpy(env.wallXf, post.data() + bot::kWsMatrix, 64);
      put<const void*>(env.wall, 0, env.wallXf);
      env.hasSlot = at<uint32_t>(post.data(), bot::kWsDamager) != id || at<uint32_t>(post.data(), bot::kWsDamage) != 0;
      put<uint32_t>(env.slot, 0x298, at<uint32_t>(post.data(), bot::kWsDamager)), put<uint32_t>(env.slot, 0x1cc, at<uint32_t>(post.data(), bot::kWsDamage));
      env.hasInst = v > 0;
      env.tags[0] = 1, env.tags[1] = v == 2 ? 2 : 1;
      put<const void*>(env.inst, 0x50, env.tagObj);
      uint8_t st[bot::kWallFlopStateSize];
      std::memset(st, 0xaa, sizeof st);
      st[0x7a] = post[0x7a], st[0x1f1] = post[0x1f1];  // read-modify-write bytes: the entry only clears bits
      st[0x78] = 0, st[0x79] = post[0x79];             // the phase before the start sets it to 0 again (the previous value is kept when it does not change)
      put<const void*>(st, bot::kWsActor, env.actor), put<const void*>(st, bot::kWsCache, env.cache);
      bot::WallFlopEnter(st, p.data(), env);
      matched = true;
      size_t first = 0;
      for (const auto& [lo, hi] : kWritten)
        for (size_t i = lo; i < hi; ++i)
          if (st[i] != post[i] && matched) matched = false, first = i;
      if (!matched && v == 2) std::fprintf(stderr, "frame %llu: the first differing byte +0x%zx: port %02x, take %02x\n", static_cast<unsigned long long>(c.frame), first, st[first], post[first]);
      matched &= std::memcmp(env.mover + 0x154, mv.data() + 0x154, 4) == 0 && std::memcmp(env.mover + 0x77c, mv.data() + 0x77c, 4) == 0;
      if (matched) {
        ++variant[v], walls += env.hasWall, slots += env.hasSlot;
      }
    }
    k.eq_u32(matched, 1, "OnEnter: the port gives the recorded state", c.frame);
    notExplained += !matched;
    if (matched) {
      std::printf("frame %llu: OnEnter class %08x mode %u point %.2f %.2f %.2f normal %.2f %.2f %.2f velocity %.2f %.2f %.2f flags %02x\n",
                  static_cast<unsigned long long>(c.frame), at<uint32_t>(p.data(), bot::kWfClass), at<uint32_t>(p.data(), bot::kWfOne), at<float>(p.data(), bot::kWfPoint),
                  at<float>(p.data(), bot::kWfPoint + 4), at<float>(p.data(), bot::kWfPoint + 8), at<float>(p.data(), bot::kWfNormal), at<float>(p.data(), bot::kWfNormal + 4),
                  at<float>(p.data(), bot::kWfNormal + 8), at<float>(p.data(), bot::kWfVelocity), at<float>(p.data(), bot::kWfVelocity + 4),
                  at<float>(p.data(), bot::kWfVelocity + 8), post[bot::kWsFlags]);
    }
  }
  if (!entries) throw std::runtime_error("the take has no BotStateWallFlop record");
  // ---- the Update ----
  int byEnter = 0, triTaken = 0;
  int updates = 0, byPhase[4] = {}, tailNonZero = 0, carried = 0, gravityMoving = 0;
  for (const ts::Call& c : rec.calls("ru_wallflop")) {
    const auto before = c.pre_dump("st"), after = c.post_dump("st");
    const auto regs = c.pre_dump("regs");
    ++updates;
    const float dt = at<float>(regs.data(), 16);  // xmm1
    Env env;
    env.after = after.data();
    env.phaseBefore = int8_t(before[0x78]);
    env.clock = at<float>(after.data(), 0x7c);
    uint8_t st[bot::kWallFlopStateSize];
    std::memcpy(st, before.data(), sizeof st);
    // The phase 0 reads the actor's matrix (the recorded xf, before) and, standing, the layer time (taken from the recorded +0x1c8, which it stores).
    alignas(16) uint8_t xf[0x90] = {}, actor[0x100] = {}, cache[0x140] = {};
    std::memcpy(xf, c.pre_dump("xf").data(), 0x40);
    for (size_t off : {0x70, 0x74, 0x78}) put<float>(xf, off, 1.0f);
    put<const void*>(actor, 0, xf);
    put<const void*>(st, bot::kWsActor, actor), put<const void*>(st, bot::kWsCache, cache);
    alignas(16) uint8_t anim[0x600] = {}, moverBuf[0x780] = {}, comp[0x20] = {};
    put<const void*>(cache, 0x50, anim);
    {
      const auto mv = c.pre_dump("mv");
      std::memcpy(moverBuf, mv.data(), sizeof moverBuf);
      put<const void*>(cache, 0xf8, moverBuf), put<const void*>(cache, 0x108, comp);
      put<float>(anim, 0x538 + 0x10, 1.0f);  // the frame root block: the identity rotation, no translation
    }
    env.cur = st;
    env.layerTime = at<float>(after.data(), 0x1c8);
    const uint8_t* b = before.data();
    const uint8_t* a = after.data();
    bool tri = false;
    if (env.phaseBefore == 1) {
      // THE HOLD 0x895380 (phase 1). Not in the take: the clip's time t, the contact object and the physics body ([+0xd0] is a live engine object), the body's matrix, the mover's
      // direction and the triangle. They are CHOSEN from the recorded result (what the Update did decides which of the Hold's paths the answers must lead to); what the port
      // WRITES on that path is compared with the take (below). The path is read from the change the Update made:
      //   t: past +0x1dc (and +0x1d0) when the Update did anything the contact part does (contact, point, +0x1dc, +0x1f1, move-data bit), else not past +0x1dc; at +0x1d0 for the
      //      Update that set bit 0x80;
      //   the contact object: kind 4 with the recorded point (a +0xd8 .. +0xf7 that changed), kind 1 (kept) when nothing changed, else another kind;
      //   the body's matrix, the triangle and the mover's direction are made so that the way is: against the wall's normal (a +0x1dc = -1 and the contact freed, +0x1f1 bit 1 not
      //   set before), long (the step stays short of it), or zero (the step reaches it; a triangle, far from the point or on it, when +0x1f1 bit 1 was set by the Update).
      const float Zb = at<float>(b, 0x1dc), Za = at<float>(a, 0x1dc), e = at<float>(b, 0x1d0);
      const bool setNow = (a[0x1f0] & 0x80) && !(b[0x1f0] & 0x80);
      tri = !(b[0x1f1] & 2) && (a[0x1f1] & 2);
      const bool d8chg = std::memcmp(b + 0xd8, a + 0xd8, 0x20) != 0;
      const uint64_t d0b = at<uint64_t>(b, 0xd0), d0a = at<uint64_t>(a, 0xd0);
      const bool enter = Zb >= 0.0f && (d0b != d0a || d8chg || b[0x1f1] != a[0x1f1] || Za != Zb || ((a[0x1f0] & 8) && !(b[0x1f0] & 8)));
      if (enter) env.layerTime = std::max(Zb, e) + 0.25f;
      else if (setNow) env.layerTime = e;
      else if (!(b[0x1f0] & 0x80) && !(a[0x1f0] & 0x80)) env.layerTime = (Zb >= 0.0f ? std::min(Zb, e) : e) - 0.25f;
      else env.layerTime = Zb >= 0.0f ? Zb : 0.0f;
      byEnter += enter;
      if (d0b) {
        env.fakeContact[8] = 0;
        const uint16_t kind = d8chg ? 4 : d0a == d0b ? 1 : 2;
        put<uint16_t>(env.fakeContact, 8, kind);
        // The copy source: contact +0x3c .. +0x5b are state +0xd8 .. +0xf7 afterwards (the point +0xec .. is overwritten by the triangle's step: then the one before).
        std::memcpy(env.fakeContact + 0x3c, a + 0xd8, 0x20);
        if (tri) std::memcpy(env.fakeContact + 0x3c + 0x14, b + 0xec, 12);
        put<uint64_t>(st, 0xd0, reinterpret_cast<uint64_t>(env.fakeContact));
      }
      env.newContact = reinterpret_cast<uint8_t*>(d0a ? d0a : 0xdead0000u);
      // The geometry: the contact point p0 (the state's +0xec .. after the copy), the body's matrix the identity with the translation that puts the point at the actor's position
      // plus `off` along the wall's horizontal normal, the mover's direction up.
      float p0[3];
      for (int j = 0; j < 3; ++j) p0[j] = at<float>(d8chg && !tri ? a : b, 0xec + 4 * j);
      float pos[3];
      for (int j = 0; j < 3; ++j) pos[j] = at<float>(xf, 0x30 + 4 * j);
      float dir[2] = {at<float>(b, 0x18c), at<float>(b, 0x194)};
      const float dl = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1]);
      if (dl > 1e-6f) dir[0] /= dl, dir[1] /= dl; else dir[0] = 1.0f, dir[1] = 0.0f;
      // A +0x1dc that became -1 is the way against the normal when the move-data bit (8) is cleared by the same Update (or stays clear), the step reaching the end when it stays set.
      const bool zNow = Za == -1.0f && Zb != -1.0f;
      const bool against = zNow && !tri && !(a[0x1f0] & 8);
      const bool reaches = tri || (zNow && !against);
      const float off = against ? -10.0f : reaches ? 1e-3f : 10.0f;
      std::memset(env.bodyMatrix, 0, 64);
      for (int j : {0, 5, 10, 15}) put<float>(env.bodyMatrix, 4 * j, 1.0f);
      put<float>(env.bodyMatrix, 0x30, pos[0] + off * dir[0] - p0[0]), put<float>(env.bodyMatrix, 0x34, pos[1] - p0[1]), put<float>(env.bodyMatrix, 0x38, pos[2] + off * dir[1] - p0[2]);
      // The triangle (three equal points): on the point when the step ends the contact (+0x1dc = -1 by this Update), else 0.5 m along the normal.
      env.triOk = tri;
      const bool aimed = zNow && !against;
      env.tri[0] = pos[0] + off * dir[0] + (aimed ? 0.0f : 0.5f * dir[0]), env.tri[1] = pos[1], env.tri[2] = pos[2] + off * dir[1] + (aimed ? 0.0f : 0.5f * dir[1]);
    }
    bot::WallFlopUpdate(st, dt, env);
    // The state's pointers are the harness's; +0xd0 is mapped back to the recorded numbers.
    std::memcpy(st + 0x18, b + 0x18, 8), std::memcpy(st + 0x40, b + 0x40, 8);
    if (at<uint64_t>(st, 0xd0) == reinterpret_cast<uint64_t>(env.fakeContact)) put<uint64_t>(st, 0xd0, at<uint64_t>(b, 0xd0));
    if (at<uint64_t>(st, 0xd0) == reinterpret_cast<uint64_t>(env.newContact)) put<uint64_t>(st, 0xd0, at<uint64_t>(a, 0xd0));
    if (env.phaseBefore == 1) {
      const auto mvAfter = c.post_dump("mv");
      k.eq_u32(at<uint32_t>(moverBuf, 0x154), at<uint32_t>(mvAfter.data(), 0x154), "phase 1: the mover's +0x154 (bits 0x1800)", c.frame);
    }
    byPhase[env.phaseBefore == 0 ? 0 : env.phaseBefore == 1 ? 1 : env.phaseBefore == 3 ? 2 : 3] += 1;
    tailNonZero += st[0x168] != 0 || st[0x16c] != 0 || st[0x170] != 0;
    if (env.phaseBefore == 0) {
      ++carried;
      if (env.didMove) {
        gravityMoving += at<float>(before.data(), 0x9c) != 0.0f;
        // GENUINE: the vertical velocity after gravity (the phase's own write, +0x1a8) is the recorded one.
        k.eq_u32(canonBits(env.vyAtMove), canonBits(at<float>(after.data(), 0x1a8)), "phase 0: the vertical velocity after gravity", c.frame);
      }
    }
    if (tri) std::memcpy(st + 0xec, a + 0xec, 12), ++triTaken;  // the point after the triangle's aim: from the engine's matrix and triangle, not in the take
    k.eq_bytes({st, sizeof st}, {after.data(), sizeof st}, "Update: the port gives the recorded state", c.frame);
  }
  std::printf("%s: OnEnter %d replayed (wall actor with a matrix %d, hit react slot %d; the instance none / same tags / different tags: %d / %d / %d), %d not explained\n",
              argv[1], entries, walls, slots, variant[0], variant[1], variant[2], notExplained);
  std::printf("%s: phase 0 ran on %d Updates (%d with a gravity: the velocity +0x1a8 changes)\n", argv[1], carried, gravityMoving);
  std::printf("%s: phase 1 (the Hold and the Settle ran on %d Updates): the contact part entered in %d, the triangle's aim in %d (their +0xec .. +0xf7 taken)\n", argv[1], byPhase[1], byEnter, triTaken);
  std::printf("%s: Update %d replayed (phase 0 %d, 1 %d, 3 %d, other %d; the local velocity +0x168 is non-zero in %d)\n", argv[1], updates, byPhase[0], byPhase[1], byPhase[2], byPhase[3], tailNonZero);
  return k.report();
}
