// Oracle test of the HeroStateSwing activation vf10 0x1328370 (port/state/swing_proc.cpp SwingProcActivate):
// the original from Spider-Man2.exe with GetHeroPointerCache 0xf230a0 returning a fixed cache, the subscription
// 0x29b9ef0 a no-op, the entity lookup 0x28a8970 unresolved (the phase clock is game time) and the actor handle
// 0x29ba730 reimplemented (the shared oracle stubs it), against the port on random processors, actors, game times
// and select states. Compares the processor (0x2f0 bytes) and the select globals 0xb24b668 / 0xb24b670 byte for
// byte. Needs the game files.
// Usage: state_swing_activate_oracle <recordings> <test set> [cases]
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/state_swing_proc.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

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
};

constexpr uint64_t kCache = 0x7f12345678f0ull;
MSABI uint64_t s_cache(void*) { return kCache; }
MSABI void s_subscribe() {}
MSABI void* s_lookup(void*) { return nullptr; }
// 0x29ba730 as in the exe (the shared oracle stubs it): the handle (gen & 0x7ff) << 20 | (slot & 0xfffff) of the
// actor at proc +0x10.
uint32_t ActorHandle(const uint8_t* actor) {
  uint16_t gen;
  uint32_t slot;
  std::memcpy(&gen, actor + 8, 2);
  std::memcpy(&slot, actor + 0xc, 4);
  return ((gen & 0x7ffu) << 20) | (slot & 0xfffffu);
}
MSABI uint32_t* s_actorid(const uint8_t* proc, uint32_t* out) {
  const uint8_t* actor;
  std::memcpy(&actor, proc + 0x10, 8);
  *out = ActorHandle(actor);
  return out;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int cases = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"state_swing_activate_oracle"};
  Rng r(1);

  o.exe.patch_jump(0xf230a0, (const void*)&s_cache);
  o.exe.patch_jump(0x29b9ef0, (const void*)&s_subscribe);
  o.exe.patch_jump(0x28a8970, (const void*)&s_lookup);
  o.exe.patch_jump(0x29ba730, (const void*)&s_actorid);
  auto o_activate = o.fn<MSABI void (*)(void*)>(0x1328370);
  double& gameTime = o.exe.ref<double>(0xc10e6e0);
  double& gameTime2 = o.exe.ref<double>(0xc10e6f8);
  uint32_t& selFrame = o.exe.ref<uint32_t>(0xb24b668);
  uint32_t* selPick = &o.exe.ref<uint32_t>(0xb24b670);

  alignas(16) uint8_t actor[0x10];
  alignas(16) uint8_t orig[sizeof(anim::SwingAnimProc)];
  anim::SwingAnimProc port;
  int fresh = 0;
  for (int i = 0; i < cases; ++i) {
    for (size_t j = 0; j < sizeof actor; j += 8) {
      const uint64_t v = r.next();
      std::memcpy(actor + j, &v, 8);
    }
    for (size_t j = 0; j < sizeof orig; j += 8) {
      const uint64_t v = r.next();
      std::memcpy(orig + j, &v, 8);
    }
    const uint64_t actorAddr = reinterpret_cast<uint64_t>(actor);
    std::memcpy(orig + 0x10, &actorAddr, 8);
    std::memcpy(&port, orig, sizeof orig);

    anim::SwingAnimSelectState sel{};
    sel.frame = r.chance(50) ? 0 : uint32_t(r.next());
    fresh += sel.frame == 0;
    for (uint32_t& v : sel.lastPick) v = uint32_t(r.next());
    selFrame = sel.frame;
    std::memcpy(selPick, sel.lastPick, sizeof sel.lastPick);
    gameTime = double(int64_t(r.next() % 2000000)) * 1e-3;
    gameTime2 = double(int64_t(r.next() % 2000000)) * 1e-3;

    o_activate(orig);

    anim::SwingAnimIn in{};
    in.gameTime = gameTime;
    in.gameTime2 = gameTime2;
    in.phaseActor = false;
    SwingProcActivate(port, kCache, ActorHandle(actor), in, sel);

    k.eq_bytes({reinterpret_cast<const uint8_t*>(&port), sizeof port}, {orig, sizeof orig}, "processor", i);
    k.eq_u32(sel.frame, selFrame, "select frame", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(sel.lastPick), sizeof sel.lastPick},
               {reinterpret_cast<const uint8_t*>(selPick), sizeof sel.lastPick}, "select last pick", i);
  }
  std::fprintf(stderr, "%d cases, %d with a fresh select counter\n", cases, fresh);
  return k.report();
}
