// Oracle test of the follow camera activation FollowCameraMover vf12 0x999960 -> 0x3344360 (port/camera/
// activate.cpp FollowCameraMover_Activate) on random movers, descs and cameras. The mover's own virtuals (vf 0xd8
// pivot, 0xf8 default pitch, 0xf0 reset, 0xb0 / 0xb8 snap) are a fake vtable logging their calls; the camera handle
// resolve 0x29bd7b0, the camera component reads 0x29838f0 / 0x2983930, the component lookups 0x29bd860 / 0x29bea20
// and the camera system matrix 0x2985240 are stubs answering the case. Compares the mover bytes and the call log.
// Cases the port throws on (the look-at solve) are counted, not run. Needs the game files.
//
//   camera_activate_oracle [cases]
#include <immintrin.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "msm2/camera.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::camera;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  Vec3 dir() {
    for (;;) {
      Vec3 v{uni(-1, 1), uni(-1, 1), uni(-1, 1)};
      const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
      if (l > 0.1f && l <= 1.0f) return {v.x / l, v.y / l, v.z / l};
    }
  }
};

Vec3 Cross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 Unit(const Vec3& v) {
  const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return {v.x / l, v.y / l, v.z / l};
}

// A camera-like matrix looking along fwd (rows side, up, forward), sometimes within a degree of vertical.
Mat4 View(Rng& r) {
  Vec3 fwd = r.dir();
  if (r.chance(20)) {
    const float s = r.chance(50) ? 1.0f : -1.0f;
    fwd = Unit({r.uni(-0.12f, 0.12f), s, r.uni(-0.12f, 0.12f)});
  }
  const Vec3 side = Unit(Cross({0, 1, 0}, fwd)), up = Cross(fwd, side);
  Mat4 m;
  m.r[0] = {side.x, side.y, side.z, 0};
  m.r[1] = {up.x, up.y, up.z, 0};
  m.r[2] = {fwd.x, fwd.y, fwd.z, 0};
  m.r[3] = {r.uni(-500, 500), r.uni(-50, 300), r.uni(-500, 500), 1};
  if (r.chance(2)) (&m.r[r.next() % 3].x)[r.next() % 3] = NAN;
  return m;
}

struct Call {
  int kind;  // 1 pivot, 2 default pitch, 3 reset, 4 snap
  int own;
};

// A camera component: vtable (vf 0x58 matrix), actor at +0x10.
struct FakeCam {
  void** vt;
  uint8_t pad[8];
  uint8_t* actor;
  Mat4 mat;
};

struct Case {
  bool target, actorMat, foundAt80;
  float blend, defaultPitch;
  Vec3 pivot;
  Mat4 systemMat;
  void* found;  // LookCameraMover component of the previous camera's actor
} g_c;

void* g_camVt[16];
alignas(16) FakeCam g_own, g_other, g_target;
alignas(16) uint8_t g_ownActor[0x100], g_otherActor[0x100], g_xform[0x10];
alignas(16) Mat4 g_actorMat;
void* g_mvVt[0x40];
alignas(16) FollowCameraMover g_mv, g_otherMover;
std::vector<Call> g_log;
const void* g_clsLook;

void need(bool ok) {
  if (!ok) std::abort();
}

MSABI const Mat4* s_cam58(FakeCam* self, Mat4* out) {
  *out = self->mat;
  return out;
}
MSABI void* s_resolve(const uint8_t* h) {
  need(h == reinterpret_cast<uint8_t*>(&g_mv) + 0x48);
  return &g_own;
}
MSABI float s_blend(void* cam) {
  need(cam == &g_own);
  return g_c.blend;
}
MSABI void* s_target(void* cam) {
  need(cam == &g_own);
  return g_c.target ? &g_target : nullptr;
}
void* found(const uint8_t* actor, const void* cls) {
  need(cls == g_clsLook && (actor == g_ownActor || actor == g_otherActor));
  return g_c.found;
}
MSABI void* s_find80(const uint8_t* at, const void* cls) { return found(at - 0x80, cls); }
MSABI void* s_find58(const uint8_t* at, const void* cls) { return found(at - 0x58, cls); }
MSABI Mat4* s_system(void*, Mat4* out, int layer, bool alt, bool current) {
  need(layer == 0 && !alt && current);
  *out = g_c.systemMat;
  return out;
}
MSABI Vec3* s_pivot(void* mv, Vec3* out, void* target) {
  need(mv == &g_mv && target == &g_target);
  g_log.push_back({1, 0});
  *out = g_c.pivot;
  return out;
}
MSABI float s_defaultPitch(void* mv) {
  need(mv == &g_mv);
  g_log.push_back({2, 0});
  return g_c.defaultPitch;
}
MSABI void s_reset(void* mv, bool own) {
  need(mv == &g_mv);
  g_log.push_back({3, own ? 1 : 0});
}
MSABI void s_rotation(void* mv) {
  need(mv == &g_mv);
  g_log.push_back({4, 0});
}
MSABI void s_position(void* mv, void* target, float dt, bool snap, bool collide) {
  need(mv == &g_mv && target == (g_c.target ? &g_target : nullptr) && dt == 0.0f && snap && collide);
  g_log.push_back({5, 0});
}
MSABI void s_unexpected() { std::abort(); }

