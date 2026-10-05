// Chain-target component (hero [cache+0x318]): chain switches, the per-frame target update and IKManager vf12
// (docs/re/ik.md).
#include <stdexcept>
#include <vector>

#include "msm2/ik.h"

namespace msm2::ik {

namespace {

constexpr float F(uint32_t b) { return FloatFromBits(b); }

constexpr Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};  // .data 0xa019980

// The 0x325e670 / driven-zero loops 0x3260a80 inlines: every entry named hash.
void DriveZeroAll(Manager& m, uint32_t hash) {
  for (uint32_t i = 0; i < m.count; ++i) {
    Entry& e = m.entries[i];
    if (e.hash != hash) continue;
    e.driven = 1;
    e.targetWeight = 0.0f;
    e.weight = 0.0f;
    e.rate = 0.0f;
  }
}

// Off: driven -> driven at weight 0, else BlendOff 0x325e670 over 0.05 s.
void Off(Manager& m, const TargetRecord& r) {
  if (r.driven)
    DriveZeroAll(m, r.hash);
  else
    BlendOff(m.entries, m.count, r.hash, F(0x3d4ccccd));
}

}  // namespace

void SetCallerFlag(Manager& m, uint32_t hash, uint8_t flag) {
  for (uint32_t i = 0; i < m.count; ++i)
    if (m.entries[i].hash == hash) m.entries[i].flag = flag;
}

void EnableChain(TargetComponent& c, uint32_t hash, uint8_t useLocator, uint8_t align, uint8_t driven, float up,
                 float down, uint32_t locator) {
  for (uint32_t i = 0; i < c.count; ++i) {
    TargetRecord& r = c.records[i];
    if (r.hash != hash) continue;
    r.enabled = 1;
    r.active = 1;
    r.useLocator = useLocator;
    r.align = align;
    r.driven = driven;
    r.probeUp = up;
    r.probeDown = down;
    r.locator = locator;
    return;
  }
}

void DisableChain(TargetComponent& c, uint32_t hash, uint8_t driven) {
  for (uint32_t i = 0; i < c.count; ++i) {
    TargetRecord& r = c.records[i];
    if (r.hash != hash) continue;
    r.active = 0;
    r.driven = driven;
    return;
  }
}

