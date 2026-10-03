// Oracle test of the jump-family camera callback (port/state/jump_camera.cpp): the original vf43 0x12ec730 (with
// vf44 0x12ec760 through the HeroStateJumpLocal vtable, 0x105cee0, SpringStep, 0x31137f0, MoveTowards and the
// frustum test 0x2c6e280) from Spider-Man2.exe against the port, on random drivers, landing predictions, movers,
// camera targets and view frustums. Patched: 0x378800 (hero position), 0x119f3f0 (processor), 0x1061090 (kept
// arguments), 0x28a8970 / 0x29bd860 / 0x29bea20 (camera entity and its view component); the camera manager's
// vf36 and vf 0x58 are a fake vtable. Compares the driver, the 0x1061090 calls and globals 0xb247100.
// Needs the game files.
// Also retains controlled charged-jump callback chains at captured/authored dt and multi-metre mover steps.
// Usage: state_jump_camera_oracle [random cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/camera_target.h"
#include "msm2/jump_camera.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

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
  // uni(a, b), sometimes a special value.
  float f(float a, float b) { return chance(3) ? ext() : uni(a, b); }
};

struct At {
  const void* cm;
  uint64_t slot;
  Vec3 p;
  uint32_t flags;
};

struct Ctx {
  const void* camVt[0x40] = {};
  alignas(16) uint8_t drv[0x3c0] = {}, cache[0x200] = {}, cm[0x1430] = {}, mover[0x780] = {}, proc[0x4e8] = {};
  alignas(16) uint8_t actor[0x10] = {}, bounds[0x80] = {}, ent[0x100] = {}, comp[0x60] = {}, view[0x2e0 + 0x60] = {};
  uint32_t handle = 0;
  Mat4 tgt{};
  alignas(16) Vec3 pos{};
  bool entityLive = false;
  std::vector<At> ats;
} c;

void need(bool ok) {
  if (!ok) std::abort();
}
template <class T> T& at(uint8_t* b, size_t o) { return *reinterpret_cast<T*>(b + o); }

MSABI Mat4* s_vf36(void* cm, Mat4* out, uint8_t flag) {
  need(cm == c.cm && flag == 0);
  *out = c.tgt;
  return out;
}
MSABI uint32_t* s_camHandle(void* cm) {
  need(cm == c.cm);
  return &c.handle;
}
MSABI void* s_entity(const uint32_t* h) {
  need(h == &c.handle);
  return c.entityLive ? c.ent : nullptr;
}
MSABI void* s_find(void* where, void*) {
  need(where == c.ent + 0x80 || where == c.ent + 0x58);
  return c.comp;
}
MSABI const Vec3* s_position(void* actor) {
  need(actor == c.actor);
  return &c.pos;
}
MSABI void* s_proc(void* drv) {
  need(drv == c.drv);
  return c.proc;
}
MSABI void s_at(const void* cm, uint64_t slot, const float* p, uint32_t flags) {
  c.ats.push_back({cm, slot, {p[0], p[1], p[2]}, flags});
}
MSABI uint64_t s_zero() { return 0; }
MSABI void s_void() {}

struct Env final : JumpCameraEnv {
  Vec3 carry{};
  std::vector<At> ats;
  Mat4 CameraTarget() override { return c.tgt; }
  Vec3 CameraTargetOffset() override {
    return camera::HeroCameraTarget_Offset(at<camera::HeroCameraTarget>(c.cm, 0x80), c.tgt);
  }
  float CameraHeight() override { return at<float>(c.cm, 0x3e4); }
  void CameraAt(const Vec3& p) override { ats.push_back({c.cm, 0, p, 0x19}); }
  Vec3 Position() override { return c.pos; }
  const ActorBounds* Bounds() override { return at<const ActorBounds*>(c.actor, 0); }
  const ViewPlanes* View() override {
    return c.entityLive && at<void*>(c.comp, 0x50) ? reinterpret_cast<const ViewPlanes*>(c.view + 0x2e0) : nullptr;
  }
  Vec3& Carry() override { return carry; }
};

