// BehaviorBotReactGraph's wall stick request 0x4bd5f0 (msm2/wall_hit.h), from the disassembly.
#include <cmath>
#include <cstring>

#include "msm2/wall_hit.h"

namespace msm2::botstate {
namespace {

template <class T> T At(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
float F(const uint8_t* p, size_t off) { return At<float>(p, off); }
float Abs(float v) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, v) & 0x7fffffffu); }
float MaxSS(float a, float b) { return a > b ? a : b;  }  // vmaxss dst, a, b: b on an unordered pair
constexpr uint32_t kTrackerClass = 0xb87d740, kWebbedClass = 0xb87a000;
constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};  // the static 0xa019980

// 0x4c1640(a, b, eps): the cross product of the two unit vectors is no longer than eps.
bool Parallel(const Vec3& a, const Vec3& b, float eps) {
  const Vec3 u = Norm(a), v = Norm(b);
  const float cx = v.z * u.y - v.y * u.z;
  const float cy = v.x * u.z - v.z * u.x;
  const float cz = v.y * u.x - v.x * u.y;
  return eps * eps >= (cy * cy + cx * cx) + cz * cz;
}

// 0x3119160(m, eps): every element finite, the rotation rows' fourth elements 0, the rows unit and at right angles within eps.
bool Orthonormal(const Mat4& m, float eps) {
  uint32_t top = 0;
  for (const Vec4& r : m.r)
    for (float c : {r.x, r.y, r.z, r.w}) top = top > (__builtin_bit_cast(uint32_t, c) & 0x7fffffffu) ? top : (__builtin_bit_cast(uint32_t, c) & 0x7fffffffu);
  if (top > 0x7f7fffffu) return false;
  const Vec4 &a = m.r[0], &b = m.r[1], &c = m.r[2];
  if (a.w != 0.0f || b.w != 0.0f || c.w != 0.0f) return false;
  if (Abs((a.x * b.x + a.y * b.y) + (a.w * b.w + a.z * b.z)) > eps) return false;
  if (Abs(((a.w * a.w + a.z * a.z) + (a.x * a.x + a.y * a.y)) - 1.0f) > eps) return false;
  if (Abs((c.x * b.x + c.y * b.y) + (c.w * b.w + c.z * b.z)) > eps) return false;
  if (Abs(((b.w * b.w + b.z * b.z) + (b.x * b.x + b.y * b.y)) - 1.0f) > eps) return false;
  if (Abs((a.x * c.x + a.y * c.y) + (c.w * a.w + a.z * c.z)) > eps) return false;
  if (Abs(((c.w * c.w + c.z * c.z) + (c.x * c.x + c.y * c.y)) - 1.0f) > eps) return false;
  return true;
}

// A row of the bot's object over its scale: 0 when the scale is not above 0.
Vec3 ScaledRow(const uint8_t* object, size_t row, size_t scale) {
  const float s = F(object, scale) > 0.0f ? 1.0f / F(object, scale) : 0.0f;
  return {s * F(object, row), s * F(object, row + 4), s * F(object, row + 8)};
}

}  // namespace

