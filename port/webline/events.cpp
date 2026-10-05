// WebLineEventManager (StartWebLineEvent / StopWebLineEvent), the WebShooterLine component and its WebLineLocation
// (msm2/web_line_events.h). RE notes: docs/log/claude-airmelee.md "Swing kick web".
#include <stdexcept>

#include "msm2/web_line_events.h"

namespace msm2::webline {

namespace {

const sf kZero = 0.0f, kOne = 1.0f;
constexpr float kNoPosition = -1048576.0f;  // .rdata 0x52f5aac
constexpr uint32_t kCasingEject = 0x7cdc4d72;  // crc 'igLoc_casingEject' (0x115fdb0 static .data 0xb224500)
constexpr uint32_t kBulletEmit = 0x8e417006;  // crc 'igLoc_bulletEmit' (static .data 0xb224508)

// vucomiss + jne / je against 0: a NaN component counts as 0 (ZF set when unordered).
bool UcomZero(sf a) { return !(a < kZero) && !(a > kZero); }
bool IsZero(const Vec3& p) { return UcomZero(p.x) && UcomZero(p.y) && UcomZero(p.z); }

// The engine's x86 timer test: true when t has run out this frame (!(t > dt) and dt >= 0).
bool RunOut(sf t, sf dt) { return !(t > dt) && dt >= kZero; }

// 0x56db00(v4, out, M): (w*r3 + z*r2) + (y*r1 + x*r0) for x, (w*r3 + z*r2) + (x*r0 + y*r1) for y and z.
Vec3 TransformV4(const Vec4& v, const Mat4& m) {
  const sf x = v.x, y = v.y, z = v.z, w = v.w;
  return {float((w * m.r[3].x + z * m.r[2].x) + (y * m.r[1].x + x * m.r[0].x)),
          float((w * m.r[3].y + z * m.r[2].y) + (x * m.r[0].y + y * m.r[1].y)),
          float((w * m.r[3].z + z * m.r[2].z) + (x * m.r[0].z + y * m.r[1].z))};
}

constexpr Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};  // .data 0xa019980

bool Resolves(uint32_t handle, LineEngine& e) {
  LineEntity t;
  return e.Entity(handle, &t);
}

uint64_t RopeManagerOf(const WebShooterLine& l, LineEngine& e, const char* where) {
  const uint64_t m = e.RopeManagerAt(l.rope_manager);
  if (!m) throw std::logic_error(std::string(where) + ": 0xab2790 on a line without a rope manager (+0x48)");
  return m;
}

}  // namespace

// ---- WebLineLocation ----

// 0x1160220
uint8_t LocationType(const LineLocation& loc, uint8_t side) { return side < 2 ? loc.side[side].type : 4; }

// 0x11602a0: no entity when both sides are points; the reference's entity while it resolves; else +8.
uint32_t LocationEntityOf(const LineLocation& loc, LineEngine& e) {
  if (loc.side[0].type == 2 && loc.side[1].type == 2) return 0;
  if (loc.ref != 0 && e.RefLive(loc.ref)) return e.RefHandle(loc.ref);  // 0x34d2bc0, 0x34d2c40, 0x34d2e50
  return loc.entity;
}

// 0x115f630: a side of type 1 attaches to one of the entities grabbing the location entity (HitReactGame), the one
// the other side uses least.
void LocationPickAttached(LineLocation& loc, uint8_t side, LineEngine& e) {
  if (side >= 2) return;
  LineLocation::Side& s = loc.side[side];
  if (s.type == 1 && Resolves(s.entity, e)) return;
  LineEntity ent;
  if (!e.Entity(LocationEntityOf(loc, e), &ent)) return;
  const uint64_t hr = e.Component(ent.id, kHitReactClass);
  if (!hr) return;
  uint32_t c[2];
  const uint32_t n = e.HitReactEntities(hr, c);
  if (n == 0) return;
  int32_t counts[2] = {0, 0};
  for (uint32_t i = 0; i < n; i++) {
    if (side != 0) {
      if (c[i] == loc.side[0].entity) counts[i]++;
      if (side == 1) continue;
    }
    if (c[i] == loc.side[1].entity) counts[i]++;
  }
  uint32_t limit = 2u / n;
  if (limit < 1) limit = 1;
  uint32_t best = 0;
  for (uint32_t i = 0; i < n; i++)
    if (counts[i] < int32_t(limit) && counts[i] < counts[best]) best = i;
  s.entity = c[best];
}

