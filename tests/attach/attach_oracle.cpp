// Oracle test: runs the original GatherVolumes (0xf423e0) and GenerateCandidates (0xf43170) from
// Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to Wine's ucrtbase.dll from the msm2 prefix)
// and the port on the same Hunter, and compares every output byte. Inputs are the recorded frames and
// mutated copies of them that reach branches the recordings may not (bottom faces, interior volumes,
// Z-face-only, custom anchors, degenerate extents, flipped axes, dive and reversed-stick flags).
// UpdateInputState (0xf41830), SlopeBounds (0xf4a9b0) and CommitHistory (0xf4a070) run with every engine
// call and object they touch replaced by one TestInput that the port queries through InputHost; host
// values follow the recorded frame (variant 0) or are randomized per branch. The SwingCollider runs against a
// deterministic collision service. The frame stage chains the original per-frame batches, job and HuntNow
// over each session from the constructor, against init_hunter / hunter_frame / hunt_now.
// Needs the game files. Sessions: the test set, or ATTACH_SESSIONS=a,b.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>

#include "../math/pe.h"
#include "msm2/attach.h"
#include "msm2/attach_collider.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::attach;

#define MSABI __attribute__((ms_abi))

namespace {

const char* EXE = "/Games/MSM2/Spider-Man2.exe";
const char* UCRT = "/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll";
constexpr size_t kSt = 0xf960;

pe::Image g_exe, g_ucrt;
uint64_t RVA(uint64_t rva) { return g_exe.base + rva; }

MSABI uint64_t stub_zero() { return 0; }
MSABI void stub_void() {}
thread_local uint8_t t_thread_data[4096];
MSABI void* stub_tlsget(uint32_t) { return t_thread_data; }
MSABI void* w_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MSABI void* w_memmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }

// Sphere query result handed to the original GatherVolumes through the patched call at 0xf4249b.
std::vector<const SwingVolume*> g_found;
float g_sphere[4];
int g_queries = 0;
MSABI int stub_query(void*, const float* sphere, const SwingVolume** out, int cap) {
  std::memcpy(g_sphere, sphere, sizeof g_sphere);
  g_queries++;
  int n = int(g_found.size()) < cap ? int(g_found.size()) : cap;
  for (int i = 0; i < n; i++) out[i] = g_found[i];
  return n;
}

// Redirects the call rel32 at `site` to `target` through a trampoline in a page below the image.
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
  t[0] = 0x48, t[1] = 0xb8;  // movabs rax, target
  std::memcpy(t + 2, &target, 8);
  t[10] = 0xff, t[11] = 0xe0;  // jmp rax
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
  *(int*)RVA(0xaabb8b0) = 6;  // __isa_available as computed by the game's CRT startup on this machine
  // GatherVolumes: profiler scope enter/leave (0x30838d0 returns false, then 0x2a6e590 / 0x2a6e5e0)
  // and the sphere database query.
  patch_call(0xf4243a, (void*)&stub_zero);
  patch_call(0xf4244a, (void*)&stub_zero);
  patch_call(0xf4249b, (void*)&stub_query);
  patch_call(0xf43039, (void*)&stub_zero);
  patch_call(0xf4307d, (void*)&stub_void);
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
};

std::vector<std::string> sessions(const std::string& rec_dir, const std::string& testset_file) {
  const char* env = std::getenv("ATTACH_SESSIONS");
  if (!env) return ts::testset(rec_dir, testset_file);
  std::vector<std::string> out;
  std::string s = env;
  for (size_t p = 0; p <= s.size();) {
    size_t q = s.find(',', p);
    if (q == std::string::npos) q = s.size();
    if (q > p) out.push_back(rec_dir + "/" + s.substr(p, q - p));
    p = q + 1;
  }
  return out;
}

uint8_t* bytes(Hunter& h) { return reinterpret_cast<uint8_t*>(&h); }
std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }
void put(Hunter& h, size_t off, std::span<const uint8_t> d) { std::memcpy(bytes(h) + off, d.data(), d.size()); }

bool inside(const ts::Call& inner, const ts::Call& outer) {
  return inner.pre > outer.pre && inner.pre < outer.post && inner.pre->tid == outer.pre->tid;
}

void compare_gather(ts::Checker& k, Hunter& a, Hunter& b, uint64_t frame, const char* what) {
  std::string w = what;
  k.eq_u32(b.volCount, a.volCount, (w + " volCount").c_str(), frame);
  k.eq_u32(b.noNearVolume, a.noNearVolume, (w + " fbc4").c_str(), frame);
  for (uint32_t i = 0; i < a.volCount && i < 128; i++)
    k.eq_bytes(span_of(&b.vol[i], sizeof(VolumeRecord)), span_of(&a.vol[i], sizeof(VolumeRecord)),
               (w + " vol").c_str(), frame);
  k.eq_bytes(span_of(b.gridCount, 0x58), span_of(a.gridCount, 0x58), (w + " gridCount+planes").c_str(), frame);
  for (int cell = 0; cell < 16; cell++)
    for (uint32_t i = 0; i < a.gridCount[cell] && i < b.gridCount[cell]; i++)
      k.eq_u32(uint32_t(b.grid[cell][i] - b.vol), uint32_t(a.grid[cell][i] - a.vol), (w + " grid").c_str(), frame);
}

void compare_generate(ts::Checker& k, Hunter& a, Hunter& b, uint64_t frame, const char* what) {
  std::string w = what;
  k.eq_u32(b.logCount, a.logCount, (w + " logCount").c_str(), frame);
  for (int i = 0; i < 128; i++)
    k.eq_bytes(span_of(&b.log[i], sizeof(LogRecord)), span_of(&a.log[i], sizeof(LogRecord)), (w + " log").c_str(),
               frame);
  k.eq_bytes(span_of(bytes(b) + kSt, sizeof(Hunter) - kSt), span_of(bytes(a) + kSt, sizeof(Hunter) - kSt),
             (w + " state").c_str(), frame);
}

using Fn = MSABI void (*)(Hunter*);
using Fn2 = MSABI void (*)(Hunter*, float);

// Copies a hunter, rebasing grid pointers to the destination's volume records.
void copy_hunter(Hunter& dst, const Hunter& src) {
  dst = src;
  for (int cell = 0; cell < 16; cell++)
    for (uint32_t i = 0; i < dst.gridCount[cell]; i++) dst.grid[cell][i] = dst.vol + (src.grid[cell][i] - src.vol);
}

