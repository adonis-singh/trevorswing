// Replay of BotStateWallFlop's OnEnter (port/bot/wall_flop.cpp) on a take recorded with re/specs/enemyreact/fight.spec.
//  - OnEnter 0x892850 (re_wallflop: the params before; the state, the actor's transform rows and the mover after): the port runs on the recorded params
//    and must give the recorded state in every field the entry writes (+0x84 .. +0xcb, +0xd0, +0xec .. +0x1cb, +0x1e0, +0x1ec .. +0x1f1, and +0x7a, +0x80).
//    NOT compared: +0x1cc .. +0x1e8 and +0x60, which 0x893ce0 writes (the start, not ported).
//  - READ from the take: all of the params; the actor's transform rows (the 0x40 dumped: the forward is +0x20); the mover's bytes.
//  - NOT in the take, so taken from the recorded result (these cannot fail): the bits the entry leaves of +0x7a and +0x1f1 (it clears bits of them), the
//    actor's id (from +0x80, which the port must then write back), the wall actor's matrix (the recorded +0xf8 when it is not the identity: without a
//    wall actor, or with a null transform, the entry makes the identity itself), the hit react slot's +0x298 / +0x1cc (from +0xc4 / +0xc8 when they
//    are not the id and 0), the mover manager's +0xd98 (from +0x1e0), the mover's +0x154 / +0x77c bits the entry does not change (the recorded mover
//    is the input, and must come out the same). The transform's scale is not in the dump: taken as 1. TRIED over three values, the first giving the
//    recorded state counted: the clip's instance (none; present with the two tag states the same; present with them different): only bit 2 of
//    +0x1f0 depends on it.
// Usage: bot_wallflop_replay <take>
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
  alignas(16) uint8_t inst[0x400] = {}, tagObj[0x40] = {}, hitReact[0x360] = {}, slot[0x2f0] = {}, target[0x20] = {}, defaultMatrix[0x40] = {};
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
};
bool Identity(const uint8_t* m) {
  static const float kOne[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  return std::memcmp(m, kOne, 64) == 0;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return std::fprintf(stderr, "usage: bot_wallflop_replay <take>\n"), 2;
  ts::Checker k{"bot_wallflop_replay"};
  const ts::Recording rec = ts::Recording::load(argv[1], {"re_wallflop"});
  // The ranges of the state the entry writes and the replay compares.
  static const std::pair<size_t, size_t> kWritten[] = {{0x7a, 0x7b}, {0x80, 0x84}, {0x84, 0xcc}, {0xd0, 0xd8}, {0xec, 0x1cc}, {0x1e0, 0x1e4}, {0x1ec, 0x1f2}};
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
      put<const void*>(env.cache, 0x50, env.target), put<const void*>(env.cache, 0x98, env.manager), put<const void*>(env.cache, 0xf8, env.mover);
      put<float>(env.manager, 0xd98, at<float>(post.data(), 0x1e0));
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
  std::printf("%s: OnEnter %d replayed (wall actor with a matrix %d, hit react slot %d; the instance none / same tags / different tags: %d / %d / %d), %d not explained\n",
              argv[1], entries, walls, slots, variant[0], variant[1], variant[2], notExplained);
  return k.report();
}
