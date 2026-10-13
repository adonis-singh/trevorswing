// Stage 1 (0x10d99a0): the hero's frame for the pipeline (docs/re/ranged-target.md). The HeroPointerCache at processor +0x48 is read as raw memory (its fields
// are opaque ids for the engine calls); every engine call is the original's in its order. Flag bytes +0x9fd8 .. +0x9fda are rebuilt bit by bit exactly as the
// original's read-modify-write sequences do.
#include "msm2/ranged_target.h"
#include "internal.h"

namespace msm2::rt {
namespace {
using detail::Abs;
using detail::C;

// ClassInfo RVAs the state checks use (the images of 0x14b25a3d0, 0x14b248790, 0x14b24be40).
constexpr uint32_t kStateClassA = 0xb25a3d0, kStateClassB = 0xb248790, kStateClassC = 0xb24be40, kBiasClass = 0xb1f6600;
// The eight targeting abilities (dword table at 0x14542e088; HeroAbilityLock ids, enum 0x41032d7a): kShoot, kAimMode, kWebStrike, kTraversalStrike, kWebYankBot,
// kWebYankEnviro, kWebThrowObject, kSlottedAbilities.
constexpr uint32_t kTargetingAbilities[8] = {0x13, 0x26, 0x2f, 0x30, 0x31, 0x33, 0x34, 0x42};

// Entity_WorldBounds' arithmetic over the transform block: the local point (+0x40) through the matrix, the radius from the scale (+0x70 .. +0x78) times +0x4c.
}  // namespace

Vec4 ActorBounds(const uint8_t* x) {
  if (!x) return {0.0f, FloatFromBits(0xc9800000), 0.0f, 0.0f};
  const sf l1 = rdf(x, 0x44), l0 = rdf(x, 0x40), l2 = rdf(x, 0x48);
  const sf by = ((l1 * rdf(x, 0x14)) + (l0 * rdf(x, 0x4))) + (l2 * rdf(x, 0x24)) + rdf(x, 0x34);
  const sf bz = ((l1 * rdf(x, 0x18)) + (l0 * rdf(x, 0x8))) + (l2 * rdf(x, 0x28)) + rdf(x, 0x38);
  const sf bx = ((l1 * rdf(x, 0x10)) + (l0 * rdf(x, 0x0))) + (l2 * rdf(x, 0x20)) + rdf(x, 0x30);
  const sf m = fmax_sse(fmax_sse(Abs(rdf(x, 0x78)), Abs(rdf(x, 0x74))), Abs(rdf(x, 0x70)));
  return {float(bx), float(by), float(bz), float(m * rdf(x, 0x4c))};
}

void GatherHero(uint8_t* p, Engine& e) {
  const uint8_t* cache = rd<const uint8_t*>(p, 0x48);
  const auto field = [&](size_t o) { return rd<uint64_t>(cache, o); };
  const uint64_t input = field(0x1a8), transition = field(0xb8), movers = field(0xf0), macro = field(0xa8), mover = field(0xf8), aim = field(0x128),
                 camera = field(0x108), queries = field(0x78), source = field(0x80), classified = field(0x148);

  const uint8_t* user = source ? e.UserConfigOf(source) : nullptr;
  if (!user) user = e.DefaultUserConfig();
  const uint64_t state = e.CurrentState(transition);
  const uint64_t aimSet = e.AimSet(aim);
  const uint64_t locks = e.AbilityLockOf(transition);
  const uint32_t count = e.HeroQueryCount(queries);

  // bit 3 of +0x9fda: the pipeline runs unless the hero has two queries or more and all eight targeting abilities are locked
  bool runs = true;
  if (count > 1) {
    p[0x9fda] &= 0xf7;
    runs = false;
    for (int i = 0; i < 8; ++i)
      if (!e.AbilityLocked(locks, kTargetingAbilities[i])) {
        runs = true;
        break;
      }
  }
  if (runs) p[0x9fda] |= 8;
  if (!(p[0x9fda] & 8)) return;

  p[0x9fd8] = uint8_t((p[0x9fd8] & 0x7f) | (e.CameraFlag(camera) << 7));
  wrf(p, 0x9f60, sf(e.CameraFloat(camera)));
  std::memcpy(p + 0x9f00, e.CameraMatrix(camera), 0x40);
  // the camera's rotation: the matrix columns as rows
  const Quat q = MatToQuat({rdf(p, 0x9f00).v, rdf(p, 0x9f10).v, rdf(p, 0x9f20).v}, {rdf(p, 0x9f04).v, rdf(p, 0x9f14).v, rdf(p, 0x9f24).v},
                           {rdf(p, 0x9f08).v, rdf(p, 0x9f18).v, rdf(p, 0x9f28).v});
  wr<Quat>(p, 0x9f40, q);
  wrf(p, 0x9f50, sf(NegElev(rd<Vec3>(p, 0x9f20))));

  // the camera's forward in XZ, normalised when it has a length
  sf z = rdf(p, 0x9f28), x = rdf(p, 0x9f20);
  const sf m = fmax_sse(fmax_sse(Abs(z), sf(0.0f)), Abs(x));
  if (m > sf(0.0f)) {
    const sf inv = C(0x3f800000) / m;
    z = inv * z, x = inv * x;
    const sf len = sqrt_ss(z * z + x * x);
    const sf k = C(0x3f800000) / len;
    x = k * x, z = k * z;
  }
  wrf(p, 0x9f54, x), wrf(p, 0x9f58, sf(0.0f)), wrf(p, 0x9f5c, z);
  wr<double>(p, 0x9fb8, e.GameClock());

  const uint64_t hero = rd<uint64_t>(p, 0x10);
  const uint8_t* xf = e.ActorTransform(hero);
  std::memcpy(p + 0x9ec0, xf ? xf : e.DefaultTransform(), 0x40);
  const Vec4 bounds = ActorBounds(xf);
  wr<float>(p, 0x9f64, bounds.x), wr<float>(p, 0x9f68, bounds.y), wr<float>(p, 0x9f6c, bounds.z);

  p[0x9fd8] = uint8_t((p[0x9fd8] & ~2) | (e.MacroBits(macro, 0x10000) << 1));
  bool bit0 = e.MacroBits(macro, 0x4000);
  if (!bit0) bit0 = state && e.StateIsA(state, kStateClassA);
  p[0x9fd8] = uint8_t((p[0x9fd8] & ~1) | bit0);
  p[0x9fd8] = uint8_t((p[0x9fd8] & ~4) | (e.MacroBits(macro, 0x80000) << 2));
  p[0x9fd8] = uint8_t((p[0x9fd8] & ~8) | (e.MacroBits(macro, 0x100000) << 3));
  p[0x9fd8] = uint8_t((p[0x9fd8] & ~0x10) | (e.MacroBits(macro, 0x1000) << 4));

  // the point ahead of the hero along its up row (+0x9ed0) and, scaled by 1.75 unless bit 2, along it again
  const sf k = C(0x3f400000);
  const sf px = rdf(p, 0x9ef0), py = rdf(p, 0x9ef4), pz = rdf(p, 0x9ef8), ux = rdf(p, 0x9ed0);
  wrf(p, 0x9f70, (ux * k) + px), wrf(p, 0x9f74, (k * rdf(p, 0x9ed4)) + py), wrf(p, 0x9f78, (k * rdf(p, 0x9ed8)) + pz);
  const sf scale = (p[0x9fd8] & 4) == 0 ? C(0x3fe00000) : C(0x3f800000);
  wrf(p, 0x9f7c, (ux * scale) + px), wrf(p, 0x9f80, (scale * rdf(p, 0x9ed4)) + py), wrf(p, 0x9f84, (scale * rdf(p, 0x9ed8)) + pz);

  if (state && e.StateIsA(state, kStateClassB) && e.StateTime(state) >= C(0x3e800000))
    p[0x9fd8] |= 0x20;
  else
    p[0x9fd8] &= 0xdf;
  const uint8_t bit6 = state && e.StateIsA(state, kStateClassC) ? 0x40 : 0;
  p[0x9fd8] = uint8_t((p[0x9fd8] & 0xbf) | bit6);
  wr<const uint8_t*>(p, off::kSelection, user + 0xd0);

  // the mover: below the ground plane (+0x6dc < 0) while not in the modes of bits 2 / 3
  const uint8_t grounded = sf(0.0f) > sf(__builtin_bit_cast(float, e.ComponentWord(mover, 0x6dc))) && !(p[0x9fd8] & 0xc) ? 2 : 0;
  p[0x9fd9] = uint8_t((p[0x9fd9] & 0xfd) | grounded);
  wr<uint32_t>(p, 0x9f98, e.ComponentWord(mover, 0x6e0));
  p[0x9fd9] = uint8_t((p[0x9fd9] & 0xfb) | (e.TransitionFlag(transition) << 2));
  p[0x9fd9] = uint8_t((p[0x9fd9] & ~8) | (e.MacroBits(macro, 0x1000000) << 3));
  p[0x9fd9] = uint8_t((p[0x9fd9] & ~0x10) | ((e.AbilityLocked(locks, 0x33) & 1) << 4));
  p[0x9fd9] = uint8_t((p[0x9fd9] & ~0x20) | ((e.AbilityLocked(locks, 0x34) & 1) << 5));
  p[0x9fd9] = uint8_t((p[0x9fd9] & ~0x40) | ((e.AbilityLocked(locks, 0x30) & 1) << 6));
  wr<uint32_t>(p, 0x9fa4, e.InputProbe(input, false));
  wr<uint32_t>(p, 0x9fa0, e.InputProbe(input, true));
  Vec3 velocity;
  const float speed = e.MoverVelocity(movers, &velocity);
  wr<Vec3>(p, 0x9f88, velocity);
  wr<float>(p, 0x9f94, speed);
  p[0x9fd9] = uint8_t((p[0x9fd9] & 0x7f) | (e.IgnoreViewCollision() << 7));

  const uint32_t mode = e.ComponentWord(aim, 0x68);
  p[0x9fda] = uint8_t((p[0x9fda] & 0xfe) | ((mode - 1) <= 1));
  const uint8_t kind = uint8_t(e.ComponentWord(classified, 0x48));
  p[0x9fda] = uint8_t((p[0x9fda] & 0xfd) | (kind == 3 ? 2 : 0));
  p[0x9fda] = uint8_t((p[0x9fda] & 0xfb) | (kind == 2 ? 4 : 0));
  wr<uint64_t>(p, 0x9fd0, e.AimCurrent(aim));
  wr<uint64_t>(p, 0x9fc8, aimSet + ((p[0x9fda] & 2) ? 0xe8 : 0xd0));
  wr<uint32_t>(p, 0x9fc0, count);

  uint32_t handle = 0;  // the aim manager's first target when it has no ranged-bias component
  if (const uint64_t actor = e.AimActor(aim))
    if (!e.FindComponent(actor, kBiasClass)) handle = e.ActorHandle(actor);
  wr<uint32_t>(p, 0x9f9c, handle);
  wr<uint64_t>(p, 0x9eb8, reinterpret_cast<uint64_t>(e.CameraObject(e.CameraId(camera))));
  p[0x9fd9] = uint8_t((p[0x9fd9] & 0xfe) | (e.ActorActive(hero) ? 1 : 0));
  const PoseEntry entry = e.TableEntry40();
  wr<uint64_t>(p, 0x9fa8, entry.a), wr<uint32_t>(p, 0x9fb0, entry.b), wr<float>(p, 0x9fb4, bounds.w);
}
}  // namespace msm2::rt
