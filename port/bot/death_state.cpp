// BotStateDeathAnimGame (params 0x823380, OnEnter 0x823410 / 0x32f1720, vf28 0x8238a0 / 0x32f1e70, Update 0x823d50 / 0x32f20e0) and
// BotStateDeathAnimLocal (0x32f24e0, 0x32f2530, its gate 0x32f2590): msm2/bot_react.h; docs/re/enemy-react.md "Round twenty".
#include <cmath>
#include <cstring>

#include "msm2/bot_react.h"
#include "msm2/wam_graph.h"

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
// min + (max - min) u, u = float(Xorshift128 >> 8) * 0x33800001 (0x32f1890).
float Draw(DeathStateEnv& env, float lo, float hi) {
  const float u = float(env.Xorshift() >> 8) * Bits(0x33800001);
  return u * (hi - lo) + lo;
}
// The exe's guarded 2D length (0x823713): m the larger of |z| and |x|, sqrt((z / m)^2 + (x / m)^2) * m, 0 unless 0 < m.
float Length2(float x, float z) {
  const float fx = std::fabs(x), fz = std::fabs(z);
  const float m = fz > fx ? fz : fx;
  const float inv = 1.0f / m;
  const float sz = inv * z, sx = inv * x;
  const float s = std::sqrt(sz * sz + sx * sx);
  return 0.0f < m ? s * m : 0.0f;
}
const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};  // 0xa019980
const uint32_t kIndexValues[4] = {0x0434dc07, 0x6f92d090, 0xce444a83, 0x16638683};  // 0xa03f790: kIndexOne ..
constexpr uint32_t kIndexOne = 0x0434dc07;
constexpr size_t kP = kDsParams;  // state +0x78 + n = params +n

// 0x823c20: the WebBlanketActivateEvent of params +0x80 / +0x7c, once, not while the bot is paused.
void WebBlanket(uint8_t* st, DeathStateEnv& env) {
  if (st[0x11c] || Get<uint32_t>(st, kDsBlanketA) == 0xffffffffu || env.HitPaused()) return;
  env.WebBlanket(Get<uint32_t>(st, kDsBlanketA), Get<uint32_t>(st, 0x118));
  st[0x11c] = 1;
}

