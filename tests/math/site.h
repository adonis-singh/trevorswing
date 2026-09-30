// Runs a byte range [start, end) of the mapped exe in place: loads a full register context, jumps to
// start, and returns when execution reaches end, where a Patch has written a 14-byte absolute jmp.
// Used to check inline idioms against the instructions of a real call site.
#pragma once
#include <cstdint>

namespace site {

enum Gpr { RAX, RCX, RDX, RBX, RSP, RBP, RSI, RDI, R8, R9, R10, R11, R12, R13, R14, R15 };

struct alignas(16) Ctx {
  float xmm[16][4];
  uint64_t gpr[16];
};

// Overwrites 14 bytes at VA `end` with `jmp [rip+0]; dq site_ret` for its lifetime. One Patch at a time;
// run() may be called from several threads while it is alive.
struct Patch {
  explicit Patch(uint64_t end);
  ~Patch();
  uint64_t end;
  uint8_t saved[14];
};

// Context with zeroed xmm registers and every GPR (rsp and rbp included) pointing into the middle of a
// 64 KiB per-thread scratch area, so the site's stack and pointer accesses stay in owned memory.
Ctx fresh();
// Pointer to byte `off` from the middle of the per-thread scratch area (off may be negative).
uint8_t* scratch(int64_t off);

// Executes from VA `start` until the patched end. Every register of `out` is the value at the end.
void run(uint64_t start, const Ctx& in, Ctx& out);

}  // namespace site
