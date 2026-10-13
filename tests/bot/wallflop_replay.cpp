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
//  - THE UPDATE 0x894a30 (ru_wallflop: the state, dt (xmm1) before; the state after): the port runs on the recorded state before. READ from the take: the phase +0x78, the
//    state before, dt. The phase functions (0x894d30, 0x895380), the base's move 0x32e8260 and 0x891f90 are not ported: the replay's Settle (0x891f90's place, the last call
//    before the tail) puts the recorded state AFTER into every byte except the ones the Update itself writes, so what is checked is only those: the velocity in the wall's local
//    frame +0x168 .. +0x173 (the tail 0x893080 from the recorded +0x1a4 and wall matrix +0xf8: GENUINE, on every Update), and for a state in phase 3 the Update's own writes
//    (+0x1f0 bit 1, the phase 4 with the one before, its flag and clock, +0x78 .. +0x7f; the clip-over answer is taken from the recorded phase 4). The takes hold no phase 3.
//  - THE PHASE 0 (WallFlopCarry, 0x894d30, run by the port in the 292 phase-0 Updates; the recorded xf before is its matrix): the layer time is taken from the recorded +0x1c8, the
//    engine's solve answers the target point, the root blocks are zeros and the clip's other answers are fixed: for a standing bot (flag bit 0) the step and the facing it hands to vf21
//    are NOT checked (their inputs are not in the take); the vertical velocity after gravity, +0x1a8, is GENUINE: compared with the recorded one, in all 292 (a gravity different from 0
//    is in 5 of them, the others are checked against an unchanged value). The recorded xf does not move in the Update's record (vf21's move is applied later), so the step cannot be measured.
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
  void RootTravel(float, float to, uint8_t block[0x78]) override {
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
  const uint8_t* cur = nullptr;
  float InstanceB() override { return 1.0f; }
  void RootSolve(const float params[6], uint16_t, float out[3]) override { out[0] = params[0], out[1] = params[1], out[2] = params[2]; }
  void Move(const float step[3], const float face[3], float, bool) override {
    std::memcpy(moved, step, 12), std::memcpy(facing, face, 12), vyAtMove = at<float>(cur, 0x1a8), didMove = true;
  }
  // The Update: the phase functions do nothing; Settle puts the recorded state after into every byte the Update itself does not write.
  const uint8_t* after = nullptr;
  int phaseBefore = 0;
  void Hold(uint8_t*, float) override {}
  void BaseMove(uint8_t*, float) override {}
  bool ClipOver(uint8_t*, bool, uint32_t) override { return after[0x78] == 4; }
  void Settle(uint8_t* st) override {
    for (size_t i = 0; i < bot::kWallFlopStateSize; ++i) {
      if (i >= 0x168 && i < 0x174) continue;                                          // the tail's output
      if (phaseBefore == 3 && ((i >= 0x78 && i < 0x80) || i == bot::kWsFlags)) continue;  // the Update's own writes in phase 3
      st[i] = after[i];
    }
  }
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
    alignas(16) uint8_t anim[0x600] = {};
    put<const void*>(cache, 0x50, anim);
    env.cur = st;
    env.layerTime = at<float>(after.data(), 0x1c8);
    bot::WallFlopUpdate(st, dt, env);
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
    k.eq_bytes({st, sizeof st}, {after.data(), sizeof st}, "Update: the port gives the recorded state", c.frame);
  }
  std::printf("%s: OnEnter %d replayed (wall actor with a matrix %d, hit react slot %d; the instance none / same tags / different tags: %d / %d / %d), %d not explained\n",
              argv[1], entries, walls, slots, variant[0], variant[1], variant[2], notExplained);
  std::printf("%s: phase 0 ran on %d Updates (%d with a gravity: the velocity +0x1a8 changes)\n", argv[1], carried, gravityMoving);
  std::printf("%s: Update %d replayed (phase 0 %d, 1 %d, 3 %d, other %d; the local velocity +0x168 is non-zero in %d)\n", argv[1], updates, byPhase[0], byPhase[1], byPhase[2], byPhase[3], tailNonZero);
  return k.report();
}
