// uint64_t tse_msabi_call(uint64_t fn, const uint64_t regs[8], const uint64_t* stack, uint64_t count, uint64_t* xmm0)
// Calls a Microsoft x64 function: rcx rdx r8 r9 = regs[0..3], xmm0..3 low quadwords = regs[4..7], `count` stack
// arguments from `stack` placed after the 32-byte shadow space; returns rax and stores xmm0's low quadword.
    .text
    .globl tse_msabi_call
    .type tse_msabi_call,@function
tse_msabi_call:
    push %rbp
    mov %rsp,%rbp
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    mov %rdi,%r12
    mov %rsi,%r13
    mov %r8,%r14
    lea 32(,%rcx,8),%rax
    sub %rax,%rsp
    and $-16,%rsp
    xor %r10,%r10
1:  cmp %rcx,%r10
    jae 2f
    mov (%rdx,%r10,8),%r11
    mov %r11,32(%rsp,%r10,8)
    inc %r10
    jmp 1b
2:  movq 32(%r13),%xmm0
    movq 40(%r13),%xmm1
    movq 48(%r13),%xmm2
    movq 56(%r13),%xmm3
    mov (%r13),%rcx
    mov 8(%r13),%rdx
    mov 16(%r13),%r8
    mov 24(%r13),%r9
    call *%r12
    movq %xmm0,(%r14)
    lea -40(%rbp),%rsp
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    pop %rbp
    ret
    .size tse_msabi_call,.-tse_msabi_call
    .section .note.GNU-stack,"",@progbits
