// 0x129a0f0 (msm2/state_web_yank_flyback_mod.h) from the disassembly. The float arithmetic is strict (sf), in the operand order of the code.
#include "msm2/state_web_yank_flyback_mod.h"

#include <cstring>

#include "msm2/math.h"

namespace msm2::state {

namespace {
constexpr uint32_t kForcedTargetClass = 0xb23fe80, kFlybackModClass = 0xb2624b0, kPerkClass = 0xb6b9cf0;
template <class T> T ld(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
template <class T> void st(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
}  // namespace

void FlybackModFromSpin(const AndThrowProc& p, FlybackModEnv& env) {
  const uint8_t* actor = env.Entity(ld<uint32_t>(p.b, 0x308));
  if (!actor) return;
  if (const uint8_t* forced = env.FindComp(actor, kForcedTargetClass); forced && forced[0x4d] == 0) return;
  const uint8_t* cfg = env.HeroConfig(p);
  const uint32_t n = ld<uint32_t>(cfg, 0xd38);
  if (n == 0) return;
  const uint32_t spins = ld<uint32_t>(p.b, 0x38c);
  uint32_t before = spins != 0 ? spins - 1 : 0;  // test ebp / cmovne: the entry of the spin before, 0 for none
  if (before >= n) before = n - 1;
  const uint32_t now = spins < n ? spins : n - 1;
  const uint8_t* a = env.SpinEntry(cfg, before);
  const uint8_t* b = env.SpinEntry(cfg, now);
  const sf k = ld<float>(p.b, 0x390);
  const sf throwMul = (sf(ld<float>(b, 0xc)) - sf(ld<float>(a, 0xc))) * k + sf(ld<float>(a, 0xc));
  const sf kinetic = (sf(ld<float>(b, 0x10)) - sf(ld<float>(a, 0x10))) * k + sf(ld<float>(a, 0x10));
  if (const uint8_t* old = env.FindComp(actor, kFlybackModClass)) env.Destroy(old);
  uint8_t* mod = env.AddComponent(actor, kFlybackModClass);
  st<float>(mod, 0x4c, float(throwMul));
  st<float>(mod, 0x48, float(kinetic));
  if (p.b[0x39d] & 2) {
    const uint8_t* hero = ld<const uint8_t*>(p.b, 0x10);
    if (const uint8_t* perk = env.FindComp(hero, kPerkClass)) st<float>(mod, 0x50, env.PerkValue(perk));
  }
}

}  // namespace msm2::state
