// 0x10e5eb0 HeroRangedTargetProcessor occlusion pass. Pass 1 turns every candidate that can occlude (type bit 0x1106
// "movement", 0xc88 "projectile") into a cone record (0xe5bc + 0x34 k: handle, direction from the hero, the point one
// radius beyond the target, the cone base and its width slope, the type bits); pass 2 measures, for every query point (0xa1f4
// + 0x38 j, indexed by candidate), how much of it the cones of the other candidates cover on each side, into +0x9ab0.
#include "msm2/ranged_target.h"

namespace msm2::rt {
namespace {
sf Abs(sf x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) & 0x7fffffffu); }

// bit 0: types 0x1106, bit 1: types 0xc88 (the vpcmpeq / sbb idiom at 0x10e5ff0).
uint8_t OcclusionTypes(uint16_t mask) { return uint8_t(((mask & 0x1106) != 0) | ((mask & 0xc88) != 0 ? 2 : 0)); }
}  // namespace

void Occlusion(uint8_t* p, Engine& e) {
  const uint8_t* cfg = rd<const uint8_t*>(p, off::kSelection);
  const sf zero(0.0f), one(1.0f), minusOne(-1.0f), half(0.5f);
  wr<uint8_t>(p, off::kOccluderCount, 0);
  const sf ring = rdf(cfg, 0x104);
  const sf ring2 = ring * ring;
  const sf negMinHeight = -rdf(cfg, 0x108);
  const sf heroX = rdf(p, off::kHeroPosition), heroY = rdf(p, off::kHeroPosition + 4),
           heroZ = rdf(p, off::kHeroPosition + 8);

  const uint8_t count = p[off::kCandidateCount];
  for (uint8_t i = 0; i < count; ++i) {
    if (p[off::kOccluderCount] >= 0x80) break;
    const size_t rec = off::kCandidates + size_t(i) * kCandidateStride;
    const uint8_t types = OcclusionTypes(rd<uint16_t>(p, rec + cand::kTypeMask));
    if (!types) continue;
    const uint64_t actor = e.ActorFromHandle(rd<uint32_t>(p, rec + cand::kActorHandle));
    if (!actor) continue;
    const uint64_t blocker = e.ComponentFromHandle(rd<uint32_t>(p, rec + cand::kHandle18));
    if (blocker && e.ComponentFlags(blocker, 0x1000)) continue;
    const Vec3 pos = e.ActorPosition(actor);
    const sf ax(pos.x), ay(pos.y), az(pos.z);
    sf dx = ax - heroX;
    sf dz = az - heroZ;
    const sf dist2 = dz * dz + dx * dx;
    const sf dy = ay - heroY;
    // jae on the squared distance, jb (unordered too) on the height.
    if (!(dist2 >= ring2) && !(dy >= negMinHeight)) continue;

    const uint64_t mover = e.ComponentFromHandle(rd<uint32_t>(p, rec + cand::kHandle1c));
    const uint8_t n = p[off::kOccluderCount];
    const sf sign = zero <= dy ? one : minusOne;
    wr<uint8_t>(p, off::kOccluderCount, uint8_t(n + 1));
    const size_t o = off::kOccluders + size_t(n) * kOccluderStride;
    const sf lift = fmin_sse(dy * sign, rdf(cfg, 0x570));
    sf dyc = dy - lift * sign;
    const sf radius = mover ? rdf(cfg, 0x560) * sf(e.ComponentRadius(mover)) : rdf(cfg, 0x568);
    const sf biggest = fmax_sse(fmax_sse(Abs(dz), Abs(dyc)), Abs(dx));
    wrf(p, o + 0x28, radius);
    sf len = zero;
    if (biggest > zero) {
      const sf s = one / biggest;
      const sf ny = s * dyc, nz = s * dz, nx = s * dx;
      const sf l = sqrt_ss((ny * ny + nx * nx) + nz * nz);
      const sf k = one / l;
      dx = k * nx;
      dyc = k * ny;
      dz = k * nz;
      len = l * biggest;
    }
    wrf(p, o + 4, dx);
    wrf(p, o + 8, dyc);
    wrf(p, o + 0xc, dz);
    wrf(p, o + 0x10, dx * radius + ax);
    wrf(p, o + 0x14, radius * dyc + ay);
    wrf(p, o + 0x18, radius * dz + az);

    const sf near = rdf(cfg, 0x574), far = rdf(cfg, 0x578);
    const sf span = far - near;
    sf t;
    if (Abs(span) > sf(0.0001f)) {
      t = fmin_sse(fmax_sse((len - near) / span, zero), one);
    } else if (len >= near) {
      t = near < len ? one : half;
    } else {
      t = zero;
    }
    const sf projNear = rdf(cfg, 0x57c), projFar = rdf(cfg, 0x580);
    const sf proj = (projFar - projNear) * t + projNear;
    // vucomiss / je: equal or unordered.
    const sf slope = !(proj.v < 0.0f || proj.v > 0.0f) ? sf(1e+30f) : radius / proj;
    wrf(p, o + 0x2c, slope);
    const sf by = rdf(p, o + 0x14) - proj * rdf(p, o + 8);
    const sf bz = rdf(p, o + 0x18) - proj * dz;
    const sf bx = rdf(p, o + 0x10) - dx * proj;
    wrf(p, o + 0x1c, bx);
    wrf(p, o + 0x20, by);
    wrf(p, o + 0x24, bz);
    p[o + 0x30] = types;
    wr<uint32_t>(p, o, rd<uint32_t>(p, rec + cand::kActorHandle));
  }

  std::memset(p + off::kOcclusionAmounts, 0, 0x400);
  const uint8_t queries = p[off::kQueryCount];
  for (uint8_t j = 0; j < queries; ++j) {
    const size_t q = off::kQueries + size_t(j) * kQueryStride;
    const uint8_t index = p[q + 1];
    const size_t rec = off::kCandidates + size_t(index) * kCandidateStride;
    uint8_t types = OcclusionTypes(rd<uint16_t>(p, rec + cand::kTypeMask));
    if (!types) continue;
    if (rd<uint32_t>(p, rec + cand::kFlags30) & 0x20000000u) continue;
    const uint64_t blocker = e.ComponentFromHandle(rd<uint32_t>(p, rec + cand::kHandle18));
    if (blocker && e.ComponentFlags(blocker, 0x8000)) continue;
    const uint64_t mover = e.ComponentFromHandle(rd<uint32_t>(p, rec + cand::kHandle1c));
    const sf receiver = mover ? sf(e.ComponentRadius(mover)) * rdf(cfg, 0x564) : rdf(cfg, 0x56c);

    sf amount[4] = {zero, zero, zero, zero};  // movement left / right, projectile left / right
    const uint8_t occluders = p[off::kOccluderCount];
    if (occluders > 0) {
      bool haveFirst0 = false, haveFirst1 = false;
      sf first0x, first0y, first0z, first1x, first1y, first1z;
      for (uint8_t k = 0; k < p[off::kOccluderCount]; ++k) {
        if (!types) break;
        const size_t oc = off::kOccluders + size_t(k) * kOccluderStride;
        const uint8_t shared = uint8_t(types & p[oc + 0x30]);
        if (!shared) continue;
        if (rd<uint32_t>(p, oc) == rd<uint32_t>(p, rec + cand::kActorHandle)) continue;
        const sf qx = rdf(p, q + 8), qy = rdf(p, q + 0xc), qz = rdf(p, q + 0x10);
        const sf d1x = qx - rdf(p, oc + 0x10), d1y = qy - rdf(p, oc + 0x14);
        const sf dirx = rdf(p, oc + 4), diry = rdf(p, oc + 8), dirz = rdf(p, oc + 0xc);
        const sf d1z = qz - rdf(p, oc + 0x18);
        const sf along = (diry * d1y + dirx * d1x) + dirz * d1z;
        if (!(along > zero)) continue;
        const sf d2x = qx - rdf(p, oc + 0x1c), d2y = qy - rdf(p, oc + 0x20), d2z = qz - rdf(p, oc + 0x24);
        const sf depth = (diry * d2y + dirx * d2x) + dirz * d2z;
        const sf width = depth * rdf(p, oc + 0x2c);
        const sf dist2 = (d2y * d2y + d2x * d2x) + d2z * d2z;
        const sf perp = sqrt_ss(fmax_sse(dist2 - depth * depth, zero));
        const sf hi = fmin_sse(perp + receiver, width);
        const sf lo = fmax_sse(perp - receiver, -width);
        const sf overlap = hi - lo;
        if (!(overlap > zero)) continue;
        const sf fraction = fmin_sse((half / receiver) * overlap, one);
        const sf lx = d1x - dirx * along;
        const sf ly = d1y - diry * along;
        const sf lz = (qz - rdf(p, oc + 0x18)) - dirz * along;
        if (types & p[oc + 0x30] & 1) {
          if (!haveFirst0) {
            haveFirst0 = true;
            first0x = lx, first0y = ly, first0z = lz;
          }
          const sf side = (lx * first0x + ly * first0y) + lz * first0z;
          const size_t s = side >= zero ? 0 : 1;  // cmovae
          amount[s] = fmax_sse(fraction, amount[s]);
          if (!((amount[1] + amount[0]) < one)) types &= 0xfe;
        }
        if (types & p[oc + 0x30] & 2) {
          if (!haveFirst1) {
            haveFirst1 = true;
            first1x = lx, first1y = ly, first1z = lz;
          }
          const sf side = (lx * first1x + ly * first1y) + first1z * lz;
          const size_t s = side >= zero ? 0 : 1;  // setb: below or unordered
          amount[2 + s] = fmax_sse(fraction, amount[2 + s]);
          if (!((amount[3] + amount[2]) < one)) types &= 0xfd;
        }
      }
    }
    const sf mult0 = (amount[0] > zero && amount[1] > zero) ? rdf(cfg, 0x584) : one;
    const sf mult1 = (amount[2] > zero && amount[3] > zero) ? rdf(cfg, 0x584) : one;
    wrf(p, off::kOcclusionAmounts + size_t(index) * 8, fmin_sse((amount[1] + amount[0]) * mult0, one));
    wrf(p, off::kOcclusionAmounts + size_t(index) * 8 + 4, fmin_sse((amount[3] + amount[2]) * mult1, one));
  }
}
}  // namespace msm2::rt
