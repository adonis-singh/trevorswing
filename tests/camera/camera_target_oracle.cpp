// Oracle test of port/camera/hero_target.cpp: runs the original HeroCameraManager target update 0x1064220 (with
// 0x1064e60, 0x1063c60, 0x105d2e0 and their math: ProfileStep, ExpLerpVec, RotateVector, EngineCos,
// QuatToAxisAngle, SpringStep, QuatFromAxisAngle) and the source setter 0x1061090 from Spider-Man2.exe (mapped at
// 0x140000000, CRT imports bound to Wine's ucrtbase.dll), and the port on the same random states. Patched: the
// surface calls 0x35139d0 / 0x3533c10 / 0x35137d0 / 0x35136a0 / 0x3513610, the handle lookups 0x29bd7b0 (target
// component, joint), the joint transform 0x35c35a0, 0x28a8970 and the component lookups of 0x1061090, the blender
// snap 0x3334000; the manager's vf 0x120 and the cache +0xa8 object's vf 0x60 are fake vtables. Compared: the
// whole manager (0x1430 bytes), the target component and the snaps. Needs the game files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../math/pe.h"
#include "msm2/camera_target.h"

using namespace msm2;
using namespace msm2::camera;

#define MSABI __attribute__((ms_abi))

namespace {

const char* EXE = "/Games/MSM2/Spider-Man2.exe";
const char* UCRT = "/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll";

pe::Image g_exe, g_ucrt;
uint64_t RVA(uint64_t rva) { return g_exe.base + rva; }

MSABI uint64_t stub_zero() { return 0; }
MSABI void stub_void() {}
thread_local uint8_t t_thread_data[4096];
MSABI void* stub_tlsget(uint32_t) { return t_thread_data; }
MSABI void* w_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MSABI void* w_memmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }

void patch_call(uint64_t site, void* target) {
  static uint8_t* page = nullptr;
  static int used = 0;
  if (!page) {
    page = (uint8_t*)mmap((void*)(g_exe.base - 0x10000), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC,
                          MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (page != (uint8_t*)(g_exe.base - 0x10000)) {
      std::perror("trampoline mmap");
      std::abort();
    }
  }
  uint8_t* t = page + used;
  used += 16;
  t[0] = 0x48, t[1] = 0xb8;
  std::memcpy(t + 2, &target, 8);
  t[10] = 0xff, t[11] = 0xe0;
  uint8_t* s = (uint8_t*)RVA(site);
  if (s[0] != 0xe8) {
    std::fprintf(stderr, "no call at %llx\n", (unsigned long long)site);
    std::abort();
  }
  int32_t rel = int32_t((uint64_t)t - (uint64_t)(s + 5));
  std::memcpy(s + 1, &rel, 4);
}

void load_images() {
  std::string home = getenv("HOME");
  g_ucrt = pe::map(home + UCRT);
  pe::bind_imports(g_ucrt, [](const std::string&, const std::string& n) -> uint64_t {
    if (n == "GetLastError" || n == "__wine_dbg_get_channel_flags" || n == "IsBadStringPtrA")
      return (uint64_t)&stub_zero;
    if (n == "SetLastError") return (uint64_t)&stub_void;
    if (n == "TlsGetValue") return (uint64_t)&stub_tlsget;
    return 0;
  });
  for (uint8_t* q = (uint8_t*)g_ucrt.base; q + 8 < (uint8_t*)(g_ucrt.base + g_ucrt.size); ++q)
    if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
  g_exe = pe::map(home + EXE);
  pe::bind_imports(g_exe, [](const std::string& dll, const std::string& n) -> uint64_t {
    if (dll == "vcruntime140.dll") {
      if (n == "memset") return (uint64_t)&w_memset;
      if (n == "memcpy" || n == "memmove") return (uint64_t)&w_memmove;
      return 0;
    }
    if (dll.rfind("api-ms-win-crt-", 0) == 0 || dll == "ucrtbase.dll") {
      auto it = g_ucrt.exports.find(n);
      return it == g_ucrt.exports.end() ? 0 : it->second;
    }
    return 0;
  });
  *(int*)RVA(0xaabb8b0) = 6;
}

alignas(16) uint8_t g_teb[0x2000];
void thread_setup() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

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
  // Mostly ordinary values, with zeros, signed zeros, exact small integers, denormals and NaN mixed in.
  float f(float scale) {
    switch (next() % 50) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, (uint32_t)(next() & 0x807fffff));
      case 3: return (float)(int)(next() % 7) - 3.0f;
      case 4: return __builtin_nanf("");
      default: return uni(-scale, scale);
    }
  }
  float pos(float scale) { return chance(4) ? f(scale) : uni(0.0f, scale); }
  Vec3 v(float scale) { return {f(scale), f(scale), f(scale)}; }
  Vec3 small(float scale) { return chance(40) ? Vec3{} : v(scale); }
  Quat unitq() {
    Quat q{uni(-1, 1), uni(-1, 1), uni(-1, 1), uni(-1, 1)};
    const float l = __builtin_sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (l > 1e-3f) q = {q.x / l, q.y / l, q.z / l, q.w / l};
    return q;
  }
};