// 0x32f1720, BotStateDeathAnim's OnEnter.
void BaseEnter(uint8_t* st, const uint8_t* params, DeathStateEnv& env) {
  env.Note(DeathStateEnv::kBaseEnter, 0);
  std::memcpy(st + kP, params, 0x68);
  const float pause = Get<float>(st, kP + 0x54);
  Put<uint16_t>(st, kDsDeleteOnImpact, 0);
  st[kDsPop] = st[kP + 0x65];
  Put<uint16_t>(st, kDsImpacted, 0);
  Put<float>(st, kDsScaleOff, -1.0f);
  Put<float>(st, kDsScaleY, 1.0f);
  Put<float>(st, kDsScaleXZ, 1.0f);
  Put<float>(st, kDsBlend, 0.0f < pause ? 0.0f : Bits(0x3d4ccccd));
  const uint32_t cls = Get<uint32_t>(st, kP + 0x44);
  uint32_t count = 0;
  const bool config = env.Config();
  if (const uint8_t* mods = config ? env.DeathMods(&count) : nullptr) {
    const uint8_t* e = nullptr;
    for (uint32_t i = 0; i < count; ++i) {
      const uint8_t* x = mods + size_t(i) * 0x40;
      const uint32_t name = Get<uint32_t>(x, 0x14);
      if (name == cls) {
        e = x;
        break;
      }
      if (name == 0) e = x;
    }
    if (e) {
      st[kDsScaled] = 1;
      Put<float>(st, kDsScaleY, Draw(env, Get<float>(e, 0x18), Get<float>(e, 0x1c)));
      Put<float>(st, kDsScaleXZ, Draw(env, Get<float>(e, 0x20), Get<float>(e, 0x24)));
      st[kDsPop] = e[0x30];
      const float rate = Get<float>(st, kP + 0x50);
      if (!(rate < 1.0f || rate > 1.0f)) Put<float>(st, kP + 0x50, Draw(env, Get<float>(e, 0x28), Get<float>(e, 0x2c)));
      st[kDsDeleteOnImpact] = e[0x31];
    }
  }
  if (!env.Movable()) return;
  uint8_t* mover = env.Mover();
  uint32_t flags = Get<uint32_t>(mover, 0x154) & 0xfffee3ffu;
  Put<uint32_t>(mover, 0x77c, Get<uint32_t>(mover, 0x77c) | 0x10000000u);
  flags = st[kP + 0x64] ? flags | 1u : flags & ~1u;
  if (st[kDsDeleteOnImpact]) flags |= 0x40u;
  Put<uint32_t>(mover, 0x154, flags);
  if (st[kP + 0x5c]) env.Note(DeathStateEnv::kMoverVf46, 0);
  env.AnimStart();
  if (config) env.Note(DeathStateEnv::kConfigVf65, 0);
  if (st[kP + 0x62] && config) env.Note(DeathStateEnv::kConfigVf71, 0);
  if (st[kP + 0x61]) env.Note(DeathStateEnv::kVf29, 0);
  Put<float>(st, 0x54, 1.0f);
  if (st[kP + 0x5f]) {
    env.Note(DeathStateEnv::kActor351fd40, 0);
    env.Note(DeathStateEnv::kObj118, 0);
  }
  const uint8_t* ragdoll = env.Component(0xc1e7f60);
  const uint32_t handle = ragdoll ? Get<uint32_t>(ragdoll, 0x1c) : 0;
  Put<uint32_t>(st, kDsRagdoll, handle);
  if (!handle && env.Machine()) env.Note(DeathStateEnv::kRegisterRagdoll, 0);
  if (st[kP + 0x60]) {
    if (env.Machine()) env.Note(DeathStateEnv::kRegisterDamageA, 0);
    if (env.Machine()) env.Note(DeathStateEnv::kRegisterDamageB, 0);
  }
  if (st[kP + 0x63] && env.CanScale(env.Instance(Get<int32_t>(st, kDsAnim))))
    Put<uint32_t>(st, kDsScaler, env.AddScaler(Get<int32_t>(st, kDsAnim), Get<float>(st, kDsScaleXZ), Get<float>(st, kDsScaleY), Get<float>(st, kP + 0x50)));
  const float duration = Get<float>(st, kP + 0x54);
  if (duration > 0.0f) {
    const float k = Bits(0x3d4ccccd);
    const float shake[3] = {k * Get<float>(st, kP + 0x24), 0.0f, k * Get<float>(st, kP + 0x2c)};
    Put<uint32_t>(st, kDsPause, env.HitPause(duration, shake));
  }
  if (env.Machine()) env.Note(DeathStateEnv::kDeathStart, 0);
  if (st[kP + 0x5d] && env.Machine()) env.Note(DeathStateEnv::kDeathFinished, 0);
}

// 0x32f1e70, BotStateDeathAnim's vf28.
void BaseStart(uint8_t* st, bool mover, DeathStateEnv& env) {
  env.DirectionTags();
  env.Note(DeathStateEnv::kAnimSetVf10, 0);
  const int32_t type = Get<int32_t>(st, kP + 0x4c);
  if (type == 1 || type == 4) env.SetTag(kTagHitLocation, kHitLocationTorso);
  const uint8_t index = st[kP + 0x5e];
  if (index != 0xff) env.SetTag(kTagIndex, index < 4 ? kIndexValues[index] : kIndexOne);
  const float blend = Get<float>(st, kDsBlend);
  if (const uint32_t first = Get<uint32_t>(st, kP + 0x48)) Put<int32_t>(st, kDsAnim, env.Request(first, blend));
  if (Get<int32_t>(st, kDsAnim) <= 0) Put<int32_t>(st, kDsAnim, env.Request(Get<uint32_t>(st, kP + 0x44), blend));
  env.SetRate(Get<float>(st, kP + 0x50));
  if (st[kP + 0x5b] && Get<int32_t>(st, kDsAnim) <= 0 && Get<uint32_t>(st, kP + 0x44) != kClassDeath) Put<int32_t>(st, kDsAnim, env.Request(kClassDeath, blend));
  if (Get<int32_t>(st, kDsAnim) <= 0) st[kP + 0x5d] = 0;
  if (st[kDsScaled])
    if (const uint8_t* in = env.Instance(Get<int32_t>(st, kDsAnim))) Put<float>(st, kDsScaleOff, env.EventRange(in, kEventScaleTranslationOff));
  if (!mover) return;
  if (st[kDsPop]) {
    if (const uint8_t* in = env.Instance(Get<int32_t>(st, kDsAnim))) env.PopToMotion(in);
  } else if (st[kP + 0x58]) {
    env.Turn(env.Tag(kTagHitDirection));
  }
}
}  // namespace

