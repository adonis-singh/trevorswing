// Shadow test of the UpdateMotion subfunctions ported outside Physics: UpdateInputAndConfig 0x1333910 and
// Facing 0x1334140. The original UpdateMotion runs on each recorded case; its calls of these two functions
// (0x133b8b3, 0x133b8e4) are redirected to stubs that run the port on a copy of the driver with the stubbed
// calls answered from the case, rewind the replay queues, run the original on the real driver, and compare
// the driver, the outputs and the stubbed calls each side made.
#include <sys/mman.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#include "compare.h"
#include "facing.h"
#include "input.h"
#include "oracle.h"

#define MS __attribute__((ms_abi))

namespace {

using msm2::Vec3;

const ts::MotionCase* g_case = nullptr;

struct Stats {
  uint64_t calls = 0, checked = 0, failed = 0;
  std::map<std::string, uint64_t> bad;
  int printed = 0;
};
std::map<std::string, Stats> g_stats;
std::map<std::string, uint64_t> g_cover;  // input conditions seen, to show which branches the sessions reach

void check(const char* fn, const std::string& what, bool ok, const std::string& detail) {
  auto& st = g_stats[fn];
  st.checked++;
  if (ok) return;
  st.failed++;
  st.bad[what]++;
  if (st.printed++ < 8)
    std::printf("  %s mismatch: frame %llu %s: %s\n", fn, (unsigned long long)g_case->frame, what.c_str(),
                detail.c_str());
}

void cmp_u32(const char* fn, const std::string& what, uint32_t port, uint32_t orig) {
  char b[64];
  std::snprintf(b, sizeof b, "port 0x%08x orig 0x%08x", port, orig);
  check(fn, what, port == orig, b);
}

void cmp_words(const char* fn, const char* obj, const uint8_t* port, const uint8_t* orig, size_t n) {
  for (size_t off = 0; off + 4 <= n; off += 4) {
    uint32_t p, o;
    std::memcpy(&p, port + off, 4);
    std::memcpy(&o, orig + off, 4);
    char label[48];
    std::snprintf(label, sizeof label, "%s+0x%03zx", obj, off);
    cmp_u32(fn, label, p, o);
  }
}

void cmp_replay(const char* fn, const ts::MotionReplay& a0, const ts::MotionReplay& port,
                const ts::MotionReplay& orig) {
  auto n = [&](const char* what, size_t ts::MotionReplay::*f) {
    cmp_u32(fn, std::string("calls.") + what, (uint32_t)(port.*f - a0.*f), (uint32_t)(orig.*f - a0.*f));
  };
  n("cam_matrix", &ts::MotionReplay::cam_matrix);
  n("stick", &ts::MotionReplay::stick);
  n("stickturn", &ts::MotionReplay::stickturn);
  n("stickplat", &ts::MotionReplay::stickplat);
  n("stickovr", &ts::MotionReplay::stickovr);
  n("stickclamp", &ts::MotionReplay::stickclamp);
  n("setting", &ts::MotionReplay::setting);
  n("facereq", &ts::MotionReplay::facereq);
  cmp_u32(fn, "calls.errors", (uint32_t)(port.errors - a0.errors), (uint32_t)(orig.errors - a0.errors));
}

template <class T>
const T* next(const std::vector<T>& v, size_t& i) {
  if (i >= v.size()) {
    ts::motion_replay().errors++;
    return nullptr;
  }
  return &v[i++];
}

// Port worlds answering from the same queues as the oracle's stubs.
struct ReplayInputWorld : msm2::SwingInputWorld {
  msm2::Mat4 CameraMatrix() override {
    auto& r = ts::motion_replay();
    msm2::Mat4 m{};
    if (auto* v = next(r.c->cam_matrix, r.cam_matrix)) std::memcpy(&m, v->data(), 64);
    return m;
  }
  Vec3 StickWorldDirection(float* mag, float* angle) override {
    auto& r = ts::motion_replay();
    Vec3 d{};
    if (auto* v = next(r.c->stick, r.stick)) {
      std::memcpy(&d, v->dir.data(), 12);
      *mag = v->mag;
      *angle = v->ang;
    }
    return d;
  }
  Vec3 StickTurn(const Vec3&, const msm2::Mat4&, float) override {
    auto& r = ts::motion_replay();
    Vec3 d{};
    if (auto* v = next(r.c->stickturn, r.stickturn)) std::memcpy(&d, v->data(), 12);
    return d;
  }
  void StickObject(uint32_t handle, Vec3* stick) override {
    auto* obj = ts::Oracle::get().fn<void*(MS*)(const uint32_t*)>(0x29bd7b0)(&handle);
    if (!obj) return;
    auto& r = ts::motion_replay();
    if (auto* v = next(r.c->stickplat, r.stickplat)) std::memcpy(stick, v->data(), 12);
  }
  bool StickOverride(Vec3* stick) override {
    auto& r = ts::motion_replay();
    auto* v = next(r.c->stickovr, r.stickovr);
    if (!v) return false;
    if (v->hit) std::memcpy(stick, v->dir.data(), 12);
    return v->hit;
  }
  void StickClamp(Vec3* stick, float, bool) override {
    auto& r = ts::motion_replay();
    if (auto* v = next(r.c->stickclamp, r.stickclamp)) std::memcpy(stick, v->data(), 12);
  }
  float GameSetting(uint32_t id) override {
    auto& r = ts::motion_replay();
    auto* v = next(r.c->setting, r.setting);
    if (!v) return 0.0f;
    if (v->key != id) r.errors++;
    return v->value;
  }
};

struct ReplayFacingWorld : msm2::SwingFacingWorld {
  uint8_t FaceRequest(Vec3* out, const Vec3&) override {
    auto& r = ts::motion_replay();
    auto* v = next(r.c->facereq, r.facereq);
    if (!v) return 0;
    std::memcpy(out, v->dir.data(), 12);
    return v->r;
  }
  msm2::Quat CharacterRotation() override {
    msm2::Quat q;
    std::memcpy(&q, ts::motion_world().hchar + 0x53c, 16);
    return q;
  }
};

MS void shadow_input(uint8_t* drv, float dt) {
  const char* fn = "UpdateInputAndConfig";
  g_stats[fn].calls++;
  auto& w = ts::physics_world();
  alignas(16) uint8_t copy[0x730];
  std::memcpy(copy, drv, sizeof copy);
  auto& d = *reinterpret_cast<msm2::SwingDriver*>(copy);
  msm2::SwingEnv env = ts::physics_env(g_case->phys, w, nullptr);
  ts::MotionReplay r0 = ts::motion_replay();
  auto& trk = *env.trk;
  g_cover["input: stick_turn set"] += d.stick_turn != 0;
  g_cover["input: loop && !loop_done"] += d.loop && !d.loop_done;
  g_cover["input: trk+0x76e & 0x20"] += (trk.flags76e & 0x20) != 0;
  g_cover["input: stick_obj != 0"] += d.stick_obj != 0;
  ReplayInputWorld world;
  msm2::Swing_UpdateInputAndConfig(d, env, world, dt);
  ts::MotionReplay rport = ts::motion_replay();
  ts::motion_replay() = r0;
  ts::Oracle::get().fn<void(MS*)(uint8_t*, float)>(0x1333910)(drv, dt);
  cmp_words(fn, "drv", copy, drv, sizeof copy);
  cmp_replay(fn, r0, rport, ts::motion_replay());
  g_cover["input: stick_mag < 0.05"] += 0.05f > d.stick_mag;
  g_cover["input: pull back (input < 0)"] += d.input < 0.0f;
  g_cover["input: assist < 0.71"] += d.assist < 0.71f;
  g_cover["input: stickovr hit"] += rport.stickovr > r0.stickovr && r0.c->stickovr[r0.stickovr].hit;
}

MS float* shadow_facing(uint8_t* drv, float* out, float dt, uint8_t* flag) {
  const char* fn = "Facing";
  g_stats[fn].calls++;
  alignas(16) uint8_t copy[0x730];
  std::memcpy(copy, drv, sizeof copy);
  auto& d = *reinterpret_cast<msm2::SwingDriver*>(copy);
  ts::MotionReplay r0 = ts::motion_replay();
  g_cover["facing: mode " + std::to_string((int)(int8_t)d.facing_mode.value)]++;
  g_cover["facing: Len2(V) < 1"] += !(msm2::Len2(d.vel) >= 1.0f);
  g_cover["facing: arc at limit"] += !(d.arc >= 0.5f) || d.arc > 179.5f;
  ReplayFacingWorld world;
  uint8_t pflag = 0xcc;
  Vec3 p = msm2::Swing_Facing(d, world, dt, &pflag);
  ts::MotionReplay rport = ts::motion_replay();
  ts::motion_replay() = r0;
  float* ret =
      ts::Oracle::get().fn<float*(MS*)(uint8_t*, float*, float, uint8_t*)>(0x1334140)(drv, out, dt, flag);
  static const char* ax[] = {"out.x", "out.y", "out.z"};
  for (int k = 0; k < 3; ++k) {
    uint32_t a, b;
    std::memcpy(&a, &(&p.x)[k], 4);
    std::memcpy(&b, &out[k], 4);
    cmp_u32(fn, ax[k], a, b);
  }
  cmp_u32(fn, "flag", pflag, *flag);
  cmp_words(fn, "drv", copy, drv, sizeof copy);
  cmp_replay(fn, r0, rport, ts::motion_replay());
  return ret;
}

// Points the `call rel32` at site (which must call rva) at a trampoline to stub, placed after the image.
void redirect(uint64_t site, uint64_t rva, const void* stub) {
  static uint8_t* page = nullptr;
  static size_t used = 0;
  auto& exe = ts::Oracle::get().exe;
  if (!page) {
    uint64_t at = (exe.base + exe.size + 0xffff) & ~0xffffull;
    void* p = mmap(reinterpret_cast<void*>(at), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (p != reinterpret_cast<void*>(at)) {
      std::fprintf(stderr, "motion_shadow: trampoline mmap failed\n");
      std::abort();
    }
    page = static_cast<uint8_t*>(p);
  }
  uint8_t* t = page + used;
  used += 16;
  t[0] = 0x48, t[1] = 0xb8;
  std::memcpy(t + 2, &stub, 8);
  t[10] = 0xff, t[11] = 0xe0;
  uint8_t* p = exe.at(site);
  int32_t rel;
  std::memcpy(&rel, p + 1, 4);
  if (p[0] != 0xe8 || site + 5 + rel != rva) {
    std::fprintf(stderr, "motion_shadow: 0x%llx is not a call to 0x%llx\n", (unsigned long long)site,
                 (unsigned long long)rva);
    std::abort();
  }
  rel = (int32_t)((int64_t)(uint64_t)t - (int64_t)(exe.base + site + 5));
  std::memcpy(p + 1, &rel, 4);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  redirect(0x133b8b3, 0x1333910, (const void*)&shadow_input);
  redirect(0x133b8e4, 0x1334140, (const void*)&shadow_facing);
  ts::Checker chk{"swing_motion_shadow"};
  for (auto& dir : ts::sessions(argc, argv)) {
    auto rec = ts::Recording::load(dir);
    auto cases = ts::motion_cases(rec);
    for (auto& c : cases) {
      g_case = &c;
      auto r = ts::run_original_motion(c);
      chk.eq_u32((uint32_t)r.call_errors, 0, "stubbed call count", c.frame);
      chk.eq_u32((uint32_t)r.query_errors, 0, "world query count", c.frame);
    }
    std::printf("%s: %zu UpdateMotion calls\n", dir.c_str(), cases.size());
  }
  uint64_t checked = chk.checked, failed = chk.failed;
  for (auto& [fn, st] : g_stats) {
    std::printf("  %-22s calls %8llu  checks %10llu  mismatches %llu\n", fn.c_str(), (unsigned long long)st.calls,
                (unsigned long long)st.checked, (unsigned long long)st.failed);
    for (auto& [what, n] : st.bad) std::printf("    %s: %llu\n", what.c_str(), (unsigned long long)n);
    checked += st.checked;
    failed += st.failed;
  }
  std::printf("  coverage (calls):\n");
  for (auto& [what, n] : g_cover) std::printf("    %-32s %llu\n", what.c_str(), (unsigned long long)n);
  std::printf("swing_motion_shadow: %llu checks, %llu mismatches -> %s\n", (unsigned long long)checked,
              (unsigned long long)failed, failed == 0 && checked > 0 ? "PASS" : "FAIL");
  return failed == 0 && checked > 0 ? 0 : 1;
}
