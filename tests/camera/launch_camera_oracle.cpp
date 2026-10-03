// Oracle test of the ZipTo point driver camera (port/camera/launch_camera.cpp): the original vf20 0x13a9650 and vf21
// 0x13a7290 (with vf22..vf27 through the HeroStateZipToPointLaunchLocal vtable 0x5464838, Len, LinearStep, powf,
// Atan2, AngleBetween, MoveTowards, NegElev, AxisAngle and Rotate) and the processor's vf+0xa8 0x139b110 from
// Spider-Man2.exe against the port, on random drivers, processors, heroes, cameras and floor sweeps. Every other
// callee is patched to a recorder (processor and handle resolves, actor position, FollowController / SwingCam /
// mode 6 module calls, 0x1061090, 0x105fce0, the collision calls); the camera manager, processor and mover vtables
// are fakes. Compares the driver, the camera manager bytes and the logs of the recorded calls.
// Needs the game files.
// Usage: launch_camera_oracle [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/launch_camera.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::launch;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed) { s = next(); }
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float ext() {
    static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-20f, 1e-40f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
    return k[next() % 11];
  }
  float f(float a, float b) { return chance(3) ? ext() : uni(a, b); }
  Vec3 v(float a, float b) { return {f(a, b), f(a, b), f(a, b)}; }
};

uint32_t bits(float x) { return __builtin_bit_cast(uint32_t, x); }

struct Ev {
  uint32_t op;
  std::vector<uint32_t> a;
  bool operator==(const Ev&) const = default;
};
void put(std::vector<uint32_t>& a, const Vec3& v) {
  a.push_back(bits(v.x));
  a.push_back(bits(v.y));
  a.push_back(bits(v.z));
}

struct Ctx {
  const void *camVt[0x40] = {}, *procVt[0x40] = {}, *moverVt[0x40] = {};
  alignas(16) uint8_t drv[0x3b0] = {}, cache[0x200] = {}, cm[0x1300] = {}, mover[0x780] = {}, local[0x200] = {};
  alignas(16) uint8_t proc[0x540] = {}, query[0x80] = {}, ent[0x10] = {}, entMover[0x10] = {};
  const Mat4* actorSlot = nullptr;
  Mat4 actor{}, procTarget{}, camTarget{}, camMatrix{};
  Mat3 camRot{};
  Vec3 pos{}, moverVel{}, pivotOff{}, hitPos{};
  float tt = 0, tf = 0, inState = 0, inPhase = 0;
  bool flying = false, window0 = false, entity = false, entityMover = false, hit = false;
  uint32_t settleHandle = 0, sweepHandle = 0, outHandle = 0;
  std::vector<Ev> log;
} c;

void need(bool ok) {
  if (!ok) std::abort();
}
template <class T> T& at(uint8_t* b, size_t o) { return *reinterpret_cast<T*>(b + o); }
uint32_t cmOff(const void* p) { return uint32_t(static_cast<const uint8_t*>(p) - c.cm); }
void log(uint32_t op, std::vector<uint32_t> a = {}) { c.log.push_back({op, std::move(a)}); }

