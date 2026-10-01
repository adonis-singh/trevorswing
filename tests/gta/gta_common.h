// Shared helpers for the GTA differential tests (recordings under data/recordings/gta/, spec gta-re/hook/specs).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <xmmintrin.h>

#include "recording.h"

namespace gtatest {

// GTA's game update thread runs with MXCSR 0x9fbf (Proton exception trace): all exceptions masked and FTZ,
// no DAZ. Sticky flags are irrelevant.
inline void set_gta_mxcsr() { _mm_setcsr(0x9f80); }

inline uint32_t bits(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return b;
}

// Counts of recorded calls per input case, printed after the run so a pass shows which branches it exercised.
struct Coverage {
  std::vector<std::pair<std::string, long>> counts;
  void add(const std::string& k) {
    for (auto& [name, n] : counts)
      if (name == k) {
        n++;
        return;
      }
    counts.push_back({k, 1});
  }
  void print() const {
    std::printf("coverage:");
    for (auto& [name, n] : counts) std::printf(" %s=%ld", name.c_str(), n);
    std::printf("\n");
  }
};

// The dump `label` of the pre (phase 0) or post (phase 1) record of a call, nullptr if the game could not read it.
inline const ts::Dump* dump_if_read(const ts::Call& c, int phase, const std::string& label) {
  for (auto& d : c.hook->dumps)
    if (d.phase == phase && d.label == label)
      for (auto& x : (phase ? c.post : c.pre)->dumps)
        if (x.id == d.id) return x.ok ? &x : nullptr;
  std::fprintf(stderr, "no dump %s in hook %s\n", label.c_str(), c.hook->name.c_str());
  std::abort();
}

// Runs `per_session(rec, chk)` on every session of the test set that has `hook`; returns the exit code.
template <class F>
int run(const char* name, const char* hook, int argc, char** argv, F per_session) {
  if (argc != 3) return 2;
  set_gta_mxcsr();
  ts::Checker total{name};
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name(hook)) {
      std::printf("  no %s hook in this session\n", hook);
      rc = 1;
      continue;
    }
    ts::Checker chk{name};
    per_session(rec, chk);
    chk.report();
    total.checked += chk.checked;
    total.failed += chk.failed;
    if (chk.failed) rc = 1;
  }
  std::printf("== total\n");
  total.report();
  return total.checked ? rc : 1;
}

}  // namespace gtatest
