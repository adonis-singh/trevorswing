// HeroStateJumpToAirTarget and HeroStateJumpToAirTargetLocal (msm2/state_jump_to_air_target.h).
#include <cstring>

#include "msm2/state_jump_to_air_target.h"

namespace msm2::state {

namespace {

constexpr float kNoPosition = FloatFromBits(0xc9800000);  // .rdata 0x52f5aac (-1048576): a target without a transform
constexpr float kTiny = FloatFromBits(0x26901d7d);        // .rdata 0x52f8500 (1e-15)
constexpr float kWindow = FloatFromBits(0x3e4ccccd);      // .rdata 0x53059a0 (0.2)
bool Zero(float x) { return !(x < 0.0f || x > 0.0f); }  // vucomiss / jne: unordered counts as zero
bool Zero(const Vec3& v) { return Zero(v.x) && Zero(v.y) && Zero(v.z); }
template <class T>
T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T>
void Put(uint8_t* p, size_t off, T v) {
  std::memcpy(p + off, &v, sizeof v);
}

}  // namespace

JumpToAirTargetRequest JumpToAirTargetRequestBase(uint32_t typeId) {
  JumpToAirTargetRequest r;
  std::memset(&r, 0, sizeof r);
  TransitionDataInitBase(reinterpret_cast<uint8_t*>(&r));
  r.typeId = typeId;
  r.size = 0x2f;
  r.anim = kJumpToAirTargetAnim;
  return r;
}

// ---- processor -----------------------------------------------------------------------------------------------------

void JumpToAirTargetProcOnEnter(JumpToAirTargetProc& p, const JumpToAirTargetRequest& r, JumpToAirTargetProcEnv& env) {
  env.StateOnEnter();
  p.target = r.target;
  env.GraphRequest(r.anim);
  env.MacroSet(0x20);
  uint8_t* mover = env.ProcMover();
  Put<uint32_t>(mover, 0x77c, Get<uint32_t>(mover, 0x77c) | 0xa0);
  Put<uint32_t>(mover, 0x154, Get<uint32_t>(mover, 0x154) | 0x10);
  env.EnterEvent();
}

void JumpToAirTargetProcOnExit(JumpToAirTargetProcEnv& env) {
  env.JumpBaseDeactivate();
  if (uint8_t* mover = env.ProcMover()) {
    Put<uint32_t>(mover, 0x77c, Get<uint32_t>(mover, 0x77c) & 0xffffff5f);
    Put<uint32_t>(mover, 0x154, Get<uint32_t>(mover, 0x154) & 0xffffffef);
  }
  env.MacroClear(0x20);
  // The enemy is let go unless the air melee takes him over.
  if (!env.NextIsMeleeAir()) env.CommunicatorRelease();
}

void JumpToAirTargetProcMessage(JumpToAirTargetProcEnv& env) {
  float rate = 1.0f;
  if (env.MessageFloat(0xef7cff89, &rate)) env.SetGraphRate(rate);
  float time = -1.0f;
  if (env.MessageFloat(0x5f0458f5, &time)) env.CommunicatorArrival(time);
  env.BaseMessage();
}

// ---- driver --------------------------------------------------------------------------------------------------------

// 0x1242340, inlined in the driver's OnEnter: the arc from where the hero is: up to the point's height (at least
// the jump's own) in the jump's time scaled with the height.
void JumpToAirTargetTrajectory(JumpToAirTargetDriver& d, JumpToAirTargetDriverEnv& env) {
  const JumpMotionConfig cfg = env.MotionConfig();
  sf h = cfg.jumpHeight;
  if (!Zero(d.point)) {
    const sf py = d.point.y;
    const Vec3 pos = env.Position();
    h = fmax_sse(py - sf(pos.y), sf(cfg.jumpHeight));
  }
  const sf tt = sf(cfg.timeToPeak) * sf(cfg.timeToPeak);
  const sf up = h * sf(-2.0f);
  const sf t2 = fmax_sse((tt * h) / sf(cfg.jumpHeight), sf(0.0f));
  const sf a = up / t2;
  const sf t = sqrt_ss(t2);
  d.vel = {0.0f, float(FlipSign(a * t)), 0.0f};
  d.accel = float(a);
  d.time = float(t + sf(d.start));
}

// 0x1242b00, inlined in 0x1242560: the arc re-aimed at the point from where the hero is now, in the time left.
void JumpToAirTargetRetarget(JumpToAirTargetDriver& d, JumpToAirTargetDriverEnv& env) {
  env.Target();  // resolved, not used
  if (Zero(d.point)) return;
  const sf T = d.time;
  const Vec3 pos = env.Position();
  sf dz = sf(d.point.z) - sf(pos.z);
  sf dx = sf(d.point.x) - sf(pos.x);
  const sf dy = sf(d.point.y) - sf(pos.y);
  if (T > sf(0.0f)) {
    const sf a = (dy * sf(-2.0f)) / (T * T);
    d.vel.y = float(FlipSign(T * a));
    const sf m = fmax_sse(fmax_sse(fabs_bits(dz), sf(0.0f)), fabs_bits(dx));
    d.accel = float(a);
    sf dist = 0.0f;
    if (m > sf(0.0f)) {
      const sf s = sf(1.0f) / m;
      dx = dx * s;
      dz = dz * s;
      const sf len = sqrt_ss(dx * dx + dz * dz);
      const sf inv = sf(1.0f) / len;
      dz = dz * inv;
      dx = dx * inv;
      dist = len * m;
    }
    const sf speed = dist / T;
    d.vel.x = float(dx * speed);
    d.vel.z = float(dz * speed);
  } else {
    d.vel.y = float(FlipSign(T * sf(d.accel)));
  }
}

void JumpToAirTargetPoint(JumpToAirTargetDriver& d, JumpToAirTargetDriverEnv& env) {
  if (!env.Target()) return;
  const bool unset = Zero(d.point);
  const Vec3 tpos = env.TargetPosition();
  Vec3 at = tpos;
  bool knockUp = false;
  if (env.TargetFlag8()) {
    uint8_t active = 0;
    Vec3 point{};
    if (env.Communicator(&active, &point) && active) at = point, knockUp = true;
  }
  if (!knockUp && !unset) {
    // A point found before, the enemy no longer held up: it follows what the enemy stands on.
    Vec3 out;
    if (env.TargetPlatform(tpos, d.point, &out)) d.point = out;
    return;
  }
  const Vec3 pos = env.Position();
  const sf dz = sf(at.z) - sf(pos.z);
  const sf dx = sf(at.x) - sf(pos.x);
  const sf l2 = dz * dz + dx * dx;
  const sf inv = sf(1.0f) / sqrt_ss(l2);
  const bool tiny = l2 < sf(kTiny);
  const sf nx = tiny ? sf(1.0f) : inv * dx;
  const sf nz = tiny ? sf(0.0f) : inv * dz;
  sf centre = kNoPosition;
  if (const float* m = env.TargetTransform()) {
    // the local centre (+0x40) in the world, its height
    centre = ((sf(m[0x44 / 4]) * m[0x14 / 4] + sf(m[0x40 / 4]) * m[0x04 / 4]) + sf(m[0x48 / 4]) * m[0x24 / 4]) + m[0x34 / 4];
  }
  const Vec3 tpos2 = env.TargetPosition();
  d.point.x = float(sf(at.x) - nx);
  d.point.y = at.y;
  d.point.z = float(sf(at.z) - nz);
  d.point.y = float(((centre - sf(tpos2.y)) + sf(d.point.y)) - sf(1.0f));
}

void JumpToAirTargetDriverOnEnter(JumpToAirTargetDriver& d, const JumpToAirTargetRequest& r, JumpToAirTargetDriverEnv& env) {
  env.BaseOnEnter();
  d.actionTag = env.ActionTag();
  d.target = r.target;
  d.f140 = env.Cache178F1c();
  d.point = {0.0f, 0.0f, 0.0f};
  // 0x1242440, inlined: the class's clip and its two times
  if (!env.Clip(r.anim)) {
    d.start = 0.0f;
    d.arrive = 0.0f;
    TransitionWindowInit(d.window, kWindow);
  } else {
    d.start = fmax_sse(env.ClipRange(kJumpToAirTravelStart), 0.0f);
    d.arrive = env.ClipRange(kJumpToAirArrive);
    if (!(d.arrive >= 0.0f)) d.arrive = env.ClipLength();
    if (!env.ClipWindow(d.window)) TransitionWindowInit(d.window, kWindow);
    env.ClipRelease();
  }
  env.Cache108();
  env.CameraTargetId();
  JumpToAirTargetPoint(d, env);
  JumpToAirTargetTrajectory(d, env);
  env.ActorFb8ca0();
  env.CameraTarget();
  env.JumpEvent();
  env.CombatD8();
  if (env.Target()) env.TargetLock();
}

bool JumpToAirTargetCheckTransitions(JumpToAirTargetDriver& d, float f7a94, JumpToAirTargetDriverEnv& env) {
  bool ended = true;
  if (env.GraphA0()) ended = env.GraphA8();
  const uint8_t* mover = env.Mover();
  const bool low = mover[0x461] != 0 && f7a94 > Get<float>(mover, 0x448);
  if (env.Window(d.window, 0xffffffbf)) return true;
  const bool rising = !(0.0f >= d.vel.y);
  if (!ended && !low && rising) return false;
  if (env.Fall(d.vel)) return true;
  if (rising) return false;
  return env.Land();
}

void JumpToAirTargetDriverOnExit(JumpToAirTargetDriverEnv& env) {
  env.BaseOnExit();
  env.TargetUnlock();
}

void JumpToAirTargetUpdate(JumpToAirTargetDriver& d, float dt, JumpToAirTargetDriverEnv& env) {
  JumpToAirTargetPoint(d, env);
  JumpToAirTargetRetarget(d, env);
  JumpToAirTargetAction a{};
  // Before the clip's travel time the hero moves by the clip; after it along the arc.
  const sf before = sf(d.start) - sf(env.GraphTime());
  if (before > sf(0.0f)) {
    const Vec3 root = env.GraphRoot();
    const Mat4& m = env.Transform();
    a.move.x = float((sf(root.y) * m.r[1].x + sf(root.x) * m.r[0].x) + sf(root.z) * m.r[2].x);
    a.move.y = float((sf(root.y) * m.r[1].y + sf(root.x) * m.r[0].y) + sf(root.z) * m.r[2].y);
    a.move.z = float((sf(root.y) * m.r[1].z + sf(root.x) * m.r[0].z) + sf(root.z) * m.r[2].z);
  } else {
    const sf step = fmin_sse(sf(d.time), sf(dt));
    const sf vy0 = d.vel.y;
    const sf vy = step * sf(d.accel) + vy0;
    const sf mean = (vy + vy0) * sf(0.5f);
    d.vel.y = float(vy);
    a.move = {float(step * sf(d.vel.x)), float(step * mean), float(step * sf(d.vel.z))};
  }
  const bool target = env.Target();
  const Mat4& m = env.Transform();
  a.facing = {m.r[2].x, m.r[2].y, m.r[2].z};
  if (target) {
    const float* xf = env.TargetTransform();
    const Vec3 tp = xf ? Vec3{xf[0x30 / 4], xf[0x34 / 4], xf[0x38 / 4]} : Vec3{kNoPosition, kNoPosition, kNoPosition};
    const Vec3 pos = env.Position();
    const sf dz = sf(tp.z) - sf(pos.z);
    const sf dx = sf(tp.x) - sf(pos.x);
    const sf mx = fmax_sse(fmax_sse(fabs_bits(dz), sf(0.0f)), fabs_bits(dx));
    sf fx = dx, fz = dz;
    if (mx > sf(0.0f)) {
      const sf s = sf(1.0f) / mx;
      const sf x = dx * s;
      const sf z = dz * s;
      const sf inv = sf(1.0f) / sqrt_ss(z * z + x * x);
      fx = inv * x;
      fz = inv * z;
    }
    a.facing = {float(fx), 0.0f, float(fz)};
  }
  // The clip's rate: its arrival time is reached when the arc ends.
  sf rate = 0.0f;
  if (!(0.0f >= d.time)) {
    const sf t = env.GraphTime();
    rate = 1.0f;
    if (t >= sf(d.start)) rate = fmin_sse(fmax_sse((sf(d.arrive) - t) / sf(d.time), sf(0.0f)), sf(2.0f));
  }
  a.rate = float(rate);
  a.time = d.time;
  env.SendAction(a);
  const sf left = d.time;
  if (left > sf(dt) || !(dt >= 0.0f)) d.time = float(left - sf(dt));
  else d.time = 0.0f;
}

// ---- transition manager --------------------------------------------------------------------------------------------

bool TmJumpToAirTarget(uint32_t tm7c0, uint64_t target, bool force, uint32_t anim, uint32_t typeId, TmJumpToAirTargetEnv& env) {
  if ((tm7c0 >> 3) & 1) return false;
  if ((tm7c0 >> 5) & 1) return false;
  if (!force && !env.JumpPressed(kWindow)) return false;
  if (!target) {
    target = env.PickedTarget();
    if (!target) return false;
  }
  JumpToAirTargetRequest r = JumpToAirTargetRequestBase(typeId);
  r.target = target;
  if (anim) r.anim = anim;
  if (!env.Request(r)) return false;
  if (!env.F50E38()) env.JumpConsume();
  return true;
}

}  // namespace msm2::state