Mat4 RandomTransform(Rng& r, const Vec3& near) {
  const float yaw = r.uni(-3.2f, 3.2f), pitch = r.uni(-0.6f, 0.6f);
  const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
  Mat4 m{};
  m.r[0] = {cy, 0.0f, -sy, 0.0f};
  m.r[1] = {sy * sp, cp, cy * sp, 0.0f};
  m.r[2] = {sy * cp, -sp, cy * cp, 0.0f};
  m.r[3] = {near.x + r.f(-6, 6), near.y + r.f(-6, 6), near.z + r.f(-6, 6), 1.0f};
  if (r.chance(5)) {
    float* w = &m.r[0].x;
    for (int i = 0; i < 16; i++)
      if (r.chance(20)) w[i] = r.ext();
  }
  return m;
}

// Fills the fake objects; returns dt.
float RandomCase(Rng& r) {
  for (auto* b : {c.drv + 8, c.mover, c.proc}) {
    const size_t n = b == c.mover ? sizeof c.mover : b == c.proc ? sizeof c.proc : sizeof c.drv - 8;
    for (size_t k = 0; k < n; k += 4) at<float>(b, k) = r.uni(-50, 50);
  }
  for (size_t k = 0x80; k < 0x18c; k += 4) at<float>(c.cm, k) = r.uni(-5, 5);
  c.pos = {r.f(-500, 500), r.f(0, 300), r.f(-500, 500)};
  const Vec3& p = c.pos;
  c.tgt = RandomTransform(r, p);

  FallDriver& s = at<FallDriver>(c.drv, 0);
  s.f1c0 = {p.x + r.f(-4, 4), p.y + r.f(-4, 4), p.z + r.f(-4, 4)};
  s.f1fc = {r.chance(30) ? 0.0f : r.f(-4, 1), r.chance(30) ? 0.0f : r.f(-10, 10), r.chance(30) ? 0.0f : r.f(-10, 10)};
  s.camMatrix = RandomTransform(r, p);
  s.camMatrixOn = r.chance(70) ? 0 : uint8_t(r.next());
  s.vy = r.f(-30, 30);
  s.gravity = r.chance(5) ? r.ext() : r.uni(-40, -5);
  s.startY = p.y + r.f(-6, 6);
  s.f368 = r.chance(50) ? 1 : r.chance(80) ? 0 : uint8_t(r.next());
  s.f372 = r.chance(60) ? 0 : uint8_t(r.next());

  auto& land = at<predict::TrajectoryResult>(c.proc, 0x108);
  land.land = {p.x + r.f(-20, 20), p.y + r.f(-30, 8), p.z + r.f(-20, 20)};
  land.step = r.chance(80) ? 0.1875f : r.f(0, 1);
  land.floorUp = r.chance(30) ? -1e30f : p.y + r.f(-30, 8);
  land.floorT = r.chance(30) ? 1000.0f : r.f(0, 3);
  land.ceilUp = r.chance(40) ? 1e30f : p.y + r.f(-5, 50);
  land.ceilT = r.f(0, 3);
  land.ceilGap = r.chance(40) ? 1e30f : r.f(-1, 10);
  land.ceilGapT = r.chance(40) ? 1000.0f : r.f(0, 3);
  land.timeToLand = r.chance(20) ? 1000.0f : r.f(0, 3);
  land.hit = r.chance(50) ? 0 : uint8_t(r.next());

  mover::MoverStandard& m = at<mover::MoverStandard>(c.mover, 0);
  m.capsule.highHeight = r.chance(70) ? 1.3f : r.f(0, 3);
  m.capsule.radius = r.chance(70) ? 0.4f : r.f(0, 1);
  m.actorDelta = {r.f(-0.5f, 0.5f), r.f(-0.5f, 0.5f), r.f(-0.5f, 0.5f)};
  m.pub178 = r.chance(50) ? Vec3{} : Vec3{r.f(-0.2f, 0.2f), r.f(-0.2f, 0.2f), r.f(-0.2f, 0.2f)};
  m.pubPointB.y = p.y + r.f(-8, 4);
  m.pubPointC.y = p.y + r.f(-8, 40);
  m.pubValidB = r.chance(50) ? 0 : uint8_t(r.next());
  m.heightGround = r.chance(20) ? 9999999.0f : r.f(-3, 30);

  at<Vec3>(c.cm, 0x130) = r.chance(40) ? Vec3{} : Vec3{r.f(-1, 1), r.f(-1, 2), r.f(-1, 1)};
  c.cm[0x149] = r.chance(50) ? 0 : uint8_t(r.next());
  at<float>(c.cm, 0x3e4) = r.f(-1, 3);

  at<void*>(c.actor, 0) = r.chance(80) ? c.bounds : nullptr;
  at<Mat4>(c.bounds, 0) = RandomTransform(r, p);
  at<Vec3>(c.bounds, 0x40) = {r.f(-0.3f, 0.3f), r.f(0, 1.2f), r.f(-0.3f, 0.3f)};
  c.entityLive = r.chance(85);
  at<uint16_t>(c.ent, 0x88) = r.chance(50) ? 0 : uint16_t(r.next());
  at<void*>(c.comp, 0x50) = r.chance(90) ? c.view : nullptr;
  const Mat4 cam = RandomTransform(r, p);
  const Vec3 eye{cam.r[3].x, cam.r[3].y, cam.r[3].z};
  for (int i = 0; i < 6; i++) {
    Vec3 n{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    const float l = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    if (l > 1e-3f) n = {n.x / l, n.y / l, n.z / l};
    const float d = -(n.x * eye.x + n.y * eye.y + n.z * eye.z) + (r.chance(85) ? r.uni(0, 30) : r.f(-10, 10));
    at<Vec4>(c.view, 0x2e0 + 16 * i) = {n.x, n.y, n.z, d};
  }
  return r.chance(10) ? r.f(0, 0.1f) : r.uni(0.008f, 0.05f);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 1 ? std::atoi(argv[1]) : 1000000;
  ts::Checker k{"state_jump_camera_oracle"};
  Rng r(1);

  // ucrtbase's math error path (special values) traces on its msvcrt debug channel: channel off (flags 0xff ->
  // 0, as camera_target_oracle), and the imports it still reaches stubbed.
  for (uint8_t* q = o.ucrt.at(0); q + 8 < o.ucrt.at(o.ucrt.size); ++q)
    if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
  for (auto& [key, slot] : o.ucrt.iat) {
    const std::string name = key.substr(key.find('!') + 1);
    if (name == "IsBadStringPtrA" || name == "GetLastError" || name == "__wine_dbg_get_channel_flags")
      *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_zero);
    if (name == "SetLastError") *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_void);
  }

  o.exe.patch_jump(0x378800, (const void*)&s_position);
  o.exe.patch_jump(0x119f3f0, (const void*)&s_proc);
  o.exe.patch_jump(0x1061090, (const void*)&s_at);
  o.exe.patch_jump(0x28a8970, (const void*)&s_entity);
  o.exe.patch_jump(0x29bd860, (const void*)&s_find);
  o.exe.patch_jump(0x29bea20, (const void*)&s_find);
  c.camVt[0x120 / 8] = (const void*)&s_vf36;
  c.camVt[0x58 / 8] = (const void*)&s_camHandle;
  at<uint64_t>(c.cm, 0) = uint64_t(c.camVt);
  at<uint64_t>(c.drv, 0) = o.exe.base + 0x5446e00;  // HeroStateJumpLocal vtable
  need(at<uint64_t>(reinterpret_cast<uint8_t*>(o.exe.base), 0x5446e00 + 0x160) == o.exe.base + 0x12ec760);
  auto cb = o.fn<MSABI void (*)(void*, float)>(0x12ec730);
  uint8_t* globals = &o.exe.ref<uint8_t>(0xb247100);

  uint64_t nBranchA = 0, nToB = 0, nHidden = 0, nB = 0;
  auto check = [&](float dt, int i) {
    at<uint64_t>(c.drv, 0x10) = uint64_t(c.actor);
    at<uint64_t>(c.drv, 0x128) = uint64_t(c.cache);
    at<uint64_t>(c.cache, 0x108) = uint64_t(c.cm);
    at<uint64_t>(c.cache, 0xf8) = uint64_t(c.mover);
    Env env;
    std::memcpy(&env.carry, globals, sizeof env.carry);
    FallDriver s;
    std::memcpy(&s, c.drv, sizeof s);
    const bool a = !s.f368;
    c.ats.clear();
    cb(c.drv, dt);
    JumpCamera_Callback(s, at<predict::TrajectoryResult>(c.proc, 0x108), at<mover::MoverStandard>(c.mover, 0), dt,
                        env);
    nBranchA += a;
    nToB += a && s.f368;
    nB += !a;
    nHidden += a && env.View() != nullptr;
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&s), sizeof s}, {c.drv, sizeof c.drv}, "driver", i);
    k.eq_u32(uint32_t(c.ats.size()), uint32_t(env.ats.size()), "0x1061090 calls", i);
    for (size_t j = 0; j < c.ats.size() && j < env.ats.size(); j++) {
      k.eq_u32(uint32_t(c.ats[j].cm == c.cm && c.ats[j].slot == 0), 1, "0x1061090 manager and slot", i);
      k.eq_u32(c.ats[j].flags, env.ats[j].flags, "0x1061090 flags", i);
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&env.ats[j].p), 12},
                 {reinterpret_cast<const uint8_t*>(&c.ats[j].p), 12}, "0x1061090 point", i);
    }
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&env.carry), 12}, {globals, 12}, "globals 0xb247100", i);
  };
  for (int i = 0; i < n; ++i) {
    const float dt = RandomCase(r);
    for (int g = 0; g < 12; g += 4) at<float>(globals, g) = r.uni(-5, 5);
    check(dt, i);
  }

  // Controlled input chains, not recorded state: phase1-device-1004 launch vy58.2468 and authored dt;
  // abilities_ground native next-step dt0.025936/0.023781. Native callback output feeds the next target.
  const float times[] = {1.0f / 30.0f, 0.015625f, 0.03125f, 0.025936f, 0.023781f, 0.05f};
  int chargedFrames = 0;
  float maxMove = 0.0f;
  for (float dt : times) {
    for (uint8_t firstDirect : {uint8_t(0), uint8_t(1)}) {
      for (float planarSpeed : {0.0f, 7.5f}) {
        std::memset(c.drv + 8, 0, sizeof c.drv - 8);
        std::memset(c.mover, 0, sizeof c.mover);
        std::memset(c.proc, 0, sizeof c.proc);
        std::memset(c.cm + 0x80, 0, sizeof c.cm - 0x80);
        std::memset(globals, 0, 12);
        c.pos = {0.0f, 30.6821f, 0.0f};
        c.tgt = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, c.pos.y, 0, 1}}};
        auto& s = at<FallDriver>(c.drv, 0);
        s.f368 = 1;
        s.f372 = firstDirect;
        s.f1c0 = c.pos;
        s.startY = c.pos.y;
        s.gravity = 34.6020699f;  // Native Peter OnEnter stores positive downward acceleration.
        s.vy = 58.2468f;
        auto& land = at<predict::TrajectoryResult>(c.proc, 0x108);
        land.step = 0.1875f;
        land.floorUp = -1e30f;
        land.ceilUp = land.ceilGap = 1e30f;
        land.ceilGapT = land.floorT = land.ceilT = land.timeToLand = 1000.0f;
        auto& m = at<mover::MoverStandard>(c.mover, 0);
        m.capsule.highHeight = 1.3f;
        m.capsule.radius = 0.4f;
        m.pubPointC.y = 1e30f;
        at<float>(c.cm, 0x3e4) = 1.3f;
        for (int frame = 0; frame < 64; ++frame) {
          m.actorDelta = {planarSpeed * dt, s.vy * dt, -planarSpeed * dt};
          c.pos = {c.pos.x + m.actorDelta.x, c.pos.y + m.actorDelta.y, c.pos.z + m.actorDelta.z};
          m.heightGround = c.pos.y - s.startY;
          maxMove = std::fmax(maxMove, std::fabs(m.actorDelta.y));
          const int i = n + chargedFrames++;
          check(dt, i);
          k.eq_u32(uint32_t(c.ats.size()), 1, "charged target count", i);
          if (c.ats.size() == 1) {
            const Vec3 p = c.ats[0].p;
            c.tgt.r[3] = {p.x, p.y, p.z, 1.0f};
          }
          s.vy -= s.gravity * dt;
        }
      }
    }
  }
  std::fprintf(stderr, "controlled charge chains: %d frames, max vertical mover step %.9g m\n", chargedFrames,
               maxMove);
  std::fprintf(stderr, "0x12ec730: %llu entered without +0x368 (%llu with a view, %llu then set it), %llu with it\n",
               (unsigned long long)nBranchA, (unsigned long long)nHidden, (unsigned long long)nToB,
               (unsigned long long)nB);
  return k.report();
}
