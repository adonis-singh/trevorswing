// Microsoft x64 entry of the platform's thunks for code run natively (the exe's own machine code in oracles):
// r11d = thunk index. Saves the Microsoft x64 non-volatile registers the System V platform code may change (rsi, rdi,
// xmm6..xmm15), moves to the thread's platform stack (TEB+0x1f00, 0: stay), calls
// tse_native_thunk(index, regs, entryRsp) with regs = {rcx, rdx, r8, r9, xmm0..xmm3 (16 bytes each)}, and returns its
// rax with xmm0 = regs' xmm0 slot (the handler's float result).
    .text
    .globl tse_native_thunk_entry
    .type tse_native_thunk_entry,@function
tse_native_thunk_entry:
    // Nothing may be written below the entry rsp on the module stack: a handler emulates its function's own stack
    // effects there (Wine's memmove saves rsi/rdi at entry rsp - 8/-16). Everything is saved on the platform stack.
    mov %rsp,%r10                 // entry rsp: the return address slot
    mov %gs:0x1f00,%rsp
    and $-16,%rsp
    sub $(16+160+128+96+32),%rsp
    mov %r10,0(%rsp)              // module rsp
    // non-volatile registers of the Microsoft x64 convention the System V code may change
    mov %rbx,16(%rsp)
    mov %rbp,24(%rsp)
    mov %rsi,32(%rsp)
    mov %rdi,40(%rsp)
    mov %r12,48(%rsp)
    mov %r13,56(%rsp)
    mov %r14,64(%rsp)
    mov %r15,72(%rsp)
    movdqu %xmm6,80(%rsp)
    movdqu %xmm7,96(%rsp)
    movdqu %xmm8,112(%rsp)
    movdqu %xmm9,128(%rsp)
    movdqu %xmm10,144(%rsp)
    movdqu %xmm11,160(%rsp)
    movdqu %xmm12,176(%rsp)
    movdqu %xmm13,192(%rsp)
    movdqu %xmm14,208(%rsp)
    movdqu %xmm15,224(%rsp)
    // block at 240: g[16] in rax rcx rdx rbx rsp rbp rsi rdi r8..r15 order, then xmm0..xmm3
    mov %rax,240(%rsp)
    mov %rcx,248(%rsp)
    mov %rdx,256(%rsp)
    mov %rbx,264(%rsp)
    mov %r10,272(%rsp)
    mov %rbp,280(%rsp)
    mov %rsi,288(%rsp)
    mov %rdi,296(%rsp)
    mov %r8,304(%rsp)
    mov %r9,312(%rsp)
    mov %r10,320(%rsp)
    mov %r11,328(%rsp)
    mov %r12,336(%rsp)
    mov %r13,344(%rsp)
    mov %r14,352(%rsp)
    mov %r15,360(%rsp)
    movdqu %xmm0,368(%rsp)
    movdqu %xmm1,384(%rsp)
    movdqu %xmm2,400(%rsp)
    movdqu %xmm3,416(%rsp)
    movdqu %xmm4,432(%rsp)
    movdqu %xmm5,448(%rsp)
    mov %rsp,%rbx                 // rbx: this frame (preserved by the System V call)
    mov %r11d,%edi
    lea 240(%rsp),%rsi
    mov %r10,%rdx
    call tse_native_thunk
    // the volatile registers as the handler left them (the translation's register file after the call)
    movdqu 368(%rbx),%xmm0
    movdqu 384(%rbx),%xmm1
    movdqu 400(%rbx),%xmm2
    movdqu 416(%rbx),%xmm3
    movdqu 432(%rbx),%xmm4
    movdqu 448(%rbx),%xmm5
    mov 248(%rbx),%rcx
    mov 256(%rbx),%rdx
    mov 304(%rbx),%r8
    mov 312(%rbx),%r9
    mov 320(%rbx),%r10
    mov 328(%rbx),%r11
    movdqu 80(%rbx),%xmm6
    movdqu 96(%rbx),%xmm7
    movdqu 112(%rbx),%xmm8
    movdqu 128(%rbx),%xmm9
    movdqu 144(%rbx),%xmm10
    movdqu 160(%rbx),%xmm11
    movdqu 176(%rbx),%xmm12
    movdqu 192(%rbx),%xmm13
    movdqu 208(%rbx),%xmm14
    movdqu 224(%rbx),%xmm15
    mov 24(%rbx),%rbp
    mov 32(%rbx),%rsi
    mov 40(%rbx),%rdi
    mov 48(%rbx),%r12
    mov 56(%rbx),%r13
    mov 64(%rbx),%r14
    mov 72(%rbx),%r15
    mov 0(%rbx),%rsp              // back on the module stack at the entry rsp
    mov 16(%rbx),%rbx
    ret
    .size tse_native_thunk_entry,.-tse_native_thunk_entry