struct PortCalls final : MoverActivateCalls {
  std::vector<Call> log;
  Vec3 pivot() override {
    log.push_back({1, 0});
    return g_c.pivot;
  }
  float defaultPitch() override {
    log.push_back({2, 0});
    return g_c.defaultPitch;
  }
  void reset(bool own) override { log.push_back({3, own ? 1 : 0}); }
  void snap() override {
    log.push_back({4, 0});
    log.push_back({5, 0});
  }
};

uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 300000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_resolve);
  o.exe.patch_jump(0x29838f0, (const void*)&s_blend);
  o.exe.patch_jump(0x2983930, (const void*)&s_target);
  o.exe.patch_jump(0x29bd860, (const void*)&s_find80);
  o.exe.patch_jump(0x29bea20, (const void*)&s_find58);
  o.exe.patch_jump(0x2985240, (const void*)&s_system);
  Mat4& identity = o.exe.ref<Mat4>(0xa019980);
  identity = {};
  identity.r[0].x = identity.r[1].y = identity.r[2].z = identity.r[3].w = 1.0f;
  g_clsLook = o.exe.at(0xc200760);
  for (auto& f : g_camVt) f = (void*)&s_unexpected;
  g_camVt[0x58 / 8] = (void*)&s_cam58;
  for (auto& f : g_mvVt) f = (void*)&s_unexpected;
  g_mvVt[0xd8 / 8] = (void*)&s_pivot;
  g_mvVt[0xf8 / 8] = (void*)&s_defaultPitch;
  g_mvVt[0xf0 / 8] = (void*)&s_reset;
  g_mvVt[0xb0 / 8] = (void*)&s_rotation;
  g_mvVt[0xb8 / 8] = (void*)&s_position;
  const auto activate = o.fn<MSABI void (*)(void*, void*, void*)>(0x999960);

  alignas(16) static uint8_t desc[0x80];
  long failed = 0, thrown = 0, snapped = 0, blended = 0, vertical = 0, copied = 0;
  for (long n = 0; n < cases; n++) {
    Rng r(n);
    for (size_t i = 0; i < sizeof g_mv; i++) reinterpret_cast<uint8_t*>(&g_mv)[i] = uint8_t(r.next());
    FollowCameraMover& mv = g_mv;
    mv.vt = reinterpret_cast<uint64_t>(g_mvVt);
    mv.cam = reinterpret_cast<uint64_t>(g_xform);
    const Mat4 b = View(r);
    mv.basis = r.chance(30) ? Mat3{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}
                            : Mat3{{{b.r[0].x, b.r[0].y, b.r[0].z}, {b.r[1].x, b.r[1].y, b.r[1].z},
                                    {b.r[2].x, b.r[2].y, b.r[2].z}}};
    mv.aim_pt = r.chance(85) ? Vec3{0, 0, 0} : Vec3{r.uni(-500, 500), r.uni(-50, 300), r.uni(-500, 500)};
    mv.aim_dir = r.chance(80) ? Vec3{0, 0, 0} : r.dir();
    if (r.chance(3)) mv.aim_dir.y = NAN;
    mv.pitch_min = r.uni(-1.5f, -0.3f);
    mv.pitch_max = r.uni(0.3f, 1.5f);
    mv.yaw = r.uni(-3, 3);
    mv.pitch = r.uni(-1, 1);
    mv.turn_vx = r.uni(-3, 3);
    mv.turn_vy = r.uni(-3, 3);
    mv.turn_acc = r.uni(0, 900);
    for (size_t i = 0; i < sizeof g_otherMover; i++) reinterpret_cast<uint8_t*>(&g_otherMover)[i] = uint8_t(r.next());
    g_otherMover.turn_vx = r.uni(-3, 3);
    g_otherMover.turn_vy = r.uni(-3, 3);

    static const uint32_t kBits[] = {1, 2, 0x10, 0x20, 0x80, 0x100, 0x800, 0x2000};
    uint32_t flags = 0;
    if (r.chance(30)) {
      flags = 0x2181;
    } else {
      for (uint32_t f : kBits)
        if (r.chance(r.chance(50) ? 15 : 40)) flags |= f;
    }
    const float time = r.chance(40) ? 0.5333f : r.chance(15) ? r.uni(-1e-4f, 1e-4f) : r.uni(0, 1.5f);
    Vec3 look{0, 0, 0};
    if (r.chance(20)) look = {r.uni(-500, 500), r.uni(-50, 300), r.uni(-500, 500)};
    if (r.chance(3)) (&look.x)[r.next() % 3] = NAN;
    std::memset(desc, 0, sizeof desc);
    for (auto& c : desc) c = uint8_t(r.next());
    std::memcpy(desc + 0x48, &look, 12);
    std::memcpy(desc + 0x54, &time, 4);
    std::memcpy(desc + 0x70, &flags, 4);

    const bool prev = r.chance(85), prevOwn = r.chance(50);
    FakeCam* prevCam = prev ? (prevOwn ? &g_own : &g_other) : nullptr;
    g_own = {g_camVt, {}, g_ownActor, View(r)};
    g_other = {g_camVt, {}, g_otherActor, View(r)};
    g_target = {g_camVt, {}, g_ownActor, View(r)};
    g_c.target = r.chance(85);
    g_c.blend = r.chance(50) ? 0.0f : r.chance(5) ? NAN : r.uni(0, 2);
    g_c.defaultPitch = r.uni(-30, 30);
    g_c.pivot = {r.uni(-500, 500), r.uni(-50, 300), r.uni(-500, 500)};
    g_c.systemMat = View(r);
    const int pm = int(r.next() % 3);
    g_c.found = pm == 0 ? nullptr : pm == 1 ? (void*)&g_mv : (void*)&g_otherMover;
    for (uint8_t* a : {g_ownActor, g_otherActor}) {
      const uint16_t count = r.chance(50) ? 1 : 0;
      std::memcpy(a + 0x88, &count, 2);
    }
    g_actorMat = View(r);
    const Mat4* actorPtr = r.chance(80) ? &g_actorMat : nullptr;
    std::memcpy(g_xform, &actorPtr, 8);

    MoverActivateGame g{};
    g.flags = flags;
    g.time = time;
    g.look = look;
    g.blend = g_c.blend;
    g.prev = prev;
    g.prev_own = prevCam == &g_own;
    if (prev) g.prev_mat = prevCam->mat;
    g.prev_mover = !prev ? nullptr : static_cast<const FollowCameraMover*>(g_c.found);
    g.system_mat = g_c.systemMat;
    g.target = g_c.target;
    g.target_mat = g_target.mat;
    g.actor_mat = actorPtr ? *actorPtr : identity;

    FollowCameraMover pmv = mv;
    PortCalls pc;
    if (g.prev_mover == &g_mv) g.prev_mover = &pmv;
    try {
      FollowCameraMover_Activate(pmv, g, pc);
    } catch (const std::runtime_error&) {
      thrown++;
      continue;
    }
    g_log.clear();
    activate(&g_mv, prevCam, desc);

    bool ok = !std::memcmp(&g_mv, &pmv, sizeof g_mv) && g_log.size() == pc.log.size();
    for (size_t i = 0; ok && i < g_log.size(); i++) ok = g_log[i].kind == pc.log[i].kind && g_log[i].own == pc.log[i].own;
    const float fy = ((flags & 1) ? g.system_mat : g.prev_mat).r[2].y;
    snapped += pc.log.size() && pc.log.back().kind == 5;
    blended += !(pc.log.size() && pc.log.back().kind == 5);
    vertical += prev && !(flags & 2) && std::fabs(fy) > 0.995f;
    copied += g.prev_mover != nullptr;
    if (!ok && failed++ < 10) {
      std::printf("case %ld: flags %x time %08x blend %08x prev %d own %d target %d found %d log exe %zu port %zu\n", n,
                  flags, bits(time), bits(g.blend), prev, g.prev_own, g.target, pm, g_log.size(), pc.log.size());
      for (size_t i = 0; i < sizeof g_mv; i += 4) {
        uint32_t a, c;
        std::memcpy(&a, reinterpret_cast<uint8_t*>(&g_mv) + i, 4);
        std::memcpy(&c, reinterpret_cast<uint8_t*>(&pmv) + i, 4);
        if (a != c) std::printf("  mv +%zx exe %08x port %08x\n", i, a, c);
      }
    }
  }
  std::printf("%ld cases, %ld failed, %ld look-at solves skipped; %ld snapped, %ld blending in, %ld near vertical, "
              "%ld with a previous mover\n",
              cases, failed, thrown, snapped, blended, vertical, copied);
  return failed ? 1 : 0;
}