bool WallStickRequest(const uint8_t* b, const uint8_t* feature, WallStickEnv& e) {
  const uint8_t* tracker = e.FindComponent(e.BotActor(), kTrackerClass);
  if (tracker) e.TrackerEffectStuck(tracker);

  // the request's constructor 0x895ea0
  uint8_t req[0x7c];
  e.InitBase(req);
  e.HandleInit(req + 0x24);
  Put<uint64_t>(req, 0x2c, 0);
  Put<uint32_t>(req, 0, At<uint32_t>(e.StateClass(), 0xc));
  for (size_t off = 0x38; off < 0x50; off += 4) Put<uint32_t>(req, off, 0xc9800000u);
  req[4] = 0x7c;
  Put<uint32_t>(req, 0x50, 0);
  Put<uint64_t>(req, 0x54, 0x3f800000u);
  Put<int16_t>(req, 0x5c, -1);
  Put<int32_t>(req, 0x60, -1);
  Put<uint64_t>(req, 0x64, 6);
  Put<uint64_t>(req, 0x70, 0);
  req[0x78] = uint8_t((req[0x78] & 0xe1) | 1);
  Put<uint32_t>(req, 0x34, 0);
  Put<uint32_t>(req, 0x6c, 0x3fc00000u);

  const uint8_t* entity = e.EntityActor(feature + 0x24);
  e.HandleFromEntity(req + 0x24, entity);
  if (entity && !e.HandleSet(req + 0x24)) Put<uint32_t>(req, 0x2c, At<uint32_t>(feature, 0x24));

  Vec3 botUp{0.0f, 1.0f, 0.0f}, botForward{0.0f, 0.0f, 1.0f};
  if (const uint8_t* object = At<const uint8_t*>(e.BotActor(), 0)) botUp = ScaledRow(object, 0x10, 0x74);
  if (const uint8_t* object = At<const uint8_t*>(e.BotActor(), 0)) botForward = ScaledRow(object, 0x20, 0x78);
  const uint32_t kind = At<uint32_t>(feature, 0x34);
  const bool onEdge = kind - 7 <= 1;
  const Vec3 n = At<Vec3>(feature, 0xc), along = onEdge ? botForward : botUp;
  Vec3 up{0.0f, 1.0f, 0.0f};
  if (!Parallel(n, along, 1e-4f)) {  // 0x52f7dd4
    const float d = (along.x * n.x + along.y * n.y) + along.z * n.z;
    float x = along.x - d * n.x, z = along.z - d * n.z, y = along.y - d * n.y;
    const float m = MaxSS(MaxSS(Abs(z), Abs(y)), Abs(x));
    if (m > 0.0f) {
      const float s = 1.0f / m;
      y = s * y, z = s * z, x = s * x;
      const float r = 1.0f / std::sqrt((y * y + x * x) + z * z);
      z = r * z, y = r * y, x = r * x;
    }
    up = {x, y, z};
  }

  if (e.HandleSet(req + 0x24) || At<uint32_t>(req, 0x2c) != 0) {
    const uint8_t* object = At<const uint8_t*>(entity, 0);
    const auto objectMatrix = [&] { return At<Mat4>(object ? object : reinterpret_cast<const uint8_t*>(kIdentity), 0); };
    Mat4 m;
    if (At<int16_t>(feature, 0x30) >= 0) {
      const uint8_t* rigid = object && object[0x5f] == 0 ? object : nullptr;
      m = Mul(At<Mat4>(At<const uint8_t*>(rigid, 0xd8), size_t(At<int16_t>(feature, 0x30)) << 6), At<Mat4>(rigid, 0));
    } else {
      m = objectMatrix();
    }
    uint32_t joint = At<uint16_t>(feature, 0x30);
    Vec3 p = At<Vec3>(feature, 0), wn = n;
    if (const uint8_t* surface = e.MovingSurface(entity)) {
      wn = e.CarryDir(surface, p, wn);
      p = e.CarryPoint(surface, p);
    }
    if (!Orthonormal(m, 0.01f)) {  // 0x5301270
      joint = 0xffffffffu;
      m = objectMatrix();
    }
    const Mat4 i = InverseAffine(m);
    Put<float>(req, 0x38, (p.y * i.r[1].x + p.x * i.r[0].x) + (i.r[2].x * p.z + i.r[3].x));
    Put<float>(req, 0x3c, (i.r[1].y * p.y + i.r[0].y * p.x) + (i.r[2].y * p.z + i.r[3].y));
    Put<float>(req, 0x40, (i.r[1].z * p.y + i.r[0].z * p.x) + (i.r[2].z * p.z + i.r[3].z));
    Put<float>(req, 0x44, (wn.y * i.r[1].x + wn.x * i.r[0].x) + i.r[2].x * wn.z);
    Put<float>(req, 0x48, (i.r[1].y * wn.y + i.r[0].y * wn.x) + i.r[2].y * wn.z);
    Put<float>(req, 0x4c, (i.r[1].z * wn.y + i.r[0].z * wn.x) + i.r[2].z * wn.z);
    Put<float>(req, 0x50, (up.x * i.r[0].x + up.y * i.r[1].x) + i.r[2].x * up.z);
    Put<float>(req, 0x54, (i.r[0].y * up.x + i.r[1].y * up.y) + i.r[2].y * up.z);
    Put<float>(req, 0x58, (i.r[0].z * up.x + i.r[1].z * up.y) + i.r[2].z * up.z);
    Put<uint16_t>(req, 0x5c, uint16_t(joint));
  } else {
    std::memcpy(req + 0x38, feature, 12);
    std::memcpy(req + 0x44, feature + 0xc, 12);
    Put<Vec3>(req, 0x50, up);
  }

  Put<uint32_t>(req, 0x68, At<uint32_t>(feature, 0x28));
  Put<uint32_t>(req, 0x64, kind);
  Put<uint32_t>(req, 0x30, At<uint32_t>(b, 0x320));
  Put<uint32_t>(req, 0x34, At<uint32_t>(b, 0x254));
  Put<uint32_t>(req, 0x60, e.FindComponent(e.BotActor(), kWebbedClass) ? 2u : uint32_t(onEdge));
  Put<uint32_t>(req, 0x70, At<uint32_t>(b, 0x254));
  uint8_t mode = 0;
  if (e.Parameter(&mode, b + 0x88)) {
    Put<uint32_t>(req, 0x74, uint32_t(mode != 0) + 1);
  } else if (tracker && At<uint32_t>(tracker, 0x48) != 0) {
    Put<uint32_t>(req, 0x74, uint32_t(tracker[0x43a] != 0) + 1);
  } else if (const uint8_t* c = e.ComponentFromHandle(b + 0x6c); c && e.Component6cTest(c) && b[0x34] == 0xe) {
    Put<uint32_t>(req, 0x74, 1);
  }
  if (const uint8_t* c = e.ComponentFromHandle(b + 0x68); c && (c[0x168] & 4)) req[0x78] |= 8;
  e.MarkActor(e.BotActor(), 2, 0);

  const bool slot = At<uint64_t>(At<const uint8_t*>(b, 8), 0x78) != 0;
  if (!e.SerialUpdate() && e.DeferOpen() && slot) {
    e.DeferState(req, req[4]);
  } else {
    e.RequestState(e.StateClass(), req);
  }
  e.ReactionStarted(0x15, 0, 6);
  return true;
}

}  // namespace msm2::botstate
