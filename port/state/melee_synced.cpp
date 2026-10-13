// HeroStateMeleeBase and HeroStateMeleeSynced (msm2/state_melee_synced.h). The base's functions take the vtable slots a
// subclass overrides as MeleeBaseSlots, so HeroStateMeleeIntoCollision (melee_into_collision.cpp) runs on them too.
#include "msm2/state_melee_synced.h"

#include <cstring>

namespace msm2::state {

namespace {

constexpr float kMinusOne = -1.0f;

// 0x1456130(probe, 1): the trajectory probe at +0x188 reset.
void ProbeReset(MeleeBase& s) {
  uint8_t* b = reinterpret_cast<uint8_t*>(&s) + 0x188;
  std::memset(b, 0, 0x24c);
  auto put = [&](size_t o, uint32_t v) { std::memcpy(b + o, &v, 4); };
  auto put64 = [&](size_t o, uint64_t v) { std::memcpy(b + o, &v, 8); };
  put(0x24c, 0);
  put(0x250, 0xc47a0000u);
  put(0x254, 0);
  put64(0x258, uint64_t(0xc47a0000u) << 32);
  put64(0x260, 0);
  put(0x268, 0x3f800000u);
  put64(0x26c, 0);
  put(0x274, 0);
  put(0x278, 0x3e400000u);
  put(0x27c, 0xf149f2cau);
  for (size_t o : {0x280, 0x288, 0x290, 0x298, 0x29c, 0x2a0}) put(o, 0x447a0000u);
  for (size_t o : {0x284, 0x28c, 0x294}) put(o, 0x7149f2cau);
  s.probeHit = 0;
}

// The actor's row 2 over its scale (HeroStateMeleeBase vf10 / vf11, batch A), (0, 0, 1) without the entity.
Vec3 EntityForward(MeleeSyncedEngine& e) {
  Mat4 m;
  Vec3 sc;
  if (!e.Entity(&m, &sc)) return {0.0f, 0.0f, 1.0f};
  sf k = 0.0f;
  if (sf(sc.z) > sf(0.0f)) k = sf(1.0f) / sf(sc.z);
  return {float(k * sf(m.r[2].x)), float(k * sf(m.r[2].y)), float(k * sf(m.r[2].z))};
}

// 0x2afae80(&l, entity, M, 0).
void LocationInit(MeleeTargetLocation& l, bool entity, uint32_t id, const Mat4& m) {
  if (!entity) {
    l.flags = 0;
    l.handle = 0;
    l.jointIdx = 0xffff;
    l.joint = 0;
    return;
  }
  l.flags |= 1;
  l.handle = id;
  l.jointIdx = 0xffff;
  l.joint = 0;
  l.rot = MatToQuat({m.r[0].x, m.r[0].y, m.r[0].z}, {m.r[1].x, m.r[1].y, m.r[1].z}, {m.r[2].x, m.r[2].y, m.r[2].z});
  l.flags |= 4;
  l.pos = {m.r[3].x, m.r[3].y, m.r[3].z};
}

}  // namespace

// HeroStateMeleeBase vf21 0x1247760.
void MeleeBaseVf21(MeleeBase& s, MeleeSyncedEngine& e) {
  const WamMove& m = e.Move();
  s.animClass = e.Anim().animClass;
  s.f454 = uint8_t((s.f454 & 0xfb) | (m.kind == 5 ? 4 : 0));
  if (const MeleeStateTypeBase* t = e.StateTypeBase()) {
    s.f454 = uint8_t((((t->f29 << 1) ^ s.f454) & 2) ^ s.f454);
    s.f454 = uint8_t((((t->f2a << 4) ^ s.f454) & 0x10) ^ s.f454);
    s.startTime = t->startTime;
    if (t->f28) s.f454 |= 0x20;
    if (t->f2d) s.f454 |= 1;
    if (t->f2e) s.f455 |= 0x20;
  }
  if (e.PrevStateIs())
    s.f454 &= 0xf7;
  else
    s.f454 = uint8_t((s.f454 & 0xf7) | 8);
}

namespace {

// HeroStateMeleeSynced vf21 0x1252ca0.
void Vf21(MeleeSynced& s, MeleeSyncedEngine& e) {
  MeleeBaseVf21(s, e);
  const WamMove& m = e.Move();
  const MeleeStateTypeSynced* t = e.StateTypeSynced();
  if (t) {
    if (!(sf(0.2f) >= sf(e.MoverF6e0()))) {
      if (s.subLocation == 0) s.f46c |= 4;
      if (!t->f28) s.f454 |= 2;
    }
    if (t->fac) {
      s.f46c |= 4;
      if (t->fa0 != 0 && !(s.f454 & 0x20) && s.object != 0) s.f454 |= 0x20;
    }
    if (t->fae) s.f46c |= 8;
    s.f460 = t->fa4;
    s.f464 = t->fa0;
    s.f468 = t->fa8;
    s.f46c = uint8_t((s.f46c & 0xfd) | (t->fad && s.object != 0 ? 2 : 0));
    if (s.f468 == 0) s.f468 = e.Action().synced != 0 ? 1 : 3;
  }
  if (e.Action().synced) s.f46c &= 0xfe;
  if (m.fd0 >> 21 & 1) s.f450 = 0.0f;
}

}  // namespace

// HeroStateMeleeBase vf11 0x1247170.
void MeleeBaseEnter(MeleeBase& s, const MeleeData& d, const MeleeSyncedGlobals& g, MeleeSyncedEngine& e, MeleeBaseSlots& v) {
  e.StateOnEnter();
  s.move = d.move;
  s.f154 = d.f33;
  s.subLocation = d.subLocation;
  s.stance = d.stance;
  const WamMove& m = e.Move();
  s.targetCount = m.count < 2 ? m.count : 2;
  for (int32_t i = 0; i < s.targetCount; ++i) s.targets[i] = int32_t(m.targets[i]);
  s.object = s.targetCount >= 1 ? uint32_t(s.targets[0]) : 0u;
  const sf small = FloatFromBits(0x3c23d70a);
  if (fabs_bits(sf(d.dir.x)) > small || fabs_bits(sf(d.dir.y)) > small || fabs_bits(sf(d.dir.z)) > small)
    s.heading = d.dir;
  else
    s.heading = EntityForward(e);
  if (s.object == 0) {
    s.subLocation = 0;
  } else if (e.HasTargetObject()) {
    uint32_t id = 0;
    const bool entity = e.TargetEntity(&id);
    if (s.subLocation != 0)
      e.LocationJoint(s.location, s.subLocation);
    else
      LocationInit(s.location, entity, id, g.localFrame);
  }
  v.Vf21();
  e.AddEventHandler(0x1248d78, 0xc26b838, 0x10101);
  e.AddEventHandler(0x1248d84, 0xba86f28, 0);
  e.AddEventHandler(0x1248f10, 0xba79ee8, 0x10101);
  e.AddEventHandler(0x1248d90, 0xba79d98, 0x10101);
  e.AddEventHandler(0x1248d9c, 0xba79db0, 0x10101);
}

namespace {

// HeroStateMeleeBase vf22 0x12478b0.
void Vf22(MeleeBase& s, const MeleeSyncedGlobals& g, MeleeSyncedEngine& e) {
  e.MoverSetF5c8(g.moverF5c8[0], g.moverF5c8[1], float(sf(g.moverF5c8[2]) * sf(FloatFromBits(0x3c8efa35))));
  if (s.f454 & 2) {
    const Vec3 v = e.MoverVelocity();
    if (!(sf(v.y) >= sf(0.0f))) {
      e.SetMoverFlags(0x20000);
      e.SetMoverVyLimit(v.y);
    }
  }
  e.SetMoverFlags((s.f454 & 0x20) ? 0x200a0u : 0x80000u);
}

// HeroStateMeleeBase vf23 0x1247960.
void Vf23(MeleeBase& s, MeleeSyncedEngine& e) {
  if (s.f454 & 0x80) return;
  const WamMove& mv = e.Move();
  const MeleeStateTypeBase* t = e.StateTypeBase();
  int32_t mode = t ? t->lockMode : 0;
  const sf r = (s.f454 & 1) ? sf(100.0f) : sf(FloatFromBits(0x3f8147ae));
  if (s.targetCount > 0 && s.targets[0] != 0) {
    sf v = r;
    bool lock = true, flags = true;
    const bool synced = e.Action().synced != 0;
    if (mode == 0) {
      if (synced) mode = 1;
      if (mv.fd0 & 1) v = fmax_sse(r, sf(1.5f));
      if (mode == 0) lock = false;
    }
    if (lock) {
      if (mode == 2) {
        v = 100.0f;
      } else if (mode == 3) {
        lock = flags = false;
      } else if (mode != 1) {
        lock = false;
      }
    }
    if (lock)
      for (int32_t i = 0; i < s.targetCount; ++i) {
        const bool sy = e.Action().synced != 0;
        e.TargetLock(uint32_t(s.targets[i]), sy);
        if (sy) s.f455 |= 1;
      }
    if (flags) {
      e.ActorFlags(0x80);
      e.ActorRange(float(v));
    }
  }
  s.f454 |= 0x80;
}

// HeroStateMeleeBase vf24 0x1247b30.
void Vf24(MeleeBase& s, MeleeSyncedEngine& e) {
  e.AnimEnter();
  if (s.stance != 0) e.UserRequest(s.stance);
  e.UserTarget(s.object, s.heading, s.move, s.stance == 0);
}

}  // namespace

// HeroStateMeleeBase vf25 0x1247bd0.
void MeleeBaseVf25(MeleeBase& s, MeleeSyncedEngine& e) {
  if (s.f154 & 1) e.SetAnimRate(0.0f);
  e.Move();
  const int32_t res = e.AnimRequest(s.animClass, s.f450);
  if (res == 0 || res < 0) e.AnimRequestFailed(res);
  if (sf(s.startTime) > sf(0.0f)) e.AnimStartTime(s.startTime);
}

namespace {

// HeroStateMeleeSynced vf25 0x1252e30.
void Vf25(MeleeSynced& s, MeleeSyncedEngine& e) {
  MeleeBaseVf25(s, e);

  const WamMove& m = e.Move();
  e.StateTypeSynced();
  e.RemoveManager();
  MeleeSyncedEngine::ManagerDesc d{};
  d.animClass = s.animClass;
  d.mode = e.DamageSynced() ? 1 : 7;
  d.f30 = (s.f46c >> 1) & 1;
  d.f20 = s.f464;
  d.f24 = s.f460;
  d.f28 = (s.f46c >> 2) & 1;
  d.f48 = s.f468;
  d.guestCount = s.targetCount < 2 ? s.targetCount : 2;
  for (int32_t i = 0; i < d.guestCount; ++i) d.guests[i] = uint32_t(s.targets[i]);
  if (m.fd0 >> 21 & 1) {
    d.f38Clear = true;
    // The WAMTarget with the largest +0x140 (a double, above 0) leads.
    double best = 0.0;
    int32_t at = 0;
    for (int32_t i = 0; i < s.targetCount; ++i) {
      const double v = e.TargetF140(uint32_t(s.targets[i]));
      if (v > best) {
        at = i;
        best = v;
      }
    }
    if (at != 0) {
      const uint32_t first = d.guests[0];
      d.guests[0] = d.guests[at];
      d.guests[at] = first;
    }
  }
  d.guestAnim = e.Anim().guestAnim;
  d.subLocation = s.subLocation;
  d.actionF34 = e.Action().f34;
  s.managerComp = e.AddManager(d);
  if (const uint32_t type = e.AnchorModifierType()) s.anchorComp = e.AddAnchorModifier(type);
  if (e.CharacterKind4()) e.Kind4Tag();
}

}  // namespace

// HeroStateMeleeBase vf26 0x1247cd0.
void MeleeBaseVf26(MeleeBase& s, MeleeSyncedEngine& e) {
  const sf zero = 0.0f;
  e.FillWindow(s.window);
  float a = e.ConfigFloat(0x5c8c0ec0);
  s.window430 = a;
  if (!(sf(a) >= zero)) a = e.ConfigFloat(0x949cd751);
  s.window430 = a;
  s.window434 = s.window.start[2];
  float b = e.ConfigFloat(0x581166e2);
  if (!(sf(b) >= zero)) b = s.window430;
  s.window438 = b;
  s.window440 = s.window.start[3];
  const float c = e.ConfigFloat(0x85074850);
  s.window43c = s.window.start[1];
  s.window444 = c;
  if (s.f455 & 0x10) {
    float v = s.window430;
    if (!(sf(v) >= zero)) v = s.window.start[3];
    s.window448 = v;
  }
  const float f = e.ConfigFloat(0x6552220d);
  s.f456 = uint8_t((s.f456 & 0xfe) | (sf(f) >= zero ? 1 : 0));
}

namespace {

// HeroStateMeleeSynced vf26 0x1253370.
void Vf26(MeleeSynced& s, MeleeSyncedEngine& e) {
  const sf zero = 0.0f;
  MeleeBaseVf26(s, e);
  if (e.Move().fd0 >> 21 & 1) {
    const float r = e.ConfigFloat(0xd6c41ca8);
    if (sf(r) >= zero) {
      s.startTime = r;
      e.AnimStartTime(r);
    }
  }
}

// HeroStateMeleeBase vf27 0x1247e20.
void Vf27(MeleeBase& s, MeleeSyncedEngine& e) {
  const bool actor = e.HasTargetObject();
  if (e.MeleeStart(s.move, uint32_t(s.f456 & 2) * 2u) && (s.f454 & 4)) e.DodgeStart(s.object, s.heading);
  if (s.f454 & 8) {
    sf d = 0.0f;
    if (actor) {
      const Vec3 t = e.LocationPos(s.location);
      const Vec3 h = e.ActorPosition();
      const sf zero = 0.0f, one = 1.0f;
      const sf dx = sf(t.x) - sf(h.x), dy = sf(t.y) - sf(h.y), dz = sf(t.z) - sf(h.z);
      const sf m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
      const sf i = one / m;
      const sf x1 = i * dx, y1 = i * dy, z1 = i * dz;
      const sf l = sqrt_ss((y1 * y1 + x1 * x1) + z1 * z1) * m;
      d = zero < m ? l : zero;
    }
    e.SetTargetDistance(float(d));
  }
  if (actor) e.CombatTarget();
}

// HeroStateMeleeBase vf28 0x1247ff0.
void Vf28(MeleeBase& s, MeleeSyncedEngine& e) {
  if ((s.f454 & 0x10) && sf(s.window438) > sf(0.0f)) e.TargetHold(s.window438);
}

// HeroStateMeleeBase vf31 0x1248130: a target with HeroInterestData bit 0 ends the locks (vf42).
void Vf31(MeleeBase& s, MeleeSyncedEngine& e, MeleeBaseSlots& v) {
  if (s.f455 & 0x80) return;
  e.Move();
  if (e.Action().f2c5) return;
  for (int32_t i = 0; i < s.targetCount; ++i)
    if (e.TargetInterest(uint32_t(s.targets[i]))) {
      v.Vf42();
      return;
    }
}

}  // namespace

// HeroStateMeleeBase vf32 0x1248200.
void MeleeBaseVf32(MeleeBase& s, MeleeSyncedEngine& e) {
  if (!(sf(0.0f) > sf(s.window43c)) && sf(e.TimeInPhase()) > sf(s.window43c)) {
    MeleeBaseUnlock(s, e);
    s.window43c = kMinusOne;
  }
}

namespace {

// HeroStateMeleeSynced vf32 0x1253a50.
void Vf32(MeleeSynced& s, MeleeSyncedEngine& e) {
  MeleeBaseVf32(s, e);
  if (!(s.f46c & 1)) return;
  const bool manager = e.Manager();
  const bool aligned = manager ? e.ManagerAligned() : true;
  bool waiting = false;
  if (manager)
    for (int32_t i = 0; i < s.targetCount; ++i)
      if (e.ManagerGuest4(uint32_t(s.targets[i]))) {
        waiting = true;
        break;
      }
  if (!aligned && waiting) return;
  MeleeBaseUnlock(s, e);
  s.f46c &= 0xfe;
}

// HeroStateMeleeSynced vf30 0x12533f0: the motion.
void Vf30(MeleeSynced& s, Vec3* disp, Vec3* face, bool* flag, MeleeSyncedEngine& e) {
  const sf zero = 0.0f, one = 1.0f;
  // The actor's rows without its scale (identity without the entity): row 1 its up, row 3 its position; raw row 2.
  Vec3 up{0.0f, 1.0f, 0.0f}, row3{0.0f, 0.0f, 0.0f}, fwd{0.0f, 0.0f, 1.0f};
  {
    Mat4 m;
    Vec3 sc;
    if (e.Entity(&m, &sc)) {
      const sf ky = sf(sc.y) > zero ? one / sf(sc.y) : zero;
      up = {float(ky * sf(m.r[1].x)), float(ky * sf(m.r[1].y)), float(ky * sf(m.r[1].z))};
      row3 = {m.r[3].x, m.r[3].y, m.r[3].z};
      fwd = {m.r[2].x, m.r[2].y, m.r[2].z};
    }
  }
  const bool manager = e.Manager();
  const bool hasTarget = e.HasTargetObject();
  *disp = {0.0f, 0.0f, 0.0f};
  bool noTargets = true;
  bool viaManager = false;
  if (manager) {
    e.ManagerMotion(disp, face);
    if (s.targetCount > 0) {
      noTargets = false;
      *flag = true;
    }
    const bool aligned = e.ManagerAligned();
    if (aligned) {
      if (s.f46c & 0x10) {
        float dy = 0.0f;
        if (e.VerticalOffset(&dy)) disp->y = float(sf(dy) + sf(disp->y));
      }
    } else if ((s.f46c & 8) && hasTarget) {
      // No motion away from the target: the horizontal direction to it (off the actor's up) bounds the displacement.
      const Vec3 t = e.TargetPos();
      sf x7 = sf(t.x) - sf(row3.x);
      const sf x8 = sf(t.y) - sf(row3.y);
      const sf x9 = sf(t.z) - sf(row3.z);
      const sf dot = (x8 * sf(up.y) + x7 * sf(up.x)) + x9 * sf(up.z);
      x7 = x7 - dot * sf(up.x);
      sf x5 = x9 - dot * sf(up.z);
      sf x6 = x8 - dot * sf(up.y);
      const sf m = fmax_sse(fmax_sse(fabs_bits(x5), fabs_bits(x6)), fabs_bits(x7));
      if (m > zero) {
        const sf i = one / m;
        const sf y4 = i * x6, z5 = i * x5, x3 = i * x7;
        const sf k = one / sqrt_ss((y4 * y4 + x3 * x3) + z5 * z5);
        x7 = k * x3;
        x6 = k * y4;
        x5 = k * z5;
      }
      const sf dx = disp->x, dyy = disp->y, dz = disp->z;
      const sf dp = (x7 * dx + x6 * dyy) + x5 * dz;
      if (!(dp >= zero)) {
        disp->x = float(dx - x7 * dp);
        disp->z = float(dz - x5 * dp);
        disp->y = float(dyy - x6 * dp);
      }
    }
    if (!noTargets) return;
    viaManager = true;
  }
  // No targets (or no manager): the root motion re-expressed from the facing basis in the heading basis.
  Quat rootRot;
  Vec3 rootMove;
  e.GraphRoot(&rootRot, &rootMove);
  sf lx, ly, lz;
  if (viaManager) {
    const Mat3 b = BasisFromDirY(up, *face);
    const sf dx = disp->x, dy = disp->y, dz = disp->z;
    lx = (dx * sf(b.r[0].x) + dy * sf(b.r[0].y)) + dz * sf(b.r[0].z);
    ly = (dx * sf(b.r[1].x) + dy * sf(b.r[1].y)) + dz * sf(b.r[1].z);
    lz = (dx * sf(b.r[2].x) + dy * sf(b.r[2].y)) + dz * sf(b.r[2].z);
  } else {
    lx = rootMove.x;
    ly = rootMove.y;
    lz = rootMove.z;
  }
  if (!((s.f456 >> 2) & 1)) {
    const sf ahead = (sf(fwd.y) * sf(s.heading.y) + sf(fwd.x) * sf(s.heading.x)) + sf(fwd.z) * sf(s.heading.z);
    e.AnimTurn(s.heading, ahead > zero, face);
  } else {
    *face = RotateInverse(fwd, rootRot);
  }
  const Mat3 h = BasisFromDirY(up, s.heading);
  disp->x = float((lx * sf(h.r[0].x) + ly * sf(h.r[1].x)) + lz * sf(h.r[2].x));
  disp->y = float((lx * sf(h.r[0].y) + ly * sf(h.r[1].y)) + lz * sf(h.r[2].y));
  disp->z = float((lx * sf(h.r[0].z) + ly * sf(h.r[1].z)) + lz * sf(h.r[2].z));
}

// HeroStateMeleeBase vf37 0x1248690: gravity off moves through 0x145a970 until the clip's landing window.
Vec3 Vf37(MeleeBase& s, const Vec3& in, MeleeSyncedEngine& e) {
  if (!(s.f454 & 0x20)) return in;
  const Vec3 out = e.GravityMove(in);
  const sf t = e.TimeInPhase();
  const sf zero = 0.0f;
  const bool ev = s.f454 & 0x40;
  bool start = false, land = false;
  if (!ev) {
    start = sf(s.window440) >= zero && t >= sf(s.window440);
    land = sf(s.window444) >= zero && t >= sf(s.window444);
  }
  if (start || land) {
    s.f454 &= 0xdf;
    const sf t1 = sf(e.AnimTime()) + sf(0.05f);
    const float t0 = e.AnimTime();
    const sf vy = sf(e.AnimRootDelta(t0, float(t1)).y) * sf(20.0f);
    const Vec3 v = e.MoverVelocity();
    sf lim;
    if (zero > sf(s.window444)) {
      const sf a = fabs_bits(vy);
      lim = fmin_sse(fmax_sse(sf(-float(a)), sf(v.y)), a);
    } else {
      lim = fmin_sse(sf(v.y), vy);
    }
    e.ClearMoverFlags(0xffffff5fu);
    e.SetMoverVyLimit(float(lim));
  }
  return out;
}

// HeroStateMeleeBase vf33 0x1248250: the web attach component's hold during the clip.
void Vf33(MeleeBase& s, MeleeSyncedEngine& e) {
  if (!e.WebComp()) return;
  bool on = true;
  if (s.f454 & 0x20) {
    // In the air (height above 0, or NaN): off; on the ground: on unless the contact time is below 0.
    const sf zero = 0.0f;
    on = sf(e.MoverF6e0()) <= zero && !(zero > sf(e.MoverF6dc()));
  }
  if ((s.f455 & 2) && on) {
    if (!(s.f455 & 4)) {
      e.WebHold(s.window.start[1]);
      s.f455 |= 4;
    } else {
      e.WebHoldAgain();
    }
    e.WebHoldTime(s.window.start[1]);
  } else if (s.f455 & 4) {
    e.WebRelease();
  }
}

// HeroStateMeleeBase vf34 0x1248310: the trajectory probe and the landing rate.
void Vf34(MeleeBase& s, MeleeSyncedEngine& e) {
  e.Trajectory(s);
  const sf zero = 0.0f;
  if (zero >= sf(s.window440) || zero >= sf(s.window444)) return;
  const sf t = e.AnimTime();
  e.AnimRate();
  if (!(t > sf(s.window440))) return;
  if (!(zero >= sf(e.MoverF6e0()))) {
    if (!s.probeHit) return;
    const sf rate = fmin_sse(fmax_sse(fmax_sse(sf(s.window444) - t, zero) / sf(s.probeTime), sf(0.5f)), sf(1.0f));
    e.SetAnimRate(float(rate));
    if (rate < sf(1.0f) || rate > sf(1.0f)) {
      s.f455 |= 0x40;
      e.RateWindowRelease();
      return;
    }
    s.f455 &= 0xbf;
  } else if (s.f455 & 0x40) {
    e.SetAnimRate(1.0f);
    s.f455 &= 0xbf;
  }
}

// HeroStateMeleeSynced vf42 0x1253b40 (with HeroStateMeleeBase vf42 0x1248a60): the guests released.
void Vf42(MeleeSynced& s, MeleeSyncedEngine& e) {
  e.BaseVf42();
  e.Manager();
  for (int32_t i = 0; i < s.targetCount; ++i) e.ManagerRelease(uint32_t(s.targets[i]));
}

// HeroStateMeleeSynced's slots (vtable 0x54499f0).
struct SyncedSlots final : MeleeBaseSlots {
  MeleeSynced& s;
  MeleeSyncedEngine& e;
  SyncedSlots(MeleeSynced& st, MeleeSyncedEngine& en) : s(st), e(en) {}
  void Vf21() override { state::Vf21(s, e); }
  void Vf25() override { state::Vf25(s, e); }
  void Vf26() override { state::Vf26(s, e); }
  void Vf30(Vec3* disp, Vec3* face, bool* flag) override { state::Vf30(s, disp, face, flag, e); }
  void Vf32() override { state::Vf32(s, e); }
  void Vf42() override { state::Vf42(s, e); }
};

}  // namespace

void MeleeBaseReset(MeleeBase& s, MeleeSyncedEngine& e) {
  e.InitProcessor();
  TransitionWindowInit(s.window, FloatFromBits(0x7149f2ca));
  s.heading = EntityForward(e);
  s.f456 &= 0xf8;
  s.window438 = kMinusOne;
  s.animClass = 0;
  s.f154 = 0;
  s.subLocation = 0;
  s.stance = 0;
  s.window43c = s.window434 = s.window440 = s.window444 = s.window448 = s.window430 = s.startTime = s.f450 = kMinusOne;
  s.f454 = 0x08;
  s.f455 = 0x0a;
  ProbeReset(s);
}

void MeleeSyncedReset(MeleeSynced& s, MeleeSyncedEngine& e) {
  MeleeBaseReset(s, e);
  s.f46c = uint8_t((s.f46c & 0xe3) | 3);
  s.f464 = 1;
  s.f460 = 2;
  s.f468 = 0;
}

void MeleeBaseVf29(MeleeBase& s, const MeleeSyncedGlobals& g, MeleeSyncedEngine& e, MeleeBaseSlots& v) {
  Vf22(s, g, e);
  Vf23(s, e);
  Vf24(s, e);
  v.Vf25();
  e.ConfigBegin();
  v.Vf26();
  Vf27(s, e);
  Vf28(s, e);
}

void MeleeSyncedEnter(MeleeSynced& s, const MeleeData& d, const MeleeSyncedGlobals& g, MeleeSyncedEngine& e) {
  SyncedSlots v(s, e);
  e.AddEventHandler(0x1254090, 0xba4d980, 0);
  MeleeBaseEnter(s, d, g, e, v);
  MeleeBaseVf29(s, g, e, v);
}

void MeleeSyncedFrameA(MeleeSynced& s, MeleeSyncedEngine& e) {
  SyncedSlots v(s, e);
  MeleeBaseFrameA(s, e, v);
}

void MeleeBaseFrameA(MeleeBase& s, MeleeSyncedEngine& e, MeleeBaseSlots& v) {
  s.heading = Rotate(s.heading, e.MoverRotation());
  e.MacroSet(0x4000000);
  const Vec3 fwd = EntityForward(e);
  Vec3 face = fwd;
  Vec3 disp{0.0f, 0.0f, 0.0f};
  bool flag = false;
  Vf31(s, e, v);
  v.Vf32();
  v.Vf30(&disp, &face, &flag);
  Vec3 a = Vf37(s, disp, e);
  e.TraversalAdjust(&a, &face);
  Vec3 b = a;
  e.TraversalPost(&b);
  const sf zero = 0.0f;
  Vec3 out = a;
  bool useB = false;
  if ((s.f454 & 0x20) && !(s.f455 & 0x20)) {
    const sf t = e.TimeInPhase();
    const sf l = s.window444;
    useB = l < zero || !(l >= zero) || t < l || !(t >= l) || zero > sf(e.MoverF6dc());
  }
  if (useB) {
    out = b;
  } else if (s.f455 & 8) {
    if (!(s.f455 & 0x10) || sf(e.TimeInPhase()) >= sf(s.window448)) {
      bool off;
      if (e.HasTargetObject()) {
        const Vec3 p = e.LocationPos(s.location);
        off = e.FaceTarget(&p, &b);
      } else {
        off = e.FaceTarget(nullptr, &b);
      }
      if (off) {
        out.x = 0.0f;
        out.z = 0.0f;
      }
    }
  }
  if (e.Paused()) {
    out = {0.0f, 0.0f, 0.0f};
    face = fwd;
  }
  e.HeroMove(out, face, flag);
}

void MeleeSyncedFrameB(MeleeSynced& s, MeleeSyncedEngine& e) { MeleeBaseFrameB(s, e); }

void MeleeBaseFrameB(MeleeBase& s, MeleeSyncedEngine& e) {
  const sf zero = 0.0f;
  if (!(zero > sf(s.window438)) && sf(e.TimeInPhase()) > sf(s.window438)) {
    s.window438 = kMinusOne;
    e.SetAnimRate(e.RateWindowHold());
  }
  if (!(zero > sf(s.window434)) && sf(e.TimeInPhase()) >= sf(s.window434)) {
    s.window434 = kMinusOne;
    e.Cache98F6c();
  }
  Vf33(s, e);
  Vf34(s, e);
}

void MeleeBaseFrameC(MeleeBase& s, MeleeSyncedEngine& e) { s.heading = e.HeadingAdjust(s.heading); }
void MeleeSyncedFrameC(MeleeSynced& s, MeleeSyncedEngine& e) { MeleeBaseFrameC(s, e); }

void MeleeSyncedUnlock(MeleeSynced& s, MeleeSyncedEngine& e) { MeleeBaseUnlock(s, e); }

void MeleeBaseUnlock(MeleeBase& s, MeleeSyncedEngine& e) {
  if (!(s.f454 & 0x80)) return;
  e.ActorClear(1);
  e.ActorClear(0x40);
  for (int32_t i = 0; i < s.targetCount; ++i) e.TargetUnlock(uint32_t(s.targets[i]), s.f455 & 1);
  e.ActorUnlockAll();
  e.MeleeCompEnd();
  s.f454 &= 0x7f;
}

void MeleeBaseExit(MeleeBase& s, MeleeSyncedEngine& e) {
  e.BaseExit();
  e.ClearMoverFlags(0xfff5ffdfu);
  MeleeBaseUnlock(s, e);
  e.ActorClear(0x80);
  e.ExitEffect();
  e.ExitAnim(s.f455 & 0x40);
  e.DodgeContinue();
  e.MeleeEnd();
  e.CombatTargetEnd();
}

void MeleeSyncedExit(MeleeSynced& s, MeleeSyncedEngine& e) {
  MeleeBaseExit(s, e);
  if (s.f46c & 0x10) e.VerticalReset();
  e.ReleaseComp(&s.anchorComp);
  e.ReleaseComp(&s.managerComp);
}

void MeleeBaseGravityOff(MeleeBase& s, bool ignored, bool enterFlag, MeleeSyncedEngine& e) {
  if (ignored) return;
  if (!(s.f454 & 0x20)) {
    s.f454 |= 0x40;
    if (!(s.f454 & 0x20)) {
      e.SetMoverFlags(0x200a0);
      s.f454 |= 0x20;
    }
    if (enterFlag)
      s.f455 &= 0xdf;
    else
      s.f455 |= 0x20;
  }
}

void MeleeSyncedGravityOff(MeleeSynced& s, bool ignored, bool enterFlag, MeleeSyncedEngine& e) {
  if (ignored) return;
  MeleeBaseGravityOff(s, false, enterFlag, e);
  if (s.f46c & 4) return;
  if (!e.Manager()) return;
  bool synced = false, kind4 = false, third = true;
  e.Move();
  if (e.Action().synced) {
    s.f455 &= 0xfd;
    synced = true;
    if (e.HasCharacter()) {
      kind4 = e.CharacterKind4();
      third = kind4;
    }
  }
  e.ManagerGuestFlags(synced, kind4, third);
}

void MeleeBaseGravityOn(MeleeBase& s, bool ignored, MeleeSyncedEngine& e) {
  if (ignored) return;
  s.f454 &= 0xbf;
  if (s.f454 & 0x20) {
    e.ClearMoverFlags(0xfff5ff5fu);
    s.f454 &= 0xdf;
    const Vec3 v = e.MoverVelocity();
    if (!(sf(v.y) >= sf(0.0f))) e.SetMoverVyLimit(v.y);
  }
}

void MeleeSyncedGravityOn(MeleeSynced& s, bool ignored, MeleeSyncedEngine& e) {
  if (ignored) return;
  MeleeBaseGravityOn(s, false, e);
  if (s.f46c & 4) return;
  s.f455 |= 2;
  if (e.Manager()) e.ManagerDetach();
  if (e.CharacterKind4()) e.MoverF6f4Zero();
}

void MeleeSyncedVertical(MeleeSynced& s, uint32_t f, MeleeSyncedEngine& e) {
  if (s.f46c & 0x10) return;
  if (!(sf(0.0f) > sf(e.MoverF6dc()))) return;
  if (e.UserState(8)) return;
  e.VerticalAcquire(s.move, f, s.self);
  s.f46c |= 0x10;
}

void MeleeSyncedFinisherEvent(MeleeSynced& s, MeleeSyncedEngine& e) {
  (void)s;
  if (!(e.Move().fd0 & 1)) return;
  if (e.Manager()) e.ManagerFinisher();
}

}  // namespace msm2::state