// 0x1160100
uint32_t LocationSideEntity(LineLocation& loc, uint8_t side, LineEngine& e) {
  if (side < 2 && loc.side[side].type == 1) {
    LocationPickAttached(loc, side, e);
    if (Resolves(loc.side[side].entity, e)) return loc.side[side].entity;
  }
  return LocationEntityOf(loc, e);
}

namespace {

// The entity 0x115fa80 / 0x115fdb0 read: the attached entity of a type-1 side while it resolves, else the location's.
uint32_t PointEntity(LineLocation& loc, uint8_t side, LineEngine& e) {
  LineLocation::Side& s = loc.side[side];
  if (s.type == 1) {
    LocationPickAttached(loc, side, e);
    if (Resolves(s.entity, e)) return s.entity;
  }
  return LocationEntityOf(loc, e);
}

bool JointOn(const LineEntity& ent, uint32_t joint, LineEngine& e) {
  return ent.object && ent.kind == 0 && (e.HasJoint(ent.id, joint) || e.HasLocator(ent.id, joint));
}

}  // namespace

// 0x115fdb0: the side's joint when the entity has it; a type-1 side on a ready BotWeapon its casing / bullet locator;
// else the TargetData attach point's joint (types 2, 3); 0 without.
uint32_t LocationJoint(LineLocation& loc, uint8_t side, LineEngine& e) {
  if (side >= 2) return 0;
  const uint8_t type = loc.side[side].type;
  if (type == 2) return 0;
  LineEntity ent;
  if (!e.Entity(PointEntity(loc, side, e), &ent)) return 0;
  const uint32_t joint = loc.side[side].joint;
  if (joint != 0 && JointOn(ent, joint, e)) return joint;
  if (type == 1) {
    const uint64_t bw = e.Component(ent.id, kBotWeaponClass);
    if (bw && e.BotWeaponReady(bw)) {
      const uint32_t j = side == 1 ? kCasingEject : kBulletEmit;
      if (JointOn(ent, j, e)) return j;
    }
  }
  const uint64_t td = e.Component(ent.id, kTargetDataClass);
  if (!td) return 0;
  AttachPoint ap;
  if (!e.AttachPointAt(td, loc.attach, &ap)) return 0;
  if (uint32_t(ap.type - 2) > 1 || ap.joint == 0) return 0;
  return JointOn(ent, ap.joint, e) ? ap.joint : 0;
}

// 0x115fa80
Vec3 LocationPoint(LineLocation& loc, uint8_t side, LineEngine& e) {
  if (side >= 2) return {0, 0, 0};
  if (loc.side[side].type == 2) return loc.side[side].point;
  LineEntity ent;
  if (!e.Entity(PointEntity(loc, side, e), &ent)) return {0, 0, 0};
  const uint32_t joint = LocationJoint(loc, side, e);
  if (joint != 0 && ent.object && ent.kind == 0) {
    bool found = true;
    Mat4 jm;
    if (e.HasJoint(ent.id, joint)) jm = e.JointMatrix(ent.id, joint);  // 0x2b16f20, 0x2b15dc0
    else if (e.HasLocator(ent.id, joint)) jm = e.LocatorMatrix(ent.id, joint);  // 0x2b16f60, 0x2b15fe0
    else found = false;
    if (found) {
      const Mat4 w = Mul(jm, ent.matrix);  // Mat4_Mul 0x31151c0
      return {w.r[3].x, w.r[3].y, w.r[3].z};
    }
  }
  const uint64_t td = e.Component(ent.id, kTargetDataClass);
  AttachPoint ap;
  if (td && e.AttachPointAt(td, loc.attach, &ap)) {
    if (ap.entity) {
      if (ap.local_on) return TransformV4(ap.local, ap.object ? ap.matrix : kIdentity);
      if (ap.type == 1)
        return {float(sf(ap.offset.x) + ap.entity_pos.x), float(sf(ap.offset.y) + ap.entity_pos.y),
                float(sf(ap.offset.z) + ap.entity_pos.z)};
    }
    return ap.point;
  }
  if (!ent.object) return {0, kNoPosition, 0};
  // The object's +0x40 point in its frame.
  const Mat4& m = ent.matrix;
  const sf cx = ent.center.x, cy = ent.center.y, cz = ent.center.z;
  return {float(((cx * m.r[0].x + cy * m.r[1].x) + cz * m.r[2].x) + m.r[3].x),
          float(((cy * m.r[1].y + cx * m.r[0].y) + cz * m.r[2].y) + m.r[3].y),
          float(((cy * m.r[1].z + cx * m.r[0].z) + cz * m.r[2].z) + m.r[3].z)};
}