Mat4 randomTransform(Rng& r) {
  Mat4 m;
  if (r.chance(5)) {
    for (auto& row : m.r) row = {r.f(2.0f), r.f(2.0f), r.f(2.0f), r.f(2.0f)};
    return m;
  }
  m = QuatToMat4(r.unitq());
  m.r[3] = {r.uni(-500, 500), r.uni(-50, 300), r.uni(-500, 500), 1.0f};
  return m;
}

template <class T> T& at(uint8_t* b, size_t o) { return *reinterpret_cast<T*>(b + o); }

// The fake game objects.
alignas(16) uint8_t g_cm[0x1430], g_comp[0x100], g_cache[0x200], g_mover[0x780], g_obj68[0x60], g_flagObj[0x10],
    g_entity[0x100], g_blender[0x10], g_joint[0x10];
void* g_cmVt[0x40];
void* g_flagVt[0x20];
alignas(16) Mat4 g_actor;
const Mat4* g_actorPtr;
uint8_t g_riderPlat, g_camPlat;
bool g_jointLive, g_entityLive, g_blenderLive;
uint8_t g_flag800;
Quat g_surfRot;
Vec3 g_surfVel;
uint32_t g_surfId;
Mat4 g_riderXf, g_camXf, g_jointXf;
int g_snaps, g_badCalls;

Vec3 apply(const Mat4& m, const Vec3& p) {
  return {(p.x * m.r[0].x + p.y * m.r[1].x) + (p.z * m.r[2].x + m.r[3].x),
          (p.x * m.r[0].y + p.y * m.r[1].y) + (p.z * m.r[2].y + m.r[3].y),
          (p.x * m.r[0].z + p.y * m.r[1].z) + (p.z * m.r[2].z + m.r[3].z)};
}
Mat4 jointOf(const Mat4& m) { return Mul(m, g_jointXf); }

MSABI void* o_riderPlat(void*) { return &g_riderPlat; }
MSABI float* o_riderPoint(void* plat, float* out, const float* p) {
  if (plat != &g_riderPlat) g_badCalls++;
  const Vec3 v = apply(g_riderXf, {p[0], p[1], p[2]});
  std::memcpy(out, &v, 12);
  return out;
}
MSABI float* o_camPoint(void* plat, float* out, const float* p) {
  if (plat != &g_camPlat) g_badCalls++;
  const Vec3 v = apply(g_camXf, {p[0], p[1], p[2]});
  std::memcpy(out, &v, 12);
  return out;
}
MSABI float* o_surfRot(void* mover, float* out) {
  if (mover != g_mover) g_badCalls++;
  std::memcpy(out, &g_surfRot, 16);
  return out;
}
MSABI float* o_surfVel(void* mover, float* out) {
  if (mover != g_mover) g_badCalls++;
  std::memcpy(out, &g_surfVel, 12);
  return out;
}
MSABI uint32_t* o_surfId(void* mover, uint32_t* out) {
  if (mover != g_mover) g_badCalls++;
  *out = g_surfId;
  return out;
}
MSABI void* o_comp(const uint32_t* h) {
  if (h != (const uint32_t*)(g_cm + 0x1bc)) g_badCalls++;
  return g_comp;
}
MSABI void* o_jointHandle(const uint32_t* h) {
  if (h != (const uint32_t*)(g_cm + 0x12b0)) g_badCalls++;
  return g_jointLive ? g_joint : nullptr;
}
MSABI float* o_joint(void* j, float* out, const float* in) {
  if (j != g_joint) g_badCalls++;
  Mat4 m;
  std::memcpy(&m, in, 64);
  m = jointOf(m);
  std::memcpy(out, &m, 64);
  return out;
}
// HeroCameraManager vf 0x120 0x1059a40 with flag 0: the target component's matrix (vf 0x58).
MSABI float* o_vf120(void* cm, float* out, uint8_t flag) {
  if (cm != g_cm || flag != 0) g_badCalls++;
  std::memcpy(out, g_comp + 0x78, 64);
  return out;
}
MSABI uint8_t o_flag(void* obj, uint32_t mask) {
  if (obj != g_flagObj || mask != 0x800) g_badCalls++;
  return g_flag800;
}
MSABI void* o_entity(const uint32_t* h) {
  if (h != (const uint32_t*)(g_cm + 0x1a8)) g_badCalls++;
  return g_entityLive ? g_entity : nullptr;
}
MSABI void* o_find(void*, void*) { return g_blenderLive ? g_blender : nullptr; }
MSABI void o_snap(void* b, uint8_t vel) {
  if (b != g_blender || vel != 0) g_badCalls++;
  g_snaps++;
}

