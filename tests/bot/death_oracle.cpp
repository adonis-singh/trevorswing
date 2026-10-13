// Oracle tests of what a bot does on a hit that kills (port/bot/react_graph.cpp, docs/re/enemy-react.md "A hit that kills"): the original functions from
// Spider-Man2.exe beside the port on random moves, targets, managers and callee answers.
//  - 0x69dae0 (the bot does not take the move's synced reaction) beside msm2::bot::Unsynced: its result. 0x699ec0 runs real (the damage application's vf8 answers
//    the IsA); the move lookup 0xfbe2c0, the components 0x29bd7b0 / 0x29bd860 / 0x29becd0, the actor 0x28a8970, the bot's handle 0x29ba730, the dead test 0x34712c0
//    and the manager's guest tests 0x36a0db0 / 0x36a0d70 are stubs answering from the case.
//  - 0x4bc180 (the generic death) beside msm2::bot::GenericDeathLaunch: the BotStateRagdollGame params it hands the state change 0x327c590 (the velocity +0x24 and the
//    flags +0x30 / +0x32). 0x2ffe480 and 0x38b4f0 run real over a stubbed Xorshift128 (0x307ec20); the dead test (the dl argument, the Health's real vf10 0x43e030
//    on a random health, its +0x100) beside msm2::bot::GenericDeathDue: a bot that is not due keeps its state and the function answers 0. The other early outs are
//    not taken (not attached), the params' constructor 0x868cb0 is a stub writing its zeros, 0x327c210 answers none (no fixed velocity).
//  - 0x16ed4d0 and 0x369f1c0 (the manager's action test and guest class) beside msm2::bot::ManagerAction / ManagerClass on random manager images.
// Needs the game files. Usage: bot_death_oracle <recordings> <test set> [cases]
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/bot_react.h"
#include "oracle.h"

using namespace msm2;
#define MSABI __attribute__((ms_abi))

namespace {
struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
};
float pick(Rng& r) {
  static const uint32_t k[] = {0x0, 0x80000000, 0x3f800000, 0xbf800000, 0x7f800000, 0xff800000, 0x7fc00000, 0xffc00002, 0x7f7fffff, 0x1, 0x3dcccccd, 0x3dccccce, 0x3dcccccc};
  switch (r.next() % 4) {
    case 0: return std::bit_cast<float>(k[r.next() % (sizeof k / sizeof *k)]);
    case 1: return r.uni(0.0f, 0.2f);
    default: return r.uni(-100.0f, 100.0f);
  }
}
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }

// One case: the fake game objects and the callees' answers.
struct Ctx {
  alignas(16) uint8_t move[0x200] = {}, def[0x300] = {}, app[0x40] = {}, appVt[0x80] = {}, target[0x200] = {}, manager[0xcb0] = {}, actor[0x100] = {};
  alignas(16) uint8_t bot[0x400] = {}, behavior[0x500] = {}, owner[0x100] = {}, health[0x110] = {}, healthVt[0x80] = {}, mover[0x700] = {}, body[0x400] = {};
  bool hasMove = true, isSynced = true, hasTarget = true, dead = false, hasActor = true, hasManager = true, guest = false, flag20 = false;
  uint32_t word = 0;  // Xorshift128's next word
  uint8_t params[0x48] = {};
  int sets = 0;
} c;

