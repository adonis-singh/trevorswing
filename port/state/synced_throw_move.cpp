// HeroStateSyncedThrowLocal OnEnter 0x12776b0 and its message handlers from the disassembly (msm2/state_synced_throw_move.h).
#include <cstring>

#include "msm2/state_synced_throw_move.h"

namespace msm2::state {

namespace {
template <class T> T ld(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
template <class T> void st(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
}  // namespace

void StlOnEnter(SyncedThrowLocal& l, const uint8_t* data, const StlHandlerKeys& keys, SyncedThrowMoveEnv& env) {
  env.EnterDriverBase(data);
  st<uint32_t>(l.b, kStlTarget, env.HandleId(data + kStdHandle));
  st<uint32_t>(l.b, kStlKind, ld<uint32_t>(data, kStdKind));
  const Vec3 facing = env.ActorFacing();
  const uint32_t target = ld<uint32_t>(l.b, kStlTarget);
  Vec3 d = facing;
  if (const uint64_t e = env.Entity(target)) {
    const Vec3 pos = env.ActorPosition();
    const Vec3 p2 = env.EntityPosition(e);
    d = {float(sf(p2.x) - sf(pos.x)), float(sf(p2.y) - sf(pos.y)), float(sf(p2.z) - sf(pos.z))};
  }
  // The direction: the horizontal pull normalised with the scale-by-max norm over |z| and |x| only (y is not in the max and is
  // zeroed); a non-positive or unordered scale keeps the actor's facing as it is.
  sf outX(facing.x), outY(facing.y), outZ(facing.z);
  const sf big = fmax_sse(fmax_sse(sf(0.0f), fabs_bits(sf(d.z))), fabs_bits(sf(d.x)));
  if (sf(0.0f) < big) {
    const sf inv = sf(1.0f) / big;
    const sf x1 = inv * sf(d.x), y1 = inv * sf(0.0f), z1 = inv * sf(d.z);
    const sf len = sqrt_ss(y1 * y1 + x1 * x1 + z1 * z1);
    const sf inv2 = sf(1.0f) / len;
    outX = inv2 * x1, outZ = inv2 * z1, outY = inv2 * y1;
  }
  const Vec3 dir{float(outX), float(outY), float(outZ)};
  if (!env.CameraBusy()) {
    const uint32_t kind = ld<uint32_t>(l.b, kStlKind);
    env.CameraThrow(dir, target, kind == 0x26 ? 1 : kind == 0x37 ? 2 : kind == 0x5b ? 3 : 1);
  }
  env.Call104a980();
  env.LockEntity(env.Entity(target));
  env.CacheSetBit();
  env.CacheSetByte();
  for (int i = 0; i < 4; i++) env.RegisterHandler(kStlHandlerRva[i], keys.key[i]);
}

void StlHandlerDodgeStart(SyncedThrowLocal& l, SyncedThrowMoveEnv& env) {
  if (ld<uint32_t>(l.b, kStlKind) == 0x37) env.DodgeStart();
}

void StlHandlerDodgeContinue(SyncedThrowLocal&, SyncedThrowMoveEnv& env) { env.DodgeContinue(); }

void StlHandlerCameraOn(SyncedThrowLocal& l, SyncedThrowMoveEnv& env) {
  if (l.b[kStlCamera]) return;
  env.CacheVf50();
  l.b[kStlCamera] = 1;
}

void StlHandlerCameraOff(SyncedThrowLocal& l, SyncedThrowMoveEnv& env) {
  if (!l.b[kStlCamera]) return;
  env.CacheVf58();
  l.b[kStlCamera] = 0;
}

}  // namespace msm2::state