// Mutations of the recorded sphere query result (applied to copies of the volumes).
void mutate_volumes(std::vector<SwingVolume>& v, int variant, Rng& r) {
  for (size_t i = 0; i < v.size(); i++) {
    SwingVolume& s = v[i];
    s.flags = uint32_t(r.next() & 0x1f);
    s.anchor[0] = r.uni(-1.0f, 1.0f) * s.half[0];
    s.anchor[1] = r.uni(-1.0f, 1.0f) * s.half[1];
    s.anchor[2] = r.uni(-1.0f, 1.0f) * s.half[2];
    s.id = uint32_t(r.next());
    if (variant == 2) {
      switch (r.next() % 6) {
        case 0: s.half[0] = r.uni(0.0f, 0.004f); break;
        case 1: s.half[2] = r.uni(0.0f, 0.004f); break;
        case 2: s.half[1] = r.uni(0.0f, 0.002f); break;
        case 3:
          for (int k = 0; k < 4; k++) s.m[1][k] = -s.m[1][k];
          break;
        case 4:
          for (int k = 0; k < 4; k++) s.m[1][k] *= r.uni(0.5f, 2.0f);
          break;
        default: break;
      }
    }
  }
}

// Mutations of a gathered hunter before GenerateCandidates.
void mutate_hunter(Hunter& h, int variant, Rng& r) {
  for (uint32_t i = 0; i < h.volCount; i++) {
    VolumeRecord& v = h.vol[i];
    const int mode = variant == 6 ? int(r.next() % 5) + 1 : variant;
    switch (mode) {
      case 1: v.onlyFace1 = 0, v.bottomFace = 1; break;
      case 2: v.onlyFace1 = 0, v.bottomFace = 1, v.sixFaces = 1; break;
      case 3: v.onlyFace1 = 1, v.bottomFace = 0, v.sixFaces = 0; break;
      case 4:
        v.anchorMode = 1;
        for (int k = 0; k < 3; k++)
          v.anchor[k] = v.m[3][k] + v.m[1][k] * v.half[1] * r.uni(-1.2f, 1.2f) + v.m[0][k] * v.half[0] * r.uni(-1, 1);
        break;
      default: break;
    }
  }
  if (variant == 5 || variant == 6) {
    h.dive = r.next() & 1;
    h.stickReversed = r.next() & 1;
    h.flagC6 = r.next() & 1;
    h.fastFall = r.next() & 1;
  }
  if (variant == 6) {
    h.hero[3][1] += r.uni(-8.0f, 8.0f);
    h.vel.y = r.uni(-60.0f, 30.0f);
    h.heightAboveFloor = r.uni(0.0f, 40.0f);
    h.floorY = h.hero[3][1] - h.heightAboveFloor;
  }
}

// ---- UpdateInputState: engine objects and calls replaced by one test host both sides query ---------

struct TestInput final : InputHost {
  const SwingPointParameters* cfgp = nullptr;
  bool c6 = false;
  float tw[2] = {}, set5b = 0;
  bool hasCam = false;
  float cam[4][4] = {}, turnActive = 0, turnRate = 0;
  Vec3 stickV{}, assistV{}, idleV{}, overV{};
  float mag = 0;
  bool assistOn = false, idleOn = false, overOn = false;
  float heroM[4][4] = {};
  bool hasMover = false, fA = false, fB = false;
  Vec3 mvel{};
  float fAY = 0, fBY = 0;
  Vec3 p16{}, p8{};
  float groundY = 0;
  bool hasDive = false, diveOn = false, hasTrans = false, transNeg = false, transFn = false;

  const SwingPointParameters* params() override { return cfgp; }
  bool flag_c6() override { return c6; }
  void tweaks(float* len, float* ang) override { *len = tw[0], *ang = tw[1]; }
  float setting_5b() override { return set5b; }
  bool camera(float out[4][4]) override {
    if (hasCam) std::memcpy(out, cam, sizeof cam);
    return hasCam;
  }
  float camera_turn_active() override { return turnActive; }
  float camera_turn_rate() override { return turnRate; }
  Vec3 stick(float* m) override {
    *m = mag;
    return stickV;
  }
  bool stick_assist_enabled() override { return assistOn; }
  Vec3 stick_assist(const Vec3& s, const float c[4][4]) override {
    return {assistV.x + s.x * c[2][0], assistV.y + s.y, assistV.z + s.z * c[2][2]};
  }
  void stick_idle(Vec3& s) override {
    if (idleOn) s = {s.x * 0.25f + idleV.x, s.y, s.z * 0.25f + idleV.z};
  }
  void stick_override(Vec3& s) override {
    if (overOn) s = overV;
  }
  void hero(float out[4][4]) override { std::memcpy(out, heroM, sizeof heroM); }
  bool mover(Vec3* v, bool* a, float* ay, bool* b, float* by) override {
    *v = mvel, *a = fA, *ay = fAY, *b = fB, *by = fBY;
    return hasMover;
  }
  Vec3 floor_probe(float dist) override { return dist == 16.0f ? p16 : p8; }
  float ground_height(const Vec3& p) override { return groundY + (p.y - p.x) * 0.001f; }
  bool dive(bool* on) override {
    *on = diveOn;
    return hasDive;
  }
  bool transition(bool* d) override {
    *d = transNeg || transFn;
    return hasTrans;
  }
};
TestInput* g_in = nullptr;

// Engine objects the original reads through the hunter (S+0x10 actor, S+0x50 component cache).
alignas(16) uint8_t o_actor[0x100], o_cache[0x260], o_tracker[0x480], o_mgr[0x800], o_comp[0x400], o_probe[0x10];
struct VObj {
  void** vt;
  uint8_t body[0x280];
};
void* cam_vt[32];
void* mover_vt[32];
VObj o_cam{cam_vt, {}}, o_mover{mover_vt, {}};

MSABI void* cam_get(void*, void*, uint8_t) { return g_in->cam; }
MSABI float cam_rate(void*) { return g_in->turnRate; }
MSABI float cam_active(void*) { return g_in->turnActive; }
MSABI void* mover_vel(void*, void*, uint64_t) { return &g_in->mvel; }
MSABI bool s_c6(void*) { return g_in->c6; }
MSABI float s_setting(void*, void*) { return g_in->set5b; }
MSABI float* s_stick(float* out, void*, float* mag) {
  Vec3 v = g_in->stick(mag);
  std::memcpy(out, &v, 12);
  return out;
}
MSABI bool s_assist_on(void*, int) { return g_in->assistOn; }
MSABI float* s_assist(float* out, const float* s, const float* cam) {
  Vec3 v = g_in->stick_assist({s[0], s[1], s[2]}, (const float(*)[4])cam);
  std::memcpy(out, &v, 12);
  return out;
}
MSABI void s_idle(void*, float* s) {
  Vec3 v = {s[0], s[1], s[2]};
  g_in->stick_idle(v);
  std::memcpy(s, &v, 12);
}
MSABI bool s_override(void*, float* s) {
  Vec3 v = {s[0], s[1], s[2]};
  g_in->stick_override(v);
  std::memcpy(s, &v, 12);
  return g_in->overOn;
}
MSABI float* s_probe(void*, float* out, float dist, float) {
  Vec3 v = g_in->floor_probe(dist);
  std::memcpy(out, &v, 12);
  return out;
}
MSABI float s_ground(const float* p) { return g_in->ground_height({p[0], p[1], p[2]}); }
MSABI void* s_component(void*, void*) { return g_in->hasDive ? o_comp : nullptr; }
MSABI bool s_trans_fn() { return g_in->transFn; }