MSABI const uint8_t* s_move(const void*) { return c.hasMove ? c.move : nullptr; }
MSABI uint8_t s_isA(const void*, uint32_t type) { return type == 0x65f62a4bu && c.isSynced; }
MSABI const uint8_t* s_component(const void* handle) { return static_cast<const uint8_t*>(handle) == c.bot + 0x334 ? (c.hasTarget ? c.target : nullptr) : c.body; }
MSABI uint32_t* s_handle(const void*, uint32_t* out) { return *out = 0x100007u, out; }
MSABI uint8_t s_dead(uint32_t) { return c.dead; }
MSABI const uint8_t* s_actor(const void*) { return c.hasActor ? c.actor : nullptr; }
MSABI const uint8_t* s_find(const void*, const void*) { return c.hasManager ? c.manager : nullptr; }
MSABI uint8_t s_guest(const void*, uint32_t, uint32_t) { return c.guest; }
MSABI uint8_t s_flag20(const void*, uint32_t) { return c.flag20; }
// 0x4bc180's callees.
MSABI const uint8_t* s_parent(const void*) { return nullptr; }  // 0x35357e0: not attached
MSABI uint8_t* s_paramsCtor(uint8_t* p) {
  std::memset(p, 0, 0x48);
  p[4] = 0x44;
  return p;
}
MSABI uint32_t s_xorshift() { return c.word; }
MSABI const uint8_t* s_none(const void*) { return nullptr; }  // 0x327c210
MSABI uint8_t s_true() { return 1; }                          // 0x30838d0: the state change is made at once
MSABI const void* s_class() { return nullptr; }               // 0x4b1de0
MSABI void s_setState(const void*, const void*, const uint8_t* params) { std::memcpy(c.params, params, sizeof c.params), ++c.sets; }
MSABI void s_phase(const void*, uint32_t, uint32_t) {}        // 0x4b1ad0
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return std::fprintf(stderr, "usage: bot_death_oracle <recordings> <test set> [cases]\n"), 2;
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"bot_death_oracle"};
  Rng r(13);
  const struct {
    uint64_t rva;
    const void* stub;
  } patches[] = {{0xfbe2c0, (const void*)&s_move},       {0x29bd7b0, (const void*)&s_component}, {0x29ba730, (const void*)&s_handle},    {0x34712c0, (const void*)&s_dead},
                 {0x28a8970, (const void*)&s_actor},     {0x29bd860, (const void*)&s_find},      {0x29becd0, (const void*)&s_find},      {0x29bea20, (const void*)&s_find},
                 {0x36a0db0, (const void*)&s_guest},     {0x36a0d70, (const void*)&s_flag20},    {0x35357e0, (const void*)&s_parent},    {0x868cb0, (const void*)&s_paramsCtor},
                 {0x307ec20, (const void*)&s_xorshift},  {0x327c210, (const void*)&s_none},      {0x30838d0, (const void*)&s_true},      {0x4b1de0, (const void*)&s_class},
                 {0x327c590, (const void*)&s_setState},  {0x4b1ad0, (const void*)&s_phase}};
  for (const auto& p : patches) o.exe.patch_jump(p.rva, p.stub);
  auto o_unsynced = o.fn<MSABI uint8_t (*)(const void*, uint32_t, const void*)>(0x69dae0);
  auto o_death = o.fn<MSABI uint8_t (*)(void*, uint8_t)>(0x4bc180);
  put<const void*>(c.appVt + 8 * 8, (const void*)&s_isA);
  put<const void*>(c.healthVt + 10 * 8, (const void*)o.fn<void (*)()>(0x43e030));
  auto o_action = o.fn<MSABI uint8_t (*)(const void*, uint32_t)>(0x16ed4d0);
  auto o_class = o.fn<MSABI uint32_t (*)(const void*, uint32_t)>(0x369f1c0);
  for (int i = 0; i < n; ++i) {
    {  // 0x69dae0
      for (size_t off = 0; off + 8 <= sizeof c.move; off += 8) put<uint64_t>(c.move + off, r.next());
      for (size_t off = 0; off + 8 <= sizeof c.def; off += 8) put<uint64_t>(c.def + off, r.next());
      for (size_t off = 0; off + 8 <= sizeof c.app; off += 8) put<uint64_t>(c.app + off, r.next());
      // The flags the function reads are zero more often than a random byte is.
      for (size_t off : {size_t(0x2c5), size_t(0x2c7), size_t(0x2c8), size_t(0x1f2)}) c.def[off] = r.chance(60) ? 0 : uint8_t(r.next());
      for (size_t off : {size_t(0x195), size_t(0x197), size_t(0x198)}) c.move[off] = r.chance(60) ? 0 : uint8_t(r.next());
      c.app[0x28] = r.chance(50) ? 0 : uint8_t(r.next());
      put<const void*>(c.app, c.appVt);
      put<const void*>(c.move + 0x90, c.def);
      put<const void*>(c.move + 0x138 + 0x28, c.app);
      put<const void*>(c.def + 0x268 + 0x28, c.app);
      put<uint32_t>(c.target + 0x108, uint32_t(r.next()) & (r.chance(50) ? 0xffffffffu : ~0x1004u));
      put<uint32_t>(c.target + 0x10c, r.chance(70) ? 0 : uint32_t(r.next()));
      put<int32_t>(c.manager + 0xbc0, r.chance(60) ? 1 : int32_t(r.next() % 4));
      put<uint16_t>(c.actor + 0x88, uint16_t(r.next() % 2));
      c.hasMove = r.chance(95), c.isSynced = r.chance(85), c.hasTarget = r.chance(85), c.dead = r.chance(50), c.hasActor = r.chance(85), c.hasManager = r.chance(85);
      c.guest = r.chance(70), c.flag20 = r.chance(50);
      const bool given = r.chance(60);  // the manager as the argument (0x4ba8e0's call), else the hero's through the move
      bot::UnsyncedIn in;
      in.move = c.hasMove ? c.move : nullptr;
      in.synced = c.hasMove && c.isSynced ? c.app : nullptr;
      in.target = c.hasTarget ? c.target : nullptr;
      in.dead = c.dead;
      in.manager = given || (c.hasActor && c.hasManager) ? c.manager : nullptr;
      in.guest = c.guest, in.guestFlag20 = c.flag20;
      const uint8_t want = o_unsynced(c.bot, 0x1234, given ? c.manager : nullptr);
      k.eq_u32(bot::Unsynced(in), want, "0x69dae0", i);
    }
    {  // 0x4bc180: a dead bot, not attached; the launch's inputs vary
      std::memset(c.behavior, 0, sizeof c.behavior), std::memset(c.owner, 0, sizeof c.owner), std::memset(c.body, 0, sizeof c.body);
      put<const void*>(c.behavior + 8, c.owner);
      put<const void*>(c.health, c.healthVt);
      put<const void*>(c.owner + 0xd8, c.health);
      const bool hasMover = r.chance(92), hasBody = r.chance(92);
      put<const void*>(c.owner + 0xf8, hasMover ? c.mover : nullptr);
      put<const void*>(c.owner + 0x78, hasBody ? c.body : nullptr);
      const float ground = pick(r);
      put<float>(c.mover + 0x6dc, ground);
      c.body[0x3dd] = r.chance(85) ? 0 : uint8_t(r.next());
      c.body[0x29a] = 1;  // 0x29bd7b0's component +0x29a bit 0 (read with the behavior's +0x498 bit 2)
      c.behavior[0x498] = r.chance(85) ? 0 : uint8_t(r.next());
      c.behavior[0x34] = r.chance(90) ? uint8_t(r.next() % 0x13) : uint8_t(0x13);
      const int32_t level = r.chance(80) ? int32_t(r.next() % 12) - 2 : int32_t(r.next());
      put<int32_t>(c.behavior + 0x1d8, level);
      const Vec3 dir{pick(r), pick(r), pick(r)};
      put<Vec3>(c.behavior + 0x270 + 0x20, dir);
      c.word = uint32_t(r.next());
      c.sets = 0;
      const uint8_t forced = r.chance(40) ? uint8_t(r.next()) : 0;
      const float health = r.chance(50) ? pick(r) : r.uni(-1.0f, 500.0f);
      put<float>(c.health + 0xd0, health);
      c.health[0x100] = r.chance(70) ? 0 : uint8_t(r.next());
      const bool due = bot::GenericDeathDue(forced != 0, health, c.health[0x100]);
      const uint8_t ret = o_death(c.behavior, forced);
      k.eq_u32(ret, due, "0x4bc180's result", i);
      k.eq_u32(uint32_t(c.sets), due, "0x4bc180's state changes", i);
      if (!due) continue;
      const bool blocked = !hasMover || !hasBody || (c.body[0x3dd] & 2) || (c.behavior[0x498] & 0x10) || c.behavior[0x34] == 0x13;
      Vec3 v{};
      const auto draw = [](void* w) { return *static_cast<uint32_t*>(w); };
      const bool launched = bot::GenericDeathLaunch(level, ground, blocked, dir, draw, &c.word, &v);
      uint8_t mine[0x10] = {};
      put<Vec3>(mine, v);
      mine[0xc] = mine[0xe] = launched;
      k.eq_bytes({mine, 0x10}, {c.params + 0x24, 0x10}, "0x4bc180 params +0x24 (velocity, flags)", i);
    }
  }
  for (int i = 0; i < n; ++i) {  // the manager's readers
    const int32_t count = int32_t(r.next() % 4);
    put<int32_t>(c.manager + 0xa18, count);
    for (int j = 0; j < 3; ++j) {
      put<uint32_t>(c.manager + 0x4c + 0x344 * j, uint32_t(r.next() % 4));
      put<uint32_t>(c.manager + 0x4c + 0x344 * j + 0x3c, uint32_t(r.next()));
    }
    const uint32_t hash = uint32_t(r.next() % 3), handle = uint32_t(r.next() % 4);
    put<uint32_t>(c.manager + 0xc98, uint32_t(r.next() % 3));
    k.eq_u32(bot::ManagerAction(c.manager, hash), o_action(c.manager, hash), "0x16ed4d0", i);
    k.eq_u32(bot::ManagerClass(c.manager, handle), o_class(c.manager, handle), "0x369f1c0", i);
  }
  std::fprintf(stderr, "%d cases\n", n);
  return k.report();
}