// 0x1160f90
void LocationSetPoint(LineLocation& loc, const Vec3& p, uint8_t side) {
  if (side >= 2) {
    for (uint8_t s = 0; s < 2; s++) LocationSetPoint(loc, p, s);
    return;
  }
  LineLocation::Side& s = loc.side[side];
  if (s.type != 2) {
    s.type = 2;
    s.entity = 0;
    s.point = {0, 0, 0};
    s.joint = 0;
  }
  s.point = p;
}

// 0x1160f00
void LocationSetJoint(LineLocation& loc, uint32_t joint, uint8_t side) {
  if (side >= 2) {
    for (uint8_t s = 0; s < 2; s++) LocationSetJoint(loc, joint, s);
    return;
  }
  LineLocation::Side& s = loc.side[side];
  if (s.type != 3) {
    s.type = 3;
    s.entity = 0;
    s.point = {0, 0, 0};
    s.joint = 0;
  }
  s.joint = joint;
}

// 0x1161030
void LocationSetAttached(LineLocation& loc, uint32_t joint, uint8_t side, LineEngine& e) {
  if (side >= 2) {
    for (uint8_t s = 0; s < 2; s++) LocationSetAttached(loc, joint, s, e);
    return;
  }
  LineLocation::Side& s = loc.side[side];
  if (s.type != 1) {
    s.type = 1;
    s.entity = 0;
    s.point = {0, 0, 0};
    s.joint = 0;
    LocationPickAttached(loc, side, e);
  }
  s.joint = joint;
}

// 0x11610d0
void LocationSetEntity(LineLocation& loc, uint32_t handle, LineEngine& e) {
  if (handle == loc.entity) return;
  loc.ref = e.EntityRef(handle);
  loc.entity = handle;
  loc.side[0].entity = 0;
  loc.side[1].entity = 0;
}

// 0x115f9b0 (0x1033900 jumps to it with line +0x4c).
void CopyLocation(LineLocation& dst, const LineLocation& src, LineEngine& e) {
  dst = src;
  if (!e.Reattach()) return;
  for (uint8_t side = 0; side < 2; side++) {
    const uint32_t old = dst.side[side].entity;
    dst.side[side].entity = 0;
    LocationPickAttached(dst, side, e);
    if (Resolves(dst.side[side].entity, e)) continue;
    LineEntity t;
    if (e.Entity(old, &t) && e.Component(t.id, kWeaponGameClass)) dst.side[side].entity = old;
  }
}

// ---- WebShooterLine ----