void patch_input_calls() {
  cam_vt[0x88 / 8] = (void*)&cam_get;
  cam_vt[0x90 / 8] = (void*)&cam_rate;
  cam_vt[0xa0 / 8] = (void*)&cam_active;
  mover_vt[0x80 / 8] = (void*)&mover_vel;
  patch_call(0xf418a8, (void*)&s_c6);
  patch_call(0xf418e5, (void*)&s_setting);
  patch_call(0xf41a90, (void*)&s_stick);
  patch_call(0xf41ab8, (void*)&s_assist_on);
  patch_call(0xf41ad7, (void*)&s_assist);
  patch_call(0xf41b3e, (void*)&s_idle);
  patch_call(0xf41b4a, (void*)&s_override);
  patch_call(0xf4217d, (void*)&s_probe);
  patch_call(0xf42195, (void*)&s_probe);
  patch_call(0xf42241, (void*)&s_ground);
  patch_call(0xf42303, (void*)&s_component);
  patch_call(0xf4230e, (void*)&s_component);
  patch_call(0xf42373, (void*)&s_trans_fn);
}

// Engine object contents for the current test host values.
void sync_objects(Hunter& h, const TestInput& in, bool actorLookupB) {
  auto put8 = [](uint8_t* o, size_t off, const void* p) { std::memcpy(o + off, &p, 8); };
  put8(o_actor, 0, in.heroM);
  const uint16_t lk = actorLookupB;
  std::memcpy(o_actor + 0x88, &lk, 2);
  put8(o_cache, 0x250, o_tracker);
  put8(o_cache, 0x108, in.hasCam ? (void*)&o_cam : nullptr);
  put8(o_cache, 0xf8, in.hasMover ? (void*)&o_mover : nullptr);
  put8(o_cache, 0xe8, o_probe);
  put8(o_cache, 0xb8, in.hasTrans ? (void*)o_mgr : nullptr);
  std::memcpy(o_tracker + 0x37c, in.tw, 8);
  std::memcpy(o_tracker + 0x418, in.cfgp, sizeof(SwingPointParameters));
  const int32_t m7c0 = in.transNeg ? -5 : 7;
  std::memcpy(o_mgr + 0x7c0, &m7c0, 4);
  o_comp[0x3a8] = in.diveOn;
  uint8_t* mv = reinterpret_cast<uint8_t*>(&o_mover);
  mv[0x24c] = in.fA, mv[0x278] = in.fB;
  std::memcpy(mv + 0x1b8, &in.fAY, 4);
  std::memcpy(mv + 0x25c, &in.fBY, 4);
  put8(bytes(h), 0x10, o_actor);
  h._cache = o_cache;
}

Vec3 jitter(Rng& r, Vec3 v, float s) { return {v.x + r.uni(-s, s), v.y + r.uni(-s, s), v.z + r.uni(-s, s)}; }

// Host values: variant 0 follows the recorded frame (hero, camera, stick, velocity after the update),
// others randomize every input and branch.
void make_input(TestInput& in, const Hunter& post, int variant, Rng& r) {
  in.cfgp = (const SwingPointParameters*)(o_tracker + 0x418);
  in.c6 = post.flagC6;
  in.tw[0] = post.lenTweak, in.tw[1] = post.angTweak;
  in.set5b = post.setting5b;
  in.hasCam = true;
  std::memcpy(in.cam, post.cam, sizeof in.cam);
  in.turnActive = 1.0f, in.turnRate = r.uni(-2.0f, 2.0f);
  in.stickV = post.stick, in.mag = post.stickMag;
  in.assistOn = in.idleOn = in.overOn = false;
  std::memcpy(in.heroM, post.hero, sizeof in.heroM);
  in.hasMover = true;
  in.mvel = post.vel;
  in.fA = true, in.fAY = post.floorY, in.fB = false, in.fBY = 0;
  in.p16 = in.p8 = {0, 0, 0};
  in.groundY = post.floorY;
  in.hasDive = true, in.diveOn = post.dive;
  in.hasTrans = true, in.transNeg = post.disabled, in.transFn = false;
  if (variant == 0) return;
  auto bit = [&](int one_in) { return r.next() % one_in == 0; };
  in.c6 = bit(2);
  in.tw[0] = r.uni(-3, 3), in.tw[1] = r.uni(-10, 10);
  in.hasCam = !bit(8);
  in.turnActive = bit(3) ? 0.005f : r.uni(0.0f, 1.0f);
  in.stickV = Norm(jitter(r, post.stick, 1.5f));
  in.mag = bit(4) ? r.uni(0.0f, 0.06f) : r.uni(0.0f, 1.0f);
  in.assistOn = bit(3), in.idleOn = bit(2), in.overOn = bit(6);
  in.assistV = jitter(r, {0, 0, 0}, 1.0f), in.idleV = jitter(r, {0, 0, 0}, 1.0f), in.overV = Norm(jitter(r, {0, 0, 1}, 2.0f));
  in.hasMover = !bit(10);
  in.mvel = bit(6) ? Vec3{r.uni(-0.001f, 0.001f), r.uni(-60, 20), r.uni(-0.001f, 0.001f)} : jitter(r, post.vel, 20.0f);
  in.fA = bit(2), in.fB = bit(2);
  in.fAY = post.hero[3][1] - r.uni(0, 60), in.fBY = post.hero[3][1] - r.uni(0, 60);
  in.p16 = bit(2) ? Vec3{0, 0, 0} : jitter(r, {post.hero[3][0], post.hero[3][1] - 20, post.hero[3][2]}, 15.0f);
  in.p8 = bit(2) ? Vec3{0, 0, 0} : jitter(r, {post.hero[3][0], post.hero[3][1] - 10, post.hero[3][2]}, 8.0f);
  in.groundY = post.hero[3][1] - r.uni(-5, 80);
  in.hasDive = !bit(4), in.diveOn = bit(2);
  in.hasTrans = !bit(4), in.transNeg = bit(8), in.transFn = bit(8);
}