struct World final : CameraTargetWorld {
  int snaps = 0;
  Vec3 riderPoint(const Vec3& p) override { return apply(g_riderXf, p); }
  Vec3 cameraSurfacePoint(const Vec3& p) override { return at<void*>(g_cache, 0x100) ? apply(g_camXf, p) : p; }
  bool joint(Mat4& m) override {
    if (!g_jointLive) return false;
    m = jointOf(m);
    return true;
  }
  void blenderSnap() override { snaps += g_entityLive && g_blenderLive; }
};

const Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

void randomSource(Rng& r, CameraTargetSource& s) {
  s.mode = r.chance(5) ? (int32_t)r.next() % 9 - 1 : (int32_t)(r.next() % 6);
  s.release = (int32_t)(r.next() % 6);
  s.out = r.v(100.0f);
  s.a = r.v(100.0f);
  s.mode_b = r.chance(60) ? 5 : (int32_t)(r.next() % 7);
  s.b_kind = (int32_t)(r.next() % 4);
  s.b_kind_req = r.chance(50) ? 0 : (int32_t)(r.next() % 4);
  s.b = r.v(100.0f);
  s.b_off = r.small(3.0f);
  s.duration = r.chance(30) ? 0.0f : r.chance(5) ? r.f(1.0f) : r.uni(0.0f, 1.0f);
  s.time = r.chance(30) ? s.duration : r.chance(20) ? 0.0f : r.f(1.0f);
  s.duration_req = r.chance(50) ? -1.0f : r.pos(1.0f);
  s.flags = (uint8_t)r.next();
  s.flags2 = (uint8_t)r.next();
}

