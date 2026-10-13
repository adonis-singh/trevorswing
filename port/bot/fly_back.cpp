// BotReactFlyBackNodeDef's executor 0x4b30c0 with BotStateFlung's params 0x832d70 and the continue test 0x4b1b70 (msm2/bot_react.h;
// docs/re/enemy-react.md "Round twenty-one"). Read from the disassembly; the comparisons keep the exe's side for an unordered value.
#include <cmath>
#include <cstring>

#include "msm2/bot_react.h"
#include "msm2/math.h"

namespace msm2::bot {
namespace {
template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
float Bits(uint32_t b) {
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}
uint32_t BitsOf(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return b;
}
float Abs(float a) { return Bits(BitsOf(a) & 0x7fffffffu); }
float Neg(float a) { return Bits(BitsOf(a) ^ 0x80000000u); }
float Mx(float a, float b) { return a > b ? a : b; }  // vmaxss a, b
float Mn(float a, float b) { return a < b ? a : b; }  // vminss a, b
bool Zero(float v) { return !(v < 0.0f || v > 0.0f); }  // vucomiss / jne: an unordered value counts as zero
bool Zero3(const float v[3]) { return Zero(v[0]) && Zero(v[1]) && Zero(v[2]); }

const float kRad = Bits(0x3c8efa35), kDeg = Bits(0x42652ee0), kTiny = Bits(0x26901d7d);  // .rdata 0x52f850c, 0x530c2a0, 0x52f8500 (1e-15)

// min + (max - min) u, u = float(Xorshift128 >> 8) * 0x33800001 (0x38b4f0).
float Draw(FlyBackEnv& env, float lo, float hi) {
  const float u = float(env.Xorshift() >> 8) * Bits(0x33800001);
  return u * (hi - lo) + lo;
}
// The guarded ground plane length: m the larger of |x| and |z|, sqrt((x / m)^2 + (z / m)^2) * m, 0 unless 0 < m.
float LenXZ(float x, float z) {
  const float m = Mx(Abs(x), Abs(z));
  const float s = 1.0f / m;
  const float a = s * z, b = s * x;
  const float r = std::sqrt(b * b + a * a) * m;
  return 0.0f < m ? r : 0.0f;
}
// The guarded length (0x4b4408, 0x4b46ad).
float Len3(const float v[3]) {
  const float m = Mx(Abs(v[0]), Mx(Abs(v[2]), Abs(v[1])));
  const float s = 1.0f / m;
  const float c = s * v[2], b = s * v[1], a = s * v[0];
  const float r = std::sqrt((a * a + b * b) + c * c) * m;
  return 0.0f < m ? r : 0.0f;
}
// (x, y, z) at length L; (L, 0, 0) for a vector shorter than 1e-15 squared (the inline idiom and 0x4c18f0).
void SetLen(float out[3], float x, float y, float z, float L) {
  const float q = (x * x + y * y) + z * z;
  const float k = L / std::sqrt(q);
  const bool tiny = q < kTiny;
  out[0] = tiny ? L : x * k;
  out[1] = tiny ? 0.0f : k * y;
  out[2] = tiny ? 0.0f : k * z;
}
// A lerp factor of n between lo and hi (0x4b3ba1, 0x4b4129): clamped; for a span under 1e-4, 0 below lo, 1 above, 0.5 at it.
float Factor(float n, float lo, float hi) {
  const float span = hi - lo;
  if (Abs(span) > Bits(0x38d1b717)) return Mn(Mx((n - lo) / span, 0.0f), 1.0f);
  if (!(n >= lo)) return 0.0f;
  return lo < n ? 1.0f : 0.5f;
}
// OutgoingSpeed lerped to OutgoingSpeedMax (when that is not negative) by the kinetic multiplier.
float Lerped(const uint8_t* data, float kinetic) {
  float v = Get<float>(data, 0x28);
  const float hi = Get<float>(data, 0x2c);
  if (hi >= 0.0f) v = (hi - v) * kinetic + v;
  return v;
}
// The damager's ability (its component) scales the speed for a move with def flag bit 11.
float AbilityScaled(float v, const uint8_t* component, const uint8_t* move, FlyBackEnv& env) {
  if (!component || !move || !((Get<uint32_t>(move, 0xd0) >> 11) & 1)) return v;
  v = v * env.AbilityScale(component);
  env.Note(FlyBackEnv::kAbilityUsed);
  return v;
}
// The rotation axis of a pitch: (v.z, 0, -v.x) normalized in the plane; zOrder: which |component| the last vmaxss takes first.
void PitchAxis(float axis[3], const float v[3], bool zFirst) {
  const float ax = v[2], az = Neg(v[0]);
  const float mz = Mx(Abs(az), 0.0f);
  const float m = zFirst ? Mx(Abs(ax), mz) : Mx(mz, Abs(ax));
  axis[1] = 0.0f;
  if (m > 0.0f) {
    const float s = 1.0f / m;
    const float z = az * s, x = ax * s;
    const float inv = 1.0f / std::sqrt(x * x + z * z);
    axis[0] = x * inv, axis[2] = z * inv;
  } else {
    axis[0] = ax, axis[2] = az;
  }
}
void Pitched(float v[3], const float axis[3], float angle) {
  const Vec3 r = Rotate(Vec3{v[0], v[1], v[2]}, AxisAngle(Vec3{axis[0], axis[1], axis[2]}, angle));
  v[0] = r.x, v[1] = r.y, v[2] = r.z;
}
// The flight's reach on level ground: twice the ground speed times the time to the top (0.25 s for a launch that does not rise).
float Reach(const float v[3], float gravity) {
  const float top = v[1] > 0.0f && !(gravity >= 0.0f) ? Neg(v[1] / gravity) : 0.25f;
  const float h = LenXZ(v[0], v[2]) * top;
  return h + h;
}
}  // namespace

void FlungParamsInit(uint8_t* p) {
  // 0x3674cd0
  Put<uint32_t>(p, 0, 0);
  Put<uint64_t>(p, 0x11, 0);
  Put<uint32_t>(p, 0x19, 0);
  Put<uint16_t>(p, 0x21, 0);
  Put<uint64_t>(p, 5, 0);
  Put<uint32_t>(p, 0xd, 0);
  // 0x832d70
  Put<uint64_t>(p, 0x24, 0);
  Put<uint64_t>(p, 0x30, 0);
  Put<uint32_t>(p, 0, wam::Crc32Name("BotStateFlung"));
  p[4] = 0xa0;
  p[0x9d] |= 1;
  Put<uint64_t>(p, 0x38, 0);
  Put<uint32_t>(p, 0x40, 0);
  Put<uint32_t>(p, 0x2c, 0);
  p[0x44] = 0;
  Put<uint64_t>(p, 0x48, 0);
  Put<uint32_t>(p, 0x50, 0);
  Put<uint64_t>(p, 0x60, 0);
  Put<uint64_t>(p, 0x68, 0);
  Put<uint32_t>(p, 0x74, 0);
  Put<uint64_t>(p, 0x88, 0);
  Put<uint64_t>(p, 0x90, 0);
  Put<uint32_t>(p, 0x98, 0);
  Put<uint32_t>(p, 0x84, 0);
  Put<uint32_t>(p, 0x70, 0);
  Put<uint64_t>(p, 0x54, 0x411ccccd);  // gravity 9.8, drag 0
  Put<uint32_t>(p, 0x5c, 0xbf800000);
  Put<uint32_t>(p, 0x78, 0xac0b39e9);
  Put<uint32_t>(p, 0x80, 0xe7ef5a86);
  Put<uint32_t>(p, 0x7c, 0x9835014c);
  p[0x9c] = 0x92;
}

bool FlyBackContinues(const uint8_t* slot, uint64_t plug, const uint8_t* syncedState) {
  if (!syncedState) return false;
  if (slot[0x2dc] && Get<uint64_t>(slot, 0x2d0) == plug) return true;
  return (syncedState[0xed] & 6) == 6;
}

void FlyBack(uint8_t* bh, const uint8_t* slot, uint32_t hit, const uint8_t* node, uint32_t nodeCls, uint32_t phase, FlyBackEnv& env) {
  const bool continues = FlyBackContinues(slot, Get<uint64_t>(node, 0x88), env.SyncedState());
  const uint32_t damagerHandle = Get<uint32_t>(slot, 0x298);
  float vel[3] = {0.0f, 0.0f, 0.0f};
  const uint8_t* damager = env.Damager(slot);
  const uint8_t* mover = env.Mover();
  const uint8_t* move = env.Move(Get<uint32_t>(slot, 0x29c));
  uint8_t p[kFlungParamsSize];
  env.ParamsInit(p);
  const uint8_t* hitReact = env.HitReactData();
  uint32_t repeat = 0;
  if (Get<uint32_t>(bh, 0x3d0) != 0 && Get<uint32_t>(bh, 0x3d0) == Get<uint32_t>(slot, 0x1cc)) repeat = Get<uint32_t>(bh, 0x3cc) + 1;
  float gravity = Bits(0xc11ccccd), drag = -0.5f;  // -9.8
  float restoreDefault = 1.0f, distance = -1.0f;
  // The mover's clock (+0x6dc: seconds on the ground, below 0 in the air; round twenty-four): on the ground for more than 0.1 s, or unordered.
  const bool grounded = !(Bits(0x3dcccccd) >= Get<float>(mover, 0x6dc));
  uint8_t dragToY = 0;

  // The kinetic multiplier: the bot's component 0xb2624b0 (+0x48, and +0x4c for the params) times the packet's KineticMultiplier when that member is set.
  float kineticA = 1.0f, kineticB = 1.0f;
  bool hasKinetic = false;
  if (const uint8_t* c = env.Component(0xb2624b0)) kineticA = Get<float>(c, 0x48), kineticB = Get<float>(c, 0x4c), hasKinetic = true;
  float kinetic = 0.0f;
  if (env.PacketFlag(slot, 0x11))
    kinetic = Mn(Mx(kineticA * Get<float>(slot, 0x158), 0.0f), 1.0f);
  else if (hasKinetic)
    kinetic = Mn(Mx(kineticA, 0.0f), 1.0f);

  float base[3];
  const uint32_t baseType = Get<uint32_t>(node, 0xc4);
  env.BaseDirection(baseType, damager, slot, base);
  if (baseType == 0) Put<uint64_t>(p, kFpTarget, env.DamagerHandle(damager));

  // The impact record: the target's place (else its own point) and its direction.
  const uint8_t* impact = env.Impact();
  const uint8_t* target = nullptr;
  float point[3], along[3] = {0.0f, 0.0f, 0.0f};
  bool impactFlag = false;
  if (impact && impact[0x74] && Get<uint32_t>(impact, 0x48) != 0) target = env.ImpactTarget(impact);  // 0x609a20
  if (target)
    env.Position(target, point);
  else
    env.ImpactPoint(impact, point);
  if (impact) {
    env.ImpactDirection(impact, along);
    impactFlag = (impact[0x70] & 1) != 0;
  }
  if (Zero3(point)) {
    if (!Zero3(along)) std::memcpy(base, along, 12);
  } else {
    float pos[3];
    env.BotPosition(pos);
    float dz = point[2] - pos[2], dy = point[1] - pos[1], dx = point[0] - pos[0];
    const float m = Mx(Abs(dx), Mx(Abs(dz), Abs(dy)));
    if (m > 0.0f) {
      const float s = 1.0f / m;
      dz = s * dz, dy = s * dy, dx = s * dx;
      const float inv = 1.0f / std::sqrt((dx * dx + dy * dy) + dz * dz);
      dz = dz * inv, dy = dy * inv, dx = dx * inv;
    }
    base[0] = dx, base[1] = dy, base[2] = dz;
  }

  const uint8_t* data = Get<const uint8_t*>(node, 0xd0);
  const uint8_t* dataType = Get<const uint8_t*>(node, 0xd8);
  const uint32_t kind = dataType ? Get<uint32_t>(dataType, 8) : 0;
  if (kind == kFlybackDistanceBased) {
    drag = Neg(Abs(Get<float>(data, 0x34)));
    float d = Lerped(data, kinetic);
    float height = Get<float>(data, 0x30), time = Get<float>(data, 0x38);
    d = AbilityScaled(d, damager ? env.DamagerAbility(damager) : nullptr, move, env);
    if (const uint8_t* c = env.Component(0xae12cc0))
      if (Get<int32_t>(slot, 0x13c) == 0x2e) d = d * Get<float>(c, 0xf8);
    const float tiny = Bits(0x38d1b717);  // 1e-4
    if (!(Get<float>(data, 0x3c) >= Get<float>(data, 0x40))) d = d * Mx(Draw(env, Get<float>(data, 0x3c), Get<float>(data, 0x40)), tiny);
    if (!(Get<float>(data, 0x44) >= Get<float>(data, 0x48))) {
      const float r = Mx(Draw(env, Get<float>(data, 0x44), Get<float>(data, 0x48)), tiny);
      height = height * r;
      time = time * std::sqrt(Mx(r, 0.0f));
    }
    const float T = Mx(time, Bits(0x3dcccccd));
    const float e = crt_expf(T * drag);
    const float speed = !(drag >= 0.0f) ? (d * drag) / (e - 1.0f) : d / T;
    gravity = (-8.0f / (T * T)) * Mx(height, 0.0f);
    const float vy = (T * -0.5f) * gravity;
    const Vec3 n = Norm(Vec3{base[0], base[1] - base[1], base[2]});
    base[0] = n.x, base[1] = n.y, base[2] = n.z;
    SetLen(vel, base[0], base[1], base[2], speed);
    vel[1] = vy;
    restoreDefault = T;
    distance = d;
  } else if (kind == kFlybackImpactBiased) {
    const float pitch = NegElev(Vec3{base[0], base[1], base[2]}) * Neg(kDeg);
    const float basePitch = Mn(Mx(Get<float>(data, 0x30), -90.0f), 90.0f);
    float over = 0.0f;
    if (!(pitch >= Get<float>(data, 0x34)))
      over = Mn(Mx(pitch - Get<float>(data, 0x34), -90.0f), 90.0f);
    else if (pitch > Get<float>(data, 0x38))
      over = Mn(Mx(pitch - Get<float>(data, 0x38), -90.0f), 90.0f);
    const float ease = 1.0f - Cos(over * kRad);
    const float angle = basePitch * Neg(kRad) - ((pitch - basePitch) * ease) * kRad;
    float speed = Lerped(data, kinetic);
    speed = AbilityScaled(speed, damager ? env.DamagerAbility(damager) : nullptr, move, env);
    SetLen(vel, base[0], base[1] - base[1], base[2], speed);
    const Vec3 axis = Norm(Vec3{vel[2], 0.0f, Neg(vel[0])});
    const float a[3] = {axis.x, axis.y, axis.z};
    Pitched(vel, a, angle);
    gravity = Neg(Abs(Get<float>(data, 0x3c)));
    drag = Neg(Abs(Get<float>(data, 0x40)));
    dragToY = data[0x44];
    distance = Reach(vel, gravity);
  } else if (kind == kFlybackSpeedFromPitch) {
    const float elev = Atan2(base[1], LenXZ(base[0], base[2]));
    const float down = Neg(elev);
    const bool same = data[0x38] != 0;  // UseSameValuesForPitchUpAndDown
    const float pitch = (same ? Abs(down) : elev) * kDeg;
    const uint8_t* lower = nullptr;
    const uint8_t* upper = nullptr;
    float below = Bits(0x7149f2ca), above = Bits(0xf149f2ca);  // 1e30, -1e30
    const uint32_t count = Get<uint32_t>(data, 0x30);
    const uint8_t* entries = count ? env.Array(data + 0x28) : nullptr;
    for (uint32_t i = 0; i < count; ++i) {
      const uint8_t* e = entries + size_t(i) * 0x40;
      const float d = pitch - Get<float>(e, 0x28);
      if (d >= 0.0f) {
        if (d < below) lower = e, below = d;
        if (d > 0.0f) continue;
      }
      if (d > above) upper = e, above = d;
    }
    if (!lower) lower = upper;
    const uint8_t* far = upper ? upper : lower;
    float speed = 0.0f, offset = 0.0f;
    if (lower && far) {
      const float t = Factor(pitch, Get<float>(lower, 0x28), Get<float>(far, 0x28));
      speed = (Get<float>(far, 0x2c) - Get<float>(lower, 0x2c)) * t + Get<float>(lower, 0x2c);
      offset = (Get<float>(far, 0x30) - Get<float>(lower, 0x30)) * t + Get<float>(lower, 0x30);
      gravity = (Get<float>(far, 0x34) - Get<float>(lower, 0x34)) * t + Get<float>(lower, 0x34);
      drag = (Get<float>(far, 0x38) - Get<float>(lower, 0x38)) * t + Get<float>(lower, 0x38);
    }
    float angle = Mn(Mx(offset + pitch, -90.0f), 90.0f);
    if (same) {
      angle = Abs(angle);
      angle = 0.0f <= down ? angle : Neg(angle);
    } else {
      angle = Neg(angle);
    }
    SetLen(vel, base[0], base[1] - base[1], base[2], speed);
    float axis[3];
    PitchAxis(axis, vel, false);
    Pitched(vel, axis, angle * kRad);
    distance = Reach(vel, gravity);
  } else if (kind == kFlybackSpeedBased) {
    const float down = Neg(Atan2(base[1], LenXZ(base[0], base[2])));
    const float pi = Bits(0x40490fdb);
    const float angle = Mn(Mx(down - Get<float>(data, 0x30) * kRad, Neg(pi)), pi);
    float speed = Lerped(data, kinetic);
    speed = AbilityScaled(speed, damager ? env.DamagerComponent(damager, 0xb6b33c0) : nullptr, move, env);
    SetLen(vel, base[0], base[1] - base[1], base[2], speed);
    float axis[3];
    PitchAxis(axis, vel, true);
    Pitched(vel, axis, angle);
    gravity = Neg(Abs(Get<float>(data, 0x34)));
    drag = Neg(Abs(Get<float>(data, 0x38)));
    dragToY = data[0x3c];
    distance = Reach(vel, gravity);
  }

  const float restoreTime = Get<float>(node, 0xc8);
  const float restore = 0.0f <= restoreTime ? restoreTime : restoreDefault;

  // RetainPreviousVelocityOnRepeatedDamage: a bot already flung keeps a share of its velocity, by how often the same damage has flung it.
  if (node[0xf0]) {
    float prev[3];
    if (env.FlungVelocity(prev)) {
      const float t = Factor(float(repeat), float(Get<uint32_t>(node, 0x100)), float(Get<uint32_t>(node, 0x104)));
      const float f = (Get<float>(node, 0x10c) - Get<float>(node, 0x108)) * t + Get<float>(node, 0x108);
      for (int i = 0; i < 3; ++i) vel[i] = (prev[i] - vel[i]) * f + vel[i];
    }
  }
  const uint32_t customDriver = env.Custom(slot, 0x9af9d386);
  p[kFpFlags] = uint8_t((p[kFpFlags] & 0xfe) | (damager && env.DamagerComponent(damager, 0xb1e7120) ? 1 : 0));

  // The target bias 0x4af390: without an impact point or direction (or with the impact's flag), and for a move with def +0x2c9.
  bool bias = impactFlag || (Zero3(point) && Zero3(along));
  if (bias && move) {
    const uint8_t flag = (move[0x1b8] & 4) ? move[0x199] : Get<const uint8_t*>(move, 0x90)[0x2c9];
    if (!flag) bias = false;
  }
  if (bias) {
    const float reach = distance < 0.0f ? 8.0f : distance;
    if (env.TargetBias(along, damager, base, Get<const uint8_t*>(node, 0xe0), grounded, reach + 2.0f)) {
      point[0] = point[1] = point[2] = 0.0f;
      target = nullptr;
    }
  }
  if (Zero3(point)) {
    if (!Zero3(along)) {
      // Along the direction, at the launch's speed and pitch.
      const float speed = Len3(vel);
      const float down = Neg(Atan2(vel[1], LenXZ(vel[0], vel[2])));
      const float yaw = Atan2(along[0], along[2]);
      const Vec3 v = FromYawNegPitch(yaw, down, speed);
      vel[0] = v.x, vel[1] = v.y, vel[2] = v.z;
    }
  } else {
    // At the point, when the launch is within the bias's MaxRedirectToTargetAngle of it on the ground plane (180 and above: always).
    float pos[3];
    env.BotPosition(pos);
    const float dz = point[2] - pos[2], dx = point[0] - pos[0], dy = point[1] - pos[1];
    float nx = dx, nz = dz;
    const float m = Mx(Abs(dx), Mx(Abs(dz), 0.0f));
    if (m > 0.0f) {
      const float s = 1.0f / m;
      const float a = s * dz, b = s * dx;
      const float inv = 1.0f / std::sqrt(b * b + a * a);
      nz = a * inv, nx = b * inv;
    }
    float hx = vel[0], hy = vel[1] - vel[1], hz = vel[2];
    const float mv = Mx(Abs(hx), Mx(Abs(hz), Abs(hy)));
    if (mv > 0.0f) {
      const float s = 1.0f / mv;
      const float c = s * hz, b = s * hy, a = s * hx;
      const float inv = 1.0f / std::sqrt((a * a + b * b) + c * c);
      hz = c * inv, hy = b * inv, hx = a * inv;
    }
    const uint8_t* biasData = Get<const uint8_t*>(node, 0xe0);
    float cone = 0.0f;
    bool aim = false;
    if (biasData) cone = Get<float>(biasData, 0x28);
    if (biasData && cone >= 180.0f) {
      aim = true;
    } else {
      const float dot = (hy * 0.0f + hx * nx) + hz * nz;
      aim = dot > Cos(cone * kRad);
    }
    if (aim) {
      if (target)
        Put<uint64_t>(p, kFpTarget, env.Handle((uint32_t(Get<uint16_t>(target, 8)) & 0x7ffu) << 20 | (Get<uint32_t>(target, 0xc) & 0xfffffu)));
      else
        std::memcpy(p + kFpPoint, point, 12);
      p[kFpAimed] = 1;
      const float speed = Len3(vel);
      const float q = (dy * dy + dx * dx) + dz * dz;
      const float k = speed / std::sqrt(q);
      const bool tiny = q < kTiny;
      vel[0] = tiny ? speed : dx * k;
      vel[1] = tiny ? 0.0f : dy * k;
      vel[2] = tiny ? 0.0f : dz * k;
    }
  }

  std::memcpy(p + kFpVelocity, vel, 12);
  Put<float>(p, kFpGravity, Abs(gravity));
  Put<float>(p, kFpDrag, drag);
  p[kFpFlags] = uint8_t((p[kFpFlags] & 0xfb) | ((dragToY & 1) << 2));
  Put<uint32_t>(p, kFpDriver, 0);
  Put<uint32_t>(p, 0x80, 0);
  Put<uint64_t>(p, kFpDamager, env.Entity(damager));
  Put<uint32_t>(p, kFpDamage, Get<uint32_t>(slot, 0x1cc));
  Put<uint32_t>(p, kFpNode110, Get<uint32_t>(node, 0x110));
  Put<uint32_t>(p, kFpNode134, Get<uint32_t>(node, 0x134));
  Put<float>(p, kFpRestore, restore);
  p[kFpFlags] = uint8_t((p[kFpFlags] & 0xf7) | ((node[0x170] & 1) << 3));
  Put<float>(p, kFpKinetic, kineticB * Get<float>(node, 0x128));
  p[kFpFlags] = uint8_t((p[kFpFlags] & 0xdf) | ((node[0xc0] & 1) << 5));
  if (env.ConfigFlag()) p[kFpFlags] = uint8_t((p[kFpFlags] & 0xbf) | ((node[0x172] & 1) << 6));
  if (!continues) {
    // The flight driver: the packet's custom driver, the node's FlightDriver, the move's react class.
    env.Note(FlyBackEnv::kAttacker);
    uint32_t driver = customDriver;
    if (!driver) driver = Get<uint32_t>(node, 0xac);
    if (!driver && move) driver = Get<uint32_t>(Get<const uint8_t*>(move, 0x98), 0x24);
    Put<uint32_t>(p, kFpDriver, driver);
  }
  const uint8_t still = hitReact[0xa2] == 0 ? 1 : 0;
  p[kFpFlags] = uint8_t((p[kFpFlags] & 0x7d) | (still << 1) | (still << 7));
  env.ParamsActor(p);
  if (Get<float>(node, 0x160) > 0.0f) {
    std::memcpy(p + kFpBlock, node + 0x160, 0x10);
    Put<float>(p, 0x98, 100.0f);
  }
  Put<uint32_t>(bh, 0x3d4, Get<uint32_t>(node, 0xbc));
  bool railing = false;
  if (nodeCls == kFlyBackOverRailing && Get<int32_t>(bh, 0x388) == 3) {
    float pos[3], rail[3];
    env.BotPosition(pos);
    env.RailingPoint(rail);
    Put<float>(p, kFpRailing, Mn(Mx((rail[1] - pos[1]) + 0.25f, 0.0f), 1.5f));
    railing = true;
  }
  env.SetState(p);
  env.Started(slot, hit, phase);
  Put<uint32_t>(bh, 0x3d0, Get<uint32_t>(slot, 0x1cc));
  Put<uint32_t>(bh, 0x3cc, repeat);
  const int32_t damageType = Get<int32_t>(slot, 0x2a0);
  if (damageType == 0x26 || damageType == 0x1d) bh[0x498] |= 0x80;
  env.Effect(env.Array(node + 0x118), Get<uint32_t>(node, 0x120), damagerHandle, uint32_t(damageType));
  env.WallReaction(slot, vel, Neg(Get<float>(p, kFpGravity)));
  if (railing) Put<float>(bh, 0x3b4, Bits(0x3e4ccccd));
  float f = Get<float>(node, 0x12c);
  if (!(f >= 0.0f)) f = Mx(Get<float>(node, 0x128), Get<float>(bh, 0x3bc));
  Put<float>(bh, 0x3bc, f);
  Put<uint32_t>(bh, 0x3c0, Get<uint32_t>(node, 0x130));
  float pos[3];
  env.BotPosition(pos);
  const float ground = mover ? Get<float>(mover, 0x6b0) : pos[1];
  env.Predict(p, pos[1] - ground);
  for (uint32_t i = 0; i < 7; ++i) {
    if (i == 6 && !node[0x171]) break;
    const int32_t n = env.FlagIndex(i);
    if (n < 0) continue;
    const size_t at = 0x370 + size_t(uint32_t(n) >> 6) * 8;
    Put<uint64_t>(bh, at, Get<uint64_t>(bh, at) | (1ull << (n & 63)));
  }
}

}  // namespace msm2::bot