// uint64_t tse_msabi_call_on(uint64_t fn, const uint64_t regs[8], const uint64_t* stack, uint64_t count,
//                            uint64_t* xmm0, uint64_t rsp)
// Calls Microsoft x64 code on the module stack: rsp = `rsp` at the call (16-aligned; stack arguments above the
// shadow space), so the callee's entry rsp is rsp - 8. The callee starts with the register file the translation's
// callbacks start with: arguments in rcx rdx r8 r9 / xmm0..xmm3, every other general and xmm register 0. The host
// frame is found again through the TEB (gs:0x1f08; nested calls keep the previous value on their own frame).
    .globl tse_msabi_call_on
    .type tse_msabi_call_on,@function
tse_msabi_call_on:
    push %rbp
    mov %rsp,%rbp
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    push %r8                      // xmm0 result pointer
    pushq %gs:0x1f08              // the enclosing call's host frame
    mov %rsp,%gs:0x1f08
    mov %rdi,%r12
    mov %rsi,%r13
    mov %r9,%rsp                  // the requested stack: shadow space at rsp, arguments at rsp + 32
    xor %r10,%r10
1:  cmp %rcx,%r10
    jae 2f
    mov (%rdx,%r10,8),%r11
    mov %r11,32(%rsp,%r10,8)
    inc %r10
    jmp 1b
2:  pxor %xmm4,%xmm4
    pxor %xmm5,%xmm5
    pxor %xmm6,%xmm6
    pxor %xmm7,%xmm7
    pxor %xmm8,%xmm8
    pxor %xmm9,%xmm9
    pxor %xmm10,%xmm10
    pxor %xmm11,%xmm11
    pxor %xmm12,%xmm12
    pxor %xmm13,%xmm13
    pxor %xmm14,%xmm14
    pxor %xmm15,%xmm15
    movq 32(%r13),%xmm0
    movq 40(%r13),%xmm1
    movq 48(%r13),%xmm2
    movq 56(%r13),%xmm3
    mov (%r13),%rcx
    mov 8(%r13),%rdx
    mov 16(%r13),%r8
    mov 24(%r13),%r9
    mov %r12,%rax
    xor %ebx,%ebx
    xor %ebp,%ebp
    xor %esi,%esi
    xor %edi,%edi
    xor %r10d,%r10d
    xor %r11d,%r11d
    xor %r12d,%r12d
    xor %r13d,%r13d
    xor %r14d,%r14d
    xor %r15d,%r15d
    // return address: the platform's fixed return trampoline (tse_msabi_return_address, in the thunk region), which
    // jumps to tse_msabi_call_on_return; the translation's callbacks write the same return address
    mov tse_msabi_return_address(%rip),%r11
    push %r11
    xor %r11d,%r11d
    jmp *%rax                     // rax: the callee (the translation's callbacks start with rax = callee too)
    .globl tse_msabi_call_on_return
tse_msabi_call_on_return:
    mov %gs:0x1f08,%rsp
    popq %gs:0x1f08
    pop %r8
    movq %xmm0,(%r8)
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    pop %rbp
    ret
    .size tse_msabi_call_on,.-tse_msabi_call_on
    .section .note.GNU-stack,"",@progbits