void InitShooterLine(WebShooterLine& l, uint32_t rope_manager) {
  // 0x10336d0 constructor: the location cleared (0x34d2b30, 0x1160d50: attach index 0xff), +0x90 .. +0xa8, the ray
  // handle 0xffff, no tentacle.
  l.location = LineLocation{};
  l.location.attach = 0xff;
  l.location.f3d = 0xff;
  l.config = 0;
  l.sound = 0;
  l.fa0 = 0xffffffff;
  l.fa4 = 0xffffffff;
  l.fa8 = 0;
  l.ray[0] = 0xff;
  l.ray[1] = 0xff;
  l.ray[2] = 0;
  l.ray[3] = 0;
  l.tentacle = 0;
  l.rope_manager = rope_manager;  // vf7 0x10332e0: the hero's RopeManager +0x1c (0 without)
  // vf0 0x1033260
  l.hand = 1;
  l.rope = 0;
  l.state = 0;
  l.timer = 0;
  l.ray_time = 0;
  l.side = 0;
  l.kind = 5;
  l.line_flags = uint8_t((l.line_flags & 0xfa) | 2);
  l.tentacle_timer = -1.0f;
  l.tentacle_retract = -1.0f;
}

// 0x10347e0
bool SpawnTentacle(WebShooterLine& l, LineEngine& e) {
  int32_t type;
  if (l.hand == 1) type = 3;
  else if (l.hand == 0) type = 0;
  else return false;
  uint32_t h;
  if (!e.SpawnTentacle(e.Component(e.ActorId(), kPointerCacheClass), type, &h)) return false;
  l.tentacle = h;
  return true;
}

// 0x1034870
void RetractTentacle(WebShooterLine& l, LineEngine& e) {
  if (l.tentacle == 0) return;
  const float r = l.tentacle_retract <= 0.0f ? FloatFromBits(0x3e4ccccd) : l.tentacle_retract;
  const uint64_t t = e.TentacleAt(l.tentacle);
  if (t) e.TentacleRetract(t, r);
  l.tentacle_timer = -1.0f;
  l.tentacle_retract = -1.0f;
}

// 0x1034080
void Attach(WebShooterLine& l, int32_t hand, LineEngine& e) {
  if (l.state != 0) return;
  uint32_t target = e.ActorHandle();  // 0x29ba730(line)
  if (uint32_t(hand - 2) < 4) {
    const uint64_t ia = e.Component(e.ActorId(), kIronArmsClass);
    target = ia ? e.IronArmsEntity(ia) : 0;
    if (!Resolves(target, e)) return;
  }
  const uint32_t fire = l.kind == 2 ? 0x1d974ef7u : 0x8eed688bu;  // kWebSwing, kWebZip
  uint8_t side = 0;
  bool locate = true;
  const char* locator = nullptr;
  switch (hand) {
    case 0:
      locator = "igLoc_webShooter_L";  // .rdata 0x54280d8
      side = 1;
      break;
    case 1:
      locator = "igLoc_webShooter_R";  // .rdata 0x54280c0
      break;
    case 2:
    case 4:
      locator = e.IronArmLocator(e.Component(e.ActorId(), kIronArmsClass), hand);
      side = 1;
      break;
    case 3:
    case 5:
      locator = e.IronArmLocator(e.Component(e.ActorId(), kIronArmsClass), hand);
      break;
    default:
      locate = false;
  }
  e.FireEvent(target, fire, hand == 1, locate, locator);  // 0x2a3eea0, 0x23eb0b0
  l.state = 1;
  l.hand = hand;
  l.side = side;
  LineEntity ent;
  const bool has = e.Entity(LocationEntityOf(l.location, e), &ent);
  uint32_t user = 5, f984 = 1;
  bool check = true;
  if (l.kind == 2) {
    f984 = 0;
    check = has;
  } else if (LocationType(l.location, side) == 2) {
    user = 7;
    f984 = 2;
    check = has;
  } else if (!has || ent.id == e.ActorId()) {
    user = 7;
    f984 = 0;
    check = has;
  }
  if (check && (e.Component(ent.id, kTargetEntityClass) || e.Component(ent.id, kHeroCharacterClass))) user |= 0x10;
  const uint64_t m = e.RopeManagerAt(l.rope_manager);
  if (!m) return;
  const int32_t mode = e.RopeManagerMode(m);
  const uint32_t acq_f984 = mode != 1 ? f984 : 0;
  const uint32_t acq_user = mode != 1 ? user : user | 0xe2;
  bool tentacle = false;
  if (e.Component(e.ActorId(), kPlayableVenomClass)) {
    tentacle = SpawnTentacle(l, e);
  } else if (has && side <= 1 && acq_f984 != 0 && LocationType(l.location, l.side) != 2) {
    const uint64_t rage = e.Component(e.ActorId(), kRageModeClass);
    if (rage && e.RageActive(rage)) tentacle = SpawnTentacle(l, e);
  }
  if (!tentacle) {
    e.Acquire(m, &l.rope, l.kind, hand, l.config, acq_user, acq_f984);
    if (l.line_flags & 4)
      throw std::logic_error(
          "0x1034080: impact flag +0xe8 bit 2 at the acquire (rope callback 0xab2a60 / 0x1033e20; set only by "
          "HeroStateWebYankGeneric through 0x10337c0)");
  }
  if (LocationType(l.location, l.side) != 2 && !Resolves(LocationSideEntity(l.location, l.side, e), e)) {
    e.ReleaseHandle(m, &l.rope, true, false);
    e.DestroyLine(l);
    return;
  }
  Update(l, 0.0f, e);
  if (l.tentacle == 0) return;
  const uint64_t t = e.TentacleAt(l.tentacle);
  if (!t) return;
  sf rate = -1.0f;
  Vec3 p;
  if (e.TentacleTarget(t, &p)) {
    const Vec3 a = e.ActorPosition();
    const Vec3 d = {float(sf(a.x) - p.x), float(sf(a.y) - p.y), float(sf(a.z) - p.z)};
    const sf dist = Len(d);
    const sf k = fmin_sse(fmax_sse((dist - sf(5.0f)) * sf(FloatFromBits(0x3d888889)), kZero), kOne);
    rate = (k + kOne) * sf(FloatFromBits(0x3daa9931));
  }
  e.TentacleShoot(t, float(rate));
}