// Random manager, mover, target component and engine answers; the port's state and inputs from the same bytes.
void randomCase(Rng& r, HeroCameraTarget& t, HeroCameraTargetYaw& y, CameraTargetManual& c, CameraTargetInputs& in) {
  for (auto* buf : {g_cm, g_comp, g_mover})
    for (size_t k = 0; k < (buf == g_cm ? sizeof g_cm : buf == g_comp ? sizeof g_comp : sizeof g_mover); k++)
      buf[k] = (uint8_t)r.next();
  for (auto& b : g_obj68) b = (uint8_t)r.next();
  for (auto& b : g_entity) b = (uint8_t)r.next();

  HeroCameraTarget& ct = at<HeroCameraTarget>(g_cm, 0x80);
  randomSource(r, ct.src);
  if (r.chance(60)) {
    ct.prev = ct.src;
    if (r.chance(30)) ct.prev.out = r.v(100.0f);
  } else {
    randomSource(r, ct.prev);
  }
  ct.off = r.small(1.0f);
  ct.off_to = r.small(1.0f);
  if (r.chance(10)) ct.off = {r.uni(-2e-4f, 2e-4f), r.uni(-2e-4f, 2e-4f), r.uni(-2e-4f, 2e-4f)};
  ct.off_platform = r.chance(50) ? (uint8_t)r.next() : 0;
  ct.off_local = r.chance(50) ? (uint8_t)r.next() : 0;
  ct.vel_ovr = r.v(10.0f);
  ct.vel_ovr_on = r.chance(20) ? (uint8_t)r.next() : 0;
  ct.push = r.chance(50) ? Vec3{} : r.v(5.0f);
  ct.from = r.v(100.0f);
  ct.w = r.chance(20) ? 1.0f : r.f(1.0f);
  ct.delay = r.chance(50) ? 0.0f : r.f(0.5f);
  ct.w_vmax = r.pos(5.0f);
  ct.w_acc = r.pos(20.0f);
  ct.w_dec = r.pos(20.0f);
  ct.w_vel = r.f(3.0f);
  at<float>(g_cm, 0x2f0) = r.chance(30) ? 0.0f : r.f(4.0f);
  at<float>(g_cm, 0x2f4) = r.f(3.0f);
  g_cm[0x2f8] = r.chance(50) ? 0 : (uint8_t)r.next();
  for (size_t o : {0x1300, 0x1301, 0x1304, 0x1306}) g_cm[o] = r.chance(75) ? 0 : (uint8_t)r.next();
  at<Vec3>(g_cm, 0x384) = r.v(2.0f);
  at<float>(g_cm, 0x3e4) = r.f(3.0f);
  at<Vec3>(g_cm, 0x1f0) = r.v(100.0f);
  at<Vec3>(g_cm, 0x12e4) = r.v(10.0f);
  at<Quat>(g_cm, 0x12f0) = r.unitq();

  at<void*>(g_cm, 0) = g_cmVt;
  g_actor = randomTransform(r);
  g_actorPtr = r.chance(10) ? nullptr : &g_actor;
  at<const void*>(g_cm, 0x10) = &g_actorPtr;
  at<void*>(g_cm, 0x68) = g_obj68;
  at<void*>(g_cm, 0x78) = g_cache;
  at<void*>(g_cache, 0xf8) = g_mover;
  at<void*>(g_cache, 0xa8) = r.chance(70) ? g_flagObj : nullptr;
  at<void*>(g_cache, 0x100) = r.chance(50) ? &g_camPlat : nullptr;
  at<void*>(g_flagObj, 0) = g_flagVt;
  g_flag800 = r.chance(50) ? 0 : (uint8_t)r.next();

  at<Vec3>(g_mover, 0x6a0) = r.v(100.0f);
  at<float>(g_mover, 0x440) = r.chance(10) ? 9999999.0f : r.f(10.0f);
  at<float>(g_mover, 0x448) = r.chance(10) ? 9999999.0f : r.f(10.0f);
  g_mover[0x460] = r.chance(50) ? 0 : (uint8_t)r.next();
  at<float>(g_mover, 0x398) = r.f(100.0f);
  at<float>(g_mover, 0x6dc) = r.f(2.0f);
  g_mover[0x1a8] = r.chance(50) ? 0 : (uint8_t)r.next();
  at<Vec3>(g_mover, 0x16c) = Norm(r.v(1.0f));
  {
    const float a = r.chance(30) ? 0.0f : r.f(0.3f);
    const Vec3 ax = r.chance(50) ? Vec3{0, 1, 0} : r.v(1.0f);
    at<Quat>(g_mover, 0x72c) = r.chance(10) ? r.unitq() : AxisAngle(ax, a);
  }
  g_surfRot = r.chance(30) ? Quat{0, 0, 0, 1} : r.unitq();
  g_surfVel = r.small(10.0f);
  g_surfId = (uint32_t)r.next();
  g_riderXf = randomTransform(r);
  g_camXf = randomTransform(r);
  g_jointXf = randomTransform(r);
  g_jointLive = r.chance(50);
  g_entityLive = r.chance(70);
  g_blenderLive = r.chance(70);
  at<uint16_t>(g_entity, 0x88) = r.chance(50) ? 0 : (uint16_t)r.next();
  at<Mat4>(g_comp, 0x78) = randomTransform(r);

  std::memcpy(&t, g_cm + 0x80, sizeof t);
  std::memcpy(&y, g_cm + 0x2f0, 9);
  std::memcpy(&c, g_comp, sizeof c);
  in.actor = g_actorPtr ? g_actor : kIdentity;
  in.smooth_target = at<Vec3>(g_mover, 0x6a0);
  in.height_ground = at<float>(g_mover, 0x440);
  in.height_c = at<float>(g_mover, 0x448);
  in.valid_b = g_mover[0x460] != 0;
  in.point_b_y = at<float>(g_mover, 0x398);
  in.contact_time = at<float>(g_mover, 0x6dc);
  in.contact = g_mover[0x1a8] != 0;
  in.contact16c = at<Vec3>(g_mover, 0x16c);
  in.surface_turn = at<Quat>(g_mover, 0x72c);
  in.surface_rot = g_surfRot;
  in.surface_vel = g_surfVel;
  in.surface = g_surfId;
  in.lift = at<void*>(g_cache, 0xa8) && !g_flag800;
  in.anim = at<Vec3>(g_cm, 0x384);
  in.cam_height = at<float>(g_cm, 0x3e4);
  in.last_pos = at<Vec3>(g_cm, 0x1f0);
  in.surface_vel_ovr = at<Vec3>(g_cm, 0x12e4);
  in.turn_ovr = at<Quat>(g_cm, 0x12f0);
  in.turn_ovr_on = g_cm[0x1300] != 0;
  in.surface_vel_ovr_on = g_cm[0x1301] != 0;
  in.no_yaw = g_cm[0x1304] != 0;
  in.no_turn = g_cm[0x1306] != 0;
  std::memcpy(in.f48, g_obj68 + 0x50, 8);
}

