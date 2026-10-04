// Shared by the MSM2 shader tests: fail fast, and NoContraction on a SPIR-V module.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <set>

namespace msm2test {

[[noreturn]] inline void Fail(const char* what) {
  std::fprintf(stderr, "%s\n", what);
  std::abort();
}

// Every float add, subtract, multiply, divide and dot product decorated NoContraction, so the driver evaluates both
// programs operation by operation instead of fusing different multiply-add pairs in the two code shapes.
inline std::vector<uint32_t> Precise(std::vector<uint32_t> m) {
  std::vector<uint32_t> ids;
  std::set<uint32_t> decorated;
  size_t annotations = 0;
  for (size_t i = 5; i < m.size(); i += m[i] >> 16) {
    const uint32_t op = m[i] & 0xffff;
    if (op == 71 || op == 72) annotations = i + (m[i] >> 16);                    // OpDecorate, OpMemberDecorate
    if(op==71&&(m[i]>>16)==3&&m[i+2]==42)decorated.insert(m[i+1]);
    if (op == 129 || op == 131 || op == 133 || op == 136 || op == 142 || op == 148) ids.push_back(m[i + 2]);
  }
  if (annotations == 0) Fail("SPIR-V module without decorations");
  std::vector<uint32_t> d;
  for (uint32_t id : ids)if(decorated.insert(id).second)
    d.insert(d.end(), {3u << 16 | 71u, id, 42u});      // OpDecorate id NoContraction, once
  m.insert(m.begin() + long(annotations), d.begin(), d.end());
  return m;
}

}  // namespace msm2test
