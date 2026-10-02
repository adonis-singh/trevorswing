// HeroStateJumpLocal camera callback 0x12ec730 / 0x12ec760 (msm2/jump_camera.h).
#include "msm2/jump_camera.h"

namespace msm2::state {
namespace {

float Neg(float x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x) ^ 0x80000000u); }

constexpr float kRise = 1.1f;   // .data 0x99e81cc, read only
constexpr float kDrop = 2.5f;   // .data 0x99e7660, read only
const Vec3 kNoBounds{0.0f, -1048576.0f, 0.0f};  // .rdata 0x52f8f30

}  // namespace

bool ViewPlanes_Contain(const ViewPlanes& v, const Vec3& p, float r) {
  for (const Vec4& n : v.p)
    if (!(((r + n.w) + p.z * n.z) + (p.y * n.y + p.x * n.x) > 0.0f)) return false;
  return true;
}

void JumpCamera_Update(FallDriver& s, const predict::TrajectoryResult& land, const mover::MoverStandard& m, float dt,
                       JumpCameraEnv& env) {
  const Mat4 target = env.CameraTarget();
  const Vec3 off = env.CameraTargetOffset();
  Vec3 t{target.r[3].x - off.x, target.r[3].y - off.y, target.r[3].z - off.z};
  if (s.camMatrixOn) t = {s.camMatrix.r[3].x, s.camMatrix.r[3].y, s.camMatrix.r[3].z};
  Vec3 p = env.Position();
  float ceilGap = land.ceilGap, ceilUp = land.ceilUp, ceilGapT = fmax_sse(land.ceilGapT - land.step, 0.0f);
  const float clampC = m.pubPointC.y;
  float clampY, floor;
  if (m.pubValidB) {
    clampY = m.pubPointB.y;
    floor = (clampY + kRise) - env.CameraHeight();
  } else {
    clampY = -1e30f;
    floor = -1000.0f;
  }
  if (!(ceilUp - clampY >= 0.75f) || p.y - ceilUp > 40.0f) {
    ceilGap = 1e30f;
    ceilUp = 1e30f;
    ceilGapT = 1000.0f;
  }

  if (!s.f368) {
    float y = land.land.y;
    const float tLand = land.hit ? land.timeToLand : 0.0f;
    const float floorUp = land.floorUp - 1.2f;
    float tUp;
    if (floorUp > y) {
      tUp = land.floorT;
      y = floorUp;
    } else {
      tUp = tLand;
    }
    float rise = 0.0f;
    if (y > t.y) {
      const float vy = s.vy, tPeak = vy / s.gravity;
      bool direct = false;
      if (vy > 0.0f && !(tPeak > tUp)) {
        const float gap = y - t.y;
        if (vy * 0.5f * tPeak >= gap) {
          rise = fmax_sse(fmin_sse(vy * dt, gap), 0.0f);
          direct = true;
        }
      }
      if (!direct) {
        float k = 1.0f;
        if (tUp > 0.05f) k = fmin_sse(fmax_sse(dt / (tUp - 0.05f), 0.0f), 1.0f);
        rise = (y - t.y) * k;
      }
    }
    p.y = fmax_sse(t.y + rise, floor);
    env.CameraAt(p);
    s.f1c0 = p;
    bool hidden = false;
    if (const ViewPlanes* v = env.View()) {
      const bool hero = ViewPlanes_Contain(*v, env.Position(), 0.1f);
      Vec3 c = kNoBounds;
      if (const ActorBounds* b = env.Bounds()) {
        const Vec3& l = b->center;
        const Mat4& x = b->m;
        c = {((l.y * x.r[1].x + l.x * x.r[0].x) + l.z * x.r[2].x) + x.r[3].x,
             ((l.x * x.r[0].y + l.y * x.r[1].y) + l.z * x.r[2].y) + x.r[3].y,
             ((l.y * x.r[1].z + l.x * x.r[0].z) + l.z * x.r[2].z) + x.r[3].z};
      }
      hidden = !(hero && ViewPlanes_Contain(*v, c, 0.1f));
    }
    const bool fallen = s.startY - env.Position().y > 2.7f;
    const bool below = p.y - 0.01f > env.Position().y && 0.0f > s.vy;
    if (hidden || fallen || below) s.f368 = 1;
  }

  if (s.f368) {
    const float lift = fmin_sse((t.y - s.f1c0.y) + s.f1fc.x, 0.0f);
    const float baseY = t.y - lift;
    s.f1fc.x = lift;
    const Vec3 hero = env.Position();
    const float dy = hero.y - baseY, dz = hero.z - t.z, dx = hero.x - t.x;
    const float mx = m.actorDelta.x - m.pub178.x, my = m.actorDelta.y - m.pub178.y, mz = m.actorDelta.z - m.pub178.z;
    float ox, oz;
    if (!(dx * mx + dz * mz >= 0.0f)) {
      s.f1fc.z = 0.0f;
      ox = 0.0f;
      oz = 0.0f;
    } else {
      float ex = dx - mx, ey = 0.0f, ez = dz - mz;
      if (!s.f372) {
        const Vec3 e = SpringStepV({0.0f, 0.0f, 0.0f}, {ex, 0.0f, ez}, &s.f1fc.z, -3.0f, -20.0f, 8.0f, dt);
        ex = e.x;
        ey = e.y;
        ez = e.z;
      }
      ox = ex + mx;
      oz = ez + mz;
      const float lHero = float(LenXZ_MaxZX(dx, dz)), lOut = float(LenXZ_MaxZX(ox, oz));
      if (lOut > lHero) {
        const float l2 = (ey * ey + ox * ox) + oz * oz;
        const float k = lHero / float(sqrt_ss(sf(l2)));
        const bool tiny = l2 < 1e-15f;
        ox = tiny ? lHero : ox * k;
        oz = tiny ? 0.0f : oz * k;
      }
    }
    float oy;
    const float sMove = 0.0f <= my ? 1.0f : -1.0f, sHero = 0.0f <= dy ? 1.0f : -1.0f;
    if (sHero == sMove) {
      const float move = fmin_sse(fabs_bits(dy), fabs_bits(my)) * sMove;
      float e = dy - move;
      if (!s.f372) e = SpringStep(0.0f, e, &s.f1fc.y, -3.0f, -20.0f, 8.0f, dt);
      oy = e + move;
    } else {
      s.f1fc.y = 0.0f;
      oy = 0.0f;
    }
    Vec3 out{ox + t.x, oy + baseY, oz + t.z};
    float low = m.capsule.highHeight - kDrop;
    if (!(clampC - ceilUp >= 0.05f)) low = low + m.capsule.radius;
    const float high = ceilGap - kDrop;
    float h = s.f1fc.x;
    if (high > h) {
      h = MoveTowards(h, 0.0f, 1.0f, dt);
      s.f1fc.x = h;
    }
    const float c = fmax_sse(fmin_sse(h, high), low);
    if (!(c >= h)) {
      const float tc = fmin_sse(fmax_sse(ceilGapT, 0.3f), 0.5f);
      h = fmin_sse(fmax_sse(dt / tc + h / c, 0.0f), 1.0f) * c;
      s.f1fc.x = h;
    }
    h = fmax_sse(Neg(fabs_bits(m.heightGround)), h);
    s.f1fc.x = h;
    out.y = fmax_sse(h + out.y, floor);
    env.CameraAt(out);
    s.f1c0 = out;
  }
  env.Carry() = s.f1fc;
}

void JumpCamera_Callback(FallDriver& s, const predict::TrajectoryResult& land, const mover::MoverStandard& m, float dt,
                         JumpCameraEnv& env) {
  JumpCamera_Update(s, land, m, dt, env);
  s.f372 = 0;
  s.camMatrixOn = 0;
}

}  // namespace msm2::state
