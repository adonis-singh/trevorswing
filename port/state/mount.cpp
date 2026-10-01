// HeroTransitionManager free-run mount 0x1113130 and TransitionFreeRun 0x1112f90
// (docs/re/abilities/free-run.md).
#include "msm2/state_mount.h"

namespace msm2::state {
namespace {

float F(uint32_t b) { return __builtin_bit_cast(float, b); }
bool Bit(uint32_t v, int b) { return (v >> b) & 1; }

// The leading nonzero bytes of the variant list (0x1113960 / 0x1113981).
int32_t CountVariants(const uint8_t* b, int n) {
  int32_t c = 0;
  for (int i = 0; i < n && b[i]; ++i) ++c;
  return c;
}

}  // namespace

bool Mount(const MountTarget& d, bool a, bool b, bool alt, const MountInput& in, MountState& st, MountWorld& w) {
  const bool low = w.LowMode();
  if (Bit(in.f7c0, 18) || Bit(in.f7c4, 4)) return false;
  const bool bit6 = in.f802 & 0x40;
  const bool pressed = w.Pressed();
  if (!d.ready && !bit6 && !alt) return false;
  if (d.needPress) {
    if (!pressed) return false;
    if (!w.KeepButton()) w.Consume();
  }
  if (d.pressOrAlt) {
    if (pressed) {
      if (!w.KeepButton()) w.Consume();
    } else if (!bit6 && !alt) {
      return false;
    }
  }

  // Direction to the target in XZ (m = vmaxss(vmaxss(|z|, 0), |x|), scaled components times k).
  sf dx = sf(d.point.x) - in.pos.x, dz = sf(d.point.z) - in.pos.z, dy0 = 0.0f;
  const sf m = fmax_sse(fmax_sse(fabs_bits(dz), sf(0.0f)), fabs_bits(dx));
  if (m > sf(0.0f)) {
    const sf s = sf(1.0f) / m, zs = s * dz, xs = s * dx;
    const sf k = sf(1.0f) / sqrt_ss(zs * zs + xs * xs);
    dx = xs * k, dz = zs * k;
  }
  Vec3 offset{float(dx * F(0x3e19999a)), 0.0f, float(dz * F(0x3e19999a))};
  const sf dy = sf(d.point.y) - in.pos.y;
  if (!pressed && !bit6 && dy > sf(2.25f)) return false;

  const MountMarkup* mk = w.Markup(d.entity);
  if (mk && mk->facing) {
    const sf nx = d.flag ? -sf(d.normal.x) : sf(d.normal.x), nz = d.flag ? -sf(d.normal.z) : sf(d.normal.z);
    if (dz * nz + dx * nx > sf(0.0f)) mk = nullptr;
  }
  if (in.f1c0 && !mk && !b) return false;

  bool sprint = w.SprintTag();
  if (w.Option59()) sprint = bit6 && narrow(sd(in.now) - in.fa0) >= sf(F(0x3ecccccd));

  uint32_t anim = 0;
  bool animSet = false;
  sf dirY = dy0;
  if (mk) {
    if (!sprint) anim = mk->a110;
    if (!anim) anim = mk->a108;
    animSet = anim != 0;
    if (anim) {
      if (!w.AnimAvailable(anim)) return false;
      offset = {0.0f, 0.0f, 0.0f};
    }
    if (!mk->e8) dx = -sf(d.normal.x), dirY = -sf(d.normal.y), dz = -sf(d.normal.z);
  } else if (in.f1c0 && b) {
    anim = 0x49a6a98c, animSet = true;
  }
  if (Bit(in.f7c4, 8) && !mk) return false;

  const MountTarget* res = w.HunterResult();
  const MountTarget* other = res && res->id == d.id ? w.HunterNext() : w.HunterTarget();
  const bool hasOther = other && other->id != d.id;

  Vec3 dir{float(dx), float(dirY), float(dz)};
  if (mk && mk->shape) {
    const Vec3 p = w.MarkupShape(d.t);
    const Vec3 n = Norm({p.z, 0.0f, float(-sf(p.x))});
    const sf dot = (sf(n.y) * dirY + sf(n.x) * dx) + sf(n.z) * dz;
    dir = dot > sf(0.0f) ? n : -n;
  }

  SprintMountRequest r{};
  r.entity = d.entity, r.t = d.t, r.flag = d.flag;
  r.dir = dir, r.offset = offset;
  r.anim = anim;
  r.cfg28 = in.cfg28;
  r.next = hasOther ? other->point : Vec3{0.0f, 0.0f, 0.0f};
  r.markup = mk != nullptr;
  r.animSet = animSet;
  r.a = a, r.b = b;
  r.f49 = d.f49, r.f4a = d.f4a;
  r.markup139 = animSet && mk && mk->b139;

  const bool vault = mk ? mk->vault : !b && !hasOther && !(dy >= sf(1.1f)) && d.vaultOk && !d.noVault;
  if (vault) {
    VaultRequest v{};
    v.base = r;
    v.f98 = -1.0f;
    if (!sprint && low) {
      v.animA = 0xd79d4d07, v.animB = 0x7e4b5374;
    } else {
      v.animA = 0xb687045a, v.animB = 0x1f511a29;
    }
    if (st.sprintVariants == -1) {
      uint8_t s[0x14] = {}, l[0x14] = {};
      const int ns = w.Variants(0xb687045a, s);
      const int nl = w.Variants(0x51afbda8, l);
      st.sprintVariants = CountVariants(s, ns);
      st.walkVariants = CountVariants(l, nl);
    }
    const uint32_t count = uint32_t(sprint ? st.sprintVariants : st.walkVariants);
    uint32_t pick = 0;
    if (count) pick = uint32_t((uint64_t(w.Random()) * 0x3e9) >> 32) % count;
    v.variant = int32_t(pick + 0x22);
    if (mk) {
      v.animA = mk->a108, v.animB = mk->a10c;
      if (!sprint) {
        if (mk->a110) v.animA = mk->a110;
        if (mk->a114) v.animB = mk->a114;
        v.b8b = mk->b138;
      }
      v.markup = 1;
      if (in.f1c0) v.f98 = 1.0f;
    }
    if (w.RequestVault(v)) return true;
  }
  return w.RequestSprintMount(r);
}

bool TransitionFreeRun(bool a, const Vec3* dir, float maxAngle, bool b, bool apex, const MountInput& in,
                       MountState& st, MountWorld& w) {
  if (in.g181c > in.f7d4 || !in.hunter) return false;
  const MountTarget* res = w.HunterResult();
  if (!res) return false;
  const bool high = apex && sf(res->point.y) - in.pos.y > sf(F(0x3ed70a3d));
  if (dir) {
    const XZ to = NormXZ_MaxZ0X(sf(res->point.x) - in.pos.x, sf(res->point.z) - in.pos.z);
    if (AngleBetween(*dir, {float(to.x), 0.0f, float(to.z)}) > maxAngle) return false;
  }
  return Mount(*res, a, b, high, in, st, w);
}

}  // namespace msm2::state