// 0x1034e00
void Update(WebShooterLine& l, float dt_in, LineEngine& e) {
  if (l.state == 0) return;
  const sf dt = dt_in;
  if (l.state == 2) {
    if (RunOut(l.timer, dt)) {
      l.timer = 0;
      Die(l, e);
      return;
    }
    l.timer = float(sf(l.timer) - dt);
    const sf te = l.tentacle_timer;
    if (te > kZero) {
      if (RunOut(te, dt)) {
        l.tentacle_timer = 0;
        RetractTentacle(l, e);
      } else {
        l.tentacle_timer = float(te - dt);
      }
    }
  }
  bool found = false;
  LineLocation& loc = l.location;
  if (LocationType(loc, l.side) == 2) {
    const uint64_t m = RopeManagerOf(l, e, "0x1034e00");
    if (e.RopeAt(m, l.rope)) {
      found = true;
      const Vec3 p = LocationPoint(loc, l.side, e);
      if (!IsZero(p)) e.FarPoint(m, l.rope, p);
    }
  } else {
    LineEntity ent;
    if (e.Entity(LocationSideEntity(loc, l.side, e), &ent)) {
      const uint64_t m = RopeManagerOf(l, e, "0x1034e00");
      if (const Rope* r = e.RopeAt(m, l.rope)) {
        found = true;
        const Vec3 p = LocationPoint(loc, l.side, e);
        const uint32_t joint = LocationJoint(loc, l.side, e);
        uint8_t f = l.line_flags;
        if (!(f & 2) && ent.handle != r->far_entity && (r->user & 1) && r->f984 == 1) {
          f |= 2;
          l.line_flags = f;
        }
        if (joint != 0) {
          if (f & 2) e.FarJoint(m, l.rope, ent.handle, joint);
        } else if (!IsZero(p)) {
          e.FarEntity(m, l.rope, ent.handle, p, false);
        }
      }
    }
  }
  if (l.tentacle != 0) {
    if (const uint64_t t = e.TentacleAt(l.tentacle)) {
      LineEntity ent;
      const bool has = e.Entity(LocationSideEntity(loc, l.side, e), &ent);
      const uint32_t joint = LocationJoint(loc, l.side, e);
      const Vec3 p = LocationPoint(loc, l.side, e);
      if (!has) e.TentacleAimPoint(t, p);  // MatrixToQuat 0x3123850 of .data identity, 0x2afb180, 0xf2bed0
      else if (joint != 0) e.TentacleAimJoint(t, ent.id, joint);  // 0x2afa600, 0xf2bed0
      else if (!IsZero(p)) e.TentacleAimEntity(t, ent.id, p);  // 0x2afae80, 0xf2bed0
    }
  }
  if (!found && !e.TentacleAt(l.tentacle)) Die(l, e);
  l.line_flags &= 0xfd;
}