void DeathParamsInit(uint8_t* p) {
  // 0x3674cd0
  Put<uint32_t>(p, 0, 0);
  Put<uint64_t>(p, 0x11, 0);
  Put<uint32_t>(p, 0x19, 0);
  Put<uint16_t>(p, 0x21, 0);
  Put<uint64_t>(p, 5, 0);
  Put<uint32_t>(p, 0xd, 0);
  // 0x32f0ea0
  p[0x40] = uint8_t((p[0x40] & 0xfd) | 1);
  Put<uint64_t>(p, 0x24, 0);
  Put<uint64_t>(p, 0x2c, 0x3f800000);
  for (size_t off : {0x34, 0x38, 0x3c}) Put<uint32_t>(p, off, 0xfe3ea8d6);  // kAny
  Put<uint32_t>(p, 0x44, kClassDeath);
  Put<uint64_t>(p, 0x50, 0x3f800000);
  Put<uint32_t>(p, 0x58, 0x1000000);
  Put<uint16_t>(p, 0x5c, 0);
  Put<uint32_t>(p, 0x5f, 0x10001);
  p[0x5e] = 0xff;
  Put<uint64_t>(p, 0x48, 0);
  Put<uint16_t>(p, 0x63, 0);
  p[0x65] = 0;
  // 0x823380
  Put<uint64_t>(p, 0x68, 0);
  Put<uint32_t>(p, 0x70, 0);
  Put<uint32_t>(p, 0, wam::Crc32Name("BotStateDeathAnimGame"));
  p[4] = 0x84;
  Put<float>(p, 0x74, -1.0f);
  Put<uint16_t>(p, 0x78, 1);
  p[0x7a] = 0;
  Put<uint32_t>(p, 0x80, 0xffffffffu);
  Put<uint32_t>(p, 0x7c, 0);
}