void test_input(const ts::Recording& rec, ts::Checker& k, Fn2 orig_input, Fn orig_slope, Fn orig_commit) {
  auto a = std::make_unique<Hunter>(), b = std::make_unique<Hunter>(), post = std::make_unique<Hunter>();
  TestInput in;
  g_in = &in;
  for (auto& c : rec.calls("sph_input")) {
    Rng r(c.frame * 977 + 3);
    *post = Hunter{};
    put(*post, kSt, c.post_dump("st"));
    const float dt = c.pre_regs().xmm_f(1);
    for (int variant = 0; variant < 4; variant++) {
      *a = Hunter{};
      put(*a, kSt, c.pre_dump("st"));
      if (variant >= 2) {
        a->syncHunt = r.next() % 4 == 0;
        a->velOverrideOn = r.next() % 3 == 0;
        a->velOverride = r.next() % 3 == 0 ? jitter(r, {0, 0, 0}, 30.0f) : Vec3{0, 0, 0};
        a->stickMag = r.uni(0.0f, 1.0f);
        for (float& x : a->camTurnRing) x = r.uni(0.0f, 0.05f);
      }
      make_input(in, *post, variant, r);
      sync_objects(*a, in, r.next() & 1);
      *b = *a;
      orig_input(a.get(), dt);
      orig_slope(a.get());
      update_input_state(*b, dt, in);
      slope_bounds(*b);
      k.eq_bytes(span_of(&b->cfg, 8), span_of(&a->cfg, 8), "input cfg", c.frame);
      k.eq_bytes(span_of(bytes(*b) + kSt, sizeof(Hunter) - kSt), span_of(bytes(*a) + kSt, sizeof(Hunter) - kSt),
                 variant == 0 ? "input state (recorded)" : "input state (random)", c.frame);

      for (size_t i = offsetof(Hunter, log); i < offsetof(Hunter, camTurnRing); i++) bytes(*a)[i] = uint8_t(r.next());
      a->logCount = uint32_t(r.next() % 129);
      a->prevLogCount = uint32_t(r.next() % 129);
      a->histIdx = uint32_t(r.next() % 8);
      for (float& x : a->selected.p) x = r.uni(-100.0f, 100.0f);
      *b = *a;
      orig_commit(a.get());
      commit_history(*b);
      k.eq_bytes(span_of(bytes(*b) + 0x9ab8, sizeof(Hunter) - 0x9ab8), span_of(bytes(*a) + 0x9ab8, sizeof(Hunter) - 0x9ab8),
                 "commit history", c.frame);
    }
  }
}

// ---- Per-frame entry point: original BatchSelect 0xf40890, BatchPre 0xf40900, job 0xf44c60 and
// HuntNow 0xf4a1f0 chained over the session from the constructor 0xf40a30, against init_hunter,
// hunter_frame and hunt_now. Host values follow the recorded frames; line test results are a function of
// the handle, so both sides see the same results only if they issued the same tests.

struct TestLines final : LineTestService {
  uint32_t seed = 0, next = 0;
  std::vector<std::array<float, 6>> issued;
  std::vector<uint32_t> read;
  uint32_t issue(const float from[3], const float to[3]) override {
    issued.push_back({from[0], from[1], from[2], to[0], to[1], to[2]});
    return ((seed & 0x7f) + 1) << 16 | (next++ & 0xffff);
  }
  bool hit(uint32_t h) const override {
    const_cast<TestLines*>(this)->read.push_back(h);
    return (h * 2654435761u ^ seed) % 3 == 0;
  }
};
TestLines* g_lines = nullptr;

struct TestDb final : VolumeDatabase {
  mutable float sphere[4] = {};
  mutable int queries = 0;
  int query(const float c[3], float r, const SwingVolume** out, int cap) const override {
    sphere[0] = c[0], sphere[1] = c[1], sphere[2] = c[2], sphere[3] = r;
    queries++;
    const int n = int(g_found.size()) < cap ? int(g_found.size()) : cap;
    for (int i = 0; i < n; i++) out[i] = g_found[i];
    return n;
  }
};

MSABI uint32_t* s_line_issue(void*, uint32_t* out, void*, const float* from, const float* to) {
  *out = g_lines->issue(from, to);
  return out;
}
MSABI void* s_line_result(uint32_t* h) {
  const bool hit = g_lines->hit(*h);
  *h = kNoLineTest;
  return hit ? (void*)g_teb : nullptr;
}

void patch_frame_calls() {
  patch_call(0xf40a50, (void*)&stub_void);  // component base init of +0x20
  for (uint64_t s : {0xf49af7ull, 0xf49b08ull, 0xf49b15ull, 0xf49d29ull})
    patch_call(s, (void*)&stub_void);  // collision params init / filters / release
  patch_call(0xf49d08, (void*)&s_line_issue);
  patch_call(0xf4a5a3, (void*)&s_line_result);
}

struct FrameStats {
  uint64_t frames = 0, huntNow = 0, selections = 0, queued = 0, issued = 0, disabled = 0, scaled = 0, found = 0,
           volumes = 0, logged = 0;
};

void compare_frame(ts::Checker& k, Hunter& a, Hunter& b, const char* what, uint64_t frame) {
  std::string w = what;
  k.eq_bytes(span_of(bytes(b) + 0x48, offsetof(Hunter, grid) - 0x48), span_of(bytes(a) + 0x48, offsetof(Hunter, grid) - 0x48),
             (w + " state before grid").c_str(), frame);
  k.eq_bytes(span_of(bytes(b) + offsetof(Hunter, gridCount), sizeof(Hunter) - offsetof(Hunter, gridCount)),
             span_of(bytes(a) + offsetof(Hunter, gridCount), sizeof(Hunter) - offsetof(Hunter, gridCount)),
             (w + " state after grid").c_str(), frame);
  for (int cell = 0; cell < 16; cell++)
    for (uint32_t i = 0; i < a.gridCount[cell] && i < b.gridCount[cell]; i++)
      k.eq_u32(uint32_t(b.grid[cell][i] - b.vol), uint32_t(a.grid[cell][i] - a.vol), (w + " grid").c_str(), frame);
}