void UpdateTargets(TargetComponent& c, Manager* m, float dtf, TargetWorld& w) {
  if (!m) return;
  const sf dt = dtf, big = F(0x7149f2ca), zero = 0.0f, one = 1.0f;  // 1e30
  std::vector<float> fitted(c.count, 0.0f), raw(c.count, 0.0f);
  std::vector<uint32_t> valid(c.count, 0);
  c.up = w.Up();
  // xmm9 / xmm10: the lowest fitted and raw offsets; xmm12 / xmm13: the lowest before the latest fit lowered them.
  sf lowFit = big, lowRaw = big, prevFit = big, prevRaw = big;
  const auto fit = [&](uint32_t i, TargetRecord& r, Mat4* target, const Mat4& reference, const Mat4& probeTarget,
                       const Mat4& probeReference) {
    const sf off = w.FitGround(r, target, reference, float(dt));
    const sf f = fmin_sse(off, lowFit);
    const sf rr = fmin_sse(sf(r.rawOffset), lowRaw);
    if (f < lowFit) prevFit = lowFit;
    if (rr < lowRaw) prevRaw = lowRaw;
    const Mat4* a = w.Actor();
    GroundRay rays[4];
    GroundProbe(c, r, probeTarget, probeReference, a ? *a : kIdentity, rays);
    for (int k = 0; k < 4; ++k) r.probe[k] = w.Ray(rays[k]);
    fitted[i] = float(off);
    raw[i] = r.rawOffset;
    valid[i] = 1;
    const bool lowered = rr < lowRaw;
    lowFit = f;
    if (lowered) lowRaw = f;
  };
  for (uint32_t i = 0; i < c.count; ++i) {
    TargetRecord& r = c.records[i];
    const Mat4* a = w.Actor();
    if (!a || w.ActorHidden()) throw std::logic_error("0x3260a80: Mat4_Mul with no actor transform");
    const Mat4 loc = Mul(w.Locator(r.hash), *a);
    r.target = loc;
    r.provided = 0;
    r.fit = 0;
    if (w.Provide(r.hash, &r.target, &r.fit)) r.provided = 1;
    if (!r.enabled) continue;
    r.below = 0;
    if (!r.active) {
      Off(*m, r);
      r.offset = 0.0f;
      r.normal = {0.0f, 1.0f, 0.0f};
      continue;
    }
    if (r.provided) {
      Mat4 t = r.target;
      if (r.fit) {
        const Mat4 ref = r.target;
        fit(i, r, &t, ref, ref, ref);
        r.target = t;
      }
      if (r.driven) {
        Drive(m->entries, m->count, r.hash);
      } else {
        BlendTo(m->entries, m->count, r.hash, F(0x3e19999a), 1.0f);  // 0.15 s
      }
      for (uint32_t k = 0; k < m->count; ++k) {
        Entry& e = m->entries[k];
        if (e.hash != r.hash) continue;
        e.target = t;
        e.entity = 0;
        e.joint = 0;
        e.kind = 1;
        break;
      }
      continue;
    }
    if (!r.useLocator) {
      Off(*m, r);
      continue;
    }
    Mat4 ref;
    if (r.locator != 0) {
      ref = Mul(w.Locator(r.locator), *a);
    } else {
      const Mat4* o = w.Actor();
      ref = o ? *o : kIdentity;
    }
    Mat4 t = loc;
    const Mat4 before = loc;
    if (r.latch) {
      r.latched = ref;
      r.hasLatched = 1;
      r.latch = 0;
    }
    if (r.hasLatched) ref = r.latched;
    fit(i, r, &t, ref, before, ref);
  }

  // .data 0xa03e8a8 (pelvis offsets on) is 1.
  sf pelvis = lowFit;
  if (dt > zero) {
    const int state = c.state;
    if (c.mode == 1) {
      if (uint32_t(state - 5) <= 1) {
        lowFit = prevFit;
        lowRaw = prevRaw;
      }
      {
        bool timed = true;
        switch (state) {
          case 3: c.stateTimer = 1.0f; break;
          case 4: {
            const sf t = fmax_sse(sf(c.stateTimer) - dt, zero);
            c.stateTimer = float(t);
            if (!(t > zero)) c.state = 1;
            break;
          }
          case 1: c.stateTimer = 0.0f; break;
          case 2: {
            const sf t = fmin_sse(dt + c.stateTimer, one);
            c.stateTimer = float(t);
            if (t >= one) c.state = 3;
            break;
          }
          case 0: timed = false; break;
          case 5: {
            const sf t = fmax_sse(sf(c.stateTimer) - dt, zero);
            c.stateTimer = float(t);
            if (!(t > zero)) c.state = 6;
            break;
          }
          case 6: c.stateTimer = 0.0f; break;
          default: break;
        }
        const sf to = timed ? (lowFit == big ? zero : lowFit) : zero;
        sf up = zero;
        if (!(zero >= sf(w.UpSourceF6dc()))) {
          up = -sf(w.UpSourceF440());
          if (!(up >= sf(-1.0f))) up = zero;
        }
        const sf t = c.stateTimer;
        pelvis = (one - t) * to + up * t;
      }
    } else if (state == 0 || lowFit.v == big.v || lowFit.v != lowFit.v) {
      pelvis = zero;
    }
    for (uint32_t i = 0; i < c.count; ++i) {
      TargetRecord& r = c.records[i];
      if (r.provided && !r.fit) continue;
      if (!r.useLocator || !r.below || !valid[i]) continue;
      if (!(sf(raw[i]) - lowRaw > sf(F(0x3ecccccd)))) continue;  // 0.4
      Off(*m, r);
      r.normal = c.up;
      valid[i] = 0;
      pelvis = zero;
      lowRaw = zero;
    }
    const sf timer = c.state == 0 ? fmin_sse(sf(c.pelvisTimer), zero) - dt : fmax_sse(sf(c.pelvisTimer), zero) + dt;
    c.pelvisTimer = float(timer);
    if (c.snap) {
      c.pelvis = float(pelvis);
    } else {
      const sf rate = dt * c.pelvisRate;
      sf k, to;
      if (c.state == 0) {
        k = fmin_sse(fmax_sse((fabs_bits(timer) - F(0x3ca3d70a)) * F(0x40f62761), zero), one);  // 0.02, 7.692307
        to = zero;
      } else {
        k = fmin_sse(fmax_sse((timer - F(0x3ca3d70a)) * F(0x4041f07d), zero), one);  // 3.0303032
        to = pelvis;
      }
      c.pelvis = StepToward(c.pelvis, float(to), float(rate * k));
    }
  }
  if (w.RootPinned()) {
    c.pelvis = 0.0f;
  } else {
    const sf p = c.pelvis;
    c.pelvisOffset = {float(p * c.up.x), float(p * c.up.y), float(p * c.up.z)};
    const Vec3 pos = w.ActorPosition();
    const Vec3 moved{float(sf(c.pelvisOffset.x) + pos.x), float(sf(pos.y) + c.pelvisOffset.y),
                     float(sf(pos.z) + c.pelvisOffset.z)};
    if (w.Actor()) w.SetActorPosition(moved);
    c.rootMoved = 1;
  }
  c.snap = 0;
}

