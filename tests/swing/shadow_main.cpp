// swing_shadow: runs the original Physics on every recorded call with the registered port subfunctions
// shadowing their originals (shadow.h), and reports per function: calls, checks, mismatches per item.
// SWING_SHADOW=Drag,ContactDamp limits the run to those functions.
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "compare.h"
#include "shadow.h"

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  std::vector<std::string> only;
  if (const char* e = std::getenv("SWING_SHADOW")) {
    std::stringstream ss(e);
    for (std::string n; std::getline(ss, n, ',');) only.push_back(n);
  }
  ts::shadow_install(only);
  ts::Checker chk{"swing_shadow"};
  for (auto& dir : ts::sessions(argc, argv)) {
    auto rec = ts::Recording::load(dir);
    auto cases = ts::physics_cases(rec);
    std::map<std::string, ts::ShadowStats> before = ts::shadow_stats();
    uint64_t sane = 0;
    for (auto& c : cases) {
      ts::shadow_set_case(&c);
      auto r = ts::run_original_physics(c);
      bool same = true;
      for (size_t off = 0; off < 0x730; off += 4)
        same &= ts::drv_pointer_word(off) || std::memcmp(&r.drv[off], &c.drv_post[off], 4) == 0;
      sane += !same;
    }
    std::printf("%s: %zu Physics calls (original with shadows differs from the recording on %llu)\n", dir.c_str(),
                cases.size(), (unsigned long long)sane);
    for (auto& [name, st] : ts::shadow_stats()) {
      auto& b = before[name];
      std::printf("  %-16s calls %8llu  checks %10llu  mismatches %llu\n", name.c_str(),
                  (unsigned long long)(st.calls - b.calls), (unsigned long long)(st.checked - b.checked),
                  (unsigned long long)(st.failed - b.failed));
    }
  }
  for (auto& [name, st] : ts::shadow_stats()) {
    chk.checked += st.checked;
    chk.failed += st.failed;
    if (st.bad.empty()) continue;
    std::printf("%s: mismatching items (item: count)\n", name.c_str());
    int n = 0;
    for (auto& [what, k] : st.bad)
      if (n++ < 40) std::printf("  %s: %llu\n", what.c_str(), (unsigned long long)k);
  }
  return chk.report();
}