MSABI void* s_resolve(const uint32_t* h) {
  need(h == &at<uint32_t>(c.drv, 0x1b4));
  return c.proc;
}
MSABI bool s_flying(void* p) {
  need(p == c.proc);
  return c.flying;
}
MSABI bool s_window(void* p, uint8_t check) {
  need(p == c.proc && check == 0);
  return c.window0;
}
MSABI float s_procA0(void* p) {
  need(p == c.proc);
  return c.tt;
}
MSABI float s_procA8(void* p) {
  need(p == c.proc);
  return c.tf;
}
MSABI Mat4* s_procB0(void* p, Mat4* out) {
  need(p == c.proc);
  *out = c.procTarget;
  return out;
}
MSABI const Vec3* s_position(void* d) {
  need(d == c.drv);
  return &c.pos;
}
MSABI float s_inState(void* d) {
  need(d == c.drv);
  return c.inState;
}
MSABI float s_inPhase(void* p, int layer) {
  need(p == c.proc && layer == 0);
  return c.inPhase;
}
MSABI void* s_entity(const uint32_t* h) {
  need(h == &at<uint32_t>(c.drv, 0x1d4));
  return c.entity ? c.ent : nullptr;
}
MSABI void* s_entityMover(void* e) {
  need(e == (c.entity ? c.ent : nullptr));
  return e && c.entityMover ? c.entMover : nullptr;
}
MSABI void s_register(void*, void*) {}
MSABI uint64_t s_zero() { return 0; }
MSABI void s_void() {}
MSABI Vec3* s_moverVel(void* m, Vec3* out, uint8_t flag) {
  need(m == c.mover && flag == 0);
  *out = c.moverVel;
  return out;
}
MSABI Mat3* s_camRot(void* cm, Mat3* out) {
  need(cm == c.cm);
  *out = c.camRot;
  return out;
}
MSABI Mat4* s_camMatrix(void* cm, Mat4* out) {
  need(cm == c.cm);
  *out = c.camMatrix;
  return out;
}
MSABI Mat4* s_camTarget(void* cm, Mat4* out, uint8_t flag) {
  need(cm == c.cm && flag == 0);
  *out = c.camTarget;
  return out;
}
MSABI void s_local12c(void* p, float v) {
  need(p == c.local);
  log(0xf01f90, {bits(v)});
}
MSABI void s_at(void* cm, int slot, const Vec3* p, uint32_t flags) {
  need(cm == c.cm && slot == 0);
  std::vector<uint32_t> a;
  put(a, *p);
  a.push_back(flags);
  log(0x1061090, a);
}
MSABI void s_forceMode(void* ctrl, int32_t mode, int32_t slot) { log(0xf7df50, {cmOff(ctrl), uint32_t(mode), uint32_t(slot)}); }
MSABI void s_reselect(void* ctrl) { log(0xf7c1b0, {cmOff(ctrl)}); }
MSABI void s_freezeOn(void* m) { log(0xf715b0, {cmOff(m)}); }
MSABI void s_freezeOff(void* m) { log(0xf71630, {cmOff(m)}); }
MSABI void s_vec(uint32_t op, void* p, const Vec3* v) {
  std::vector<uint32_t> a{cmOff(p)};
  put(a, *v);
  log(op, a);
}
MSABI void s_m6Dir(void* m, const Vec3* v) { s_vec(0xf715c0, m, v); }
MSABI void s_swingVel(void* m, const Vec3* v) { s_vec(0xf74520, m, v); }
MSABI void s_pivotPoint(void* m, const Vec3* v) { s_vec(0xf7e5f0, m, v); }
MSABI Vec3* s_pivotOff(void* ctrl, Vec3* out) {
  need(ctrl == c.cm + 0x3a8);
  *out = c.pivotOff;
  return out;
}
MSABI void s_pivotRelease(void* ctrl) { log(0xf7e040, {cmOff(ctrl)}); }
MSABI void s_snap(void* cm, uint8_t a) { log(0x1061ad0, {cmOff(cm), a}); }
std::vector<uint32_t> desc(const camera::CameraSettleDesc& d) {
  std::vector<uint32_t> a(0x38 / 4);
  std::memcpy(a.data(), &d, 0x38);
  a.push_back(uint32_t(d.mode));
  return a;
}
MSABI uint32_t* s_settle(void* cm, uint32_t* out, int z, const camera::CameraSettleDesc* d) {
  need(cm == c.cm && z == 0 && std::strcmp(reinterpret_cast<const char*>(d->name), "PointLaunchWindow") == 0);
  log(0x105fce0, desc(*d));
  *out = c.settleHandle;
  return out;
}
MSABI const Vec3* s_result(uint32_t* h) {
  log(0x2beea10, {*h});
  *h = 0xffff;
  return c.hit ? &c.hitPos : nullptr;
}
MSABI const Vec3* s_hitPos(const Vec3* r, int i) {
  need(r == &c.hitPos && i == 0);
  return r;
}
MSABI void s_qInit(void* q, int type) {
  need(q != nullptr && type == 5);
  std::memset(q, 0xff, 0x18);
}
MSABI void s_qMode(void*, int m) { need(m == 0); }
MSABI void s_qExclude(void*, void* actor) { need(actor == at<void*>(c.drv, 0x10)); }
MSABI void s_qDone(void*) {}
MSABI uint32_t* s_sweep(void*, uint32_t* out, const uint8_t* q, const Vec3* from, const Vec3* to, float radius,
                        uint8_t flags, const char*) {
  need((q[0x14] & 1) == 0 && flags == 2);
  std::vector<uint32_t> a;
  put(a, *from);
  put(a, *to);
  a.push_back(bits(radius));
  log(0x2c00900, a);
  *out = c.sweepHandle;
  return out;
}