void compare_io(ts::Checker& k, const TestLines& la, const TestLines& lb, const TestDb& db, int origQueries,
                const char* what, uint64_t frame) {
  std::string w = what;
  k.eq_u32(uint32_t(lb.issued.size()), uint32_t(la.issued.size()), (w + " line tests issued").c_str(), frame);
  for (size_t i = 0; i < la.issued.size() && i < lb.issued.size(); i++)
    k.eq_bytes(span_of(lb.issued[i].data(), 24), span_of(la.issued[i].data(), 24), (w + " line test segment").c_str(),
               frame);
  k.eq_u32(uint32_t(lb.read.size()), uint32_t(la.read.size()), (w + " line results read").c_str(), frame);
  for (size_t i = 0; i < la.read.size() && i < lb.read.size(); i++)
    k.eq_u32(lb.read[i], la.read[i], (w + " line result handle").c_str(), frame);
  k.eq_u32(uint32_t(db.queries), uint32_t(origQueries), (w + " volume queries").c_str(), frame);
  if (origQueries && db.queries) k.eq_bytes(span_of(db.sphere, 16), span_of(g_sphere, 16), (w + " query sphere").c_str(), frame);
}

void test_frames(const ts::Recording& rec, ts::Checker& k, FrameStats& st) {
  using Ctor = MSABI void (*)(Hunter*);
  using Batch = MSABI void (*)(Hunter**, int);
  using BatchDt = MSABI void (*)(Hunter**, int, float);
  using Hunt = MSABI void (*)(Hunter*, const float*);
  const auto o_ctor = (Ctor)RVA(0xf40a30);
  const auto o_select = (Batch)RVA(0xf40890);
  const auto o_pre = (BatchDt)RVA(0xf40900);
  const auto o_job = (Ctor)RVA(0xf44c60);
  const auto o_hunt = (Hunt)RVA(0xf4a1f0);

  auto a = std::make_unique<Hunter>(), b = std::make_unique<Hunter>(), post = std::make_unique<Hunter>();
  std::memset(a.get(), 0, sizeof(Hunter));
  o_ctor(a.get());
  init_hunter(*b);
  k.eq_bytes(span_of(bytes(*b) + 0x48, sizeof(Hunter) - 0x48), span_of(bytes(*a) + 0x48, sizeof(Hunter) - 0x48),
             "constructor", 0);
  bytes(*a)[0x25] = 1;  // component flags: active
  Hunter* list[2] = {a.get(), a.get()};

  auto inputs = rec.calls("sph_input");
  auto gathers = rec.calls("sph_gather");
  auto queries = rec.calls("sph_query");
  auto gens = rec.calls("sph_generate");
  size_t gi = 0, qi = 0, ni = 0;
  TestInput in;
  g_in = &in;
  TestLines la, lb;
  la.seed = lb.seed = 0x5a;
  TestDb db;
  std::vector<SwingVolume> vols;
  for (auto& c : inputs) {
    Rng r(c.frame * 613 + 11);
    *post = Hunter{};
    put(*post, kSt, c.post_dump("st"));
    make_input(in, *post, 0, r);
    const bool lookupB = r.next() & 1;
    sync_objects(*a, in, lookupB);
    sync_objects(*b, in, lookupB);

    // Volumes: the recorded query result of this frame (none when the frame has no query).
    g_found.clear();
    while (gi < gathers.size() && gathers[gi].frame < c.frame) gi++;
    while (qi < queries.size() && queries[qi].frame < c.frame) qi++;
    if (gi < gathers.size() && gathers[gi].frame == c.frame)
      std::memcpy(o_tracker + 0x418, gathers[gi].pre_dump("cfg").data(), sizeof(SwingPointParameters));
    if (gi < gathers.size() && gathers[gi].frame == c.frame && qi < queries.size() && inside(queries[qi], gathers[gi])) {
      const ts::Call& qc = queries[qi];
      const int count = std::min(int(int32_t(qc.pre_regs().rax)), 640);
      vols.assign(count, SwingVolume{});
      for (int i = 0; i < count; i++) {
        if (ts::at<uint64_t>(qc.pre_dump("ptr"), i * 8) == 0) {
          g_found.push_back(nullptr);
          continue;
        }
        char label[8];
        std::snprintf(label, sizeof label, "v%03d", i);
        std::memcpy(&vols[i], qc.pre_dump(label).data(), sizeof(SwingVolume));
        g_found.push_back(&vols[i]);
      }
    }
    while (ni < gens.size() && gens[ni].frame < c.frame) ni++;
    if (ni < gens.size() && gens[ni].frame == c.frame)
      std::memcpy((void*)RVA(0x99c9760), gens[ni].pre_dump("g").data(), 0x40);

    const float frameDt = c.pre_regs().xmm_f(1);
    const float scale = c.frame % 5 == 0 ? 0.5f : 1.0f;
    std::memcpy(bytes(*a) + 0x18, &scale, 4);
    la.issued.clear(), la.read.clear(), lb.issued.clear(), lb.read.clear();
    g_queries = 0, db.queries = 0;
    const bool selecting = a->pending;
    g_lines = &la;
    o_select(list, 1);
    o_pre(list, 1, frameDt);
    o_job(a.get());
    hunter_frame(*b, frameDt * scale, in, db, lb);
    compare_frame(k, *a, *b, "frame", c.frame);
    compare_io(k, la, lb, db, g_queries, "frame", c.frame);
    st.frames++;
    st.scaled += scale != 1.0f;
    st.disabled += a->disabled;
    st.selections += selecting && a->selected.clear;
    st.queued += a->queueCount;
    st.issued += la.issued.size();
    st.found += !g_found.empty();
    st.volumes += a->volCount;
    st.logged += a->logCount;

    if (c.frame % 40 == 7) {
      float m[4][4];
      std::memcpy(m, post->hero, sizeof m);
      for (int i = 0; i < 3; i++) m[3][i] += r.uni(-3.0f, 3.0f);
      la.issued.clear(), la.read.clear(), lb.issued.clear(), lb.read.clear();
      g_queries = 0, db.queries = 0;
      o_hunt(a.get(), &m[0][0]);
      hunt_now(*b, m, in, db, lb);
      compare_frame(k, *a, *b, "hunt now", c.frame);
      compare_io(k, la, lb, db, g_queries, "hunt now", c.frame);
      st.huntNow++;
    }
  }
}

// ---- SwingCollider: collision manager, swing state and hero component replaced by test objects -------

// Deterministic collision service: handles count up, results are a function of the handle and seed.
// Hits land on the issued segment (at the result fraction) so wall plant grids form real surfaces.
struct TestCollision final : CollisionQueries {
  struct Op {
    char kind;  // 'r' ray, 's' sweep, '?' ready, 'g' result
    Vec3 from, to;
    float radius;
    uint32_t handle;
  };
  uint64_t seed = 0;
  uint32_t next = 0;
  bool allHit = false;
  std::vector<Op> ops;

