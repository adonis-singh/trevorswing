#include "shadow.h"

#include <sys/mman.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ts {

namespace {

const PhysicsCase* g_case = nullptr;

std::string fmt_f32(float f) {
  char b[64];
  uint32_t u;
  std::memcpy(&u, &f, 4);
  std::snprintf(b, sizeof b, "%.9g (0x%08x)", f, u);
  return b;
}

// Trampolines (`movabs rax, stub; jmp rax`) in a page right after the image, within rel32 reach of every site.
uint8_t* trampoline(const void* stub) {
  static uint8_t* page = nullptr;
  static size_t used = 0;
  auto& exe = Oracle::get().exe;
  if (!page) {
    uint64_t at = (exe.base + exe.size + 0xffff) & ~0xffffull;
    void* p = mmap(reinterpret_cast<void*>(at), 0x10000, PROT_READ | PROT_WRITE | PROT_EXEC,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (p != reinterpret_cast<void*>(at)) { std::fprintf(stderr, "shadow: trampoline mmap failed\n"); std::abort(); }
    page = static_cast<uint8_t*>(p);
  }
  uint8_t* t = page + used;
  used += 16;
  t[0] = 0x48, t[1] = 0xb8;
  std::memcpy(t + 2, &stub, 8);
  t[10] = 0xff, t[11] = 0xe0;
  return t;
}

}  // namespace

std::vector<ShadowFn>& shadow_registry() {
  static std::vector<ShadowFn> r;
  return r;
}

std::map<std::string, ShadowStats>& shadow_stats() {
  static std::map<std::string, ShadowStats> s;
  return s;
}

void shadow_set_case(const PhysicsCase* c) { g_case = c; }

// Redirects the registered call sites (all functions, or those named in `only`).
void shadow_install(const std::vector<std::string>& only) {
  auto& exe = Oracle::get().exe;
  for (auto& f : shadow_registry()) {
    if (!only.empty() && std::find(only.begin(), only.end(), f.name) == only.end()) continue;
    uint8_t* t = trampoline(f.stub);
    for (uint64_t site : f.sites) {
      uint8_t* p = exe.at(site);
      int32_t rel;
      std::memcpy(&rel, p + 1, 4);
      if (p[0] != 0xe8 || site + 5 + rel != f.rva) {
        std::fprintf(stderr, "shadow: %s: 0x%llx is not a call to 0x%llx\n", f.name, (unsigned long long)site,
                     (unsigned long long)f.rva);
        std::abort();
      }
      int64_t nrel = (int64_t)(uint64_t)t - (int64_t)(exe.base + site + 5);
      rel = (int32_t)nrel;
      std::memcpy(p + 1, &rel, 4);
    }
    shadow_stats()[f.name];
  }
}

ShadowCall::ShadowCall(const char* fn, void* drv)
    : d(*reinterpret_cast<msm2::SwingDriver*>(drv_)), fn_(fn), real_(static_cast<uint8_t*>(drv)) {
  auto& w = physics_world();
  std::memcpy(drv_, real_, sizeof drv_);
  std::memcpy(trk_, w.trk, sizeof trk_);
  std::memcpy(proc_, w.proc, sizeof proc_);
  std::memcpy(cam_, w.camera + 0x14c, sizeof cam_);
  env = physics_env(*g_case, w, &world_);
  env.trk = reinterpret_cast<msm2::TraversalTracker*>(trk_);
  env.proc = reinterpret_cast<msm2::SwingProcessor*>(proc_);
  env.camhint = reinterpret_cast<msm2::SwingCameraHint*>(cam_);
  q0_ = query_replay();
  msgs0_ = original_impacts().size();
  shadow_stats()[fn_].calls++;
}

void* ShadowCall::map(void* p) {
  auto* b = static_cast<uint8_t*>(p);
  if (b >= real_ && b < real_ + sizeof drv_) return drv_ + (b - real_);
  return p;
}

void ShadowCall::store(const float* out, const msm2::Vec3& v) {
  auto* b = reinterpret_cast<const uint8_t*>(out);
  if (b >= real_ && b < real_ + sizeof drv_) std::memcpy(drv_ + (b - real_), &v, 12);
}

void ShadowCall::store(const float* out, float v) {
  auto* b = reinterpret_cast<const uint8_t*>(out);
  if (b >= real_ && b < real_ + sizeof drv_) std::memcpy(drv_ + (b - real_), &v, 4);
}

void ShadowCall::original() {
  qport_ = query_replay();
  query_replay() = q0_;
  ran_original_ = true;
}

void ShadowCall::check(const std::string& what, bool ok, const std::string& detail) {
  auto& st = shadow_stats()[fn_];
  st.checked++;
  if (ok) return;
  st.failed++;
  st.bad[what]++;
  if (st.printed++ < 8)
    std::printf("  %s mismatch: frame %llu %s: %s\n", fn_, (unsigned long long)g_case->frame, what.c_str(),
                detail.c_str());
}

void ShadowCall::cmp(const char* what, float port, float orig) {
  check(what, std::memcmp(&port, &orig, 4) == 0, "port " + fmt_f32(port) + " orig " + fmt_f32(orig));
}

void ShadowCall::cmp(const char* what, uint32_t port, uint32_t orig) {
  check(what, port == orig, "port " + std::to_string(port) + " orig " + std::to_string(orig));
}

void ShadowCall::cmp(const char* what, const msm2::Vec3& port, const float* orig) {
  static const char* ax[] = {".x", ".y", ".z"};
  for (int k = 0; k < 3; ++k) cmp((std::string(what) + ax[k]).c_str(), (&port.x)[k], orig[k]);
}

ShadowCall::~ShadowCall() {
  if (!ran_original_) { std::fprintf(stderr, "shadow: %s: original() not called\n", fn_); std::abort(); }
  auto& w = physics_world();
  auto words = [&](const char* obj, const uint8_t* port, const uint8_t* orig, size_t n) {
    for (size_t off = 0; off + 4 <= n; off += 4) {
      float p, o;
      std::memcpy(&p, port + off, 4);
      std::memcpy(&o, orig + off, 4);
      char label[48];
      std::snprintf(label, sizeof label, "%s+0x%03zx", obj, off);
      cmp(label, p, o);
    }
  };
  words("drv", drv_, real_, sizeof drv_);
  words("trk", trk_, w.trk, sizeof trk_);
  words("proc", proc_, w.proc, sizeof proc_);
  words("camhint", cam_, w.camera + 0x14c, sizeof cam_);
  auto& q = query_replay();
  cmp("queries.floorpoint", (uint32_t)(qport_.fp - q0_.fp), (uint32_t)(q.fp - q0_.fp));
  cmp("queries.groundheight", (uint32_t)(qport_.gh - q0_.gh), (uint32_t)(q.gh - q0_.gh));
  cmp("queries.platvel", (uint32_t)(qport_.pv - q0_.pv), (uint32_t)(q.pv - q0_.pv));
  cmp("queries.platdisp", (uint32_t)(qport_.pd - q0_.pd), (uint32_t)(q.pd - q0_.pd));
  cmp("queries.cam", (uint32_t)(qport_.cam - q0_.cam), (uint32_t)(q.cam - q0_.cam));
  cmp("queries.errors", (uint32_t)(qport_.errors - q0_.errors), (uint32_t)(q.errors - q0_.errors));
  auto orig = original_impacts();
  cmp("impacts", (uint32_t)world_.impacts.size(), (uint32_t)(orig.size() - msgs0_));
  for (size_t i = 0; i < world_.impacts.size() && msgs0_ + i < orig.size(); ++i) {
    cmp("impact.value", world_.impacts[i][0], orig[msgs0_ + i][0]);
    cmp("impact.f138", world_.impacts[i][1], orig[msgs0_ + i][1]);
  }
}

}  // namespace ts