uint64_t report(uint64_t& bad, const char* name, uint64_t i, const uint8_t* got, const uint8_t* want, size_t n,
                size_t base) {
  if (std::memcmp(got, want, n) == 0) return 0;
  if (bad++ < 8)
    for (size_t o = 0; o + 4 <= n; o += 4) {
      uint32_t a, b;
      std::memcpy(&a, got + o, 4);
      std::memcpy(&b, want + o, 4);
      if (a != b)
        std::printf("%s case %llu +0x%zx: got %08x (%g) want %08x (%g)\n", name, (unsigned long long)i, base + o, a,
                    __builtin_bit_cast(float, a), b, __builtin_bit_cast(float, b));
    }
  return 1;
}

// The port's manager and component bytes against the original's.
uint64_t compare(uint64_t& bad, const char* name, uint64_t i, const uint8_t* cm0, const HeroCameraTarget& t,
                 const HeroCameraTargetYaw& y, const CameraTargetManual& c) {
  static uint8_t want[sizeof g_cm];
  std::memcpy(want, cm0, sizeof want);
  std::memcpy(want + 0x80, &t, sizeof t);
  std::memcpy(want + 0x2f0, &y, 9);
  uint64_t f = report(bad, name, i, want, g_cm, sizeof g_cm, 0);
  f |= report(bad, name, i, reinterpret_cast<const uint8_t*>(&c), g_comp, sizeof c, 0x10000);
  return f;
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  const uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 1000000;
  load_images();
  thread_setup();
  ((MSABI void (*)())RVA(0x294f60))();
  ((MSABI void (*)())RVA(0x294fa0))();
  if (std::memcmp((void*)RVA(0xa019980), &kIdentity, 64) != 0) {
    std::printf("0xa019980 is not the identity\n");
    return 1;
  }
  patch_call(0x1063cc2, (void*)&o_riderPlat);
  for (uint64_t s : {0x1063ce9, 0x1063d09}) patch_call(s, (void*)&o_riderPoint);
  patch_call(0x106433f, (void*)&o_camPoint);
  for (uint64_t s : {0x1064404, 0x1064431, 0x10648ee}) patch_call(s, (void*)&o_surfRot);
  patch_call(0x1064487, (void*)&o_comp);
  patch_call(0x1064640, (void*)&o_surfVel);
  patch_call(0x106467f, (void*)&o_surfId);
  patch_call(0x10647ab, (void*)&o_jointHandle);
  patch_call(0x10647c0, (void*)&o_joint);
  patch_call(0x106114c, (void*)&o_comp);
  patch_call(0x1061196, (void*)&o_entity);
  for (uint64_t s : {0x10611b8, 0x10611c3}) patch_call(s, (void*)&o_find);
  patch_call(0x10611d2, (void*)&o_snap);
  g_cmVt[0x120 / 8] = (void*)&o_vf120;
  g_flagVt[0x60 / 8] = (void*)&o_flag;
  auto update = (MSABI void (*)(void*, float))RVA(0x1064220);
  auto targetAt = (MSABI void (*)(void*, int, const float*, uint32_t))RVA(0x1061090);
  static uint8_t cm0[sizeof g_cm];
  uint64_t fails = 0;

  {
    Rng r(1);
    uint64_t bad = 0, nModeChange = 0, nBlend = 0, nKind2 = 0, nYaw = 0, nJoint = 0, nOff = 0, nPush = 0;
    uint64_t nMode[7] = {};
    for (uint64_t i = 0; i < N; i++) {
      HeroCameraTarget t;
      HeroCameraTargetYaw y;
      CameraTargetManual c;
      CameraTargetInputs in;
      randomCase(r, t, y, c, in);
      const float dt = r.chance(10) ? r.f(0.05f) : r.chance(10) ? r.uni(0.0f, 0.001f) : r.uni(0.001f, 0.05f);
      std::memcpy(cm0, g_cm, sizeof cm0);
      g_badCalls = 0;
      World w;
      nModeChange += t.prev.mode != t.src.mode || (t.src.flags2 & 2);
      nOff += std::fabs(t.off.x) > 1e-4f || std::fabs(t.off_to.x) > 1e-4f;
      nPush += t.push.x != 0.0f;
      update(g_cm, dt);
      HeroCameraTarget_Update(t, y, c, dt, in, w);
      uint64_t f = compare(bad, "0x1064220", i, cm0, t, y, c);
      if (g_badCalls) {
        if (bad++ < 8) std::printf("0x1064220 case %llu: %d stub calls with unexpected arguments\n",
                                   (unsigned long long)i, g_badCalls);
        f = 1;
      }
      fails += f;
      nMode[std::clamp(t.src.mode, -1, 5) + 1]++;
      nBlend += t.src.duration > 1e-4f;
      nKind2 += t.src.b_kind == 2 && (t.src.flags2 & 4);
      nYaw += y.on != 0;
      nJoint += g_jointLive;
    }
    std::printf("camera_target_oracle update 0x1064220: %llu cases (modes -1..5: %llu %llu %llu %llu %llu %llu %llu; "
                "%llu mode changes, %llu blending, %llu held B along up, %llu offsets, %llu pushes, %llu yaw springs, "
                "%llu joints), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nMode[0], (unsigned long long)nMode[1],
                (unsigned long long)nMode[2], (unsigned long long)nMode[3], (unsigned long long)nMode[4],
                (unsigned long long)nMode[5], (unsigned long long)nMode[6], (unsigned long long)nModeChange,
                (unsigned long long)nBlend, (unsigned long long)nKind2, (unsigned long long)nOff,
                (unsigned long long)nPush, (unsigned long long)nYaw, (unsigned long long)nJoint,
                (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  {
    Rng r(2);
    uint64_t bad = 0, nSet = 0, nSnap = 0;
    for (uint64_t i = 0; i < N / 4; i++) {
      HeroCameraTarget t;
      HeroCameraTargetYaw y;
      CameraTargetManual c;
      CameraTargetInputs in;
      randomCase(r, t, y, c, in);
      const int slot = r.chance(80) ? 0 : (int)(r.next() % 3);
      const uint32_t flags = r.chance(10) ? (uint32_t)r.next() : (uint32_t)(r.next() & 0x3f);
      Vec3 p = r.v(100.0f);
      if (r.chance(5)) p.y = r.chance(50) ? __builtin_inff() : __builtin_nanf("");
      std::memcpy(cm0, g_cm, sizeof cm0);
      g_badCalls = 0;
      g_snaps = 0;
      World w;
      targetAt(g_cm, slot, &p.x, flags);
      HeroCameraTarget_At(t, c, slot, p, flags, in, w);
      uint64_t f = compare(bad, "0x1061090", i, cm0, t, y, c);
      if (g_badCalls || g_snaps != w.snaps) {
        if (bad++ < 8) std::printf("0x1061090 case %llu: %d bad stub calls, snaps %d want %d\n",
                                   (unsigned long long)i, g_badCalls, w.snaps, g_snaps);
        f = 1;
      }
      fails += f;
      nSet += std::memcmp(cm0 + 0x94, &p, 12) != 0 && std::memcmp(g_cm + 0x94, &p, 12) == 0;
      nSnap += g_snaps;
    }
    std::printf("camera_target_oracle set 0x1061090: %llu cases (%llu set, %llu blender snaps), %llu mismatches -> %s\n",
                (unsigned long long)(N / 4), (unsigned long long)nSet, (unsigned long long)nSnap,
                (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }
  return fails ? 1 : 0;
}