  uint64_t mix(uint32_t h, uint32_t salt) const {
    Rng r(seed ^ (uint64_t(h) << 8) ^ salt);
    return r.next();
  }
  float unit(uint32_t h, uint32_t salt) const { return float((mix(h, salt) >> 40) * 0x1p-24); }
  uint32_t issue(char kind, const Vec3& from, const Vec3& to, float radius) {
    const uint32_t h = (uint32_t(seed & 0x7f) + 1) << 16 | (next++ & 0xfff);
    ops.push_back({kind, from, to, radius, h});
    return h;
  }
  uint32_t issue_ray(const Vec3& from, const Vec3& to) override { return issue('r', from, to, 0.0f); }
  uint32_t issue_sweep(const Vec3& from, const Vec3& to, float radius) override {
    return issue('s', from, to, radius);
  }
  bool ready(uint32_t h) override {
    ops.push_back({'?', {}, {}, 0.0f, h});
    return mix(h, 1) % 4 != 0;
  }
  bool result(uint32_t& handle, Hit* hit) override {
    const uint32_t h = handle;
    ops.push_back({'g', {}, {}, 0.0f, h});
    handle = kNoCollision;
    if (h == kNoCollision || (!allHit && mix(h, 2) % 3 == 0)) return false;
    Vec3 from{}, to{};
    for (const Op& o : ops)
      if ((o.kind == 'r' || o.kind == 's') && o.handle == h) from = o.from, to = o.to;
    hit->fraction = unit(h, 3);
    const float n = 0.05f * (unit(h, 4) - 0.5f);
    hit->pos = {from.x + (to.x - from.x) * hit->fraction + n, from.y + (to.y - from.y) * hit->fraction,
                from.z + (to.z - from.z) * hit->fraction - n};
    hit->normal = Norm({unit(h, 5) - 0.5f, unit(h, 6) - 0.5f, unit(h, 7) - 0.5f});
    return true;
  }
};
TestCollision* g_cq = nullptr;
ColliderInput* g_cin = nullptr;

alignas(16) uint8_t c_owner[0x800], c_actor[0x100];
alignas(16) float c_hero[4][4];
void* ccomp_vt[32];
struct CComp {
  void** vt;
  uint8_t body[0x1c0];
};
CComp c_comp{ccomp_vt, {}};

struct FakeResult {
  float fraction;
  Vec3 pos, normal;
};
FakeResult g_results[64];
uint32_t g_result_i = 0;

MSABI float* sc_mover(void*, float* out, uint64_t) {
  std::memcpy(out, &g_cin->moverVel, 12);
  return out;
}
MSABI void* sc_comp(void*, void*) { return &c_comp; }
MSABI float* sc_attach(void*, float* out) {
  std::memcpy(out, &g_cin->attach, 12);
  return out;
}
MSABI float sc_time(void*) { return g_cin->timeInState; }
MSABI uint32_t* sc_ray(void*, uint32_t* out, void*, const float* from, const float* to, uint8_t, uint8_t,
                       const char*) {
  *out = g_cq->issue_ray({from[0], from[1], from[2]}, {to[0], to[1], to[2]});
  return out;
}
MSABI uint32_t* sc_sweep(void*, uint32_t* out, void*, const float* from, const float* to, float radius, uint8_t,
                         const char*) {
  *out = g_cq->issue_sweep({from[0], from[1], from[2]}, {to[0], to[1], to[2]}, radius);
  return out;
}
MSABI bool sc_ready(const uint32_t* h) { return g_cq->ready(*h); }
MSABI FakeResult* sc_result(uint32_t* h) {
  CollisionQueries::Hit hit;
  if (!g_cq->result(*h, &hit)) return nullptr;
  FakeResult& r = g_results[g_result_i++ % 64];
  r = {hit.fraction, hit.pos, hit.normal};
  return &r;
}
MSABI float sc_fraction(const FakeResult* r, int) { return r->fraction; }
MSABI const Vec3* sc_hitpos(const FakeResult* r, int) { return &r->pos; }
MSABI const Vec3* sc_normal(const FakeResult* r, int) { return &r->normal; }

void patch_collider_calls() {
  ccomp_vt[0x80 / 8] = (void*)&sc_mover;
  for (uint64_t s : {0x146873aull, 0x1468758ull, 0x1468765ull, 0x14687b1ull, 0x1466d23ull, 0x1466d40ull,
                     0x1466d4cull, 0x1467115ull, 0x14673e7ull, 0x1467405ull, 0x1467412ull, 0x1467529ull})
    patch_call(s, (void*)&stub_void);  // collision params init / filters / release
  for (uint64_t s : {0x146874bull, 0x1466d34ull, 0x14673f8ull}) patch_call(s, (void*)&stub_zero);
  patch_call(0x146870f, (void*)&sc_attach);
  patch_call(0x14687a2, (void*)&sc_ray);
  patch_call(0x14674f3, (void*)&sc_ray);
  for (uint64_t s : {0x1466f2cull, 0x14670b3ull, 0x14670edull}) patch_call(s, (void*)&sc_sweep);
  for (uint64_t s : {0x14672e9ull, 0x14672f4ull, 0x146850dull, 0x1468518ull}) patch_call(s, (void*)&sc_comp);
  patch_call(0x1468644, (void*)&sc_time);
  patch_call(0x14678fb, (void*)&sc_ready);
  for (uint64_t s : {0x146791eull, 0x1467608ull, 0x14676faull, 0x14677beull, 0x1467ae9ull})
    patch_call(s, (void*)&sc_result);
  patch_call(0x1467930, (void*)&sc_fraction);
  for (uint64_t s : {0x1467942ull, 0x1467622ull, 0x1467680ull, 0x1467714ull, 0x1467773ull, 0x14677d8ull,
                     0x1467836ull, 0x1467afcull})
    patch_call(s, (void*)&sc_hitpos);
  for (uint64_t s : {0x1467698ull, 0x146778bull, 0x146784full}) patch_call(s, (void*)&sc_normal);
}

void sync_collider_objects(const ColliderInput& in, Rng& r) {
  const void* hero = c_hero;
  std::memcpy(c_actor, &hero, 8);
  const uint16_t lk = r.next() & 1;
  std::memcpy(c_actor + 0x88, &lk, 2);
  const void* actor = c_actor;
  std::memcpy(c_owner + 0x10, &actor, 8);
  std::memcpy(c_owner + 0x404, &in.ownerX, 4);
  std::memcpy(c_owner + 0x40c, &in.ownerZ, 4);
  std::memcpy(c_owner + 0x598, &in.vel, 12);
  for (int i = 0; i < 4; i++)
    for (int k = 0; k < 4; k++) c_hero[i][k] = i == k ? 1.0f : 0.0f;
  std::memcpy(c_hero[3], &in.heroPos, 12);
  reinterpret_cast<uint8_t*>(&c_comp)[0x1a8] = in.wallPlant;
}

