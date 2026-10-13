// SAAMFixedDistance (ClassInfo 0xb87de70), an anchor modifier component of SyncedAnimManagerGame: Init 0x16eb460, enable 0x16eb400 and Solve 0x16eb600.
// Every float operation follows the disassembly's operand order (sf: one strict instruction each; compares as the compare's jump takes a NaN).
#include "msm2/synced_anim.h"

namespace msm2::syncanim {
namespace {

template <class T> T Ld(const uint8_t* p) {
  T v;
  __builtin_memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void St(uint8_t* p, T v) { __builtin_memcpy(p, &v, sizeof v); }

// 0x29ba730(mod): the participant id of the entity record at mod +0x10.
uint32_t OwnerId(const uint8_t* mod) { return EntityView{Ld<const uint8_t*>(mod + kFixedDistanceEntity)}.ParticipantId(); }

}  // namespace

void FixedDistanceCreate(uint8_t* mod, const float* prius, SyncedEnv& env) {
  St<uint32_t>(mod + kModifierStart, Ld<uint32_t>(reinterpret_cast<const uint8_t*>(prius)));
  St<uint32_t>(mod + kFixedDistanceEnd, Ld<uint32_t>(reinterpret_cast<const uint8_t*>(prius) + 4));
  // The entity's component of a class: its table (+0x80) when the selector ushort at +0x88 is nonzero, else its list (+0x58).
  const uint8_t* const ent = Ld<const uint8_t*>(mod + kFixedDistanceEntity);
  const bool table = Ld<uint16_t>(ent + 0x88) != 0;
  const auto handleOf = [&](uint32_t cls) -> uint32_t {
    const uint8_t* const c = static_cast<const uint8_t*>(table ? env.ComponentFromTable(ent + 0x80, cls) : env.ComponentFromList(ent + 0x58, cls));
    return c != nullptr ? Ld<uint32_t>(c + 0x1c) : 0u;
  };
  St<uint32_t>(mod + kModifierManager, handleOf(kSyncedManagerBase));
  St<uint32_t>(mod + kModifierAnim, handleOf(kSyncedAnimComponent));
  mod[kModifierFlags] &= 0xfc;
  St<uint32_t>(mod + kFixedDistanceVertical, Ld<uint32_t>(reinterpret_cast<const uint8_t*>(prius) + 0xc));
  mod[kModifierFlags] &= 0xfd;
  St<uint32_t>(mod + kFixedDistanceHorizontal, Ld<uint32_t>(reinterpret_cast<const uint8_t*>(prius) + 8));
  St<float>(mod + kFixedDistanceHorizontalScale, -1.0f);
  St<float>(mod + kFixedDistanceVerticalScale, -1.0f);
}

bool FixedDistanceUpdate(uint8_t* mod, float, SyncedEnv& env) {
  mod[kModifierFlags] &= 0xfd;
  void* const manager = env.Resolve(reinterpret_cast<const uint32_t*>(mod + kModifierManager));
  void* const anim = env.Resolve(reinterpret_cast<const uint32_t*>(mod + kModifierAnim));
  if (manager == nullptr || anim == nullptr) return false;
  const float t = env.LayerTime(anim, 0);
  if (!(t >= Ld<float>(mod + kModifierStart))) return true;  // before the window (or a NaN time)
  const uint8_t flags = mod[kModifierFlags];
  if ((flags & 1) != 0) {
    const float end = Ld<float>(mod + kFixedDistanceEnd);
    if (end >= 0.0f && t >= end) return false;  // an initialised component past its end
  }
  mod[kModifierFlags] = flags | 2;
  FixedDistanceEnable(mod, *static_cast<SyncedAnimManager*>(manager));
  return true;
}

bool FixedDistanceInit(uint8_t* mod, SyncedAnimManager& m, SyncedEnv& env) {
  Participant* const rec = FindParticipant(m, int(OwnerId(mod)));
  void* const comp = rec != nullptr ? env.Resolve(&rec->handle) : nullptr;
  if (comp == nullptr) return false;
  const float t0 = env.LayerTime(comp, 0);
  float end = Ld<float>(mod + kFixedDistanceEnd);
  if (!(end >= 0.0f)) end = env.LayerDuration(comp, 0);
  alignas(16) uint8_t block[0x78];
  env.RootDelta(comp, block, t0, end);
  const sf zero = 0.0f, small = 0.01f, one = 1.0f;
  const float vertical = Ld<float>(mod + kFixedDistanceVertical);
  if (vertical >= 0.0f) {
    const sf y = Ld<float>(block + 0x18);
    if (!(fabs_bits(y) > small)) St<float>(mod + kFixedDistanceVertical, -1.0f);
    else St<float>(mod + kFixedDistanceVerticalScale, float(sf(vertical) / y));
  }
  const float horizontal = Ld<float>(mod + kFixedDistanceHorizontal);
  if (horizontal >= 0.0f) {
    const sf x = Ld<float>(block + 0x14), z = Ld<float>(block + 0x1c);
    const sf big = fmax_sse(fabs_bits(x), fabs_bits(z));
    const sf inv = one / big;
    const sf zz = inv * z, xx = inv * x;
    const sf s = sqrt_ss(zz * zz + xx * xx);
    const sf len = zero < big ? s * big : zero;
    if (!(len > small)) St<float>(mod + kFixedDistanceHorizontal, -1.0f);
    else St<float>(mod + kFixedDistanceHorizontalScale, float(sf(horizontal) / len));
  }
  return true;
}

void FixedDistanceEnable(uint8_t* mod, SyncedAnimManager& m) {
  const Participant* const rec = FindParticipant(m, int(OwnerId(mod)));
  if (rec != nullptr && (rec->flags & 8) != 0) {
    m.kindOverride = 0;
    mod[kModifierFlags] |= 2;
  } else {
    mod[kModifierFlags] &= 0xfd;
  }
}

Mat4 FixedDistanceSolve(const uint8_t* mod, const SyncedAnimManager& m, const Mat4& anchor, const uint8_t* owner) {
  Mat4 out = anchor;
  if ((mod[kModifierFlags] & 2) == 0) return out;
  const Participant* const rec = FindParticipant(const_cast<SyncedAnimManager&>(m), int(OwnerId(mod)));
  if (rec == nullptr) return out;  // the exe dereferences the null record
  const sf zero = 0.0f, one = 1.0f;
  const sf tx = Ld<float>(owner + 0x54c), ty = Ld<float>(owner + 0x550), tz = Ld<float>(owner + 0x554);
  const sf hScale = Ld<float>(mod + kFixedDistanceHorizontalScale), vScale = Ld<float>(mod + kFixedDistanceVerticalScale);
  const bool hAxis = !(zero > Ld<float>(mod + kFixedDistanceHorizontal)), vAxis = !(zero > Ld<float>(mod + kFixedDistanceVertical));
  const sf x = hAxis ? tx * hScale : tx, z = hAxis ? tz * hScale : tz, y = vAxis ? ty * vScale : ty;
  // The owner object's frame: its rows divided by the scale components (+0x70 .. +0x78, a non-positive one gives 0).
  const uint8_t* const obj = Ld<const uint8_t*>(Ld<const uint8_t*>(mod + kFixedDistanceEntity));
  sf m00, m01, m02, m10, m11, m12, m20, m21, m22;
  if (obj != nullptr) {
    const sf s2 = Ld<float>(obj + 0x78), s1 = Ld<float>(obj + 0x74), s0 = Ld<float>(obj + 0x70);
    const sf i2 = s2 > zero ? one / s2 : zero, i1 = s1 > zero ? one / s1 : zero, i0 = s0 > zero ? one / s0 : zero;
    m10 = i1 * Ld<float>(obj + 0x10), m11 = i1 * Ld<float>(obj + 0x14), m12 = i1 * Ld<float>(obj + 0x18);
    m20 = i2 * Ld<float>(obj + 0x20), m21 = i2 * Ld<float>(obj + 0x24), m22 = i2 * Ld<float>(obj + 0x28);
    m01 = i0 * Ld<float>(obj + 4), m02 = i0 * Ld<float>(obj + 8), m00 = i0 * Ld<float>(obj);
  } else {
    m00 = 1.0f, m01 = 0.0f, m02 = 0.0f, m10 = 0.0f, m11 = 1.0f, m12 = 0.0f, m20 = 0.0f, m21 = 0.0f, m22 = 1.0f;
  }
  const sf lx = rec->locator2.r[3].x, ly = rec->locator2.r[3].y, lz = rec->locator2.r[3].z;
  out.r[3].x = float((m10 * y + m00 * x) + (m20 * z + lx));
  out.r[3].y = float((m21 * z + m01 * x) + (m11 * y + ly));
  out.r[3].z = float((m22 * z + m02 * x) + (m12 * y + lz));
  out.r[3].w = 1.0f;
  return out;
}

}  // namespace msm2::syncanim
