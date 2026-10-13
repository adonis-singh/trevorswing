// The thrown-object pick 0x10dc6d0 (stage 9, pick type 4; docs/re/ranged-target.md): the aim-mode scorer over the query list around a direction that
// comes from the held target (processor +0xe568), the previous direction, or the stick, limited to a cone about the view direction (+0xe54c).
#include "internal.h"

namespace msm2::rt {
using namespace detail;

void PickThrownObject(uint8_t* p, Engine& e) {
  if (!(p[0xa194] & 0x10)) return;
  const sf zero(0.0f), one(1.0f);
  uint8_t* r = p + 0xdc18;  // the type 4 record (0xd898 + 4 * 0xe0)
  r[0xd8] |= 1;
  const PickGlobals& g = e.Globals();
  wr<uint64_t>(r, 0, callback::kAimMode);
  r[0x7a] = 0;
  wr<uint16_t>(r, 0x78, 4);
  wr<uint32_t>(r, 0x1c, rd<uint32_t>(p, 0xe530));
  wr<uint32_t>(r, 0x20, 0xffffffffu);

  // the held target and the unit direction from the hero to its bone
  uint64_t target = 0;
  Vec3 toward = {};
  if (p[0xe594]) {
    target = e.ActorFromHandle(rd<uint32_t>(p, 0xe568));
    if (target) {
      const Vec3 bone = e.ActorBonePosition(target, rd<int32_t>(p, 0xe56c));
      sf dx = sf(bone.x) - rdf(p, off::kHeroPosition), dz = sf(bone.z) - rdf(p, off::kHeroPosition + 8),
         dy = sf(bone.y) - rdf(p, off::kHeroPosition + 4);
      const sf m = fmax_sse(fmax_sse(Abs(dz), Abs(dy)), Abs(dx));
      if (m > zero) {
        const sf s = one / m;
        const sf ny = s * dy, nz = s * dz, nx = s * dx;
        const sf k = one / sqrt_ss((ny * ny + nx * nx) + nz * nz);
        dx = k * nx;
        dy = k * ny;
        dz = k * nz;
      }
      toward = {dx.v, dy.v, dz.v};
    }
  }
  const Vec3 previous = rd<Vec3>(p, 0xe558);
  // which direction: toward the target, or a direct one (stored as in 0x10dc9e1, with the target's handle and weight when there is a target)
  bool useToward = false;
  Vec3 direction = {};
  const bool latched = p[0x9fe0] == 0 && (rd<uint32_t>(p, 0xa064) & 0x10);  // dl == 0 && the recent-press bit
  if (p[0xe564]) {
    useToward = target != 0;
    direction = previous;
  } else if (rd<double>(p, 0xe538) > rd<double>(p, 0xa000)) {
    useToward = target != 0;
    direction = NonZero(p + 0xe540) ? rd<Vec3>(p, 0xe540) : rd<Vec3>(p, 0xa034);
  } else {
    const sf stick = rdf(p, 0x9fec);
    const bool towardTest = latched || !(stick > C(0x3f333333));
    if (towardTest && target) {
      useToward = true;
    } else if (!p[0xe5a0]) {
      direction = (!latched && stick > C(0x3f333333)) ? rd<Vec3>(p, 0xa058) : previous;
    } else {
      const sf a = rdf(p, 0xe5a4), b = rdf(p, 0xe5a8);
      Vec3 vec;
      if (a > zero && b > zero) {
        const sf deg = rdf(p, 0xa024) * C(0x42652ee0);
        const sf na = -a;
        sf w;
        if (!(deg >= na)) {
          const sf t = sf(Ramp(deg.v, -180.0f, na.v));
          w = sf(-180.0f) - t * (b - sf(180.0f));
        } else if (deg > a) {
          const sf t = sf(Ramp(deg.v, a.v, 180.0f));
          w = t * (sf(180.0f) - b) + b;
        } else {
          const sf t = sf(Ramp(deg.v, na.v, a.v));
          w = t * (b + b) - b;
        }
        vec = e.StickAtAngle(rd<uint64_t>(p, 0x10), rd<float>(p, 0xa020), (w * C(0x3c8efa35)).v);
      } else {
        vec = rd<Vec3>(p, 0xa014);
      }
      direction = StickTurn(p, vec, g.stickTurnEnabled != 0);
    }
  }
  if (useToward) {
    direction = toward;
    wr<uint32_t>(r, 0xb4, 0);
    wr<uint32_t>(r, 0x10, e.ActorHandle(target));
  } else if (target) {
    wrf(r, 0xb4, fmin_sse(fmax_sse(one - rdf(p, 0xe58c), zero), one));
    wr<uint32_t>(r, 0x10, e.ActorHandle(target));
  }
  wr<Vec3>(r, 0x50, direction);

  // the held direction, limited to the cone about the view direction
  wr<Vec3>(p, 0xe558, direction);
  const Vec3 view = rd<Vec3>(p, 0xe54c);
  const sf limit = rdf(p, 0xe578);
  if (sf(AngleBetweenXZ(direction, view)) * C(0x42652ee0) > limit) {
    const sf cross = rdf(p, 0xe554) * sf(direction.x) - sf(direction.z) * rdf(p, 0xe54c);
    const sf turn = (zero <= cross ? C(0x3c8efa35) : C(0xbc8efa35)) * limit;
    direction = RotateY(view, turn);
    wr<Vec3>(r, 0x50, direction);
  }
  std::memcpy(r + 0x44, p + off::kHeroPosition, 8);
  std::memcpy(r + 0x4c, p + off::kHeroPosition + 8, 4);
  std::memcpy(r + 0x38, p + off::kHeroPosition, 8);
  std::memcpy(r + 0x40, p + off::kHeroPosition + 8, 4);
  wr<float>(r, 0x7c, Atan2(direction.x, direction.z));
  wr<float>(r, 0x80, NegElev(direction));
  wr<Vec3>(r, 0x5c, Norm({direction.x, 0.0f, direction.z}));
  float inner, outer;
  AngleRegionAt(p, direction, view, &inner, &outer);
  wr<float>(r, 0x84, inner);
  wr<float>(r, 0x88, outer);
  if (rd<uint32_t>(p, 0xffd0) != 0 || p[0xe595] == 0) {
    sf lim = C(0x43340000);  // 180 degrees
    bool clamp = latched;
    if (!clamp) {
      if (!(rdf(p, 0x9fec) > zero)) {
        clamp = true;
      } else {
        lim = rdf(p, 0xe57c);
        clamp = lim >= zero;
      }
    }
    if (clamp) {
      wrf(r, 0x84, fmin_sse(lim, rdf(r, 0x84)));
      wrf(r, 0x88, lim);
    }
  }
  wr<uint32_t>(r, 0x8c, rd<uint32_t>(p, 0xe580));
  sf lo = rdf(p, 0xe584);
  if (!(lo > zero)) lo = rdf(p, 0xa118);
  sf hi = rdf(p, 0xe584);
  if (!(hi > zero)) hi = rdf(p, 0xa11c);
  wrf(r, 0x90, lo);
  wrf(r, 0x94, hi);
  const sf none(-1.0f), margin = rdf(p, 0xa170);
  wrf(r, 0x98, lo >= zero ? lo * lo : none);
  wrf(r, 0x9c, hi >= zero ? hi * hi : none);
  wrf(r, 0xa0, lo >= zero ? (lo + margin) * (lo + margin) : none);
  wrf(r, 0xa4, hi >= zero ? (hi + margin) * (hi + margin) : none);
  wrf(r, 0xb0, rdf(p, 0xe590) * rdf(p, 0xe590));
  BestPick(p, r, p + 0xe428, e);
  wr<uint32_t>(p, 0xe568, rd<uint32_t>(p, 0xe428));
  wr<uint32_t>(p, 0xe56c, rd<uint32_t>(p, 0xe430));
}

}  // namespace msm2::rt
