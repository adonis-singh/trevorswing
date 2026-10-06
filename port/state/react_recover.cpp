// HeroStateReactRecover and HeroStateReactRecoverLocal (msm2/state_react_recover.h).
#include <cstring>

#include "msm2/state_react_recover.h"

namespace msm2::state {

namespace {

constexpr float k1e30 = FloatFromBits(0x7149f2ca);
sf F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
bool Zero(float x) { return !(x < 0.0f || x > 0.0f); }  // vucomiss / jne: unordered counts as zero
bool Zero(const Vec3& v) { return Zero(v.x) && Zero(v.y) && Zero(v.z); }
Vec3 Row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }

}  // namespace

ReactRecoverRequest ReactRecoverRequestBase(uint32_t typeId) {
  ReactRecoverRequest r;
  std::memset(&r, 0, sizeof r);
  TransitionDataInitBase(reinterpret_cast<uint8_t*>(&r));
  r.typeId = typeId;
  r.size = 0x44;
  return r;
}

void ReactRecoverProcReset(ReactRecoverProcEnv& env) {
  env.InitProcessor();
  env.ProcFlags(1);
}

void ReactRecoverProcOnEnter(ReactRecoverProc& p, const ReactRecoverRequest& r, ReactRecoverProcEnv& env) {
  env.StateOnEnter();
  p.started = 0;
  p.continues = r.flags & 1;
  p.anim = r.anim;
  if (!p.continues) {
    ReactRecoverProcStart(p, env);
  } else {
    env.SetGraphRate(1.0f);
    if (env.GraphPlaying(p.anim)) {
      p.anim = 0;
      p.started = 1;
    }
  }
  env.MacroSet(0x20000000);
}

void ReactRecoverProcOnExit(ReactRecoverProcEnv& env) {
  env.BaseOnExit();
  env.MacroClear(0x20000000);
  env.CameraGroupLeave();
}

void ReactRecoverProcMessage(ReactRecoverProcEnv& env) {
  const bool move = env.MessageDirty(0xcb86ef8f);
  const bool facing = env.MessageDirty(0xb37847ee);
  if (move || facing) {
    uint8_t turn = 0;
    env.MessageField(0x7a248ff0, &turn, 1);
    env.MessageBase(turn);
  }
}

void ReactRecoverProcStart(ReactRecoverProc& p, ReactRecoverProcEnv& env) {
  p.started = 1;
  env.ClipDirection(env.GraphRequest(p.anim));
  env.CameraGroupEnter(p.anim);
}

void ReactRecoverProcBatch(ReactRecoverProc& p, float dt, ReactRecoverProcEnv& env) {
  env.Clock(dt);
  if (!p.started && env.NearEnd(FloatFromBits(0x3d4ccccd))) ReactRecoverProcStart(p, env);
  if (!env.MoverF150()) env.MoverStop();
}

void ReactRecoverDriverReset(ReactRecoverDriver& d, ReactRecoverDriverEnv& env) {
  env.InitDriver();
  TransitionWindowInit(d.window, k1e30);
  d.start = -1.0f;
  d.end = k1e30;
  d.clip = 0;
  d.started = 0;
  env.Combat744();
}

void ReactRecoverDriverOnEnter(ReactRecoverDriver& d, const ReactRecoverRequest& r, ReactRecoverDriverEnv& env) {
  env.BaseOnEnter();
  d.vel = r.vel;
  d.facing = r.facing;
  if (Zero(d.facing)) d.facing = Row(env.Transform(), 2);
  const sf x = d.vel.x, z = d.vel.z;
  const sf m = fmax_sse(fabs_bits(x), fabs_bits(z));
  const sf k = sf(1.0f) / m;
  const sf zz = z * k, xx = x * k;
  const sf len0 = sqrt_ss(zz * zz + xx * xx) * m;
  const sf len = sf(0.0f) < m ? len0 : sf(0.0f);
  const sf eight = F(0x41000000);
  if (len > eight) {
    const sf q = x * x + z * z;
    const bool tiny = q < F(0x26901d7d);
    const sf s = eight / sqrt_ss(q);
    const sf nz = tiny ? sf(0.0f) : z * s;
    d.vel.x = float(tiny ? eight : x * s);
    d.vel.y = 0.0f;
    d.vel.z = float(nz);
  }
}

bool ReactRecoverCheckTransitions(ReactRecoverDriver& d, ReactRecoverDriverEnv& env) {
  if (env.Fall()) return true;
  if (!(d.window.end < k1e30 || d.window.end > k1e30)) return false;  // je: unordered is equal
  return env.AnimTransition(d.window, 0xffffffffu);
}

void ReactRecoverMotion(ReactRecoverDriver& d, float dt, ReactRecoverDriverEnv& env) {
  const Mat4& T = env.Transform();
  const Vec3 R0 = Row(T, 0), R1 = Row(T, 1), R2 = Row(T, 2);
  const uint32_t clip = env.CurrentClip();
  Vec3 move, facing;
  if (Zero(d.vel) || (d.clip != 0 && clip != d.clip)) {
    const GraphRootMotion root = env.RootMotion();
    const sf tx = root.move.x, ty = root.move.y, tz = root.move.z;
    move = {float((ty * R1.x + tx * R0.x) + tz * R2.x), float((ty * R1.y + tx * R0.y) + tz * R2.y),
            float((ty * R1.z + tx * R0.z) + tz * R2.z)};
    facing = Rotate(R2, root.rot);
  } else {
    if (!d.started) {
      d.clip = clip;
      d.start = env.GraphTime();
      d.end = env.ActorValue(0xfaac5e2);
      if (!(d.end >= 0.0f)) d.end = env.ClipLength();
      d.started = 1;
    }
    const uint8_t* mv = env.Mover();
    Vec3 up;
    if (mv[0x24c]) std::memcpy(&up, mv + 0x1cc, 12);
    else up = {0.0f, 1.0f, 0.0f};
    const sf span = sf(d.end) - d.start;
    const sf f = span > sf(0.0f) ? sf(env.TimeInState()) / span : sf(1.0f);
    const sf vx = d.vel.x, vy = d.vel.y, vz = d.vel.z;
    const sf dot = (vx * up.x + vy * up.y) + vz * up.z;
    const sf k = fmax_sse(sf(1.0f) - f, sf(0.0f));
    const sf t = dt;
    move = {float(((vx - dot * up.x) * k) * t), float(((vy - dot * up.y) * k) * t), float(((vz - sf(up.z) * dot) * k) * t)};
    facing = d.facing;
    if (env.GraphTime() > d.end) d.vel = {0.0f, 0.0f, 0.0f};
  }
  if (env.HasTracker()) env.TrackFacing(&move, &facing);
  env.DropoffDirection(move);
  if (env.DropEdge()) move = {0.0f, 0.0f, 0.0f};
  env.SendAction(move, facing);
}

void ReactRecoverDriverAction(ReactRecoverDriver& d, float dt, ReactRecoverDriverEnv& env) {
  env.Clock(0, dt);
  if (env.Proc().started && !(d.window.end < k1e30 || d.window.end > k1e30)) env.WindowReset();
  ReactRecoverMotion(d, dt, env);
}

void ReactRecoverDriverUpdate(ReactRecoverDriverEnv& env, float dt) {
  env.Clock(3, dt);
  if (env.TimeInState() > F(0x3ba3d70a) && env.TimeSinceMessage() >= F(0x3e4ccccd)) env.SendUpdate();
}

}  // namespace msm2::state