// Inputs around a recorded hero position and velocity; variants reach the stuck timer, degenerate
// velocities and extreme values.
ColliderInput make_collider_input(const Hunter& post, int variant, Rng& r) {
  ColliderInput in{};
  in.heroPos = {post.hero[3][0], post.hero[3][1], post.hero[3][2]};
  in.vel = post.vel;
  in.ownerX = in.heroPos.x + r.uni(-0.5f, 0.5f), in.ownerZ = in.heroPos.z + r.uni(-0.5f, 0.5f);
  in.attach = {in.heroPos.x + r.uni(-30, 30), in.heroPos.y + r.uni(-2, 40), in.heroPos.z + r.uni(-30, 30)};
  in.wallPlant = r.next() % 2;
  in.moverVel = post.vel * r.uni(0.0f, 1.0f);
  in.timeInState = r.uni(0.0f, 2.0f);
  switch (variant) {
    case 1:
      in.vel = in.vel * r.uni(0.0f, 0.3f);
      in.moverVel = in.vel * r.uni(0.0f, 0.3f);
      break;
    case 2:
      in.vel = r.next() % 2 ? Vec3{0.0f, r.uni(-30, 30), 0.0f} : Vec3{0.0f, 0.0f, 0.0f};
      in.attach = in.heroPos + Vec3{0.0f, 2.0f, 0.0f};
      break;
    case 3:
      in.vel = {r.uni(-80, 80), r.uni(-80, 80), r.uni(-80, 80)};
      in.moverVel = {r.uni(-3, 3), r.uni(-3, 3), r.uni(-3, 3)};
      in.attach = in.heroPos + Vec3{r.uni(-4, 4), r.uni(0, 8), r.uni(-4, 4)};
      break;
    default: break;
  }
  return in;
}

void random_collider(SwingCollider& c, const ColliderInput& in, Rng& r) {
  std::memset(&c, 0, sizeof c);
  auto* w = reinterpret_cast<uint32_t*>(&c);
  for (int i = 0; i < 0x68 / 4; i++) w[i] = r.next() % 5 == 0 ? kNoCollision : uint32_t(r.next() & 0x7f0fff);
  c._owner = c_owner;
  c.lineFrom = in.heroPos + Vec3{0.0f, 2.0f, 0.0f};
  c.lineTo = in.attach;
  const float fr[] = {-1.0f, -1.0f, 0.05f, 0.5f, 1.0f};
  c.lineFraction = fr[r.next() % 5];
  c.lineBlockedTime = r.uni(0.0f, 0.3f);
  c.stuckTime = r.uni(0.0f, 0.3f);
  c.wallPending = r.next() % 2;
}

void compare_ops(ts::Checker& k, const TestCollision& a, const TestCollision& b, const char* what, uint64_t frame) {
  std::string w = what;
  k.eq_u32(uint32_t(b.ops.size()), uint32_t(a.ops.size()), (w + " op count").c_str(), frame);
  for (size_t i = 0; i < a.ops.size() && i < b.ops.size(); i++) {
    const auto &x = a.ops[i], &y = b.ops[i];
    k.eq_u32(uint32_t(y.kind), uint32_t(x.kind), (w + " op kind").c_str(), frame);
    k.eq_u32(y.handle, x.handle, (w + " op handle").c_str(), frame);
    k.eq_bytes(span_of(&y.from, 12), span_of(&x.from, 12), (w + " op from").c_str(), frame);
    k.eq_bytes(span_of(&y.to, 12), span_of(&x.to, 12), (w + " op to").c_str(), frame);
    k.eq_bytes(span_of(&y.radius, 4), span_of(&x.radius, 4), (w + " op radius").c_str(), frame);
  }
}

struct ColliderStats {
  uint64_t rays = 0, sweeps = 0, hits = 0, stuck = 0, blocked = 0, broken = 0, walls = 0;
};