// 0x1033490
void UpdateBatch(WebShooterLine* const* lines, int32_t n, float dt, LineEngine& e) {
  for (int32_t i = 0; i < n; i++) {
    WebShooterLine* l = lines[i];
    if (!l || (l->flags & 2) || !(l->flags & 1)) continue;
    const float ldt = float(sf(dt) * l->time_scale);
    Update(*l, ldt, e);
    if ((l->line_flags & 1) && l->rope != 0)
      throw std::logic_error("0x1033910: line ray (+0xe8 bit 0; its setter 0x10337a0 has no caller)");
    if ((l->line_flags & 4) && l->tentacle != 0 && e.TentacleAt(l->tentacle))
      throw std::logic_error(
          "0x1033c60: tentacle impact (+0xe8 bit 2, set only by HeroStateWebYankGeneric through 0x10337c0)");
  }
}

// 0x1033eb0
void ReleaseRope(WebShooterLine& l, LineEngine& e) {
  if (l.rope == 0) return;
  const uint64_t m = e.Component(e.ActorId(), kRopeManagerClass);
  if (!m) return;
  if (Rope* r = e.RopeAt(m, l.rope)) e.Release(m, *r, false);
}

// 0x1034720
void Stop(WebShooterLine& l, LineEngine& e) {
  if (l.state != 1) return;
  l.state = 2;
  l.timer = 2.0f;
  ReleaseRope(l, e);
  if (l.tentacle == 0) return;
  if (e.Component(e.ActorId(), kWebYankClass) || e.Component(e.ActorId(), kWebRushToMeleeClass)) {
    l.tentacle_timer = FloatFromBits(0x3e4ccccd);
    l.tentacle_retract = -1.0f;
    return;
  }
  RetractTentacle(l, e);
}

// 0x1033870
void Die(WebShooterLine& l, LineEngine& e) {
  if (l.rope != 0) {
    if (const uint64_t m = e.Component(e.ActorId(), kRopeManagerClass)) e.ReleaseHandle(m, &l.rope, false, true);
  }
  e.DestroyLine(l);  // 0x29ba570(line, 0)
}

// vf3 0x1033340
void OnDestroy(WebShooterLine& l, LineEngine& e) {
  if (l.rope != 0) {
    if (const uint64_t m = e.Component(e.ActorId(), kRopeManagerClass)) e.ReleaseHandle(m, &l.rope, false, true);
  }
  e.ComponentReset(l);
  if (const uint64_t t = e.TentacleAt(l.tentacle)) {
    e.TentacleRetract(t, -1.0f);
    l.tentacle = 0;
  }
}

// ---- WebLineEventManager ----

// 0x10320a0
uint32_t LocationEntity(const WebLineEventManager& m, int32_t index, LineEngine& e) {
  const uint64_t synced = e.Component(e.ActorId(), kSyncedAnimClass);
  if (m.synced && synced) return e.SyncedEntity(synced, index);
  if (index == 0) return e.ActorHandle();
  if (index > 0 && index - 1 < m.entity_count) return m.entities[index - 1];
  return 0;
}

