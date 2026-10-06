// The rope manager: handles, create 0xaabd20 with Hero vf+0x70 0x10eb190, acquire 0xaac7a0, the far end setters
// 0xab5290 / 0xab2800 / 0xab51d0 / 0xab5230, the slot change 0xab5170 with Hero vf+0x78 0x10eb640, the release
// 0xaae910 / 0xab25e0, and the per-frame update (Hero vf10 0x10e9550, base vf10 0xaaad00).
#include <cstdlib>
#include <cstring>

#include "msm2/webline.h"
#include "msm2/webline_cone.h"

namespace msm2::webline {

namespace {

const sf kZero = 0.0f, kOne = 1.0f;

Rope* Ropes(RopeManager& m) { return reinterpret_cast<Rope*>(m.ropes); }

// The engine's x86 timer: true when t has run out this frame (t <= dt with dt >= 0); else t -= dt.
bool RunOut(float* t, sf dt) {
  const sf v = *t;
  if (v > dt || !(dt >= kZero)) {
    *t = float(v - dt);
    return false;
  }
  return true;
}

// Hero vf+0x70 0x10eb190 (the base 0xaab380 before it only sets instance visibility).
void InitRecord(RopeManager& m, const Rope& r, RopeCalls& c) {
  HeroRope& rec = c.Record(m, r.index);
  rec.slot2 = -1;
  rec.grab = 0;
  rec.grab_rate = 0;
  rec.strands_on = (c.SuitFlag() || c.ForceStrands()) && r.cfg != 0 && c.Config(r.cfg).strands;
  if (!rec.strands_on) return;
  for (int k = 0; k < 3; k++) {
    rec.strand_inst[k] = c.StrandInstance(m);
    rec.strand_count[k] = 0;
  }
}

// 0xab2800(r, entity, &p, local).
void FarEntity(Rope& r, uint32_t entity, const Vec3& p, bool local, RopeCalls& c) {
  Vec3 q = p;
  EntityRef e;
  if (!local && c.Entity(entity, &e)) {
    const Mat3 M = {{{e.world.r[0].x, e.world.r[0].y, e.world.r[0].z},
                     {e.world.r[1].x, e.world.r[1].y, e.world.r[1].z},
                     {e.world.r[2].x, e.world.r[2].y, e.world.r[2].z}}};
    const sf dx = sf(p.x) - e.pos.x, dz = sf(p.z) - e.pos.z, dy = sf(p.y) - e.pos.y;
    const Mat3 I = Inverse(M);
    q.x = float((dy * I.r[1].x + dx * I.r[0].x) + dz * I.r[2].x);
    q.y = float((dx * I.r[0].y + dy * I.r[1].y) + dz * I.r[2].y);
    q.z = float((dx * I.r[0].z + dy * I.r[1].z) + dz * I.r[2].z);
  }
  r.far_local = q;
  r.far_entity = entity;
  r.far_joint = 0;
}

// Base vf10 0xaaad00.
void UpdateBase(RopeManager& m, sf dt, RopeCalls& c) {
  if (m.release_handle != 0) {
    if (RunOut(&m.release_timer, dt)) {
      m.release_timer = 0;
      if (Rope* r = Lookup(m, m.release_handle)) Release(m, *r, false, c);
      m.release_handle = 0;
    }
  }
  if (m.live != 0 || (m.flags & 2)) c.RefreshSlots(m);
  Vec3 up;
  if (c.UpSource(&up)) {
    const Vec3 prev = m.up;
    m.up = up;
    // ucomiss with jne: a NaN component compares equal.
    const auto same = [](float a, float b) { return !(a < b || a > b); };
    if (same(prev.x, up.x) && same(prev.y, up.y) && same(prev.z, up.z)) m.up_turn = {0, 0, 0, 1};
    else m.up_turn = QuatFromTo(prev, m.up);
  }
  Rope* ropes = Ropes(m);
  for (uint32_t i = 0; i < m.rope_count && m.live != 0; i++) {
    Rope& r = ropes[i];
    if (sf(r.delay) > kZero && RunOut(&r.delay, dt)) {
      r.delay = 0;
      Release(m, r, false, c);
      continue;
    }
    if (r.kind == 0) continue;
    if (r.kind == 7) c.EventRope(m, r);  // 0xaaea70: the tracking, then 0xaafef0
    UpdateRope(m, r, float(dt), c);
  }
  for (uint32_t i = 0; i < m.rope_count && m.live != 0; i++) {
    Rope& r = ropes[i];
    if ((r.flags & 1) && r.cb_a00 != 0) c.Callback(m, r);
  }
  c.Submit(m);
}

}  // namespace

Rope* Lookup(RopeManager& m, uint32_t handle) {
  const uint32_t i = handle & 0xffff;
  if (i >= m.rope_count) return nullptr;
  Rope& r = Ropes(m)[i];
  if (!(r.flags & 1) || r.gen != uint16_t(handle >> 16) || r.gen == 0) return nullptr;
  return &r;
}

uint32_t Create(RopeManager& m, int32_t kind, int32_t slot, uint64_t cfg, RopeCalls& c) {
  m.flags = uint8_t((m.flags & ~1) | (c.SuitFlag() ? 1 : 0));
  Rope* ropes = Ropes(m);
  int32_t free = -1, oldest = -1;
  sf most = -1.0f;
  for (uint32_t i = 0; i < m.rope_count; i++) {
    if (ropes[i].kind == 0) {
      free = int32_t(i);
      break;
    }
    if ((ropes[i].flags & 2) && sf(ropes[i].released) > most) {
      oldest = int32_t(i);
      most = ropes[i].released;
    }
  }
  const int32_t idx = free < 0 ? oldest : free;
  if (idx == -1) return 0;
  Rope& r = ropes[idx];
  if (r.kind != 0) KillRope(m, r, c);
  if (cfg == 0 && (cfg = c.KindConfig(kind)) == 0) return 0;
  m.live++;
  const uint16_t gen = uint16_t(r.gen + 1);
  std::memset(&r, 0, sizeof r);
  r.index = uint16_t(idx);
  r.gen = gen;
  r.kind = kind;
  r.slot = slot;
  r.flags = 0x49;
  r.cfg = cfg;
  const RopeConfig& k = c.Config(cfg);
  r.width = k.width;
  r.wave_scale = 1;
  r.f870 = k.f3c;
  r.f988 = r.width;
  r.f98c = -1;
  r.fa10 = -1;
  r.f878 = 3;
  const int order[9] = {0, 1, 3, 4, 5, 6, 2, 7, 8};
  for (int i = 0; i < 9; i++) r.copied[i] = k.copied[order[i]];
  uint8_t* block = m.render_block[m.flags & 1];
  std::memcpy(&r.f8a0, block + 0xa0, 4);
  r.block[0] = reinterpret_cast<uint64_t>(block);
  r.block[1] = reinterpret_cast<uint64_t>(block + 0x40);
  r.block[2] = reinterpret_cast<uint64_t>(block + 0x60);
  r.inst[0] = c.TubeInstance(m);
  if (m.cap_asset < 0) r.inst[1] = c.CapInstance(m);
  const int64_t splat = (m.flags & 1) && m.splat_asset[1] < 0 ? m.splat_asset[1] : m.splat_asset[0];
  if (k.splat_on && splat < 0) {
    r.splat = c.SplatInstance(m, splat);
    for (int32_t& f : r.f944) f = -1;
    Vec3 t;
    if (c.SplatJoint(r.splat, &t)) r.splat_size = Len(t);
    r.splat_state = kind == 7 ? 1 : 2;
    r.cap_joint = -1;
    r.f932 = k.f175;
  }
  r.f8e0 = c.SoundEntity(m);
  InitRecord(m, r, c);
  return uint32_t(gen) << 16 | uint32_t(idx);
}

bool Acquire(RopeManager& m, uint32_t* handle, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user, uint32_t f984,
             RopeCalls& c) {
  if (Lookup(m, *handle)) return true;
  *handle = Create(m, kind, slot, cfg, c);
  Rope* r = Lookup(m, *handle);
  if (!r) return false;
  r->user = user;
  r->f984 = f984;
  r->count = 1;
  r->fixed_count = 0;
  r->age = 0;
  r->released = 0;
  r->phase1 = 0;
  r->phase2 = 0;
  r->travel = 0;
  r->delay = -1;
  r->width = c.Config(r->cfg).width;
  return true;
}

void SetFarEntity(RopeManager& m, uint32_t handle, uint32_t entity, const Vec3& p, bool local, RopeCalls& c) {
  if (Rope* r = Lookup(m, handle)) FarEntity(*r, entity, p, local, c);
}

void SetFarPoint(RopeManager& m, uint32_t handle, const Vec3& p) {
  Rope* r = Lookup(m, handle);
  if (!r) return;
  r->far_entity = 0;
  r->far_joint = 0;
  r->far_local = p;
}

void SetFarJoint(RopeManager& m, uint32_t handle, uint32_t entity, uint32_t joint) {
  Rope* r = Lookup(m, handle);
  if (!r) return;
  r->far_local = {0, 0, 0};
  r->far_entity = entity;
  r->far_joint = joint;
}

void SetSlot(RopeManager& m, uint32_t handle, int32_t slot, RopeCalls& c) {
  Rope* r = Lookup(m, handle);
  if (!r || r->slot == slot) return;
  r->slot = slot;
  HeroRope& rec = c.Record(m, r->index);
  if (rec.slot2 != r->slot) return;
  if (rec.slot2 == 0) rec.slot2 = 1;
  else if (rec.slot2 == 1) rec.slot2 = 0;
}

void Release(RopeManager& m, Rope& r, bool now, RopeCalls& c) {
  if (r.inst[2] != 0) c.Fade(r.inst[2], fmin_sse(c.Config(r.cfg).release_time, 0.25f));
  if (r.inst[4] != 0) c.Fade(r.inst[4], fmax_sse(c.Config(r.cfg).release_time, 0.0f));
  if (r.user & 0x20) {
    if (r.flags & 0x20) return;
    r.released = 0;
    r.flags = uint8_t((r.flags & 0xfd) | 0x24);
    return;
  }
  if ((r.flags2 & 1) || c.Config(r.cfg).release_kills || now) return KillRope(m, r, c);
  if (r.flags & 2) return;
  r.released = 0;
  r.flags = uint8_t((r.flags & 0x79) | 6);
  const RopeConfig& k = c.Config(r.cfg);
  if (k.dissolve < 0) r.sound = c.DissolveSound(k);
}

void ReleaseHandle(RopeManager& m, uint32_t* handle, bool now, bool keep, RopeCalls& c) {
  if (Rope* r = Lookup(m, *handle)) Release(m, *r, now, c);
  if (!keep) *handle = 0;
}

void ReleaseAfter(RopeManager& m, const uint32_t* handle, float t) {
  m.release_timer = t;
  m.release_handle = *handle;
}

void SingleHand(RopeManager& m, uint32_t handle, RopeCalls& c) {
  if (Lookup(m, handle)) c.Record(m, uint16_t(handle)).slot2 = -1;
}

void TwoHands(RopeManager& m, uint32_t handle, RopeCalls& c) {
  Rope* r = Lookup(m, handle);
  if (!r) return;
  HeroRope& rec = c.Record(m, uint16_t(handle));
  if (r->slot == 0) rec.slot2 = 1;
  else if (r->slot == 1) rec.slot2 = 0;
}

void SetGrabTime(RopeManager& m, uint32_t handle, float t, RopeCalls& c) {
  Rope* r = Lookup(m, handle);
  if (!r) return;
  c.Record(m, r->index).grab_rate = t >= 1e-4f ? float(kOne / sf(t)) : 100000.0f;
}

void DelayRelease(RopeManager& m, uint32_t h0, uint32_t h1, float t, RopeCalls& c) {
  if (m.delayed[0] != h0 && m.delayed[0] != h1) ReleaseHandle(m, &m.delayed[0], false, false, c);
  if (m.delayed[1] != h0 && m.delayed[1] != h1) ReleaseHandle(m, &m.delayed[1], false, false, c);
  m.delayed[0] = h0;
  m.delayed[1] = h1;
  m.delay_timer = fmin_sse(t, 2.0f);
}

void ReleaseDelayed(RopeManager& m, RopeCalls& c) {
  ReleaseHandle(m, &m.delayed[0], false, false, c);
  ReleaseHandle(m, &m.delayed[1], false, false, c);
  m.delayed[0] = m.delayed[1] = 0;
  m.delay_timer = -1;
}

void TakeDelayed(RopeManager& m, uint32_t* h0, uint32_t* h1) {
  *h0 = m.delayed[0];
  *h1 = m.delayed[1];
  m.delayed[0] = m.delayed[1] = 0;
  m.delay_timer = -1;
}

// 0xaae010 / 0xaae380's search: the first kind-7 rope of the hand (or any hand for -1) not released, as a handle
// (index | generation << 16), 0 without one.
uint32_t FindEventRope(RopeManager& m, int32_t hand) {
  Rope* ropes = Ropes(m);
  for (uint32_t i = 0; i < m.rope_count; i++) {
    const Rope& r = ropes[i];
    if (r.kind == 7 && (hand == r.slot || hand == -1) && !(r.flags & 2)) return uint32_t(r.gen) << 16 | i;
  }
  return 0;
}

void RopeAttachEvent(RopeManager& m, int32_t hand, float autoRelease, uint64_t cfg, RopeCalls& c) {
  if (Rope* old = Lookup(m, FindEventRope(m, hand))) Release(m, *old, false, c);
  Rope* r = Lookup(m, Create(m, 7, hand, cfg, c));
  if (!r) return;
  uint64_t k = cfg;
  if (k == 0 && (k = c.KindConfig(r->kind)) == 0) return;
  r->delay = autoRelease;
  r->count = 1;
  r->fixed_count = 0;
  r->age = 0;
  r->released = 0;
  r->phase1 = 0;
  r->phase2 = 0;
  r->travel = 0;
  r->cfg = k;
  r->width = c.Config(k).width;
}

void RopeReleaseEvent(RopeManager& m, int32_t hand, RopeCalls& c) {
  if (Rope* r = Lookup(m, FindEventRope(m, hand))) Release(m, *r, false, c);
}

void TrackEventRope(RopeManager& m, Rope& r, RopeCalls& c, ConeCalls& cc) {
  const Vec3 start = Slot(m, m.web_start, r.slot, c), end = Slot(m, m.web_end, r.slot, c);
  if ((r.flags & 2) || r.splat_state > 1) return;
  r.far_entity = 0;
  r.far_joint = 0;
  r.far_local = end;
  if (cc.Ready(r.rays[0])) {
    const uint64_t result = cc.Result(&r.rays[0]);
    const int32_t index = result ? EndConeHit(r, result, cc) : -1;
    if (index >= 0) {
      const ConeHit hit = cc.Hit(result, index);
      const bool entity = cc.Entity(hit.entity);
      if (!(entity && hit.excluded)) {
        r.far_entity = 0;
        r.far_joint = 0;
        r.far_local = hit.point;
        r.splat_state = 3;
        r.cap_world = hit.point;
        r.cap_normal = hit.normal;
        r.f92c = hit.shape;
        if (!entity) {
          r.entity = 0;
        } else {
          Vec3 p = hit.point;
          if (hit.joint >= 0) {
            // The hit's local point through the joint's model matrix, then the entity's world matrix.
            const Mat4 J = cc.HitJoint(hit.entity, hit.joint), W = cc.EntityFrame(hit.entity);
            const sf lx = hit.local.x, ly = hit.local.y, lz = hit.local.z;
            const sf z = ((ly * J.r[1].z + lx * J.r[0].z) + lz * J.r[2].z) + J.r[3].z;
            const sf y = ((ly * J.r[1].y + lx * J.r[0].y) + lz * J.r[2].y) + J.r[3].y;
            const sf x = ((ly * J.r[1].x + lx * J.r[0].x) + lz * J.r[2].x) + J.r[3].x;
            p.z = float(((x * W.r[0].z + y * W.r[1].z) + z * W.r[2].z) + W.r[3].z);
            p.y = float(((x * W.r[0].y + y * W.r[1].y) + z * W.r[2].y) + W.r[3].y);
            p.x = float(((x * W.r[0].x + y * W.r[1].x) + z * W.r[2].x) + W.r[3].x);
          }
          FarEntity(r, hit.entity, p, false, c);
          // The captured point and normal in the entity's frame, by the inverse's 3x3 alone.
          const Mat4 I = Inverse(cc.EntityFrame(hit.entity));
          const Vec3 w = r.cap_world, n = r.cap_normal;
          r.cap_local = {float((sf(I.r[0].x) * w.x + sf(I.r[1].x) * w.y) + sf(w.z) * I.r[2].x),
                         float((sf(I.r[0].y) * w.x + sf(I.r[1].y) * w.y) + sf(w.z) * I.r[2].y),
                         float((sf(w.x) * I.r[0].z + sf(w.y) * I.r[1].z) + sf(w.z) * I.r[2].z)};
          r.cap_nlocal = {float((sf(n.x) * I.r[0].x + sf(n.y) * I.r[1].x) + sf(n.z) * I.r[2].x),
                          float((sf(n.x) * I.r[0].y + sf(n.y) * I.r[1].y) + sf(n.z) * I.r[2].y),
                          float((sf(n.x) * I.r[0].z + sf(n.y) * I.r[1].z) + sf(n.z) * I.r[2].z)};
          r.entity = hit.entity;
        }
      }
    }
  }
  if (r.splat_state == 3) return;
  // A ray from the hand slot past the web end by half a metre (Coll_IssueRay preset 13 with 0xab30f0's filter).
  const sf dz = sf(end.z) - start.z, dy = sf(end.y) - start.y, dx = sf(end.x) - start.x;
  sf nz = dz, ny = dy, nx = dx;
  const sf most = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), fabs_bits(dy)));
  if (most > sf(0.0f)) {
    const sf inv = sf(1.0f) / most;
    const sf sz = inv * dz, sy = inv * dy, sx = inv * dx;
    const sf k = sf(1.0f) / sqrt_ss((sx * sx + sy * sy) + sz * sz);
    nz = sz * k, ny = sy * k, nx = sx * k;
  }
  const sf half = 0.5f;
  const Vec3 to{float(sf(end.x) + nx * half), float(ny * half + end.y), float(nz * half + end.z)};
  r.rays[0] = cc.Ray(EndConeQuery(m, r, cc), start, to);
}

void UpdateManager(RopeManager& m, float dt_, RopeCalls& c) {
  const sf dt = dt_;
  for (int i = 0; i < 11; i++) m.prev_slot[i] = m.web_start[i];
  UpdateBase(m, dt, c);
  if (sf(m.delay_timer) > kZero && RunOut(&m.delay_timer, dt)) ReleaseDelayed(m, c);
  const sf inv = kOne / dt;
  for (int i = 0; i < 11; i++) {
    const Vec3 &a = m.web_start[i], &b = m.prev_slot[i];
    m.slot_vel[i] = {float((sf(a.x) - b.x) * inv), float((sf(a.y) - b.y) * inv), float((sf(a.z) - b.z) * inv)};
  }
}

}  // namespace msm2::webline