void DeathAnimEnter(uint8_t* st, const uint8_t* params, DeathStateEnv& env) {
  const uint32_t damager = env.DamagerId(params + 0x68);
  Put<uint32_t>(st, kDsDamager, damager);
  Put<uint32_t>(st, kDsBlanketA, Get<uint32_t>(params, 0x80));
  Put<uint32_t>(st, 0x118, Get<uint32_t>(params, 0x7c));
  st[0x112] = params[0x7a];
  Put<uint32_t>(st, 0x10c, Get<uint32_t>(params, 0x70));
  st[0x111] = 0;
  st[0x11c] = 0;
  Put<float>(st, kDsScaleXZ, 1.0f);
  const float back[3] = {-Get<float>(params, 0x24), -Get<float>(params, 0x28), -Get<float>(params, 0x2c)};
  env.HitReactPose(back, damager);
  BaseEnter(st, params, env);
  st[0x110] = params[0x78];
  const uint8_t* in = env.Instance(Get<int32_t>(st, kDsAnim));
  const float distance = Get<float>(params, 0x74);
  if (in && !(0.0f >= distance)) {
    // The clip's travel from now to its 0xff3aaef6 event (its end without one), and of that the part between the 0x3425fd39 event (0 without) and the
    // AnimScaleTranslationOffEvent (the end without): the x, z scale makes the whole the knock-back distance.
    st[kDsScaled] = 1;
    const float end = Get<float>(in, 0x400);
    const float a = env.EventRange(in, 0x3425fd39);
    Put<float>(st, kDsScaleFrom, a == -1.0f ? 0.0f : a);
    const float b = env.EventRange(in, kEventScaleTranslationOff);
    Put<float>(st, 0x68, b == -1.0f ? end : b);
    const float c = env.EventRange(in, 0xff3aaef6);
    const float stop = c == -1.0f ? Get<float>(in, 0x400) : c;
    const float now = Get<float>(in, 0x400) * Get<float>(in, 0x3f4);
    float whole[3], part[3];
    env.RootBetween(in, now, stop, whole);
    const float now2 = Get<float>(in, 0x400) * Get<float>(in, 0x3f4);
    const float to = stop < Get<float>(st, 0x68) ? stop : Get<float>(st, 0x68);
    const float from = now2 > Get<float>(st, kDsScaleFrom) ? now2 : Get<float>(st, kDsScaleFrom);
    env.RootBetween(in, from, to, part);
    static const float kOne[3] = {1.0f, 1.0f, 1.0f};  // 0x837c650
    const uint8_t* xf = env.Transform();
    const float* scale = xf ? reinterpret_cast<const float*>(xf + 0x70) : kOne;
    float s[3];
    std::memcpy(s, scale, 12);
    const float wx = whole[0] * s[0], wz = whole[2] * s[2];
    const float px = part[0] * s[0], pz = part[2] * s[2];
    const float scaled = Length2(px, pz);
    if (scaled > 0.0f) {
      const float all = Length2(wx, wz);
      const float k = ((distance - all) + scaled) / scaled;
      Put<float>(st, kDsScaleXZ, k > 0.0f ? k : 0.0f);
    }
  }
  if (params[0x79]) env.Note(DeathStateEnv::kFlag100, 0);
  env.Note(DeathStateEnv::kAttacker, 0);
  uint8_t* mover = env.Mover();
  if (Get<uint32_t>(st, 0x10c) != 0 && mover) env.Note(DeathStateEnv::kMover3534390, Get<uint32_t>(params, 0x70));
  if (mover) Put<uint32_t>(mover, 0x154, Get<uint32_t>(mover, 0x154) & 0xffefffffu);
}

void DeathAnimStart(uint8_t* st, bool mover, DeathStateEnv& env) {
  env.PauseShare();
  if (env.HitPaused()) Put<float>(st, kDsBlend, 0.0f);
  else if (st[0x112]) Put<float>(st, kDsBlend, -1.0f);
  BaseStart(st, mover, env);
  const uint32_t tag = env.Tag(kTagHitDirection);
  if (st[kP + 0x58] && tag == kHitDirectionBack) {
    const uint8_t* in = env.Instance(Get<int32_t>(st, kDsAnim));
    if (in && Get<uint32_t>(in, 0) == kClassReactKnockdown && env.Component(0xae511e0)) {
      // The actor turned about: its rows without the scale, the forward negated.
      float m[16];
      const uint8_t* xf = env.Transform();
      if (xf) {
        std::memcpy(m, xf, sizeof m);
        const auto inv = [&](size_t off) {
          const float v = Get<float>(xf, off);
          return v > 0.0f ? 1.0f / v : 0.0f;
        };
        const float sz = inv(0x78), sy = inv(0x74), sx = inv(0x70);
        for (int i = 0; i < 3; ++i) m[i] = sx * m[i], m[4 + i] = sy * m[4 + i], m[8 + i] = sz * m[8 + i];
      } else {
        std::memcpy(m, kIdentity, sizeof m);
      }
      const Mat4 turned = BasisFromDirPos({m[12], m[13], m[14]}, {-m[8], -m[9], -m[10]}, {m[4], m[5], m[6]});
      if (xf) env.SetTransform(turned);
    }
  }
  const float impact = env.EventTime(kEventSyncedAnimImpact);
  if (impact > 0.0f) env.SetTime(impact);
  WebBlanket(st, env);
}

