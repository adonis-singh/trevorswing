// HeroStateAirFire / HeroStateAirFireLocal overrides (msm2/state_air_fire.h), from the disassembly.
#include <cmath>
#include <cstring>

#include "msm2/math.h"
#include "msm2/state_air_fire.h"

namespace msm2::state {

namespace {
constexpr uint64_t kAirFireLocalClass = 0xb2393e0;
constexpr float kFarPoint = -1048576.0f;  // the static default position 0xac3cc60 (0xc9800000 x3)
}  // namespace

void AirFireProcOnEnter(uint8_t& f474, AirFireProcEnterEnv& env) {
  env.OwnerSetMode3();
  env.OwnerSetMode1();
  env.SetTag(0x6db5aa73, 0x434dc07);
  env.SetStance(0x17ea5606);
  env.JumpProcOnEnter();
  f474 &= 0xbe;
  env.SetGraphSpeed(1.0f);
}

void AirFireProcOnExit(AirFireProcExitEnv& env) {
  env.JumpProcOnExit();
  if (env.HasOwner()) env.OwnerClear();
}

void AirFireLocalInit(AirFireLocal& l, AirFireLocalEnv& env) {
  env.JumpInit();
  l.timeScaleUndo = 1.0f;
  l.vyRate = 0.0f;
  l.flags &= 0xfc;
  l.fireTime = 0.0f;
}

void AirFireLocalOnEnter(AirFireLocal& l, const uint8_t* request, AirFireLocalEnv& env) {
  l.entity = env.HandleId(request + 0x9c);
  Vec3 aim;
  std::memcpy(&aim, request + 0xa4, sizeof aim);
  // vucomiss 0, x; jne: an unordered component counts as zero.
  const auto zero = [](float v) { return v == 0.0f || v != v; };
  if (zero(aim.x) && zero(aim.y) && zero(aim.z)) aim = env.ActorForward();
  l.aim = aim;
  const uint32_t charges = env.Charges();
  l.charges = charges < 1 ? 1 : charges;
  env.JumpOnEnter();
  env.PickerSet();
  AirFireSelectStep(l, true, env);
  env.Cache110Range();
  env.Listen();
}

void AirFireLocalOnExit(AirFireLocal& l, uint64_t next, AirFireLocalEnv& env) {
  env.JumpOnExit();
  if (env.HasManager()) env.ManagerExit();
  if (!(next != 0 && next == kAirFireLocalClass) && env.HasCache208()) env.Cache208Exit();
  if (env.HasCache178()) env.Cache178Exit();
  env.Cache110Exit();
  if (l.flags & 2) {
    l.flags &= 0xfd;
    if (env.HasCamera()) {
      for (int which = 0; which < 2; which++) {
        if (const uint64_t e = env.Entity(env.CameraHandle(which)))
          if (const uint64_t comp = env.FocusComponent(e)) env.FocusRelease(comp);
      }
    }
  }
}

bool AirFireVf25(AirFireLocal&, AirFireLocalEnv& env) {
  if (!env.ManagerFiringOver()) return true;
  const float t = env.TimeInState();
  return !(t >= 0.3f);  // vcomiss; setb: unordered counts as below
}

bool AirFireVf26(AirFireLocal& l, AirFireLocalEnv& env) {
  if (AirFireVf25(l, env)) return false;
  return env.JumpVf26();
}

bool AirFireVf27(AirFireLocal& l, AirFireLocalEnv& env) {
  // vcomiss 0, f6dc; jbe: needs 0 > f6dc; vcomiss 0, f3cc; jae: an unordered f3cc continues.
  if (!(0.0f > env.MoverF6dc())) return false;
  if (0.0f >= l.fireTime) return false;
  return !AirFireVf25(l, env);
}

bool AirFireVf29(AirFireLocal& l, AirFireLocalEnv& env) {
  l.jump.f250 = env.JumpGravity();
  return env.JumpVf29();
}

bool AirFireLocalCheck(AirFireLocal& l, AirFireLocalEnv& env) {
  if (!AirFireVf25(l, env)) {
    // vf66 0x1221d40 returns true.
    if (env.Tm688()) return true;
  }
  return env.JumpChecks();
}

void AirFireSelectStep(AirFireLocal& l, bool force, AirFireStepEnv& env) {
  uint32_t charges = env.Charges();
  if (charges < 1) charges = 1;
  if (!force && charges == l.charges) return;
  const uint32_t count = env.StepCount();
  if (count == 0) return;
  uint32_t last = count - 1;
  int32_t want = int32_t(charges - 1);
  int32_t clamped = want > 0 ? want : 0;
  uint32_t index = last;
  if (int64_t(clamped) < int64_t(uint64_t(last))) index = uint32_t(clamped);
  const AirFireStep s = env.Step(index);
  l.maxSpeed = s.maxSpeed;
  l.thrust = s.startThrust;
  l.thrustTime = s.thrustTime;
  float slope = 0.0f;
  if (s.thrustTime > 0.0f) slope = float((sf(s.endThrust) - sf(s.startThrust)) / sf(s.thrustTime));
  l.thrustSlope = slope;
  l.gravity = fabs_bits(s.startGravity);
  l.gravityTime = s.gravityTime;
  l.timeScaleUndo = s.timeScaleUndo;
  l.charges = charges;
}

void AirFireVf60(AirFireLocal& l, Vec3* fin, float dt, const AirFireGlobals& g, AirFireLocalEnv& env) {
  if (l.flags & 1) {
    if (!env.Cache0xb0(4)) {
      l.flags &= 0xfe;
      l.jump.vy = l.vyRate;
    }
  }
  sf step = dt;
  if (l.jump.type == 0x31) step = sf(dt) / ((sf(env.ActorTimeScale()) - sf(1.0f)) * sf(l.timeScaleUndo) + sf(1.0f));
  bool boosted = false;
  if (l.thrustTime > 0.0f) {
    const sf base = l.thrust;
    const sf vy = l.jump.vy;
    const sf next = fmax_sse(step * sf(l.thrustSlope) + base, sf(0.0f));
    l.thrust = float(next);
    if (!(float(vy) >= l.maxSpeed)) {  // vcomiss vy, max; jae: unordered falls through
      l.jump.vy = float(fmin_sse((next + base) * sf(0.5f) * step + vy, sf(l.maxSpeed)));
      boosted = true;
    }
    l.thrustTime = float(sf(l.thrustTime) - step);
  }
  float gt = l.gravityTime;
  const bool gtPositive = gt > 0.0f;
  if (gtPositive) {
    if (boosted) {
      l.jump.gravity = l.gravity;
      l.jump.f250 = l.gravity;
    }
    gt = float(sf(gt) - step);
    l.gravityTime = gt;
  }
  if (!(gt >= 0.0f)) {  // vcomiss gt, 0; jae
    const float g0 = env.JumpGravity();
    const float v = MoveTowards(l.jump.gravity, g0, 50.0f, float(step));
    l.jump.gravity = v;
    l.jump.f250 = v;
  }
  env.BaseGravity(fin, float(step));
  const float d1 = float(g.d6a0);
  if (0.0f < d1) {
    const float d2 = float(g.d6e8);
    const sf q = sf(d2) / sf(d1);
    if (sf(0.0f) < q) l.vyRate = float(sf(fin->y) / q);
  }
}

void AirFireLocalBatchStep(AirFireLocal& l, float dt, AirFireLocalEnv& env) {
  if (const uint64_t e = env.Entity(l.entity)) {
    Vec3 target;
    if (!env.EntityPosition(e, &target)) target = {kFarPoint, kFarPoint, kFarPoint};
    const Vec3 pos = env.ActorPosition();
    sf z = sf(target.z) - sf(pos.z);
    sf x = sf(target.x) - sf(pos.x);
    const sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
    if (sf(0.0f) < m) {
      const sf s = sf(1.0f) / m;
      const sf sx = s * x, sz = s * z;
      const sf len = sqrt_ss(sz * sz + sx * sx);
      const sf k = sf(1.0f) / len;
      x = k * sx;
      z = k * sz;
    }
    l.aim = {float(x), 0.0f, float(z)};
  }
  if (env.OwnerFlag()) l.fireTime = 0.0f;
  else l.fireTime = float(sf(dt) + sf(l.fireTime));
  AirFireSelectStep(l, false, env);
  env.DriverUpdate(dt);
}

void AirFireLocalBatchA(AirFireLocal* const* list, int n, float dt, AirFireLocalEnv& env) {
  for (int i = 0; i < n; i++) {
    AirFireLocal& l = *list[i];
    const uint8_t f = reinterpret_cast<const uint8_t*>(&l)[0x25];
    if ((f & 2) == 0 && (f & 1) != 0) AirFireLocalBatchStep(l, float(sf(dt) * sf(l.jump.dtScale)), env);
  }
}

void AirFireLocalEvent(AirFireLocal& l, AirFireLocalEnv& env) {
  if (l.jump.type != 0x31) return;
  env.Cache178Set();
  const uint8_t old = l.flags;
  l.flags = old | 1;
  if (old & 2) return;
  l.flags = old | 3;
  for (int which = 0; which < 2; which++) {
    if (const uint64_t e = env.Entity(env.CameraHandle(which)))
      if (const uint64_t comp = env.FocusComponent(e)) env.FocusSet(comp);
  }
}

}  // namespace msm2::state
