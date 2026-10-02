// HeroStateVaultDismount processor and HeroStateVaultDismountLocal driver (docs/re/abilities/sprint-mount.md).
#include "msm2/state_vault_dismount.h"

namespace msm2::state {
namespace {

constexpr uint32_t kExitEvent = 0x3bff28c9, kIdleEvent = 0x372bbe14, kReleaseEvent = 0xaf644be4;
constexpr uint32_t kCameraBone = 0x6fa4c3e9;

Vec3 Xyz(const Vec4& v) { return {v.x, v.y, v.z}; }

// vcmpltss + blend: a missing event (negative) is 1e30.
float EventOr1e30(float t) { return t < 0.0f ? 1e30f : t; }

// UpdateCollision 0x133d710: the results of last frame's sweeps, the root motion left to the release event, the
// release, and this frame's sweeps ahead (wall) and then down past the wall (ground).
void UpdateCollision(VaultDismountProc& p, VaultDismountWorld& w) {
  const Mat4 a = w.ActorMatrix();
  const Vec4 u = a.r[1], f = a.r[2], o = a.r[3];
  sf far = 1e30f;
  bool landed = false;
  if (w.SweepReady(p.wallSweep)) {
    if (const uint64_t r = w.SweepResult(&p.wallSweep)) {
      const Vec3 h = w.HitPosition(r);
      const sf d = ((sf(h.x) - o.x) * f.x + sf(f.y) * (sf(h.y) - o.y)) + sf(f.z) * (sf(h.z) - o.z);
      far = fmax_sse(d - 0.4f, sf(0.0f));
    }
    if (const uint64_t r = w.SweepResult(&p.groundSweep)) {
      p.land = w.HitPosition(r);
      landed = true;
    }
  }
  const AnimClip* c = w.CurrentClip();
  if (!c) return;
  const Vec3 rest = w.RootDelta(float(sf(c->prevPhase) * c->duration), p.releaseT < 1e30f ? p.releaseT : 100.0f);
  far = fmin_sse(sf(rest.z), far);
  p.rest = rest;
  if (!(p.flags & 2) && float(sf(c->phase) * c->duration) >= p.releaseT) {
    p.flags |= 2;
    w.MoverFlags(false, false, false);
    p.flags &= ~4;
  }
  if (p.flags & 4) {
    const sf d = rest.z;
    const Vec3 from{o.x, float(sf(o.y) + 1.0f), o.z};
    const Vec3 to{float(sf(f.x) * d + o.x), float((sf(f.y) * d + o.y) + 1.0f), float(sf(o.z) + sf(f.z) * d)};
    p.wallSweep = w.Sweep(0.3f, from, to);
    const Vec3 down{float(sf(f.x) * far + from.x), float(sf(f.y) * far + from.y), float(sf(f.z) * far + from.z)};
    p.groundSweep = w.Sweep(p.radius, down, {down.x, float(sf(down.y) - 10.0f), down.z});
  }
  if (!(p.flags & 1) && landed) {
    p.flags |= 1;
    const sf h = ((sf(o.x) - p.land.x) * u.x + (sf(o.y) - p.land.y) * u.y) + (sf(o.z) - p.land.z) * u.z;
    w.GraphVar(0xf6e5e8c1, float(h));
  }
}

// 0x133e4f0: the exit times and outro clips of the request's clip.
void ClipConfig(VaultDismountDriver& d, uint32_t anim, VaultDismountDriverWorld& w) {
  d.exitT = d.idleT = 1e30f;
  uint32_t h;
  if (const AnimClip* c = w.ClipFor(anim, &h)) {
    d.exitT = EventOr1e30(w.Range(c, kExitEvent));
    d.idleT = EventOr1e30(w.Range(c, kIdleEvent));
    d.moveExit = w.Range(c, kReleaseEvent) >= 0.0f;
    SprintMountEvent e;
    if (w.ClipEvent(c, &e)) {
      d.clipExit = e.clipExit;
      d.clipIdle = e.clipIdle;
      d.moveExit = d.moveExit && !e.land;
    }
  }
  w.ClipDone(h);
}

}  // namespace

void VaultDismountOnEnter(VaultDismountProc& p, const VaultDismountData& d, VaultDismountWorld& w) {
  w.BaseOnEnter();
  p.flags &= ~1;
  p.anim = d.anim;
  p.land = w.ActorPosition();
  p.rest = {0.0f, 0.0f, 0.0f};
  p.wallSweep = p.groundSweep = 0xffff;
  p.radius = 0.0f <= d.radius ? d.radius : 0.2f;
  w.SetProcFlags();
  p.graph = w.GraphHandle();
  w.Request(p.anim);
  p.exitT = p.releaseT = 1e30f;
  uint32_t h;
  if (const AnimClip* c = w.ClipFor(p.anim, &h)) {
    p.exitT = EventOr1e30(w.Range(c, kExitEvent));
    const float r = w.Range(c, kReleaseEvent);
    p.releaseT = r >= 0.0f ? r : p.exitT;
  }
  w.ClipDone(h);
  w.MoverFlags(d.bits & 1, true, true);
  p.flags = (p.flags & ~2) | 4;
  w.FallMode();
  w.TraversalEnter();
  w.Message(0x9d031696);
}

void VaultDismountOnExit(VaultDismountWorld& w) {
  w.BaseOnExit();
  w.MoverFlags(false, false, false);
  if (w.Traversal()) w.TraversalExit();
  w.Message(0xb2bf1846);
}

// The root step turned into the actor frame; its height is scaled so the drop left (land.y - y) is covered in
// the time the clip's own vertical motion to the release event takes.
void VaultDismountUpdate(VaultDismountProc& p, VaultDismountWorld& w) {
  UpdateCollision(p, w);
  const sf ry = fabs_bits(p.rest.y);
  const Vec3 s = w.RootStep();
  const Mat4 a = w.ActorMatrix();
  const sf dy = sf(p.land.y) - a.r[3].y;
  const sf k = ry > sf(0.001f) ? fabs_bits(sf(s.y)) / ry : sf(1.0f);
  const Vec3 step{float((sf(a.r[0].x) * s.x + sf(a.r[1].x) * s.y) + sf(a.r[2].x) * s.z), float(k * dy),
                  float((sf(a.r[0].z) * s.x + sf(a.r[1].z) * s.y) + sf(a.r[2].z) * s.z)};
  w.Move(step, Xyz(a.r[2]));
}

void VaultDismountDriverOnEnter(VaultDismountDriver& d, const VaultDismountData& r, VaultDismountDriverWorld& w) {
  w.BaseOnEnter();
  d.camTarget = w.CameraTarget();
  w.CameraMode();
  w.CameraTargetAt(d.camTarget, false);
  d.facing = 0;
  d.camDir = w.CameraDirection();
  d.clipExit = d.clipIdle = 0;
  d.moveExit = 0;
  d.camFacing = (r.bits >> 1) & 1;
  d.dir = r.dir;
  ClipConfig(d, r.anim, w);
  w.RegisterCamera();
}

bool VaultDismountCheckTransitions(const VaultDismountDriver& d, VaultDismountDriverWorld& w) {
  const float t = w.LayerTime();
  const bool done = w.LayerDone();
  const bool atExit = t >= d.exitT, atIdle = t >= d.idleT;
  if (!atExit && !atIdle && !done) return false;
  if (!d.moveExit) {
    if (!w.MoverF716()) {
      if (!w.TmStick()) {
        if (w.RequestLandIdle(d.clipIdle, uint8_t((w.LookHash() == 0x248b72be) + 1))) return true;
      } else if (w.RequestLand(d.clipExit, uint8_t((w.LookHash() == 0x248b72be) + 1))) {
        return true;
      }
    }
    return done && w.TmB0();
  }
  if ((done || atExit) && w.Tm70(uint8_t((d.clipExit != 0) + 1), d.clipExit)) return true;
  if (w.Tm6f0(w.Strafe())) return true;
  if (w.Tm68(d.clipIdle)) return true;
  return done && w.TmB0();
}

void VaultDismountDriverOnExit(const VaultDismountDriver& d, VaultDismountDriverWorld& w) {
  if (w.CameraHandle() == d.facing) w.CameraRelease();
  w.BaseOnExit();
}

void VaultDismountDriverUpdate(VaultDismountDriverWorld& w) { w.Tm113a470(fmax_sse(0.2f, w.TimeInState())); }

// The camera follows the bone; its height eases to the landing height over the time left to the exit event.
void VaultDismountCamera(VaultDismountDriver& d, float dt, VaultDismountDriverWorld& w) {
  if (!w.Graph()) return;
  const AnimClip* c = w.CurrentClip();
  if (!c) return;
  const VaultDismountProc& p = w.Processor();
  const sf dur = c->duration;
  const sf left = fmax_sse(fmin_sse(sf(d.exitT), dur) - dur * c->prevPhase, sf(0.0f));
  const sf k = left >= sf(0.001f) ? Sat(sf(dt) / left) : sf(1.0f);
  sf y = d.camTarget.y;
  if (w.TimeInState() >= 0.1f) y = (sf(p.land.y) - y) * k + y;
  const Mat4 m = Mul(w.SampleBone(c, float(sf(c->phase) * dur), kCameraBone), w.ActorMatrix());
  d.camTarget = {m.r[3].x, float(y), m.r[3].z};
  w.CameraTargetAt(d.camTarget, true);
  if (!d.camFacing) return;
  if (w.FacingUpdate(d.facing, d.dir)) return;
  d.facing = w.FacingCreate(d.dir);
}

}  // namespace msm2::state