void test_collider(const ts::Recording& rec, ts::Checker& k, ColliderStats& st) {
  using FnIssue = MSABI void (*)(SwingCollider*);
  using FnUpdate = MSABI void (*)(SwingCollider*, float);
  using FnBroken = MSABI bool (*)(SwingCollider*);
  using FnWall = MSABI bool (*)(SwingCollider*, float*);
  auto o_issue = (FnIssue)RVA(0x14686c0);
  auto o_update = (FnUpdate)RVA(0x14684c0);
  auto o_broken = (FnBroken)RVA(0x1468470);
  auto o_wall = (FnWall)RVA(0x1466b70);
  auto post = std::make_unique<Hunter>();
  SwingCollider a, b;
  TestCollision qa, qb;
  // Runs the original on (a, qa) and the port on (b, qb) from the same state and compares everything.
  auto both = [&](const char* what, uint64_t frame, auto orig, auto port) {
    b = a;
    qb = qa;
    g_cq = &qa;
    auto ra = orig();
    auto rb = port();
    k.eq_bytes(span_of(&rb, sizeof rb), span_of(&ra, sizeof ra), (std::string(what) + " return").c_str(), frame);
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), (std::string(what) + " collider").c_str(), frame);
    compare_ops(k, qa, qb, what, frame);
  };
  for (auto& c : rec.calls("sph_input")) {
    *post = Hunter{};
    put(*post, kSt, c.post_dump("st"));
    for (int variant = 0; variant < 4; variant++) {
      Rng r(c.frame * 131 + variant * 7 + 1);
      ColliderInput in = make_collider_input(*post, variant, r);
      g_cin = &in;
      sync_collider_objects(in, r);
      random_collider(a, in, r);
      qa = TestCollision{};
      qa.seed = r.next();
      qa.allHit = variant % 2;
      const float dt = r.uni(0.01f, 0.05f);

      both("issue", c.frame, [&] { o_issue(&a); return 0; }, [&] { collider_issue(b, in, qb); return 0; });
      for (auto& o : qa.ops) (o.kind == 'r' ? st.rays : st.sweeps)++;
      both("update", c.frame, [&] { o_update(&a, dt); return 0; },
           [&] { collider_update(b, dt, in, qb); return 0; });
      for (int i = 0; i < 7; i++) st.hits += a.aheadDist[i] != 40.0f;
      st.stuck += a.stuckTime > 0.0f;
      st.blocked += a.lineBlockedTime > 0.0f;
      if (r.next() % 2) a.lineFraction = -1.0f;
      const double dtd = double(r.uni(0.01f, 0.05f));
      std::memcpy((void*)RVA(0xc10e6e8), &dtd, 8);
      bool broken = false;
      both("line broken", c.frame, [&] { return broken = o_broken(&a); },
           [&] { return collider_line_broken(b, float(dtd), qb); });
      st.broken += broken;
      Vec3 na{}, nb{};
      bool wall = false;
      both("wall hit", c.frame, [&] { return wall = o_wall(&a, &na.x); },
           [&] { return collider_wall_hit(b, qb, &nb); });
      k.eq_bytes(span_of(&nb, 12), span_of(&na, 12), "wall hit normal", c.frame);
      st.walls += wall;
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recordings dir> <testset file>\n", argv[0]);
    return 2;
  }
  load_images();
  patch_input_calls();
  patch_collider_calls();
  patch_frame_calls();
  thread_setup();
  const Fn orig_gather = (Fn)RVA(0xf423e0), orig_generate = (Fn)RVA(0xf43170);
  auto a = std::make_unique<Hunter>(), b = std::make_unique<Hunter>(), base = std::make_unique<Hunter>(),
       gathered = std::make_unique<Hunter>();
  int rc = 0;
  for (auto& dir : sessions(argv[1], argv[2])) {
    ts::Recording rec = ts::Recording::load(dir);
    std::string s = dir.substr(dir.rfind('/') + 1);
    ts::Checker gk{s + " oracle gather"}, ck{s + " oracle generate"};
    std::map<std::string, std::array<uint64_t, 5>> stats;
    auto gathers = rec.calls("sph_gather");
    auto queries = rec.calls("sph_query");
    auto gens = rec.calls("sph_generate");
    size_t qi = 0, gi = 0;
    SwingPointParameters cfg;
    for (auto& g : gathers) {
      // Recorded query result and the globals block GenerateCandidates reads.
      while (qi < queries.size() && queries[qi].pre < g.pre) qi++;
      while (gi < gens.size() && gens[gi].pre < g.post) gi++;
      if (qi == queries.size() || !inside(queries[qi], g) || gi == gens.size()) continue;
      const ts::Call& qc = queries[qi];
      const int count = int(int32_t(qc.pre_regs().rax));
      if (count > 640) continue;
      std::memcpy((void*)RVA(0x99c9760), gens[gi].pre_dump("g").data(), 0x40);
      std::vector<SwingVolume> vols(count);
      std::vector<bool> present(count);
      for (int i = 0; i < count; i++) {
        present[i] = ts::at<uint64_t>(qc.pre_dump("ptr"), i * 8) != 0;
        if (!present[i]) continue;
        char label[8];
        std::snprintf(label, sizeof label, "v%03d", i);
        std::memcpy(&vols[i], qc.pre_dump(label).data(), sizeof(SwingVolume));
      }
      std::memcpy(&cfg, g.pre_dump("cfg").data(), sizeof cfg);
      Rng r(g.frame * 131 + 7);

      for (int gv = 0; gv < 3; gv++) {
        std::vector<SwingVolume> vv = vols;
        if (gv) mutate_volumes(vv, gv, r);
        g_found.clear();
        for (int i = 0; i < count; i++) g_found.push_back(present[i] ? &vv[i] : nullptr);
        *base = Hunter{};
        put(*base, kSt, g.pre_dump("st"));
        base->cfg = &cfg;
        if (gv == 2) base->minDy = r.uni(-40.0f, 5.0f);
        *a = *base, *b = *base;
        orig_gather(a.get());
        gather_volumes(*b, g_found.data(), int(g_found.size()));
        static const char* gnames[3] = {"recorded", "flags+anchor", "extents+axes"};
        compare_gather(gk, *a, *b, g.frame, gnames[gv]);
        if (a->disabled) continue;

        // GenerateCandidates on the original's gather output.
        copy_hunter(*gathered, *a);
        for (int cv = 0; cv < (gv == 0 ? 7 : 1); cv++) {
          copy_hunter(*base, *gathered);
          if (cv) mutate_hunter(*base, cv, r);
          copy_hunter(*a, *base);
          copy_hunter(*b, *base);
          orig_generate(a.get());
          generate_candidates(*b);
          static const char* cnames[7] = {"recorded", "bottom",       "interior", "z-face-only",
                                          "anchor",   "dive/reverse", "mixed"};
          std::string what = std::string(gnames[gv]) + "/" + (gv == 0 ? cnames[cv] : "recorded");
          compare_generate(ck, *a, *b, g.frame, what.c_str());
          auto& st = stats[what];
          st[0]++;
          st[1] += a->logCount;
          st[2] += a->queueCount;
          for (uint32_t i = 0; i <= a->logCount && i < 128; i++) st[3] += a->log[i].blocked;
          for (uint32_t i = 0; i < a->queueCount; i++) st[4] += a->queue[i].anchorMode;
        }
      }
    }
    for (auto& [what, st] : stats)
      std::printf("%s oracle %-28s %6llu frames, %7llu log records, %6llu blocked, %6llu queued (%llu anchored)\n",
                  s.c_str(), what.c_str(), (unsigned long long)st[0], (unsigned long long)st[1],
                  (unsigned long long)st[3], (unsigned long long)st[2], (unsigned long long)st[4]);
    ts::Checker ik{s + " oracle input/slope/commit"};
    test_input(rec, ik, (Fn2)RVA(0xf41830), (Fn)RVA(0xf4a9b0), (Fn)RVA(0xf4a070));
    ts::Checker colk{s + " oracle collider"};
    ColliderStats cs;
    test_collider(rec, colk, cs);
    std::printf("%s oracle collider: %llu rays, %llu sweeps issued; %llu look-ahead hits, %llu stuck, %llu blocked, "
                "%llu line broken, %llu wall normals\n",
                s.c_str(), (unsigned long long)cs.rays, (unsigned long long)cs.sweeps, (unsigned long long)cs.hits,
                (unsigned long long)cs.stuck, (unsigned long long)cs.blocked, (unsigned long long)cs.broken,
                (unsigned long long)cs.walls);
    ts::Checker fk{s + " oracle frame"};
    FrameStats fs;
    test_frames(rec, fk, fs);
    std::printf("%s oracle frame: %llu frames (%llu with time scale 0.5, %llu disabled, %llu with volumes), %llu "
                "HuntNow, %llu gathered volumes, %llu log records, %llu queued, %llu line tests, %llu selections\n",
                s.c_str(), (unsigned long long)fs.frames, (unsigned long long)fs.scaled,
                (unsigned long long)fs.disabled, (unsigned long long)fs.found, (unsigned long long)fs.huntNow,
                (unsigned long long)fs.volumes, (unsigned long long)fs.logged, (unsigned long long)fs.queued,
                (unsigned long long)fs.issued, (unsigned long long)fs.selections);
    rc |= gk.report() | ck.report() | ik.report() | colk.report() | fk.report();
  }
  return rc;
}