// 0x1032350
uint32_t Spawn(WebLineEventManager& m, int32_t slot, const WebLineEvent& ev, LineEngine& e) {
  if (slot >= 11) return 0;
  if (m.spawns == 0) m.first_spawn = e.FrameClock();
  m.spawns++;
  WebShooterLine& l = *e.CreateLine();
  CopyLocation(l.location, m.location, e);  // 0x1033900
  l.kind = ev.rope_type == 2 ? 2 : 5;
  LineLocation& loc = l.location;
  const uint8_t side = slot == 0;
  switch (ev.location_type) {
    case 0:
      break;
    case kLocationWebEndJoints:
      LocationSetEntity(loc, e.ActorHandle(), e);
      LocationSetJoint(loc, slot == 0 ? 0xf5e6fda9u : 0xaf7a521cu, side);
      break;
    case kLocationDefault:
      LocationSetEntity(loc, LocationEntity(m, ev.index, e), e);
      break;
    case kLocationLocator: {
      const uint8_t type = LocationType(loc, side);
      LocationSetEntity(loc, LocationEntity(m, ev.index, e), e);
      if (type == 1 || ev.attached == 1) LocationSetAttached(loc, ev.joint, side, e);
      else LocationSetJoint(loc, ev.joint, side);
      break;
    }
    case kLocationOffset: {
      LocationSetEntity(loc, LocationEntity(m, ev.index, e), e);
      LineEntity ent;
      const bool has = e.Entity(LocationEntityOf(loc, e), &ent);
      Vec3 p;
      if (slot >= 0 && ((m.point_mask >> (slot & 63)) & 1)) {
        p = m.points[slot];
      } else {
        if (!has) return 0;
        p = ent.object ? Vec3{ent.matrix.r[3].x, ent.matrix.r[3].y, ent.matrix.r[3].z}
                       : Vec3{kNoPosition, kNoPosition, kNoPosition};  // .data 0xac3cc60
      }
      if (IsZero(p)) return 0;
      // Facing: the hero -> point direction in xz, or the hero object's forward row over its +0x78.
      const Vec3 a = e.ActorPosition();
      const sf dx = sf(p.x) - a.x, dz = sf(p.z) - a.z;
      Vec3 fwd = {0, 0, 1};
      Mat4 om;
      float f78;
      if (e.ActorObject(&om, &f78)) {
        const sf s = sf(f78) > kZero ? kOne / sf(f78) : kZero;
        fwd = {float(s * om.r[2].x), float(s * om.r[2].y), float(s * om.r[2].z)};
      }
      const sf mx = fmax_sse(fmax_sse(fabs_bits(dz), kZero), fabs_bits(dx));
      Vec3 dir = fwd;
      if (mx > kZero) {
        const sf k = kOne / mx;
        const sf z1 = k * dz, x1 = k * dx;
        const sf k2 = kOne / sqrt_ss(z1 * z1 + x1 * x1);
        dir = {float(k2 * x1), 0.0f, float(k2 * z1)};
      }
      const Mat3 b = BasisFromDir(dir, {0, 1, 0});  // 0x311d2f0
      const sf ox = ev.offset.x, oy = ev.offset.y, oz = ev.offset.z;
      const Vec3 out = {float(((oy * b.r[1].x + ox * b.r[0].x) + oz * b.r[2].x) + p.x),
                        float(((oy * b.r[1].y + ox * b.r[0].y) + oz * b.r[2].y) + p.y),
                        float(((oy * b.r[1].z + ox * b.r[0].z) + oz * b.r[2].z) + p.z)};
      LocationSetPoint(loc, out, side);
      break;
    }
    default:
      break;
  }
  if (LocationEntityOf(loc, e) != 0) {
    const uint32_t h = LocationEntityOf(loc, e);
    for (int32_t i = 0; i < m.ignore_count; i++) {
      if (m.ignore[i] == h) {
        e.DestroyLine(l);  // 0x29ba570(line, 0)
        return 0;
      }
    }
  }
  if (m.attach_points) {
    LineEntity ent;
    if (e.Entity(LocationEntityOf(loc, e), &ent)) {
      if (const uint64_t td = e.Component(ent.id, kTargetDataClass)) {
        // Attach points taken by the hero's other attached lines. 0x1032350 compares this line's location entity
        // with itself, so every other attached line takes this line's own attach index.
        uint64_t taken = 0;
        for (WebShooterLine* o : e.Lines())
          if (o != &l && o->state == 1 && LocationEntityOf(loc, e) == LocationEntityOf(loc, e))
            taken |= 1ull << (loc.attach & 63);
        uint32_t free[16];
        int32_t n = 0;
        uint64_t bit = 1;
        for (uint32_t i = 0; i < e.AttachPointCount(td) && i < 16; i++) {
          if (!(taken & bit)) free[n++] = i;
          bit = bit << 1 | bit >> 63;
        }
        uint32_t pick;
        if (n != 0) {
          const uint32_t r = e.Random();
          pick = free[(uint64_t(n) * r) >> 32];
        } else {
          const uint32_t c = e.AttachPointCount(td);
          const uint32_t r = e.Random();
          pick = c >= 1 ? uint32_t((uint64_t(c) * r) >> 32)
                        : uint32_t(int32_t(int64_t(2 - int64_t(c)) * int64_t(r) >> 32) - 1 + int32_t(c));
        }
        loc.attach = uint8_t(pick);  // 0x1161130
      }
    }
  }
  Attach(l, slot, e);  // 0x1034080
  if (l.flags & 2) return 0;
  return l.handle;
}