struct Env final : LaunchCameraQueries, LaunchCameraManager {
  alignas(16) uint8_t cm[sizeof c.cm];
  explicit Env() { std::memcpy(cm, c.cm, sizeof cm); }
  bool Flying() override { return c.flying; }
  bool Window0() override { return c.window0; }
  float TimeToTarget() override { return c.tt; }
  float TimeToFinish() override { return c.tf; }
  Mat4 ProcTarget() override { return c.procTarget; }
  Vec3 ActorPosition() override { return c.pos; }
  Mat4 Hero() override { return c.actorSlot ? *c.actorSlot : ts::Oracle::get().exe.ref<Mat4>(0xa019980); }
  Vec3 MoverVelocity() override { return c.moverVel; }
  Vec3 MoverSurfaceNormal() override { return at<Vec3>(c.mover, 0x600); }
  float TimeInState() override { return c.inState; }
  bool TargetMover() override { return c.entity && c.entityMover; }
  void HeroLocal12c(float v) override { log(0xf01f90, {bits(v)}); }
  Mat4 CameraTarget() override { return c.camTarget; }
  Mat4 CameraMatrix() override { return c.camMatrix; }
  Mat3 CameraRotation() override { return c.camRot; }
  void TargetMode(int32_t mode, int32_t release) override {
    at<int32_t>(cm, 0x80) = mode;
    at<int32_t>(cm, 0x84) = release;
  }
  void TargetAt(const Vec3& p, uint32_t flags) override {
    std::vector<uint32_t> a;
    put(a, p);
    a.push_back(flags);
    log(0x1061090, a);
  }
  void TargetFlagsA0() override { cm[0xd0] |= 0xa0; }
  void ForceMode(int32_t mode) override { log(0xf7df50, {0x3a8, uint32_t(mode), 1}); }
  void ModeReselect() override { log(0xf7c1b0, {0x3a8}); }
  void Mode6Freeze(bool on) override { log(on ? 0xf715b0 : 0xf71630, {0x868}); }
  void Mode6Dir(const Vec3& d) override { vec(0xf715c0, 0x868, d); }
  void Mode2BLocal(const Vec3& v) override { at<Vec3>(cm, 0x830) = v; }
  void SwingCamVelocity(const Vec3& v) override { vec(0xf74520, 0xc98, v); }
  Vec3 PivotOffset() override { return c.pivotOff; }
  void PivotPoint(const Vec3& p) override { vec(0xf7e5f0, 0x3a8, p); }
  void PivotRelease() override { log(0xf7e040, {0x3a8}); }
  void BlenderSnap() override { log(0x1061ad0, {0, 0}); }
  uint32_t Settle(const camera::CameraSettleDesc& d) override {
    log(0x105fce0, desc(d));
    return c.settleHandle;
  }
  bool FloorHit(uint32_t h, Vec3* pos) override {
    log(0x2beea10, {h});
    if (c.hit) *pos = c.hitPos;
    return c.hit;
  }
  uint32_t FloorSweep(const Vec3& from, const Vec3& to) override {
    std::vector<uint32_t> a;
    put(a, from);
    put(a, to);
    a.push_back(bits(0.2f));
    log(0x2c00900, a);
    return c.sweepHandle;
  }
  static void vec(uint32_t op, uint32_t off, const Vec3& v) {
    std::vector<uint32_t> a{off};
    put(a, v);
    log(op, a);
  }
};