void DeathAnimUpdate(uint8_t* st, float dt, DeathStateEnv& env) {
  WebBlanket(st, env);
  const float zero[3] = {0.0f, 0.0f, 0.0f};
  const uint8_t* xf = env.Transform();
  const float* rows = xf ? reinterpret_cast<const float*>(xf) : kIdentity;
  float m[16];
  std::memcpy(m, rows, sizeof m);
  if (env.HitPaused()) {
    env.Move(zero, m + 8, dt);
    return;
  }
  const bool scaler = env.Scaler();
  if (st[kDsStill]) {
    env.Move(zero, m + 8, dt);
  } else if (scaler) {
    float delta[3] = {0.0f, 0.0f, 0.0f}, q[4], t[3];
    env.ScalerDelta(delta);
    env.RootDelta(q, t);
    const Vec3 f = Rotate({m[8], m[9], m[10]}, Quat{q[0], q[1], q[2], q[3]});
    const float facing[3] = {f.x, f.y, f.z};
    env.Move(delta, facing, dt);
  } else if (st[kDsScaled]) {
    float q[4], t[3];
    env.RootDelta(q, t);
    const Vec3 f = Rotate({m[8], m[9], m[10]}, Quat{q[0], q[1], q[2], q[3]});
    const float facing[3] = {f.x, f.y, f.z};
    const float xz = Get<float>(st, kDsScaleXZ);
    const float y = ((m[5] * t[1] + m[1] * t[0]) + t[2] * m[9]) * Get<float>(st, kDsScaleY);
    const float x = ((m[4] * t[1] + m[0] * t[0]) + t[2] * m[8]) * xz;
    const float z = ((m[6] * t[1] + m[2] * t[0]) + t[2] * m[10]) * xz;
    const float delta[3] = {x, y, z};
    env.Move(delta, facing, dt);
    const float off = Get<float>(st, kDsScaleOff);
    if (!(0.0f >= off)) {
      const uint8_t* in = env.Instance(Get<int32_t>(st, kDsAnim));
      if (in && Get<float>(in, 0x400) * Get<float>(in, 0x3f4) > off) {
        st[kDsScaled] = 0;
        env.SetRate(1.0f);
      }
    }
  } else {
    env.DefaultMove(dt);
  }
  if ((st[kP + 0x5a] && env.NearEnd(dt + dt)) || (st[kDsDeleteOnImpact] && st[kDsImpacted])) {
    if (env.Machine()) env.Note(DeathStateEnv::kDeathComplete, 0);
    env.Note(DeathStateEnv::kDestroy, 0);
  }
}

void DeathLocalEnter(DeathLocal& l, uint32_t draw) {
  l.delay = float(draw >> 8) * Bits(0x31cccccf) + Bits(0x3d4ccccd);
  l.eventTime = -1.0f;
}

void DeathLocalUpdate(DeathLocal& l, float (*eventTime)(void*), void* ctx) {
  if (!(0.0f > l.eventTime)) return;
  const float t = eventTime(ctx);
  l.eventTime = t < 0.0f ? Bits(0x7149f2ca) : t;
}

bool DeathLocalGate(const DeathLocal& l, DeathLocalEnv& env) {
  if (env.Component(0xbae3b20)) return true;
  const uint8_t* game = env.Game();
  const uint8_t* health = env.Health();
  if (!game) return true;
  if (env.Gone()) return true;
  if (!env.Dead() && !((health[0x100] >> 1) & 1)) return true;
  bool early = 0.0f > l.eventTime;
  if (!early) {
    const float t = env.AnimTime();
    early = !(t >= l.eventTime);
  }
  if (early) {
    if (!env.NearEnd(l.delay) && game[kDsImpacted] == 0) return false;
  } else {
    env.NearEnd(l.delay);
  }
  if (!env.Ragdoll()) return false;
  const uint8_t* xf = env.Transform();
  if (xf && xf[0x5f] == 0 && (xf[0x8e] & 1)) return false;
  return env.RagdollReady();
}

}  // namespace msm2::bot
