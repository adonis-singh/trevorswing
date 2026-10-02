// HeroTransitionManager TransitionWebZip 0x111b670: the web-zip transition data (docs/re/webzip.md 1.1).
#include <cstring>

#include "msm2/zip_td.h"

namespace msm2::zip {
namespace {

template <class T>
void put(uint8_t* p, size_t off, T v) {
  std::memcpy(p + off, &v, sizeof v);
}
template <class T>
T get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

bool bit(uint32_t v, int i) { return (v >> i) & 1; }

// 0x1393380 / 0x13934e0: handle at +off, point at +off+8 (entity-local when the handle is valid), flag.
void SetAttach(uint8_t* zt, size_t off, uint32_t flag, uint32_t id, const Vec3& p, ZipTDWorld& w) {
  const uint64_t h = w.AttachHandle(id);
  put(zt, off, h);
  Vec3 o = p;
  if (h) {
    const Mat4 m = abilities::WorldMatrix(w.AttachEntity(id));
    const sf dx = sf(p.x) - m.r[3].x, dy = sf(p.y) - m.r[3].y, dz = sf(p.z) - m.r[3].z;
    o.x = float((dy * m.r[0].y + dx * m.r[0].x) + dz * m.r[0].z);
    o.y = float((dy * m.r[1].y + dx * m.r[1].x) + dz * m.r[1].z);
    o.z = float((dy * m.r[2].y + dx * m.r[2].x) + dz * m.r[2].z);
  }
  put(zt, off + 8, o);
  put(zt, 0x60, get<uint32_t>(zt, 0x60) | flag);
}

// 0x1161fe0: re-zip count from the tracker's three counters: +0x48 while they sum to less than 2, else at least 2.
uint32_t ReZipCount(const uint8_t* t) {
  const uint32_t a = get<uint32_t>(t, 0), b = get<uint32_t>(t, 4), c = get<uint32_t>(t, 8);
  if (c + b + a < 2) return a;
  return a > 2 ? a : 2;
}

}  // namespace

void ZipTargetInit(uint8_t (&zt)[0x64]) {
  std::memset(zt, 0, sizeof zt);
  put(zt, 0x0c, 0xffffffffu);
  put(zt, 0x4c, 1.0f);
}

void SetZipPoint(uint8_t (&zt)[0x64], const uint32_t handle[2], float t, bool b18, ZipTDWorld& w) {
  std::memcpy(zt, handle, 8);
  uint32_t f = get<uint32_t>(zt, 0x60) | 2;
  f = b18 ? f | 0x40000 : f & ~0x40000u;
  put(zt, 0x5c, t);
  put(zt, 0x60, f);
  Mat4 m;
  Vec3 p;
  if (!w.ZipPointFrame(handle, t, m, p)) return;
  put(zt, 0x38, ZipPointWorld(m, p));
}

Vec3 ZipPointWorld(const Mat4& m, const Vec3& p) {
  const sf px = p.x, py = p.y, pz = p.z;
  return {float((py * m.r[1].x + px * m.r[0].x) + (pz * m.r[2].x + m.r[3].x)),
          float((px * m.r[0].y + py * m.r[1].y) + (pz * m.r[2].y + m.r[3].y)),
          float((px * m.r[0].z + py * m.r[1].z) + (pz * m.r[2].z + m.r[3].z))};
}

void ZipTargetBuild(const ZipTDInputs& in, uint8_t (&zt)[0x64]) {
  ZipTargetInit(zt);
  const uint32_t b = in.tm_7d0;
  uint32_t f = 0;
  if (bit(in.flags, 1)) f |= 1u << 3;
  if (bit(b, 14)) f |= 1u << 5;
  if (bit(b, 16)) f |= 1u << 7;
  if (bit(b, 19)) f |= 1u << 4;
  if (bit(b, 2)) f |= 1u << 6;
  if (bit(b, 18)) f |= 1u << 8;
  if (bit(b, 20)) f |= 1u << 9;
  if (bit(b, 11)) f |= 1u << 10;
  if (in.tm_801 & 4) f |= 1u << 11;
  put(zt, 0x60, f);
  if (f & 0x40) put(zt, 0x50, in.cache_d24);
}

bool BuildWebZipTD(const ZipTDInputs& in, ZipTDWorld& w, ZipTD& td) {
  uint8_t zt[0x64];
  ZipTargetBuild(in, zt);
  const uint32_t b = in.tm_7d0;
  if (bit(in.flags, 1) || bit(in.flags, 3)) return false;
  if (!(FloatFromBits(0x38d1b717) > get<float>(in.rezip, 0x54 - 0x48))) return false;
  const uint8_t tracker_60 = in.rezip[0x60 - 0x48];
  const ZipEntry* e = w.Target();
  if (!e) return false;
  const bool zip_point = (e->zp_h[0] | e->zp_h[1]) && w.ZipPointEntity(e->zp_h);
  if (zip_point) {
    SetZipPoint(zt, e->zp_h, e->zp_t, false, w);
  } else {
    put(zt, 0x38, e->target);
    put(zt, 0x44, e->normal);
    put(zt, 0x60, get<uint32_t>(zt, 0x60) & ~6u);
    bool left = e->has_l, right = e->has_r;
    if (!tracker_60 && left && right) {
      if ((w.Random() >> 15) & 1)
        right = false;
      else
        left = false;
    }
    if (left) SetAttach(zt, 0x10, 0x1000, e->id_l, e->left, w);
    if (right) SetAttach(zt, 0x24, 0x2000, e->id_r, e->right, w);
  }
  if (!(in.tracker_76f & 0x20) && 1.0f > in.tm_a8c && !(float(LenXZ_MaxXZ(in.tm_7b4, in.tm_7bc)) >= 12.0f))
    put(zt, 0x60, get<uint32_t>(zt, 0x60) | 0x800000);
  uint32_t kind = in.tm_a7c;
  if (bit(in.flags, 15)) kind = 4;
  if (bit(b, 8)) kind = 5;

  // 0x1392790 init, 0x1393610 copy, then the fields 0x111b670 sets.
  std::memset(td.b, 0, sizeof td.b);
  put(td.b, 0x00, in.td_type);
  td.b[4] = 0xac;
  put(td.b, 0x2f, 0xffffffffu);
  std::memcpy(td.b + 0x23, zt, sizeof zt);
  if (in.anim) {
    put(td.b, 0x87, in.anim[0]);
    put(td.b, 0x8b, in.anim[1]);
  }
  put(td.b, 0x93, kind);
  put(td.b, 0x9b, ReZipCount(in.rezip));
  if (in.cache_1c0) {
    put(td.b, 0x93, 0u);
    put(td.b, 0x87, 0x78a6128u);
    put(td.b, 0x8b, 0xe51aa00cu);
  }
  return true;
}

namespace {

// 0xf3c840: the zip press window per jump type.
float JumpTypeZipWindow(uint32_t type) {
  switch (type) {
    case 0x0: case 0x1: case 0x2: case 0x3: case 0x4: case 0x5: case 0xb: case 0xc: case 0xd: case 0xe:
    case 0xf: case 0x20: case 0x21: case 0x22: case 0x24: case 0x25: case 0x26: case 0x27: case 0x2a:
    case 0x2d: case 0x31: case 0x32: case 0x35: case 0x36: case 0x37: case 0x39: case 0x3a: case 0x3c:
      return FloatFromBits(0x3e4ccccd);
    case 0x3d:
      return 0.0f;
    default:
      return -1.0f;
  }
}

}  // namespace

float ZipPressWindow(uint32_t flags, uint32_t type) {
  if (bit(flags, 5)) return FloatFromBits(0x3e4ccccd);
  const float x = JumpTypeZipWindow(type);
  return 0.0f <= x ? x : FloatFromBits(0x3eb33333);
}

bool ZipInputGate(uint32_t flags, uint32_t type, ZipInput& in) {
  const float window = ZipPressWindow(flags, type);
  const bool blocked = in.Down(kActZipBlock);
  const bool pressed = bit(flags, 0) || (!blocked && in.Pressed(kActZip, window));
  return pressed && !in.Down(kActAim);
}

}  // namespace msm2::zip
