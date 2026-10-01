// Wall run state value set 0x3676910, steering assistant 0xf656a0 / 0x1429e50, side step 0x1427620 and the
// exit checks 0x142a110.
#include "msm2/wallrun.h"

namespace msm2::wallrun {

const Mat4& ActorOrIdentity(WallRunWorld& w) {
  static const Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  const Mat4* m = w.ActorMatrix();
  return m ? *m : kIdentity;
}

static float StateClock(const WallRunStateValue& sv, WallRunWorld& w) {
  double e;
  if (sv.flags & 2) return w.Clock34588b0();
  if (sv.flags & 4) return float(w.Now6f8());
  if ((sv.flags & 8) && w.EntityClock(&sv.handle, &e)) return float(e);
  return float(w.Now());
}

float StateAge(const WallRunStateValue& sv, WallRunWorld& w) {
  return float(fmax_sse(sf(StateClock(sv, w)) - sf(sv.time), sf(0.0f)));
}

void SetStateValue(WallRunStateValue& sv, uint8_t v, WallRunWorld& w) {
  float t = StateClock(sv, w);
  if (sv.value != v) sv.prev = sv.value;
  sv.flags |= 1;
  sv.time = t;
  sv.value = v;
}

bool ReadAssistant(const WallRunSteeringAssistant& c, Vec3* dir, float* amount, float* f35c, float* f360) {
  sf a = c.f364;
  if (!(fabs_bits(a) > sf(0.0001f))) return false;
  *dir = a > sf(0.0f) ? c.dir : -c.dir;
  *amount = float(fabs_bits(sf(c.f364)));
  *f35c = c.f35c;
  *f360 = c.f360;
  return true;
}

void SideStep(WallRunMove& d, const Vec3& dir, float amount, float gap, WallRunWorld& w) {
  sf g = fmax_sse(sf(gap) - sf(1.0f), sf(0.0f));
  sf time = fmax_sse(g / (sf(d.speed) * sf(d.vel_dir.y)), sf(0.25f));
  d.side_time = float(time);
  d.side_dir = dir;
  d.side_speed = float(sf(amount) / time);
  d.side_active = 1;
  d.pull_valid = 0;
  if (fabs_bits(sf(amount)) > sf(0.25f)) {
    const Vec4& x = ActorOrIdentity(w).r[0];
    sf s = (sf(x.y) * sf(d.side_dir.y) + sf(x.x) * sf(d.side_dir.x)) + sf(x.z) * sf(d.side_dir.z);
    d.side_left = !(s > sf(0.0f));
  }
  d.f214 = 1;
  d.anim_hash = 0xd5f3a30a;
  d.f1f6 = 0;
  SetStateValue(d.anim, 3, w);
}

void AssistantPull(WallRunMove& d, WallRunWorld& w) {
  if (d.side_active) {
    d.pull_valid = 0;
    return;
  }
  Vec3 cdir;
  float amount, f35c, f360;
  if (!ReadAssistant(w.SteeringAssistant(), &cdir, &amount, &f35c, &f360)) {
    d.pull_valid = 0;
    return;
  }
  sf up = d.vel_dir.y;
  if (!(up >= sf(0.71f))) {
    d.pull_valid = 0;
    return;
  }
  // Horizontal perpendicular of the wall normal, (-n.z, 0, n.x), normalized.
  sf a = d.normal.x, b = -sf(d.normal.z);
  sf m = fmax_sse(fmax_sse(fabs_bits(a), sf(0.0f)), fabs_bits(b));
  if (m > sf(0.0f)) {
    sf k = sf(1.0f) / m;
    a = k * a;
    b = b * k;
    sf k2 = sf(1.0f) / sqrt_ss(a * a + b * b);
    b = k2 * b;
    a = k2 * a;
  }
  sf dot = a * sf(cdir.z) + b * sf(cdir.x);
  Vec3 v = dot > sf(0.0f) ? Vec3{float(b), 0.0f, float(a)} : Vec3{float(-b), -0.0f, float(-a)};
  sf ss = up * sf(d.speed);
  d.pull_dir = v;
  sf gap = fmax_sse(sf(f35c) - sf(1.0f), sf(0.0f));
  d.pull_valid = 1;
  sf q = 2.0f;
  sf r;
  if (ss >= sf(0.0001f)) {
    q = gap / ss;
    r = q >= sf(0.0001f) ? sf(amount) / q : sf(8.0f);
  } else {
    r = sf(amount) / q;
  }
  d.pull_rate = float(fmax_sse(r, sf(0.5f)));
  if (!(sf(f360) >= sf(3.0f))) {
    sf s = (up * sf(d.pull_dir.y) + sf(d.pull_dir.x) * sf(d.vel_dir.x)) + sf(d.pull_dir.z) * sf(d.vel_dir.z);
    if (!(s >= sf(0.0f))) d.vel_dir = {0.0f, 1.0f, 0.0f};
  }
  if (gap > sf(1.5f) && !(gap >= sf(4.0f))) SideStep(d, d.pull_dir, amount, float(gap), w);
}

void ExitChecks(WallRunMove& d, const WallRunMover& m, WallRunWorld& w, float a, float b) {
  sf tis = w.TimeInState();
  bool locked = w.AssistLocked();
  sf lim = fmax_sse(sf(a) + sf(0.01f), sf(0.07f));
  if (tis > lim && m.grounded && !locked) {
    const Vec3& n = m.ground_normal;
    sf s = (sf(n.y) * sf(d.vel_dir.y) + sf(n.x) * sf(d.vel_dir.x)) + sf(n.z) * sf(d.vel_dir.z);
    if (!(s >= sf(-0.707f)) || !(sf(n.y) >= sf(-0.4f))) d.exit = 1;
  }
  std::vector<float> contacts = w.ResolverContacts();
  if (!contacts.empty()) {
    bool hit = !locked;
    if (locked)
      for (float c : contacts)
        if (sf(-0.4f) > sf(c)) hit = true;
    if (hit) {
      d.exit = 1;
      d.exit_contact = 1;
    }
  }
  Vec3 p = w.Position();
  sf ax = d.w3ec.x, az = d.w3ec.z;
  sf dx = sf(p.x) - sf(d.w3d4.x), dz = sf(p.z) - sf(d.w3d4.z), dy = sf(p.y) - sf(d.w3d4.y);
  sf s = (dy * sf(d.w3ec.y) + ax * dx) + az * dz;
  sf ex = dx - ax * s, ez = dz - az * s;
  if (d.dist_check) {
    sf mm = fmax_sse(fabs_bits(ez), fabs_bits(ex));
    sf k = sf(1.0f) / mm;
    sf zs = ez * k, xs = ex * k;
    sf len = sqrt_ss(zs * zs + xs * xs);
    sf dist = sf(0.0f) < mm ? len * mm : sf(0.0f);
    if (dist > fmax_sse(sf(b) * sf(0.3f), sf(0.5f))) d.exit = 1;
  }
}

}  // namespace msm2::wallrun
