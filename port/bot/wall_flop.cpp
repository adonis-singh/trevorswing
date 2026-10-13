// BotStateWallFlop (vtable of class info 0x3f6500, 0x1f8 bytes): the state BotReactMeleeWallFlopNodeDef's executor 0x4b9ab0 starts. OnEnter (vf2)
// 0x892850 on the params 0x891ec0 built (port/bot/wall_flop_node.cpp), with 0x893080 and the start 0x893ce0 inside it. msm2/bot_react.h;
// docs/re/enemy-react.md "Round twenty-eight: BotStateWallFlop's OnEnter", "Round twenty-nine: BotStateWallFlop's start and update".
// tests/bot/wallflop_oracle.cpp runs the exe's beside this.
#include <cmath>
#include <cstring>

#include "msm2/bot_react.h"
#include "msm2/math.h"

namespace msm2::bot {
namespace {
template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
float Bits(uint32_t b) {
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}
float Abs(float a) {
  uint32_t b;
  std::memcpy(&b, &a, 4);
  return Bits(b & 0x7fffffffu);
}
float Mx(float a, float b) { return a > b ? a : b; }  // vmaxss a, b
float Mn(float a, float b) { return a < b ? a : b; }  // vminss a, b
float Neg(float a) {
  uint32_t b;
  std::memcpy(&b, &a, 4);
  return Bits(b ^ 0x80000000u);
}

// The actor's forward: its transform's (the actor's first qword) +0x20 over the scale +0x78 (0 for a scale that is not above 0), (0, 0, 1) without one.
void Forward(const uint8_t* actor, float f[3]) {
  const uint8_t* xf = Get<const uint8_t*>(actor, 0);
  if (!xf) {
    f[0] = 0.0f, f[1] = 0.0f, f[2] = 1.0f;
    return;
  }
  const float scale = Get<float>(xf, 0x78);
  const float inv = scale > 0.0f ? 1.0f / scale : 0.0f;
  f[0] = inv * Get<float>(xf, 0x20), f[1] = inv * Get<float>(xf, 0x24), f[2] = inv * Get<float>(xf, 0x28);
}

// A vector through the matrix's 3x3 part (rows are the input's components), the point form with the translation row.
void VectorF(const Mat4& m, const float v[3], float o[3]) {
  o[0] = (v[0] * m.r[0].x + v[1] * m.r[1].x) + v[2] * m.r[2].x;
  o[1] = (v[0] * m.r[0].y + v[1] * m.r[1].y) + v[2] * m.r[2].y;
  o[2] = (v[0] * m.r[0].z + v[1] * m.r[1].z) + v[2] * m.r[2].z;
}
void PointF(const Mat4& m, const float v[3], float o[3]) {
  o[0] = (v[1] * m.r[1].x + v[0] * m.r[0].x) + (v[2] * m.r[2].x + m.r[3].x);
  o[1] = (v[1] * m.r[1].y + v[0] * m.r[0].y) + (v[2] * m.r[2].y + m.r[3].y);
  o[2] = (v[1] * m.r[1].z + v[0] * m.r[0].z) + (v[2] * m.r[2].z + m.r[3].z);
}
void Vector(const Mat4& m, const float v[3], uint8_t* st, size_t off) {
  float o[3];
  VectorF(m, v, o);
  std::memcpy(st + off, o, 12);
}
void Point(const Mat4& m, const float v[3], uint8_t* st, size_t off) {
  float o[3];
  PointF(m, v, o);
  std::memcpy(st + off, o, 12);
}
// The actor's position: its transform's translation row (+0x30), without a transform the thread's default vector 0x404400 forms (-1048576 three times).
void Position(const uint8_t* actor, float p[3]) {
  const uint8_t* xf = Get<const uint8_t*>(actor, 0);
  if (!xf) {
    p[0] = p[1] = p[2] = Bits(0xc9800000u);
    return;
  }
  p[0] = Get<float>(xf, 0x30), p[1] = Get<float>(xf, 0x34), p[2] = Get<float>(xf, 0x38);
}
// The transform's scale (+0x70, +0x74, +0x78), ones without a transform (0x837c650).
void Scale(const uint8_t* actor, float s[3]) {
  const uint8_t* xf = Get<const uint8_t*>(actor, 0);
  for (size_t i = 0; i < 3; ++i) s[i] = xf ? Get<float>(xf, 0x70 + 4 * i) : 1.0f;
}
// 0x3676910(v, x): the value before kept when it changes, flag bit 0, the set's time (the clock by the value's flags: the byte at +2).
void SetValue(uint8_t* v, uint8_t x, WallFlopEnv& env) {
  const float t = env.Clock(v[2]);
  if (v[0] != x) v[1] = v[0];
  v[2] |= 1;
  Put<float>(v, 4, t);
  v[0] = x;
}
const float kMinTime = Bits(0x3d072b02) /* 0.033 */, kTenth = Bits(0x3dcccccd) /* 0.1 */, kFar = Bits(0x7149f2ca) /* 1e30 */;
}  // namespace

// 0x893080(state, all): the wall's inverse transform (0x3117860 of the matrix at +0xf8) takes the velocity (+0x1a4) to +0x168; with `all` also the
// world point (+0x180) to +0x138, the normal (+0x18c) to +0x144, the velocity (+0x198) to +0x150, the facing (+0x1bc) to +0x15c and the horizontal
// normal (+0x1b0) to +0x174.
void WallFlopToLocal(uint8_t* st, bool all) {
  Mat4 m;
  std::memcpy(&m, st + kWsMatrix, sizeof m);
  const Mat4 inv = InverseAffine(m);
  float v[3] = {Get<float>(st, 0x1a4), Get<float>(st, 0x1a8), Get<float>(st, 0x1ac)};
  Vector(inv, v, st, 0x168);
  if (!all) return;
  float r[3];
  const auto load = [&](size_t off) { return std::memcpy(r, st + off, 12), r; };
  Point(inv, load(0x180), st, 0x138);
  Vector(inv, load(0x18c), st, 0x144);
  Vector(inv, load(0x198), st, 0x150);
  Vector(inv, load(0x1bc), st, 0x15c);
  Vector(inv, load(0x1b0), st, 0x174);
}

// 0x893ce0(state): the start, called last by OnEnter. It makes sure the class is on the bot's anim (the state's vf26 asks for it when no instance of it plays) and
// takes the clip's events through the entity config (the clip's times in +0x1cc .. +0x1dc), how far the bot is from the wall (+0x1e4 the clip's travel along
// the wall's normal, +0x1e8 the bot's distance from the wall point), and sets the clip's rate so that the clip's remaining ground travel brings the bot to the
// wall point in the time left; the phase +0x78 is 0.
void WallFlopStart(uint8_t* st, WallFlopEnv& env) {
  const uint8_t* actor = Get<const uint8_t*>(st, kWsActor);
  const uint8_t* anim = Get<const uint8_t*>(Get<const uint8_t*>(st, kWsCache), 0x50);  // 0x32e9030
  const uint32_t cls = Get<uint32_t>(st, kWsClass);
  const bool playing = env.ClassPlaying(cls);  // 0x28cc1a0(anim, class): the graph's instance of it
  bool fresh = false;
  if (cls != 0 && !playing) {
    if (!env.RequestClass(st, cls)) return;  // the state's vf26 [vtable +0xd0](state, class, 0, -1.0f); it sets +0x60
    fresh = true;
  } else {
    // Handle_Get 0x28d2480(anim +0x70, &h, 0): the first handle of the graph's list (+0x150), 0x80000007 when it is 0 or negative.
    const uint32_t h = Get<uint32_t>(Get<const uint8_t*>(anim, 0x150), 0);
    Put<uint32_t>(st, 0x60, int32_t(h) > 0 ? h : 0x80000007u);
  }
  const int32_t handle = int32_t(Get<uint32_t>(st, 0x60));
  env.ConfigBegin(actor, env.Instance(handle));  // 0x3256630(cfg, actor, instance, 0.0, 1e30)
  if (fresh) {
    const float v = env.ConfigFloat(0x5c8c0ec0);
    if (v > 0.0f) env.SetClipTime(v);  // 0x28ce660(anim, v, 0)
  }
  // +0x1cc: the time the bot is at the wall: the config's, else 0.1 s from now, at least 0.033, and at least a frame from now.
  const float c2 = env.ConfigFloat(0xbbdfd32d);
  Put<float>(st, 0x1cc, c2);
  float x = c2;
  if (!(c2 >= 0.0f)) x = env.LayerTime() + kTenth;  // 0x28cc750(anim, 0)
  Put<float>(st, 0x1cc, Mx(x, kMinTime));
  const float now = env.LayerTime();
  float left = Get<float>(st, 0x1cc) - now;
  const float dt = env.ActorDt();  // 0x28a5370(actor)
  if (!(left > dt)) {
    Put<float>(st, 0x1cc, env.LayerTime() + dt);
    left = dt;
  }
  const float c3 = env.ConfigFloat(0xfaac5e2);
  float end = c3;
  if (!(c3 >= 0.0f)) end = Get<float>(st, 0x1cc) + Bits(0x3e19999a) /* 0.15 */;
  Put<float>(st, 0x1d0, Mx(kMinTime + Get<float>(st, 0x1cc), end));
  Put<float>(st, 0x1d4, env.ConfigFloat(0xc0e8036d));
  const float c4 = env.ConfigFloat(0x3bff28c9);
  Put<float>(st, 0x1d8, c4);
  if (!(c4 >= 0.0f))
    if (const uint8_t* inst = env.Instance(handle)) Put<uint32_t>(st, 0x1d8, Get<uint32_t>(inst, 0x400));
  float rate = -1.0f;
  if (Get<uint32_t>(st, kWsMode) < 2) rate = Mx(env.ConfigFloat(0x28053412), Get<float>(st, 0x1d0));
  Put<float>(st, 0x1dc, rate);
  // +0x1e4: |scale z x (the root block's +0x3c + its translation turned by its rotation, z)| of the clip's travel from 0 to +0x1cc.
  uint8_t block[0x78];
  env.RootTravel(0.0f, Get<float>(st, 0x1cc), block);  // 0x28cbd60(anim, block, 0, +0x1cc)
  Vec3 turned = Rotate(Vec3{Get<float>(block, 0x14), Get<float>(block, 0x18), Get<float>(block, 0x1c)},
                       Quat{Get<float>(block, 0x24), Get<float>(block, 0x28), Get<float>(block, 0x2c), Get<float>(block, 0x30)});  // 0x31297d0
  float scale[3];
  Scale(actor, scale);
  Put<float>(st, 0x1e4, Abs((Get<float>(block, 0x3c) + turned.z) * scale[2]));
  // +0x1e8: the bot's signed distance from the wall point along the horizontal normal.
  const float nx = Get<float>(st, 0x1b0), ny = Get<float>(st, 0x1b4), nz = Get<float>(st, 0x1b8);
  const float wx = Get<float>(st, 0x180), wy = Get<float>(st, 0x184), wz = Get<float>(st, 0x188);
  float pos[3];
  Position(actor, pos);  // 0x404400
  Put<float>(st, 0x1e8, ((pos[1] - wy) * ny + (pos[0] - wx) * nx) + (pos[2] - wz) * nz);
  // The ground length L of the clip's travel from now to +0x1cc.
  uint8_t rest[0x78];
  env.RootTravel(env.LayerTime(), Get<float>(st, 0x1cc), rest);
  const float tx = Get<float>(rest, 0x14) * scale[0], tz = Get<float>(rest, 0x1c) * scale[2];
  float L = 0.0f;
  {
    const float big = Mx(Abs(tz), Abs(tx));
    const float inv = 1.0f / big;
    const float a = inv * tx, b = inv * tz;
    const float len = std::sqrt(b * b + a * a) * big;
    if (0.0f < big) L = len;
  }
  // Where the bot has to go: dx, dz from the bot to the point 1e4 out from the wall point along the normal.
  const float reach = Get<float>(st, 0x1e4);
  Position(actor, pos);
  const float aimY = reach * ny + pos[1];
  Position(actor, pos);
  const float dx = (reach * nx + wx) - pos[0], dz = (reach * nz + wz) - pos[2];
  float r6, cap, lo;  // the time left over the time the travel takes (the rate wanted), the rate's cap, its floor
  const auto share = [&](float r) { return Mn(((1.0f - r) * 0.5f + r) + kTenth, 1.0f); };
  if (st[kWsFlags] & 1) {
    float D = 0.0f;  // the ground distance
    {
      const float big = Mx(Abs(dz), Abs(dx));
      const float inv = 1.0f / big;
      const float a = inv * dz, b = inv * dx;
      const float len = std::sqrt(a * a + b * b) * big;
      if (0.0f < big) D = len;
    }
    if (L >= 0.5f) {
      r6 = D > 0.0f ? L / D : kFar;
      cap = 2.0f;
      lo = share(r6);
    } else {
      lo = Bits(0x3a83126f);  // 0.001
      r6 = ((Mn(Mx(D * Bits(0x3f2aaaab), 0.0f), 1.0f) * 6.0f + 2.0f) * left) / D;
      cap = kFar;
    }
  } else {
    const float vx = Get<float>(st, 0x198), vy = Get<float>(st, 0x19c), vz = Get<float>(st, 0x1a0);
    float speed = 0.0f;
    {
      const float big = Mx(Mx(Abs(vz), Abs(vy)), Abs(vx));
      const float inv = 1.0f / big;
      const float a = inv * vx, b = inv * vy, c = inv * vz;
      const float len = std::sqrt((b * b + a * a) + c * c) * big;
      if (0.0f < big) speed = len;
    }
    float q = kFar;
    bool ahead = true;
    if (speed > 0.0f) {
      q = (((pos[1] - aimY) * ny - nx * dx) - dz * nz) / speed;
      ahead = q > 0.0f;
    }
    r6 = (ahead && left > 0.0f) ? left / q : kFar;
    cap = kFar;
    lo = share(r6);
  }
  const float perFrame = left / env.ActorDt();
  if (perFrame > 0.0f) lo = Mn(Mn(Mx(lo, r6), cap), perFrame);
  env.SetRate(lo);  // 0x28ce590(anim, rate, 0)
  SetValue(st + 0x78, 0, env);
}

// 0x425ee0(anim, block): the anim's frame root block (+0x538, 0x78 bytes without the padding of its first dword) copied.
void FrameRoot(const uint8_t* anim, uint8_t* out) {
  static const uint8_t kDwords[] = {4, 8, 0xc, 0x10, 0x1c, 0x20, 0x24, 0x28, 0x2c, 0x30, 0x3c, 0x40, 0x44, 0x48, 0x4c, 0x58, 0x5c, 0x60, 0x64, 0x68, 0x74};
  static const uint8_t kQwords[] = {0x14, 0x34, 0x50, 0x6c};
  out[0] = anim[0x538];
  for (uint8_t o : kDwords) std::memcpy(out + o, anim + 0x538 + o, 4);
  for (uint8_t o : kQwords) std::memcpy(out + o, anim + 0x538 + o, 8);
}

// 0x894d30(state, dt) (the Update's phase 0). The bot's step this frame: while the velocity is nearly 0 (flag bit 0) the clip's own root motion to the wall point (the engine's
// solve before the clip's time +0x1cc, after it the root travel since +0x1cc turned by the actor's matrix, or the anim's frame root block when +0x1cc was passed in an earlier frame),
// else the velocity (gravity added to the vertical one, trapezoid) times dt. The facing slerps toward the wall's horizontal normal (away from it with flag bit 2) by one minus the
// share of the way still to go over what the step covers; vf21 moves the bot.
void WallFlopCarry(uint8_t* st, float dt, WallFlopEnv& env) {
  const uint8_t* actor = Get<const uint8_t*>(st, kWsActor);
  const uint8_t* anim = Get<const uint8_t*>(Get<const uint8_t*>(st, kWsCache), 0x50);
  Mat4 M;
  {
    const uint8_t* xf = Get<const uint8_t*>(actor, 0);
    std::memcpy(&M, xf ? xf : env.DefaultMatrix(), sizeof M);
  }
  float P[3];
  Position(actor, P);  // 0x404400
  const float vx = Get<float>(st, 0x1a4), vyOld = Get<float>(st, 0x1a8);
  const float reach = Get<float>(st, 0x1e4);
  const float nx = Get<float>(st, 0x1b0), ny = Get<float>(st, 0x1b4), nz = Get<float>(st, 0x1b8);
  const float tx = reach * nx + Get<float>(st, 0x180), ty = reach * ny + P[1], tz = reach * nz + Get<float>(st, 0x188);  // the point 1e4 out from the wall point
  uint8_t flags = st[kWsFlags];
  Put<float>(st, 0x1a8, dt * Get<float>(st, 0x9c) + vyOld);  // gravity (-|g| at +0x9c)
  const float sx = (vx + Get<float>(st, 0x1a4)) * 0.5f, sy = (vyOld + Get<float>(st, 0x1a8)) * 0.5f, sz = (Get<float>(st, 0x1ac) + Get<float>(st, 0x1ac)) * 0.5f;
  const float X = M.r[3].x, Y = M.r[3].y, Z = M.r[3].z;
  float step[3];
  if (flags & 1) {
    const float t = env.LayerTime();  // 0x28cc750(anim, 0)
    env.InstanceB();                  // 0x28cc700(anim, 0), the answer unused
    const float c1cc = Get<float>(st, 0x1cc);
    if (!(t >= c1cc)) {
      const float params[6] = {tx, ty, tz, Bits(0x41400000) /* 12.0 */, 0.0f, c1cc};
      env.RootSolve(params, 0x0100, step);
    } else {
      uint8_t block[0x78];
      float d[3] = {0.0f, 0.0f, 0.0f};
      bool offset = c1cc > Get<float>(st, 0x1c8);
      if (offset) {
        d[0] = tx - X, d[1] = ty - Y, d[2] = tz - Z;
        env.RootTravel(c1cc, t, block);  // 0x28cbd60(anim, block, +0x1cc, now): the travel back from the wall time
      } else {
        FrameRoot(anim, block);  // 0x425ee0
      }
      const float x = Get<float>(block, 0x14), y = Get<float>(block, 0x18), z = Get<float>(block, 0x1c);
      float a = ((M.r[1].x * y) + (M.r[0].x * x)) + (M.r[2].x * z);
      float b = ((M.r[1].y * y) + (M.r[0].y * x)) + (M.r[2].y * z);
      float c = ((M.r[1].z * y) + (M.r[0].z * x)) + (M.r[2].z * z);
      if (offset) a += d[0], b += d[1], c += d[2];
      step[0] = a, step[1] = b, step[2] = c;
    }
    Put<float>(st, 0x1c8, t);
    const float inv = 1.0f / dt;
    Put<float>(st, 0x1a4, inv * step[0]);
    Put<float>(st, 0x1ac, inv * step[2]);
    flags = st[kWsFlags];
  } else {
    step[0] = sx * dt, step[1] = sy * dt, step[2] = sz * dt;
  }
  // How much of the way to the wall is left against what the step covers: the horizontal distance to the point against the step's length, over the distance still to go (+0x1e8 - +0x1e4).
  const float dx = tx - X, dz = tz - Z;
  const float big = Mx(Abs(dz), Abs(dx));
  const float inv = 1.0f / big;
  const float na = dx * inv, nb = dz * inv;
  const float big2 = Mx(Mx(Abs(step[1]), Abs(step[2])), Abs(step[0]));
  const float inv2 = 1.0f / big2;
  const float ux = inv2 * step[0], uy = step[1] * inv2, uz = inv2 * step[2];
  const float rest = Get<float>(st, 0x1e8) - Get<float>(st, 0x1e4);
  float ratio = 1.0f;
  if (rest > 0.0f) {
    const float far = (0.0f < big) ? std::sqrt(nb * nb + na * na) * big : 0.0f;
    const float covered = (0.0f < big2) ? std::sqrt((uy * uy + ux * ux) + uz * uz) * big2 : 0.0f;
    ratio = (far - covered) / rest;
  }
  const float u = 1.0f - Mn(Mx(ratio, 0.0f), 1.0f);
  const Vec3 dir = (flags & 4) ? Vec3{Neg(nx), Neg(ny), Neg(nz)} : Vec3{nx, ny, nz};
  const Vec3 turned = SlerpDir(Vec3{Get<float>(st, kWsFacing), Get<float>(st, kWsFacing + 4), Get<float>(st, kWsFacing + 8)}, dir, u);  // 0x3129880
  float f[3] = {turned.x, turned.y, turned.z};
  const float big3 = Mx(Mx(Abs(f[2]), Abs(f[1])), Abs(f[0]));
  if (big3 > 0.0f) {
    const float k = 1.0f / big3;
    f[1] *= k, f[2] *= k, f[0] *= k;
    const float len = std::sqrt((f[1] * f[1] + f[0] * f[0]) + f[2] * f[2]);
    const float k2 = 1.0f / len;
    f[0] = k2 * f[0], f[1] = k2 * f[1], f[2] = k2 * f[2];
  }
  env.Move(step, f, dt, true);  // [[state] +0xa8](state, step, facing, dt, 1)
}

// A vector made a unit vector the way the exe does inline in 0x895380 (the Normalize 0x38a3d0 idiom, which also gives the length): m = max(max(|z|, |y|), |x|); m > 0:
// v scaled by 1 / m, then by 1 / sqrt((y^2 + x^2) + z^2), the length sqrt(..) x m; else v unchanged and the length 0.
namespace {
float UnitLen(float v[3]) {
  const float big = Mx(Mx(Abs(v[2]), Abs(v[1])), Abs(v[0]));
  if (!(big > 0.0f)) return 0.0f;
  const float inv = 1.0f / big;
  const float y = inv * v[1], z = inv * v[2], x = inv * v[0];
  const float r = std::sqrt((y * y + x * x) + z * z);
  const float k = 1.0f / r;
  v[0] = k * x, v[1] = k * y, v[2] = k * z;
  return r * big;
}
}  // namespace

// 0x891f90(state): called after every phase of the Update. From the clip's root pose (the engine's 0x28cba80: the pose at the clip's time and the clip's start pose) it
// takes how far the clip's root has moved along its own up axis (the pose's point, projected on the axis and taken through the inverse of the two rotations' product,
// scaled by the actor) and lifts the mover manager's feet by what is left of the manager's lift (+0x1e0, saved by OnEnter) in the direction of the rotated up axis.
// The state is not written.
void WallFlopSettle(uint8_t* st, WallFlopEnv& env) {
  const uint8_t* actor = Get<const uint8_t*>(st, kWsActor);
  uint8_t pose[0x40];
  env.AnimPose(pose);  // 0x28cba80(anim, out)
  const auto at = [&](size_t off) { return Get<float>(pose, off); };
  const float a = at(0x4), b = at(0x8), c = at(0xc), d = at(0x10);  // the pose's rotation x y z w
  const float e = at(0x24), f = at(0x28), g = at(0x2c), h = at(0x30);  // the start pose's
  // The point: the start pose's translation + the pose's translation turned by the start pose's rotation (0x31297d0).
  const Vec3 rot = Rotate(Vec3{at(0x14), at(0x18), at(0x1c)}, Quat{e, f, g, h});
  const float px = at(0x34) + rot.x, py = at(0x38) + rot.y, pz = at(0x3c) + rot.z;
  // The start pose's rotation times the pose's (q1 q0, Hamilton), then its conjugate over its squared norm: the inverse of the product.
  const float X = (((a * h) + (d * e)) - (b * g)) + (c * f);
  const float Yp = ((g * a) + (f * d)) + (b * h);
  const float ce = c * e;
  const float Z = (((g * d) - (f * a)) + (b * e)) + (c * h);
  const float W = (((h * d) - (a * e)) - (f * b)) - (c * g);
  const float nx = Neg(X), ny = ce - Yp, nz = Neg(Z);
  const float inv = 1.0f / ((W * W + nz * nz) + (ny * ny + nx * nx));
  const Quat qi{inv * nx, ny * inv, inv * nz, W * inv};
  // The up axis: (0, 0, 1), or (-0, -0, -1) when the start pose's translation z is not above 0.
  const bool up = at(0x3c) > 0.0f;
  const float D[3] = {up ? 0.0f : -0.0f, up ? 0.0f : -0.0f, up ? 1.0f : -1.0f};
  const float n2 = (D[0] * D[0] + D[1] * D[1]) + D[2] * D[2];  // always 1, so the threshold below always holds
  const float dot = (D[0] * px + D[1] * py) + D[2] * pz;
  const float s = (Bits(0x26901d7d) /* 1e-15 */ < Abs(n2)) ? dot / n2 : 0.0f;
  const Vec3 along = Rotate(Vec3{D[0] * s, D[1] * s, D[2] * s}, qi);  // the point's part along the up axis, turned by the inverse
  float scale[3];
  Scale(actor, scale);
  const float wx = scale[0] * along.x, wy = scale[1] * along.y, wz = scale[2] * along.z;
  // Its length (the inline form with the max of y and z first).
  float len = 0.0f;
  {
    const float big = Mx(Mx(Abs(wy), Abs(wz)), Abs(wx));
    const float k = 1.0f / big;
    const float y = k * wy, z = k * wz, x = k * wx;
    const float r = std::sqrt((y * y + x * x) + z * z) * big;
    if (0.0f < big) len = r;
  }
  // The lift: what is left of +0x1e0 after the 0.02 m the clip may move for free, at most 0.8 of it.
  const float lift = Get<float>(st, 0x1e0);
  const float v = Mn(Mx(lift - Mx(len - Bits(0x3ca3d70a) /* 0.02 */, 0.0f), 0.0f), lift * Bits(0x3f4ccccd) /* 0.8 */);
  // Its direction: the up axis turned by the inverse, scaled to v (v, 0, 0 for one shorter than 1e-15).
  const Vec3 E = Rotate(Vec3{D[0], D[1], D[2]}, qi);
  const float m2 = (E.x * E.x + E.y * E.y) + E.z * E.z;
  const float k = v / std::sqrt(m2);
  const bool tiny = m2 < Bits(0x26901d7d);
  const float L[3] = {tiny ? v : E.x * k, tiny ? 0.0f : E.y * k, tiny ? 0.0f : E.z * k};
  env.FeetBlend(lift, L, -1.0f, Bits(0x3d4ccccd) /* 0.05 */, Bits(0x3d4ccccd));  // 0x3f8060(cache, lift, &L, -1.0, 0.05, 0.05)
  env.ProbeFeet(L, false, v * Bits(0x41a00000) /* 20 */, true);                   // 0x350d2f0([cache +0x98], &L, 0, v x 20, 1)
}

// 0x895380(state, dt) (the Update's phase 1, "the bot is on the wall"). The step this frame: the clip's frame root motion (the anim's frame root block turned by the actor's
// matrix) blended with the velocity (+0x1a4 .. x dt) by a share f of the clip's time between +0x1cc and +0x1d0 (1 for a bot that stands, flag bit 0). While the clip's time is past
// +0x1dc (when that is not negative) and the bot is not paused, a contact object ([+0xd0], made here from the physics component) keeps the bot on the wall: the step goes
// toward the contact's point (+0xd8 .. +0xf4, in the contact body's frame) at the speed that brings it there by +0x1d8, or, once that step covers the way, the contact is given
// up (+0x1dc = -1) and the bot goes the rest of the way to the contact triangle's centre. The facing handed to vf21 is the actor's forward turned by the frame root rotation.
void WallFlopHold(uint8_t* st, float dt, WallFlopEnv& env) {
  const uint8_t* actor = Get<const uint8_t*>(st, kWsActor);
  const uint8_t* cache = Get<const uint8_t*>(st, kWsCache);
  const uint8_t* anim = Get<const uint8_t*>(cache, 0x50);
  uint8_t block[0x78];
  FrameRoot(anim, block);  // 0x425ee0(anim, block)
  Mat4 M;
  {
    const uint8_t* xf = Get<const uint8_t*>(actor, 0);
    std::memcpy(&M, xf ? xf : env.DefaultMatrix(), sizeof M);
  }
  const Vec3 turned = Rotate(Vec3{M.r[2].x, M.r[2].y, M.r[2].z}, Quat{Get<float>(block, 4), Get<float>(block, 8), Get<float>(block, 0xc), Get<float>(block, 0x10)});
  const Vec3 facing = Norm(turned);  // 0x38a3d0
  // The frame root translation turned by the actor's matrix, and the velocity times dt.
  const float Tx = Get<float>(block, 0x14), Ty = Get<float>(block, 0x18), Tz = Get<float>(block, 0x1c);
  const float Rx = ((Ty * M.r[1].x) + (Tx * M.r[0].x)) + (Tz * M.r[2].x);
  const float Ry = ((Ty * M.r[1].y) + (Tx * M.r[0].y)) + (Tz * M.r[2].y);
  const float Rz = ((Ty * M.r[1].z) + (Tx * M.r[0].z)) + (Tz * M.r[2].z);
  const float vx = dt * Get<float>(st, 0x1a4), vy = dt * Get<float>(st, 0x1a8), vz = dt * Get<float>(st, 0x1ac);
  const float t = env.LayerTime();  // 0x28cc750(anim, 0)
  // The share f of the clip's own motion: all of it for a standing bot, else the clip's time through +0x1cc .. +0x1d0 (a window of 1e-4 or less: half at +0x1cc).
  float f;
  if (st[kWsFlags] & 1) {
    f = 1.0f;
  } else {
    const float c = Get<float>(st, 0x1cc), e = Get<float>(st, 0x1d0);
    const float span = e - c;
    if (Abs(span) > Bits(0x38d1b717) /* 1e-4 */) f = Mn(Mx((t - c) / span, 0.0f), 1.0f);
    else if (t >= c) f = (c < t) ? 1.0f : Bits(0x3f000000) /* 0.5 */;
    else f = 0.0f;
  }
  const float Ax = (Rx - vx) * f + vx, Ay = (Ry - vy) * f + vy, Az = (Rz - vz) * f + vz;
  float step[3] = {Ax, Ay, Az};
  const bool paused = env.Paused();  // 0x342a180(actor)
  if (t >= Get<float>(st, 0x1d0) && int8_t(st[kWsFlags]) >= 0) {
    uint8_t* mover = Get<uint8_t*>(cache, 0xf8);  // 0x32e90c0
    Put<uint32_t>(mover, 0x154, Get<uint32_t>(mover, 0x154) | 0x1800u);
    st[kWsFlags] |= 0x80;
  }
  const float Z = Get<float>(st, 0x1dc);
  bool escaped = false;  // r14: the contact was given up with the step to its end
  bool common = true;    // the end that clears the move-data bit
  if (paused) {
    step[0] = step[1] = step[2] = 0.0f, common = false;  // a paused actor does not move
  } else if (Z >= 0.0f && t > Z) {
    const float k07 = Bits(0x3f333333);  // 0.7
    // The contact object: freed unless it is of kind 1 or +0x1f1 bit 1 is set (a kind 4 hands its point over first), then made from the physics component.
    {
      const uint8_t* contact = Get<const uint8_t*>(st, 0xd0);
      bool skip = false;
      if (contact) {
        const uint16_t kind = Get<uint16_t>(contact, 8);
        if (kind == 1 || (st[0x1f1] & 2)) {
          skip = true;
        } else {
          if (kind == 4) {
            std::memcpy(st + 0xd8, contact + 0x3c, 16);
            Put<uint32_t>(st, 0xe8, Get<uint32_t>(contact, 0x4c)), Put<uint32_t>(st, 0xec, Get<uint32_t>(contact, 0x50));
            Put<uint32_t>(st, 0xf0, Get<uint32_t>(contact, 0x54)), Put<uint32_t>(st, 0xf4, Get<uint32_t>(contact, 0x58));
            st[0x1f1] |= 1;
          }
          env.ContactFree(contact);  // 0x2b7f7d0
          Put<uint64_t>(st, 0xd0, 0);
        }
      }
      if (!skip && !(st[0x1f1] & 2)) {
        if (const uint8_t* comp = Get<const uint8_t*>(cache, 0x108)) {
          const uint64_t body = env.ContactBody(comp);  // 0x354cbb0(comp, &body)
          float pos[3];
          Position(actor, pos);  // 0x404400
          const uint32_t id = ((uint32_t(Get<uint16_t>(actor, 8)) & 0x7ffu) << 20) | (Get<uint32_t>(actor, 0xc) & 0xfffffu);
          Put<const uint8_t*>(st, 0xd0, env.ContactCreate(id, body, pos, k07, 1, 0));  // 0x2b7e610("BotStateWallFlop::UpdateWallContact", id, body, &pos, 0.7, 1, 0)
        }
      }
    }
    if (st[0x1f1] & 1) {
      uint8_t* mover = Get<uint8_t*>(cache, 0xf8);
      // The contact point in the world: the point (+0xec ..) through the contact body's matrix (with its translation row).
      Mat4 N;
      std::memcpy(&N, env.ContactMatrix(Get<uint64_t>(st, 0xd8)), sizeof N);  // 0x2b843d0([st +0xd8])
      const float p0[3] = {Get<float>(st, 0xec), Get<float>(st, 0xf0), Get<float>(st, 0xf4)};
      float P[3];
      PointF(N, p0, P);
      // A way d with the mover's surface normal n taken out (d - (d . n) n), made a unit vector u with its length. n is MoverStandard's vf17 0x350f180 (the mover's class in the
      // takes: vtable 0x83cb718), a leaf that copies the published surface normal, mover +0x2f8 (3 floats).
      const auto flatten = [&](const float d[3], float u[3]) {
        const float n[3] = {Get<float>(mover, 0x2f8), Get<float>(mover, 0x2fc), Get<float>(mover, 0x300)};
        const float dp = ((d[1] * n[1]) + (d[0] * n[0])) + (d[2] * n[2]);
        u[0] = d[0] - dp * n[0], u[1] = d[1] - dp * n[1], u[2] = d[2] - dp * n[2];
        return UnitLen(u);
      };
      float pos[3];
      Position(actor, pos);  // 0x404400
      float u[3];
      const float d1[3] = {P[0] - pos[0], P[1] - pos[1], P[2] - pos[2]};
      float len = flatten(d1, u);
      // The speed that brings the point by +0x1d8 from +0x1dc (0.7 over the span between them; 0 for a span of 1e-10 or less) over a frame; s is the larger of it and the step's share along u.
      const float span = Get<float>(st, 0x1d8) - Get<float>(st, 0x1dc);
      const float k = (Bits(0x2edbe6ff) /* 1e-10 */ < Abs(span)) ? k07 / span : 0.0f;
      const float kdt = k * dt;
      const float ua = ((u[1] * Ay) + (u[0] * Ax)) + (u[2] * Az);
      const float s = Mx(kdt, ua);
      const float un = ((u[1] * Get<float>(st, 0x190)) + (u[0] * Get<float>(st, 0x18c))) + (u[2] * Get<float>(st, 0x194));
      if (!(un >= 0.0f)) {
        // The way points against the wall's normal: the contact is given up for good and the step stays the blend.
        Put<float>(st, 0x1dc, -1.0f);
        env.ContactFree(Get<const uint8_t*>(st, 0xd0));
        Put<uint64_t>(st, 0xd0, 0);
      } else if (!(s >= len)) {
        step[0] = u[0] * s, step[1] = u[1] * s, step[2] = u[2] * s;
        if (!(st[kWsFlags] & 8)) env.MoveDataSet(1), st[kWsFlags] |= 8;  // 0x35206b0(actor, 1)
      } else {
        // The step reaches the end of the way. With +0x1f1 bit 1 clear the contact's triangle is asked for: its centre (at most 0.07 m past the contact point along the
        // way to it) is where the bot is aimed, in the contact body's local frame (+0xec ..); the contact is freed.
        bool aim = true;
        if (!(st[0x1f1] & 2)) {
          float v1[3], v2[3], v3[3];
          if (env.ContactTriangle(st + 0xd8, v1, v2, v3)) {  // 0x2b7ace0
            const float third = Bits(0x3eaaaaab);
            const float c[3] = {((v1[0] + v2[0]) + v3[0]) * third - P[0], ((v1[1] + v2[1]) + v3[1]) * third - P[1], ((v1[2] + v2[2]) + v3[2]) * third - P[2]};
            float u2[3];
            const float len2 = flatten(c, u2);
            const float m = Mn(len2, Bits(0x3d8f5c29) /* 0.07 */);
            const float Q[3] = {u2[0] * m + P[0], u2[1] * m + P[1], u2[2] * m + P[2]};
            Position(actor, pos);  // 0x404400
            float u3[3] = {Q[0] - pos[0], Q[1] - pos[1], Q[2] - pos[2]};
            const float len3 = UnitLen(u3);
            const Mat4 inv = InverseAffine(N);  // 0x3117860
            Vector(inv, Q, st, 0xec);
            std::memcpy(u, u3, 12);
            len = len3;
            aim = !(len3 > s);
          }
          st[0x1f1] |= 2;
          env.ContactFree(Get<const uint8_t*>(st, 0xd0));
          Put<uint64_t>(st, 0xd0, 0);
        }
        if (!(st[kWsFlags] & 8)) env.MoveDataSet(1), st[kWsFlags] |= 8;
        if (aim) {
          Put<float>(st, 0x1dc, -1.0f);
          escaped = true;
          step[0] = u[0] * len, step[1] = u[1] * len, step[2] = u[2] * len;
        } else {
          step[0] = u[0] * s, step[1] = u[1] * s, step[2] = u[2] * s;
        }
      }
    }
  }
  if (common && (st[kWsFlags] & 8) && 0.0f > Get<float>(st, 0x1dc) && !escaped) {
    env.MoveDataClear(1);  // 0x351fc80(actor, 1)
    st[kWsFlags] &= 0xf7;
  }
  const float face[3] = {facing.x, facing.y, facing.z};
  env.Move(step, face, dt, true);  // [[state] +0xa8](state, step, facing, dt, 1)
}

// 0x894a30(state, dt) (BotStateWallFlop::vf10): the function of the state's phase (+0x78: 0 carried to the wall, 1 on the wall, 3 comes off), then 0x891f90, then the
// velocity into the wall's local frame (a tail jump into 0x893080).
void WallFlopUpdate(uint8_t* st, float dt, WallFlopEnv& env) {
  switch (int8_t(st[0x78])) {
    case 0: WallFlopCarry(st, dt, env); break;
    case 1: WallFlopHold(st, dt, env); break;
    case 3:
      env.BaseMove(st, dt);
      if (env.ClipOver(st, false, 0)) {
        st[kWsFlags] |= 2;
        SetValue(st + 0x78, 4, env);
      }
      break;
    default: break;
  }
  WallFlopSettle(st, env);
  WallFlopToLocal(st, false);
}

void WallFlopEnter(uint8_t* st, const uint8_t* p, WallFlopEnv& env) {
  env.Note(WallFlopEnv::kBaseEnter, 0);  // 0x32e8060(state, params)
  Put<uint32_t>(st, kWsClass, Get<uint32_t>(p, kWfClass));
  Put<uint32_t>(st, 0x88, Get<uint32_t>(p, kWfNode9c));
  Put<uint64_t>(st, 0x8c, Get<uint64_t>(p, kWfWall));
  Put<uint32_t>(st, 0x94, Get<uint32_t>(p, kWfBehavior3ac));
  Put<uint32_t>(st, kWsWallActor, Get<uint32_t>(p, kWfBehavior38c));
  Put<uint64_t>(st, 0x138, Get<uint64_t>(p, kWfPoint));
  Put<uint32_t>(st, 0x140, Get<uint32_t>(p, kWfPoint + 8));
  Put<uint64_t>(st, 0x144, Get<uint64_t>(p, kWfNormal));
  Put<uint32_t>(st, 0x14c, Get<uint32_t>(p, kWfNormal + 8));
  Put<uint64_t>(st, 0x198, Get<uint64_t>(p, kWfVelocity));
  Put<uint32_t>(st, 0x1a0, Get<uint32_t>(p, kWfVelocity + 8));
  Put<uint32_t>(st, 0x9c, Get<uint32_t>(p, 0x60) | 0x80000000u);  // -|params +0x60|
  for (size_t i = 0; i < 7; ++i) Put<uint32_t>(st, 0xa0 + 4 * i, Get<uint32_t>(p, 0x64 + 4 * i));
  // Params +0x8c bit 1 -> state +0x1f0 bit 6, bit 0 -> bit 4; the state's +0x1f0 bits 3 and 5 are cleared.
  uint8_t flags = st[kWsFlags];
  flags = uint8_t((flags & ~0x40) | ((p[0x8c] << 5) & 0x40));
  flags = uint8_t((flags & ~0x10) | ((p[0x8c] << 4) & 0x10));
  Put<uint32_t>(st, 0xbc, Get<uint32_t>(p, kWfConfigB));
  Put<uint32_t>(st, kWsMode, Get<uint32_t>(p, kWfOne));
  Put<uint32_t>(st, 0x1ec, Get<uint32_t>(p, 0x84));
  const uint8_t* actor = Get<const uint8_t*>(st, kWsActor);
  float f[3];
  Forward(actor, f);
  st[0x1f1] &= 0xfc;
  st[kWsFlags] = flags & 0xd7;
  Put<uint32_t>(st, 0xc8, 0);
  std::memcpy(st + kWsFacing, f, 12);
  // The wall's transform matrix (+0xf8), the identity; the wall actor's own when it is there (the default matrix 0xa019980 for an actor without one).
  Put<uint64_t>(st, 0xec, 0), Put<uint32_t>(st, 0xf4, 0), Put<uint64_t>(st, 0xf8, 0x3f800000), Put<uint64_t>(st, 0x100, 0), Put<uint32_t>(st, 0x108, 0);
  Put<uint64_t>(st, 0x10c, 0x3f800000), Put<uint64_t>(st, 0x114, 0), Put<uint32_t>(st, 0x11c, 0), Put<uint64_t>(st, 0x120, 0x3f800000);
  Put<uint64_t>(st, 0x128, 0), Put<uint32_t>(st, 0x130, 0), Put<uint32_t>(st, 0x134, 0x3f800000), Put<uint64_t>(st, 0xd0, 0);
  if (const uint8_t* wall = env.Actor(Get<uint32_t>(st, kWsWallActor))) {
    const uint8_t* m = Get<const uint8_t*>(wall, 0);
    std::memcpy(st + kWsMatrix, m ? m : env.DefaultMatrix(), 64);
  }
  Put<uint64_t>(st, 0x1a4, Get<uint64_t>(st, 0x198));
  Put<uint32_t>(st, 0x1ac, Get<uint32_t>(st, 0x1a0));
  // The point and the normal in the wall's matrix (world): the point by the translation row too, the normal's x and z made a unit horizontal normal.
  Mat4 m;
  std::memcpy(&m, st + kWsMatrix, sizeof m);
  const float pt[3] = {Get<float>(st, 0x138), Get<float>(st, 0x13c), Get<float>(st, 0x140)};
  const float n[3] = {Get<float>(st, 0x144), Get<float>(st, 0x148), Get<float>(st, 0x14c)};
  Point(m, pt, st, 0x180);
  Vector(m, n, st, 0x18c);
  const float nx = Get<float>(st, 0x18c), nz = Get<float>(st, 0x194);
  float x = nx, z = nz;
  const float big = Mx(Mx(Abs(nz), 0.0f), Abs(nx));
  if (big > 0.0f) {
    const float inv = 1.0f / big;
    const float a = inv * nx, b = inv * nz;
    const float r = std::sqrt(b * b + a * a);
    const float inv2 = 1.0f / r;
    x = inv2 * a, z = inv2 * b;
  }
  Put<float>(st, 0x1b0, x), Put<float>(st, 0x1b4, 0.0f), Put<float>(st, 0x1b8, z);
  // Bit 0 of +0x1f0: the velocity is (nearly) zero; bit 1 cleared.
  const float tiny = Bits(0x38d1b717);  // 1e-4
  const bool still = !(Abs(Get<float>(st, 0x1a4)) > tiny) && !(Abs(Get<float>(st, 0x1a8)) > tiny) && !(Abs(Get<float>(st, 0x1ac)) > tiny);
  st[kWsFlags] = uint8_t(((st[kWsFlags] & 0xfe) | (still ? 1 : 0)) & 0xfd);
  Put<uint32_t>(st, 0x1c8, 0);
  const uint32_t id = ((uint32_t(Get<uint16_t>(actor, 8)) & 0x7ffu) << 20) | (Get<uint32_t>(actor, 0xc) & 0xfffffu);
  Put<uint32_t>(st, kWsId, id);
  st[0x7a] = uint8_t((st[0x7a] & 0xf9) | 8);
  WallFlopToLocal(st, true);  // 0x893080(state, 1)
  st[kWsFlags] &= 0xfb;
  // The clip: the class requested on the bot's anim; its instance gets two tags, and when their state differs the bit 2 says whether the bot's forward
  // is against the horizontal normal (a dot product at or below 0, or unordered).
  const uint8_t* cache = Get<const uint8_t*>(st, kWsCache);
  const int32_t handle = env.Request(Get<uint32_t>(st, kWsClass));
  if (uint8_t* inst = env.Instance(handle)) {
    const uint8_t* object = ((Get<uint32_t>(inst, 4) & 0x2000000u) || inst[0x36c]) ? inst + 0x58 : Get<const uint8_t*>(inst, 0x50);
    env.InstanceTag(object, 0x4548da6, 0x3444af63);
    const uint32_t first = env.InstanceState(inst);
    env.InstanceTag(object, 0x4548da6, 0xa97bead5);
    const uint32_t second = env.InstanceState(inst);
    if (first != second) {
      float g[3];
      Forward(actor, g);
      const float dot = (g[1] * Get<float>(st, 0x1b4) + g[0] * Get<float>(st, 0x1b0)) + g[2] * Get<float>(st, 0x1b8);
      st[kWsFlags] = uint8_t((st[kWsFlags] & 0xfb) | (dot <= 0.0f || std::isnan(dot) ? 4 : 0));
    }
    env.AnimApply(handle);
  }
  // The bot's hit react component (read unchecked: the exe faults without one) is told the bot's id for this hit and the horizontal normal's world form.
  const uint8_t* comp = env.HitReact();
  const uint8_t* config = Get<const uint8_t*>(comp, 0x310);  // 0x69acb0
  env.HitReactSet(comp, config ? Get<uint32_t>(config, 0x84) : 0x4a5d0d0au);
  const float normal[3] = {Get<float>(st, 0x18c), Get<float>(st, 0x190), Get<float>(st, 0x194)};
  env.HitReactNormal(comp, normal);
  Put<uint32_t>(st, kWsDamager, id);
  if (const uint8_t* slot = env.HitReactSlot(comp)) {
    Put<uint32_t>(st, kWsDamager, Get<uint32_t>(slot, 0x298));
    Put<uint32_t>(st, kWsDamage, Get<uint32_t>(slot, 0x1cc));
  }
  env.TargetTags(env.Target(Get<uint16_t>(actor, 0x88) > 0));
  const uint32_t mode = Get<uint32_t>(st, kWsMode);
  if (mode == 1) env.SetTag(0x6341694, 0x4796a3f6);
  else if (mode == 2) env.SetTag(0x6341694, 0xeec9fb65);
  uint8_t* mover = Get<uint8_t*>(cache, 0xf8);  // 0x32e90c0, unchecked
  Put<uint32_t>(mover, 0x154, Get<uint32_t>(mover, 0x154) & 0xfffec3ffu);
  Put<uint32_t>(mover, 0x77c, Get<uint32_t>(mover, 0x77c) | 0x220f0u);
  st[kWsFlags] &= 0x7f;
  Put<uint32_t>(st, 0x1e0, Get<uint32_t>(Get<const uint8_t*>(cache, 0x98), 0xd98));  // 0x32e90b0: the mover manager's +0xd98
  env.TargetFlag(0x40);
  WallFlopStart(st, env);  // 0x893ce0(state)
}

}  // namespace msm2::bot
