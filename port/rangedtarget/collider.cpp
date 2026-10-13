// The HeroRangedTargetCollider's direct checks (docs/re/ranged-target.md "Sixth round" / "Seventh round"): 0x10d4340 IssueDirectPath and 0x10d6a70, the test of a
// resolved check, from the disassembly (Hex-Rays drops 0x10d4340's default-radius branch).
#include "internal.h"
#include "msm2/ranged_target.h"

namespace msm2::rt {
using namespace detail;

namespace {
// The vector scaled to unit length the way both normalizations of 0x10d4340 do it (by the largest component first); the length, 0 when no component is above 0.
sf Normalize(sf& x, sf& y, sf& z) {
  const sf m = fmax_sse(fmax_sse(Abs(z), Abs(y)), Abs(x));
  if (!(m > sf(0.0f))) return sf(0.0f);
  const sf inv = sf(1.0f) / m;
  y = inv * y, z = inv * z, x = inv * x;
  const sf s = sqrt_ss((y * y + x * x) + z * z);
  const sf q = sf(1.0f) / s;
  x = q * x, y = q * y, z = q * z;
  return s * m;
}
}  // namespace

void UpdateColliderFrame(uint8_t* c, Engine& e) {
  constexpr uint32_t kClassA = 0xb25af40, kClassB = 0xb215be0, kClassC = 0xb1f8b70, kClassD = 0xae9da20;
  const uint8_t* cache = rd<const uint8_t*>(c, 0x48);
  const uint8_t* config = e.MoverConfigOf(rd<uint64_t>(cache, 0x80));
  const uint64_t macro = rd<uint64_t>(cache, 0xa8), hero = rd<uint64_t>(c, 0x10);
  const uint8_t* mover = rd<const uint8_t*>(cache, 0xf8);
  const bool wall = e.MacroBits(macro, 0x10000), noOffset = e.MacroBits(macro, 0x4000);
  const uint8_t* swing = e.SwingFrame(rd<uint64_t>(cache, 0x140));
  const uint8_t* xf = e.ActorTransform(hero);
  std::memcpy(c + 0x2b458, xf ? xf : e.DefaultTransform(), 0x40);
  std::memcpy(c + 0x2b498, swing, 0x40);
  std::memcpy(c + 0x2b4d8, e.CameraMatrix(rd<uint64_t>(cache, 0x108)), 0x40);
  std::memcpy(c + 0x2b518, wall ? c + 0x2b478 : mover + 0x60c, 12);
  wrf(c, 0x2b544, rdf(config, 0x70) * C(0x3f400000));  // DefaultBodySize.BodyRadius x 0.75 (.rdata 0x52f91cc)
  uint8_t flags = uint8_t(((c[0x2b548] & ~0x10) | (e.MacroBits(macro, 0x40000) ? 0x10 : 0)) & 0xfe);
  wr<uint64_t>(c, 0x2b530, 0);
  wr<uint32_t>(c, 0x2b538, 0);
  if (!noOffset) {  // the swing collider's position moves by the mover's offset (+0x4c), through the hero's matrix unless +0x89
    sf ox = rdf(mover, 0x4c), oy = rdf(mover, 0x50), oz = rdf(mover, 0x54);
    if (!mover[0x89]) {
      const sf x = ox, y = oy, z = oz;
      ox = (y * rdf(c, 0x2b468) + x * rdf(c, 0x2b458)) + z * rdf(c, 0x2b478);
      oy = (x * rdf(c, 0x2b45c) + y * rdf(c, 0x2b46c)) + z * rdf(c, 0x2b47c);
      oz = (x * rdf(c, 0x2b460) + y * rdf(c, 0x2b470)) + z * rdf(c, 0x2b480);
    }
    wrf(c, 0x2b4c8, ox + rdf(c, 0x2b4c8));
    wrf(c, 0x2b4cc, oy + rdf(c, 0x2b4cc));
    wrf(c, 0x2b4d0, oz + rdf(c, 0x2b4d0));
    wr<uint32_t>(c, 0x2b4d4, 0x3f800000);
  }
  if (wall) {
    flags |= 0x20;
  } else {
    flags &= 0xdf;
    if (e.MacroBits(macro, 0x4000))
      if (const uint64_t comp = e.FindComponent(hero, kClassA)) flags = uint8_t((flags & ~0x20) | ((e.ComponentData(comp, 0x4c)[0] & 1) << 5));
  }
  if (e.MacroBits(macro, 0x180000)) {
    const uint64_t holder = e.FindComponent(hero, kClassB);
    uint64_t other = 0;
    bool marked = false;
    if (holder) {
      other = e.ResolveEntity(rd<uint64_t>(e.ComponentData(holder, 0x7c), 0));
      if (other)
        if (const uint64_t comp = e.FindComponent(other, kClassC)) marked = (e.ComponentData(comp, 0x78)[0] >> 7) & 1;
    }
    flags = marked ? uint8_t(flags | 2) : uint8_t(flags & 0xfd);
    const bool held = other && e.FindComponent(other, kClassD);
    flags = uint8_t((flags & 0xf7) | (held ? 8 : 0));
    flags = uint8_t((flags & ~4) | ((flags & 2) ? 0 : 4));
    std::memcpy(c + 0x2b524, holder ? e.ComponentData(holder, 0x58) : c + 0x2b478, 12);
    flags = uint8_t((flags & 0xbf) | (((flags & 6) && !(flags & 8)) ? 0x40 : 0));
    c[0x2b548] = flags;
    return;
  }
  flags &= 0xf1;
  if (!(c[0x2bbe8] & 2)) {
    flags &= 0xbf;
    std::memset(c + 0x2b524, 0, 12);
  }
  c[0x2b548] = flags;
  if (const uint64_t perch = rd<uint64_t>(cache, 0x258))
    if (const uint8_t* point = e.PerchPoint(perch)) {
      std::memcpy(c + 0x2b530, point + 0x5c, 12);
      c[0x2b548] |= 1;
    }
}

void IssueDirectPath(const uint8_t* c, uint64_t request, const uint8_t* slot, uint8_t* check, float radiusIn, float startUp, float endUp, Engine& e) {
  const sf zero(0.0f), half = C(0x3f000000), defaultUp = C(0x3f99999a);  // .rdata 0x52f7df0, 0x52f995c (1.2)
  const sf radius = (sf(radiusIn) > zero ? sf(radiusIn) : rdf(c, 0x2b544)) * rdf(slot, 0x54);
  const sf tx = rdf(slot, 0x44), ty = rdf(slot, 0x48), tz = rdf(slot, 0x4c);
  const sf up = (zero < sf(startUp) ? sf(startUp) : defaultUp) + radius;
  sf sx = up * rdf(c, 0x2b4a8) + rdf(c, 0x2b4c8);
  sf sy = rdf(c, 0x2b4ac) * up + rdf(c, 0x2b4cc);
  sf sz = up * rdf(c, 0x2b4b0) + rdf(c, 0x2b4d0);
  const sf ey = (zero < sf(endUp) ? sf(endUp) + radius : radius + defaultUp) + ty;
  if (c[0x2b548] & 0x40) {
    const sf cx = rdf(c, 0x2b524), cz = rdf(c, 0x2b52c);
    const sf d = (tz - sz) * cz + (tx - sx) * cx;
    sf vx = cx * d, vy = d * rdf(c, 0x2b528), vz = cz * d;
    const sf lean = fmin_sse(fmax_sse(Normalize(vx, vy, vz), C(0x3e800000)), half);  // 0.25 .. 0.5 (.rdata 0x52f8510)
    sx = vx * lean + sx;
    sz = vz * lean + sz;
    sy = vy * lean + sy;
  }
  sf dx = tx - sx, dy = ey - sy, dz = tz - sz;
  const sf back = fmin_sse(Normalize(dx, dy, dz) * half, radius);
  dx = dx * back, dy = dy * back, dz = dz * back;
  const Vec3 from = {float(dx + sx), float(dy + sy), float(dz + sz)};
  const Vec3 to = {float(tx - dx), float(ey - dy), float(tz - dz)};
  const uint32_t handle = e.IssueSweep(request, from, to, float(radius));
  check[0x1c] |= 1;
  wr<Vec3>(check, 4, from);
  wr<Vec3>(check, 0x10, to);
  wr<uint32_t>(check, 0, handle);
}

void IssueDirectPaths(uint8_t* c, Engine& e) {
  const sf zero(0.0f), one(1.0f);
  const sf scale = C(0x3dcccccd);  // 0.1 (.rdata 0x52f7de8; the register is the start add's too and is loaded again at 0x10d3569 for the next slot)
  for (uint32_t k = 0; k < 0x80; ++k) {
    uint8_t* slot = c + 0x58 + size_t(k) * 0x568;
    if (rd<uint32_t>(slot, 0) != rd<uint32_t>(c, 0x2b54c)) continue;
    const uint64_t actor = e.ActorFromHandle(rd<uint32_t>(slot, 0xc));
    if (!actor) continue;
    const uint32_t flags = rd<uint32_t>(slot, 4);
    if (flags & 0x5f00) NotPorted("0x10d2f80: the collider requests 0x100 .. 0x1000 and 0x4000 (other requesters' checks)");
    const uint8_t* xf = e.ActorTransform(actor);
    std::memcpy(slot + 0x14, xf ? xf : e.DefaultTransform(), 0x40);
    const sf dz = rdf(slot, 0x4c) - rdf(c, 0x2b490), dy = rdf(slot, 0x48) - rdf(c, 0x2b48c), dx = rdf(slot, 0x44) - rdf(c, 0x2b488);
    const sf m = fmax_sse(Abs(dx), Abs(dz));
    const sf inv = one / m;
    const sf nz = inv * dz, nx = inv * dx;
    const sf flat = m * sqrt_ss(nx * nx + nz * nz);
    const sf elevation = sf(Atan2(float(dy), float(zero < m ? flat : zero))) * C(0xc2652ee0);  // degrees, negative for a target above (.rdata 0x531efd8)
    const sf add = fmin_sse(fmax_sse(Abs(elevation) * scale, zero), one) * C(0x3f000000);
    const sf endAdd = elevation < zero ? add : zero, startAdd = zero < elevation ? add : zero;
    const struct {
      uint32_t bit;
      size_t check;
      uint32_t height;
    } paths[3] = {{1, 0x78, 0x3f19999a}, {2, 0x98, 0x3f99999a}, {4, 0xb8, 0x3fd9999a}};  // 0.6, 1.2, 1.7 (.rdata 0x530c28c, 0x52f995c, 0x53059b4)
    for (const auto& path : paths)
      if (flags & path.bit) IssueDirectPath(c, kDirectPathRequest, slot, slot + path.check, -1.0f, float(startAdd + C(path.height)), float(endAdd + C(path.height)), e);
    if (flags & 8) IssueDirectPath(c, kDirectPathRequest, slot, slot + 0xd8, -1.0f, FloatFromBits(0x400ccccd), FloatFromBits(0x400ccccd), e);  // 2.2 (.rdata 0x53b88ec)
    if (flags & 0x10) IssueDirectPath(c, kLowPathRequest, slot, slot + 0xf8, FloatFromBits(0x3e4ccccd), FloatFromBits(0x3e4ccccd), -1.0f, e);  // 0.2 (.rdata 0x53059a0)
    if (flags & 0x20) {  // "IssueDirectLine": a ray from 1.2 m up the swing collider's axis to 1.2 m above the target's position
      const sf up = C(0x3f99999a);
      const Vec3 from = {float(rdf(c, 0x2b4a8) * up + rdf(c, 0x2b4c8)), float(rdf(c, 0x2b4ac) * up + rdf(c, 0x2b4cc)), float(up * rdf(c, 0x2b4b0) + rdf(c, 0x2b4d0))};
      const Vec3 to = {rd<float>(slot, 0x44), float(up + rdf(slot, 0x48)), rd<float>(slot, 0x4c)};
      wr<uint32_t>(slot, 0x118, e.IssueRay(kDirectLineRequest, from, to));
      wr<Vec3>(slot, 0x11c, from);
      wr<Vec3>(slot, 0x128, to);
      slot[0x134] |= 1;
    }
  }
}

bool ResolveDirectCheck(const uint8_t* slot, uint8_t* check, Engine& e) {
  const uint64_t result = e.CollResult(check);
  uint64_t hitActor = 0;
  bool beyond = false;
  uint64_t target;
  if (result) {
    hitActor = e.CollHitActor(result, 0);
    target = e.ActorFromHandle(rd<uint32_t>(slot, 0xc));
    if (target) {
      const sf ax = rdf(check, 4), ay = rdf(check, 8), az = rdf(check, 0xc), bx = rdf(check, 0x10), by = rdf(check, 0x14), bz = rdf(check, 0x18);
      const Vec3 t = e.ActorPosition(target);
      const Vec3 h = e.CollHitPosition(result, 0);
      beyond = ((sf(h.y) - t.y) * (by - ay) + (sf(h.x) - t.x) * (bx - ax)) + (sf(h.z) - t.z) * (bz - az) > sf(0.0f);
    }
  } else {
    target = e.ActorFromHandle(rd<uint32_t>(slot, 0xc));
  }
  if (!result || hitActor == target || beyond) check[0x1d] = 1;
  return beyond;
}

void IssueCameraChecks(uint8_t* c, Engine& e) {
  const uint8_t* camera = e.CameraObject(0);
  for (uint32_t k = 0; k < 0x80; ++k) {
    uint8_t* S = c + 0x58 + size_t(k) * 0x568;
    if (rd<uint32_t>(S, 0) != rd<uint32_t>(c, 0x2b54c)) continue;
    const uint64_t actor = e.ActorFromHandle(rd<uint32_t>(S, 0xc));
    // a turret's own actor and the actor it is attached to are taken out of both requests for this slot's checks
    uint32_t ignore[2];
    int32_t ignored = 0;
    if (actor) {
      if ((S[0x564] & 1) && !e.RequestIgnores(kJointRequest, e.ActorEntityId(actor))) ignore[ignored++] = e.ActorEntityId(actor);
      if ((S[0x564] & 2) && !e.RequestIgnores(kJointRequest, e.ActorEntityId(actor)) && ignored < 2) ignore[ignored++] = rd<uint32_t>(S, 0x560);
    }
    for (int32_t i = 0; i < ignored; ++i) e.RequestIgnore(kJointRequest, ignore[i]), e.RequestIgnore(kCameraLineRequest, ignore[i]);
    const uint32_t flags = rd<uint32_t>(S, 4);
    if (flags & 0xc0) NotPorted("0x10d46a0: the joint groups (request bits 0x40, 0x80)");
    if (flags & 0x2000) {  // the line from the camera to the target's head joint (TargetData's joint of kind 5), without a TargetData to 1.2 m above its position
      const Vec3 from = rd<Vec3>(c, 0x2b508);
      Vec3 to = {rd<float>(S, 0x44), float(C(0x3f99999a) + rdf(S, 0x48)), rd<float>(S, 0x4c)};
      if (const uint64_t targetData = e.ComponentFromHandle(rd<uint32_t>(S, 0x10))) {
        const int32_t joint = e.JointOfKind(targetData, 5);
        to = e.JointPosition(e.JointRecord(targetData, uint8_t(joint < 0 ? 0 : joint)));
      }
      wr<uint32_t>(S, 0x58, e.IssueRay(kCameraLineRequest, from, to));
      wr<Vec3>(S, 0x5c, from);
      wr<Vec3>(S, 0x68, to);
      S[0x74] |= 1;
    }
    if (flags & 0x8000) {
      if (const uint64_t target = e.ActorFromHandle(rd<uint32_t>(S, 0xc))) {
        const uint8_t* xf = e.ActorTransform(target);
        if (xf && !xf[0x5f] && e.QueueVisibility(camera + 0x1c78, xf)) S[0x558] |= 1;
      }
    }
    for (int32_t i = 0; i < ignored; ++i) e.RequestUnignore(kJointRequest, ignore[i]), e.RequestUnignore(kCameraLineRequest, ignore[i]);
  }
}

void ResolveJointGroup(const uint8_t* slot, uint8_t* group, Engine& e) {
  const uint64_t targetData = e.ComponentFromHandle(rd<uint32_t>(slot, 0x10));
  if (!targetData) return;
  for (uint32_t i = 0; i < group[1]; ++i) {
    const uint32_t joint = rd<uint32_t>(group, 0x10 + 8 * size_t(i));
    if (!e.JointLive(targetData, joint)) continue;
    const uint64_t result = e.CollResult(group + 0x14 + 8 * size_t(i));
    if (result && e.CollHitActor(result, 0) != e.ActorFromHandle(rd<uint32_t>(slot, 0xc))) continue;
    wr<uint64_t>(group, 8, rd<uint64_t>(group, 8) | 1ull << (rd<uint32_t>(group, 0x10 + 8 * size_t(i)) & 63));
  }
}

namespace {
constexpr uint32_t kOwnerClass = 0xad6ec60;  // the component a hit's actor must have to be named (ClassInfo RVA)

// The handle of the first hit's actor when it has the owner component, through the job handle at `at`; false without.
bool HitOwner(const uint8_t* at, uint32_t* handle, Engine& e) {
  const uint64_t result = e.CollResult(at);
  if (!result) return false;
  const uint64_t actor = e.CollHitActor(result, 0);
  if (!actor || !e.FindComponent(actor, kOwnerClass)) return false;
  *handle = e.ActorHandle(actor);
  return true;
}
// A line check (+0x58, +0x118): clear when its job has no result or the first hit is on the slot's target.
bool LineClear(const uint8_t* slot, const uint8_t* check, Engine& e) {
  const uint64_t result = e.CollResult(check);
  if (!result) return true;
  const uint64_t hit = e.CollHitActor(result, 0);
  return hit == e.ActorFromHandle(rd<uint32_t>(slot, 0xc));
}
}  // namespace

void ResolveColliderSlots(uint8_t* c, Engine& e) {
  wr<uint64_t>(c, 0x2b53c, 0);
  wr<uint64_t>(c, 0x2b568, 0);
  wr<uint32_t>(c, 0x2b578, 0);
  c[0x2b580] = 0;
  wr<uint32_t>(c, 0x2b54c, e.FrameCounter());
  wr<uint32_t>(c, 0x2b558, 0);
  uint32_t handle;
  // the target-agnostic checks (0x10d2f80's tail issues them)
  if ((c[0x2b550] & 1) && HitOwner(c + 0x2b552, &handle, e)) wr<uint32_t>(c, 0x2b558, handle);
  if (c[0x2b55c] & 1) {
    if (HitOwner(c + 0x2b55e, &handle, e)) wr<uint32_t>(c, 0x2b568, handle);
    if (HitOwner(c + 0x2b562, &handle, e)) wr<uint32_t>(c, 0x2b56c, handle);
  }
  if (c[0x2b570] & 1) {
    if (const uint64_t result = e.CollResult(c + 0x2b572)) {
      int32_t i = 0;
      if (e.CollHitCount(result) > 0) {
        do {
          const uint64_t actor = e.CollHitActor(result, uint32_t(i));
          if (actor && e.FindComponent(actor, kOwnerClass)) {
            wr<uint32_t>(c, 0x2b578, e.ActorHandle(actor));
            break;
          }
        } while (++i < e.CollHitCount(result));
      }
    }
    if (e.CollResult(c + 0x2b57c)) c[0x2b580] = 1;
  }
  c[0x2b550] &= 0xfe, c[0x2b55c] &= 0xfe, c[0x2b570] &= 0xfe;
  const uint8_t* camera = e.CameraObject(0);
  const uint64_t* used = rd<const uint64_t*>(c, 0x2bad0);  // the slot allocator's bitmap (0x312af80's, collider +0x2bac0): bit 63 of a word is its first slot
  for (int32_t k = 0; k < 0x80; ++k) {
    if (k > rd<int32_t>(c, 0x2bae0)) continue;
    if (!(used[k >> 6] & (0x8000000000000000ull >> (k & 63)))) continue;
    uint8_t* S = c + 0x58 + size_t(k) * 0x568;
    wr<uint32_t>(S, 8, rd<uint32_t>(S, 4));
    wr<uint32_t>(S, 4, 0);
    wr<uint64_t>(S, 0x140, 0), wr<uint64_t>(S, 0x250, 0);
    wr<uint32_t>(S, 0x54, 0x3f800000);
    for (size_t off : {0x75, 0x95, 0xb5, 0xd5, 0xf5, 0x115, 0x135}) S[off] = 0;
    wr<uint32_t>(S, 0x514, 0), wr<uint64_t>(S, 0x518, 0), wr<uint16_t>(S, 0x521, 0);
    S[0x525] = 0;
    wr<uint16_t>(S, 0x533, 0), wr<uint16_t>(S, 0x53b, 0);
    wr<uint32_t>(S, 0x55c, 0);
    S[0x547] = 0, S[0x555] = 0;
    const uint32_t target = rd<uint32_t>(S, 0xc);
    if (!e.ActorFromHandle(target)) continue;
    if ((S[0x74] & 1) && LineClear(S, S + 0x58, e)) S[0x75] = 1;
    for (size_t check : {0x78, 0x98, 0xb8, 0xd8, 0xf8})
      if (S[check + 0x1c] & 1) ResolveDirectCheck(S, S + check, e);
    if ((S[0x134] & 1) && LineClear(S, S + 0x118, e)) S[0x135] = 1;
    if (S[0x138] & 1) ResolveJointGroup(S, S + 0x138, e);
    if (S[0x248] & 1) ResolveJointGroup(S, S + 0x248, e);
    if (S[0x520] & 1) NotPorted("0x10d7000: the resolved group of slot +0x358 (request bit 0x100)");
    if (S[0x524] & 1) {
      const uint32_t a = rd<uint32_t>(c, 0x2b568), b = rd<uint32_t>(c, 0x2b56c);
      S[0x525] = !((a && a != target) || (b && b != target));
    }
    if (S[0x532] & 1) {
      const uint64_t r1 = e.CollResult(S + 0x526), r2 = e.CollResult(S + 0x52a), r3 = e.CollResult(S + 0x52e);
      S[0x533] = !r1 && !r2 && !r3;
      if (const uint32_t h = rd<uint32_t>(c, 0x2b578); h && h != target) S[0x533] = 0;
      S[0x534] = c[0x2b580];
    }
    if (S[0x53a] & 1) {
      const uint64_t r = e.CollResult(S + 0x536);
      if (r) e.CollHitActor(r, 0);
      S[0x53b] = !r;
      if (const uint32_t h = rd<uint32_t>(c, 0x2b578); h && h != target) S[0x53b] = 0;
      S[0x53c] = c[0x2b580];
    }
    if (S[0x546] & 1) {
      const uint64_t rA = e.CollResult(S + 0x53e), rB = e.CollResult(S + 0x542);
      bool free = true;
      if (rB)
        if (const uint64_t hit = e.CollHitActor(rB, 0); hit && hit != e.ActorFromHandle(target)) free = !e.FindComponent(hit, kOwnerClass);
      S[0x547] = !rA && free;
    }
    if (S[0x554] & 1) {
      const uint64_t r1 = e.CollResult(S + 0x548), r2 = e.CollResult(S + 0x54c), r3 = e.CollResult(S + 0x550);
      const bool clear = !r1 && !r2;
      S[0x555] = (c[0x2b548] & 0x10) ? clear : (r3 ? clear : false);
    }
    if (S[0x558] & 1) {
      sf fraction(0.0f);
      if (const uint64_t actor = e.ActorFromHandle(target)) {
        const uint8_t* xf = e.ActorTransform(actor);
        uint32_t visible = 0, total = 0;
        if (xf && !xf[0x5f] && e.VisibleSamples(camera + 0x1c78, xf, &visible, &total) && sf(float(total)) > sf(0.0f)) fraction = sf(float(visible)) / sf(float(total));
      }
      wrf(S, 0x55c, fraction);
    }
    for (size_t pending : {0x74, 0x94, 0xb4, 0xd4, 0xf4, 0x114, 0x134, 0x138, 0x248, 0x520, 0x524, 0x532, 0x53a, 0x546, 0x554, 0x558}) S[pending] &= 0xfe;
  }
}

}  // namespace msm2::rt
