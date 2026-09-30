// Shadow tests: each port subfunction is diffed against the original on the exact inputs it gets inside the
// original Physics. The original's call sites of the subfunction are redirected to a stub (ms_abi, same
// signature) that
//   1. constructs a ShadowCall: copies of the driver, tracker, processor and camera hint for the port,
//   2. runs the port on the copies (world queries answered from the replay queues),
//   3. calls s.original(), which rewinds the replay queues, then calls the original on the real objects,
//   4. compares the results (s.cmp), and on destruction the copies against the real objects, the queries
//      each side consumed and the impact messages each side posted,
// and returns the original's results, so the enclosing original Physics is unaffected.
//
// Registering a stub (in a tests/swing/shadow_*.cpp file):
//
//   MS float* shadow_drag(uint8_t* drv, float* out, const float* v, float h) {
//     ts::ShadowCall s("Drag", drv);
//     Vec3 p = msm2::Swing_Drag(s.d, s.vec(v), h);
//     s.store(out, p);
//     s.original();
//     ts::original<decltype(&shadow_drag)>(0x1332a60)(drv, out, v, h);
//     s.cmp("out", p, out);
//     return out;
//   }
//   SWING_SHADOW(Drag, 0x1332a60, shadow_drag, {0x1334dcc});
#pragma once
#include <cstdint>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>

#include "msm2/swing.h"
#include "oracle.h"

#define MS __attribute__((ms_abi))

namespace ts {

struct ShadowFn {
  const char* name;
  uint64_t rva;
  const void* stub;
  std::vector<uint64_t> sites;  // RVAs of `call rel32` instructions that call rva
};
std::vector<ShadowFn>& shadow_registry();
struct ShadowReg {
  ShadowReg(const char* n, uint64_t rva, const void* stub, std::initializer_list<uint64_t> sites) {
    shadow_registry().push_back({n, rva, stub, sites});
  }
};
#define SWING_SHADOW(name, rva, stub, ...) \
  static ts::ShadowReg shadow_reg_##name{#name, rva, (const void*)&stub, __VA_ARGS__}

// The original function at rva (not redirected: only call sites are).
template <class F> F original(uint64_t rva) { return Oracle::get().fn<F>(rva); }

// Per-function results.
struct ShadowStats {
  uint64_t calls = 0, checked = 0, failed = 0;
  std::map<std::string, uint64_t> bad;  // mismatch count per compared item
  int printed = 0;
};
std::map<std::string, ShadowStats>& shadow_stats();

// Case being run (set by the test driver before each original Physics call).
void shadow_set_case(const PhysicsCase* c);
// Redirects the call sites of the registered functions (all, or those named in `only`).
void shadow_install(const std::vector<std::string>& only);

class ShadowCall {
 public:
  ShadowCall(const char* fn, void* drv);
  ~ShadowCall();
  ShadowCall(const ShadowCall&) = delete;

  msm2::SwingDriver& d;  // port copy of the driver
  msm2::SwingEnv env;    // port environment: copies of tracker, processor, camera hint; replay world

  // A pointer argument of the original as the port must see it: pointers into the real driver map to the copy.
  template <class T> T* arg(T* p) { return reinterpret_cast<T*>(map(const_cast<void*>((const void*)p))); }
  const msm2::Vec3& vec(const float* p) { return *arg(reinterpret_cast<const msm2::Vec3*>(p)); }
  // Writes the port's result where the original writes its out value, when that is inside the driver.
  void store(const float* out, const msm2::Vec3& v);
  void store(const float* out, float v);

  void original();  // rewinds the replay queues; call right before the original

  void cmp(const char* what, const msm2::Vec3& port, const float* orig);
  void cmp(const char* what, float port, float orig);
  void cmp(const char* what, uint32_t port, uint32_t orig);

 private:
  void* map(void* p);
  void check(const std::string& what, bool ok, const std::string& detail);

  const char* fn_;
  uint8_t* real_;
  alignas(16) uint8_t drv_[0x730];
  alignas(16) uint8_t trk_[0x780];
  alignas(16) uint8_t proc_[0x2f0];
  alignas(16) uint8_t cam_[0x10];
  ReplayWorld world_;
  QueryReplay q0_, qport_;
  size_t msgs0_;
  bool ran_original_ = false;
};

}  // namespace ts