// 0x1032f50
void StopSide(WebLineEventManager& m, uint8_t side, LineEngine& e) {
  for (int i = 0; i < 4; i++)
    if (WebShooterLine* l = e.Line(m.ring[side][i])) Stop(*l, e);
  m.ring_index[side] = 0;
}

// 0x1032180
void StoreLine(WebLineEventManager& m, uint8_t side, uint32_t handle, LineEngine& e) {
  if (!e.Line(handle)) return;
  uint32_t& slot = m.ring[side][m.ring_index[side]];
  if (WebShooterLine* old = e.Line(slot)) Stop(*old, e);
  slot = handle;
  m.ring_index[side] = (m.ring_index[side] + 1) & 3;
}

// 0x1032d90
void StartWebLine(WebLineEventManager& m, const WebLineEvent& ev, LineEngine& e) {
  if (!e.EventEnabled(ev)) return;
  const uint32_t hand = ev.hand;
  if (hand - 2 < 2 && (!m.single || m.ring_index[1] == 0)) {
    if (!m.keep) StopSide(m, 1, e);
    StoreLine(m, 1, Spawn(m, 0, ev, e), e);
  }
  if ((hand & ~3u) == 0 && hand != 2 && (!m.single || m.ring_index[0] == 0)) {
    if (!m.keep) StopSide(m, 0, e);
    StoreLine(m, 0, Spawn(m, 1, ev, e), e);
  }
}

// 0x1032e70
void StopWebLine(WebLineEventManager& m, const WebLineEvent& ev, LineEngine& e) {
  if (!e.EventEnabled(ev)) return;
  const uint32_t hand = ev.hand;
  if (hand & ~3u) return;
  if (hand != 1) StopSide(m, 1, e);
  if (hand != 2) StopSide(m, 0, e);
}

// 0x10330e0
void SetPoint(WebLineEventManager& m, const Vec3& p, int32_t slot) {
  if (slot != -1 && slot < 11) {
    if (slot < 0) throw std::logic_error("0x10330e0: a slot below -1 writes before the point array");
    m.point_mask |= 1ull << slot;
    m.points[slot] = p;
    return;
  }
  m.point_mask = 0x7ff;
  for (Vec3& q : m.points) q = p;
}

// 0x1031fd0 (vf3) without its base 0x29b9e30.
void Reset(WebLineEventManager& m, LineEngine& e) {
  for (int i = 0; i < 4; i++)
    if (WebShooterLine* l = e.Line(m.ring[1][i])) Stop(*l, e);
  m.ring_index[1] = 0;
  for (int i = 0; i < 4; i++)
    if (WebShooterLine* l = e.Line(m.ring[0][i])) Stop(*l, e);
  m.ring_index[0] = 0;
}

}  // namespace msm2::webline
