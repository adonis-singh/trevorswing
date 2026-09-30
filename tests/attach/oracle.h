// Oracle execution: Spider-Man2.exe mapped at its preferred base (0x140000000) in this process, so the
// original hunter functions can be called on the port's own structs (same memory layout).
#pragma once
#include <cstdint>

namespace oracle {

constexpr uint64_t kBase = 0x140000000ull;

// Maps the exe (once). Every import traps except memset/memmove/memcpy and powf/cosf/tanf/sinf/expf,
// which call the functions given to set_crt (default: the host C library).
void load();

using F1 = float (*)(float);
using F2 = float (*)(float, float);
void set_crt(F2 powf_, F1 cosf_, F1 tanf_, F1 sinf_, F1 expf_);

template <class F>
F fn(uint32_t rva) {
  return reinterpret_cast<F>(kBase + rva);
}

}  // namespace oracle