Mat4 RandomTransform(Rng& r, const Vec3& near, float spread) {
  const float yaw = r.uni(-3.2f, 3.2f), pitch = r.uni(-1.5f, 1.5f);
  const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
  Mat4 m{};
  m.r[0] = {cy, 0.0f, -sy, 0.0f};
  m.r[1] = {sy * sp, cp, cy * sp, 0.0f};
  m.r[2] = {sy * cp, -sp, cy * cp, 0.0f};
  m.r[3] = {near.x + r.f(-spread, spread), near.y + r.f(-spread, spread), near.z + r.f(-spread, spread), 1.0f};
  if (r.chance(4)) {
    float* w = &m.r[0].x;
    for (int i = 0; i < 16; i++)
      if (r.chance(20)) w[i] = r.ext();
  }
  return m;
}

void RandomCase(Rng& r) {
  for (size_t k = 8; k < sizeof c.drv; k += 4) at<float>(c.drv, k) = r.uni(-50, 50);
  c.pos = {r.f(-500, 500), r.f(0, 300), r.f(-500, 500)};
  const Vec3 p = c.pos;
  c.actor = RandomTransform(r, p, 0.5f);
  if (r.chance(70)) c.actor.r[3] = {p.x, p.y, p.z, 1.0f};
  c.actorSlot = r.chance(90) ? &c.actor : nullptr;
  c.procTarget = RandomTransform(r, p, r.chance(30) ? 3.0f : 30.0f);
  c.camTarget = RandomTransform(r, p, 3.0f);
  c.camMatrix = RandomTransform(r, p, 6.0f);
  const Mat4 rot = RandomTransform(r, p, 0.0f);
  for (int i = 0; i < 3; i++) c.camRot.r[i] = {rot.r[i].x, rot.r[i].y, rot.r[i].z};

  ZipToPointLaunchLocal& d = at<ZipToPointLaunchLocal>(c.drv, 0);
  d.CamPoint = {p.x + r.f(-6, 6), p.y + r.f(-6, 6), p.z + r.f(-6, 6)};
  d.CamOffset = r.v(-6, 6);
  d.CamVel[0] = r.v(-30, 30);
  d.CamVel[1] = r.v(-30, 30);
  d.CamWeight = r.chance(30) ? 1e30f : r.f(0, 1);
  static const int32_t modes[] = {-1, 1, 2, 3, 6, 8};
  d.F36c = r.chance(90) ? modes[r.next() % 6] : int32_t(r.next());
  d.F371 = r.chance(50) ? 0 : r.chance(40) ? 1 : r.chance(70) ? 2 : uint8_t(r.next());
  d.F372 = r.chance(50) ? 0 : r.chance(50) ? 1 : r.chance(80) ? 2 : uint8_t(r.next());
  d.F1bc = uint32_t(r.next());
  d.F1c0 = uint32_t(r.next());
  d.Flags3a5 = uint8_t(r.next()), d.Flags3a6 = uint8_t(r.next()), d.Flags3a7 = uint8_t(r.next());
  d.Flags3a8 = uint8_t(r.next()), d.Flags3a9 = uint8_t(r.next()), d.Flags3aa = uint8_t(r.next());
  if (r.chance(50)) d.Flags3a7 &= 0xbf;
  if (r.chance(50)) d.Flags3a9 &= 0x81;
  d.TargetWorld = RandomTransform(r, p, 20.0f);
  d.TargetInv = InverseRigid(d.TargetWorld);
  if (r.chance(5)) d.TargetInv = RandomTransform(r, {}, 5.0f);

  c.flying = r.chance(40);
  c.window0 = r.chance(30);
  c.tt = r.chance(10) ? r.ext() : r.uni(0, 3);
  c.tf = r.chance(10) ? r.ext() : c.tt + r.uni(0, 1.5f);
  c.inState = r.f(0, 0.3f);
  c.entity = r.chance(70);
  c.entityMover = r.chance(50);
  c.moverVel = r.v(-30, 30);
  at<Vec3>(c.mover, 0x600) = r.v(-1, 1);
  c.pivotOff = r.v(-2, 2);
  c.hit = r.chance(40);
  c.hitPos = {p.x + r.f(-3, 3), p.y + r.f(-6, 3), p.z + r.f(-3, 3)};
  c.settleHandle = uint32_t(r.next());
  c.sweepHandle = uint32_t(r.next());
  for (size_t k = 0x80; k < 0x100; k += 4) at<uint32_t>(c.cm, k) = uint32_t(r.next());
  at<Vec3>(c.cm, 0x830) = r.v(-1, 1);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 1 ? std::atoi(argv[1]) : 1000000;
  ts::Checker k{"launch_camera_oracle"};
  Rng r(1);

  for (uint8_t* q = o.ucrt.at(0); q + 8 < o.ucrt.at(o.ucrt.size); ++q)
    if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
  for (auto& [key, slot] : o.ucrt.iat) {
    const std::string name = key.substr(key.find('!') + 1);
    if (name == "IsBadStringPtrA" || name == "GetLastError" || name == "__wine_dbg_get_channel_flags")
      *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_zero);
    if (name == "SetLastError") *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_void);
  }

  const std::pair<uint64_t, const void*> patches[] = {
      {0x29bd7b0, (const void*)&s_resolve},    {0x13a0090, (const void*)&s_flying},
      {0x13a0000, (const void*)&s_window},     {0x29ba760, (const void*)&s_position},
      {0x3673d70, (const void*)&s_inState},    {0x3673d20, (const void*)&s_inPhase},
      {0x28a8970, (const void*)&s_entity},     {0x35357e0, (const void*)&s_entityMover},
      {0x29b9ef0, (const void*)&s_register},   {0xf01f90, (const void*)&s_local12c},
      {0x1061090, (const void*)&s_at},         {0xf7df50, (const void*)&s_forceMode},
      {0xf7c1b0, (const void*)&s_reselect},    {0xf715b0, (const void*)&s_freezeOn},
      {0xf71630, (const void*)&s_freezeOff},   {0xf715c0, (const void*)&s_m6Dir},
      {0xf74520, (const void*)&s_swingVel},    {0xf7c1c0, (const void*)&s_pivotOff},
      {0xf7e5f0, (const void*)&s_pivotPoint},  {0xf7e040, (const void*)&s_pivotRelease},
      {0x1061ad0, (const void*)&s_snap},       {0x105fce0, (const void*)&s_settle},
      {0x2beea10, (const void*)&s_result},     {0x2bf1a40, (const void*)&s_hitPos},
      {0x2bcdee0, (const void*)&s_qInit},      {0x2bd6cd0, (const void*)&s_qMode},
      {0x2bd6bc0, (const void*)&s_qExclude},   {0x2bd6b90, (const void*)&s_qDone},
      {0x2c00900, (const void*)&s_sweep},
  };
  for (const auto& [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.camVt[0x78 / 8] = (const void*)&s_camRot;
  c.camVt[0x80 / 8] = (const void*)&s_camMatrix;
  c.camVt[0x120 / 8] = (const void*)&s_camTarget;
  c.procVt[0xa0 / 8] = (const void*)&s_procA0;
  c.procVt[0xa8 / 8] = (const void*)&s_procA8;
  c.procVt[0xb0 / 8] = (const void*)&s_procB0;
  c.moverVt[0x80 / 8] = (const void*)&s_moverVel;
  at<uint64_t>(c.cm, 0) = uint64_t(c.camVt);
  at<uint64_t>(c.proc, 0) = uint64_t(c.procVt);
  at<uint64_t>(c.mover, 0) = uint64_t(c.moverVt);
  const uint64_t vt = o.exe.base + 0x5464838;  // HeroStateZipToPointLaunchLocal vtable
  need(o.exe.ref<uint64_t>(0x5464838 + 21 * 8) == o.exe.base + 0x13a7290);
  auto enter = o.fn<MSABI void (*)(void*)>(0x13a9650);
  auto update = o.fn<MSABI void (*)(void*, float)>(0x13a7290);
  auto finish = o.fn<MSABI float (*)(void*)>(0x139b110);

  uint64_t nEnter = 0, nFly = 0, nFollow = 0, nReaim = 0, nSweep = 0;
  for (int i = 0; i < n; ++i) {
    RandomCase(r);
    at<uint64_t>(c.drv, 0) = vt;
    at<uint64_t>(c.drv, 0x10) = uint64_t(&c.actorSlot);
    at<uint64_t>(c.drv, 0x128) = uint64_t(c.cache);
    at<uint64_t>(c.cache, 0x108) = uint64_t(c.cm);
    at<uint64_t>(c.cache, 0xf8) = uint64_t(c.mover);
    at<uint64_t>(c.cache, 0xa0) = uint64_t(c.local);
    const bool isEnter = r.chance(30);
    const float dt = r.chance(5) ? r.ext() : r.uni(0.008f, 0.05f);
    Env env;
    ZipToPointLaunchLocal d;
    std::memcpy(&d, c.drv, sizeof d);
    c.log.clear();
    if (isEnter)
      enter(c.drv);
    else
      update(c.drv, dt);
    std::vector<Ev> want;
    want.swap(c.log);
    if (isEnter)
      LaunchCamera_Enter(d, env, env);
    else
      LaunchCamera_Update(d, dt, env, env);
    nEnter += isEnter;
    nFly += !isEnter && c.flying;
    for (const Ev& e : want) {
      nFollow += e.op == 0x1061090 && !isEnter && !c.flying;
      nReaim += e.op == 0x105fce0;
      nSweep += e.op == 0x2c00900;
    }
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, {c.drv, sizeof c.drv}, "driver", i);
    k.eq_bytes({env.cm, sizeof env.cm}, {c.cm, sizeof c.cm}, "camera manager", i);
    k.eq_u32(uint32_t(c.log.size()), uint32_t(want.size()), "call count", i);
    for (size_t j = 0; j < want.size() && j < c.log.size(); j++) {
      k.eq_u32(c.log[j].op, want[j].op, "call", i);
      if (c.log[j].op == want[j].op)
        k.eq_bytes({reinterpret_cast<const uint8_t*>(c.log[j].a.data()), c.log[j].a.size() * 4},
                   {reinterpret_cast<const uint8_t*>(want[j].a.data()), want[j].a.size() * 4}, "call arguments", i);
    }
  }

  struct Probe final : QueryEngine {
    Mat4 HeroMatrix() override { std::abort(); }
    float TimeInPhase() override { return c.inPhase; }
    bool LayerDone() override { std::abort(); }
    bool NearEnd(float) override { std::abort(); }
    bool TargetVelocity(Vec3*) override { std::abort(); }
  } probe;
  c.procVt[0xa0 / 8] = (const void*)&s_procA0;
  for (int i = 0; i < n / 4; ++i) {
    for (size_t o2 = 8; o2 < sizeof c.proc; o2 += 4) at<float>(c.proc, o2) = r.f(0, 3);
    ZipToPointLaunch& p = at<ZipToPointLaunch>(c.proc, 0);
    const uint32_t ids[] = {0, 0x11, 0x22, 0x33, 0x44};
    p.Phase = ids[r.next() % 5];
    p.PhasePlanted = r.chance(80) ? 0x22 : ids[r.next() % 5];
    p.PhaseWindow = r.chance(80) ? 0x33 : ids[r.next() % 5];
    p.F509 = r.chance(50) ? 0 : uint8_t(r.next());
    c.tt = r.f(0, 3);
    c.inPhase = r.f(0, 3);
    const float want = finish(c.proc);
    k.eq_f32(TimeToFinish(p, c.tt, probe), want, "vf+0xa8", i);
  }
  std::fprintf(stderr, "vf20 %llu, vf21 %llu (flying %llu, follow writes %llu), re-aims %llu, floor sweeps %llu\n",
               (unsigned long long)nEnter, (unsigned long long)(n - nEnter), (unsigned long long)nFly,
               (unsigned long long)nFollow, (unsigned long long)nReaim, (unsigned long long)nSweep);
  return k.report();
}
