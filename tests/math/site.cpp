#include "site.h"

#include <cstring>

extern "C" {
thread_local site::Ctx site_in, site_out;
thread_local uint64_t site_host_rsp, site_start;
void site_enter();
void site_ret();
}

// site_enter: save the host's callee-saved registers and rsp, load site_in (xmm0-15, then every GPR,
// rsp last) and jump to site_start. site_ret (reached through the patched jmp): store every register to
// site_out, restore the host stack and return from site_enter. TLS is addressed %fs-relative
// (local-exec) so no register is needed at either transition.
__asm__(R"(
  .text
  .globl site_enter
  .type site_enter, @function
site_enter:
  push %rbx
  push %rbp
  push %r12
  push %r13
  push %r14
  push %r15
  mov %rsp, %fs:site_host_rsp@tpoff
  .irp i, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
  vmovups %fs:site_in@tpoff+16*\i, %xmm\i
  .endr
  mov %fs:site_in@tpoff+256+8*0, %rax
  mov %fs:site_in@tpoff+256+8*1, %rcx
  mov %fs:site_in@tpoff+256+8*2, %rdx
  mov %fs:site_in@tpoff+256+8*3, %rbx
  mov %fs:site_in@tpoff+256+8*5, %rbp
  mov %fs:site_in@tpoff+256+8*6, %rsi
  mov %fs:site_in@tpoff+256+8*7, %rdi
  mov %fs:site_in@tpoff+256+8*8, %r8
  mov %fs:site_in@tpoff+256+8*9, %r9
  mov %fs:site_in@tpoff+256+8*10, %r10
  mov %fs:site_in@tpoff+256+8*11, %r11
  mov %fs:site_in@tpoff+256+8*12, %r12
  mov %fs:site_in@tpoff+256+8*13, %r13
  mov %fs:site_in@tpoff+256+8*14, %r14
  mov %fs:site_in@tpoff+256+8*15, %r15
  mov %fs:site_in@tpoff+256+8*4, %rsp
  jmp *%fs:site_start@tpoff

  .globl site_ret
  .type site_ret, @function
site_ret:
  mov %rax, %fs:site_out@tpoff+256+8*0
  mov %rcx, %fs:site_out@tpoff+256+8*1
  mov %rdx, %fs:site_out@tpoff+256+8*2
  mov %rbx, %fs:site_out@tpoff+256+8*3
  mov %rsp, %fs:site_out@tpoff+256+8*4
  mov %rbp, %fs:site_out@tpoff+256+8*5
  mov %rsi, %fs:site_out@tpoff+256+8*6
  mov %rdi, %fs:site_out@tpoff+256+8*7
  mov %r8, %fs:site_out@tpoff+256+8*8
  mov %r9, %fs:site_out@tpoff+256+8*9
  mov %r10, %fs:site_out@tpoff+256+8*10
  mov %r11, %fs:site_out@tpoff+256+8*11
  mov %r12, %fs:site_out@tpoff+256+8*12
  mov %r13, %fs:site_out@tpoff+256+8*13
  mov %r14, %fs:site_out@tpoff+256+8*14
  mov %r15, %fs:site_out@tpoff+256+8*15
  .irp i, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
  vmovups %xmm\i, %fs:site_out@tpoff+16*\i
  .endr
  mov %fs:site_host_rsp@tpoff, %rsp
  pop %r15
  pop %r14
  pop %r13
  pop %r12
  pop %rbp
  pop %rbx
  ret
)");

namespace site {

namespace {
alignas(64) thread_local uint8_t t_scratch[1 << 16];
}

uint8_t* scratch(int64_t off) { return t_scratch + (1 << 15) + off; }

Ctx fresh() {
  Ctx c;
  std::memset(&c, 0, sizeof c);
  for (auto& g : c.gpr) g = (uint64_t)scratch(0);
  return c;
}

Patch::Patch(uint64_t e) : end(e) {
  std::memcpy(saved, (void*)e, sizeof saved);
  uint8_t j[14] = {0xff, 0x25, 0, 0, 0, 0};
  uint64_t t = (uint64_t)&site_ret;
  std::memcpy(j + 6, &t, 8);
  std::memcpy((void*)e, j, sizeof j);
}

Patch::~Patch() { std::memcpy((void*)end, saved, sizeof saved); }

void run(uint64_t start, const Ctx& in, Ctx& out) {
  site_in = in;
  site_start = start;
  site_enter();
  out = site_out;
}

}  // namespace site