bool PassTarget(const Manager& m, const TargetComponent* targets, int i, StoreWorld& w) {
  const Entry& e = m.entries[i];
  if (!(e.weight >= F(0x38d1b717))) return false;  // 1e-4
  const float weight = float(sf(e.weight) * F(0x3f800000));  // .data 0xa03e8ac
  if (targets) {
    for (uint32_t k = 0; k < targets->count; ++k) {
      const TargetRecord& r = targets->records[k];
      if (r.hash != e.hash) continue;
      if (r.provided) {
        w.StoreMatrix(e.hash, r.target, weight, e.flag);
        return true;
      }
      break;
    }
  }
  const auto entityJoint = [&](Mat4* out) {
    const Mat4* t;
    bool hidden;
    if (!w.Entity(e.entity, &t, &hidden) || !t || hidden) return false;
    Mat4 model;
    if (!w.EntityJoint(e.entity, e.joint, &model)) return false;
    *out = Mul(model, *t);
    return true;
  };
  switch (e.kind) {
    case 0:
      w.StorePoint(e.hash, {e.target.r[3].x, e.target.r[3].y, e.target.r[3].z}, weight, e.flag);
      return true;
    case 1:
      w.StoreMatrix(e.hash, e.target, weight, e.flag);
      return true;
    case 2: {
      const Mat4* t;
      bool hidden;
      if (!w.Entity(e.entity, &t, &hidden)) return true;
      const Mat4& a = t ? *t : kIdentity;
      const sf px = e.target.r[3].x, py = e.target.r[3].y, pz = e.target.r[3].z;
      const Vec3 p{float(((sf(a.r[1].x) * py + sf(a.r[0].x) * px) + sf(a.r[2].x) * pz) + a.r[3].x),
                   float(((sf(a.r[1].y) * py + sf(a.r[0].y) * px) + sf(a.r[2].y) * pz) + a.r[3].y),
                   float(((sf(a.r[1].z) * py + sf(a.r[0].z) * px) + sf(a.r[2].z) * pz) + a.r[3].z)};
      w.StorePoint(e.hash, p, weight, e.flag);
      return true;
    }
    case 3: {
      const Mat4* t;
      bool hidden;
      if (!w.Entity(e.entity, &t, &hidden)) return true;
      w.StoreMatrix(e.hash, Mul(e.target, t ? *t : kIdentity), weight, e.flag);
      return true;
    }
    case 4: {
      Mat4 j;
      if (entityJoint(&j)) w.StorePoint(e.hash, {j.r[3].x, j.r[3].y, j.r[3].z}, weight, e.flag);
      return true;
    }
    case 5: {
      Mat4 j;
      if (entityJoint(&j)) w.StoreMatrix(e.hash, j, weight, e.flag);
      return true;
    }
    default:
      return false;
  }
}

}  // namespace msm2::ik
