    .intel_syntax noprefix

    .text

/* Generic hook entry/exit.
   Ctx layout (matches struct Ctx in hooks.h): xmm[16] at 0 (256 bytes), gpr[16] at 256
   (rax rcx rdx rbx rsp rbp rsi rdi r8..r15), rflags at 384. Frame is 400 bytes.

   ts_entry: reached from a per-hook thunk with r11 = Hook*, rsp -> caller's return address.
   ts_on_pre(Hook*, Ctx*) records, replaces [entry rsp] with ts_exit and returns the trampoline. */

    .macro SAVE_CTX
    mov [rsp+256+0*8], rax
    mov [rsp+256+1*8], rcx
    mov [rsp+256+2*8], rdx
    mov [rsp+256+3*8], rbx
    mov [rsp+256+5*8], rbp
    mov [rsp+256+6*8], rsi
    mov [rsp+256+7*8], rdi
    mov [rsp+256+8*8], r8
    mov [rsp+256+9*8], r9
    mov [rsp+256+10*8], r10
    mov [rsp+256+11*8], r11
    mov [rsp+256+12*8], r12
    mov [rsp+256+13*8], r13
    mov [rsp+256+14*8], r14
    mov [rsp+256+15*8], r15
    movups [rsp+0*16], xmm0
    movups [rsp+1*16], xmm1
    movups [rsp+2*16], xmm2
    movups [rsp+3*16], xmm3
    movups [rsp+4*16], xmm4
    movups [rsp+5*16], xmm5
    movups [rsp+6*16], xmm6
    movups [rsp+7*16], xmm7
    movups [rsp+8*16], xmm8
    movups [rsp+9*16], xmm9
    movups [rsp+10*16], xmm10
    movups [rsp+11*16], xmm11
    movups [rsp+12*16], xmm12
    movups [rsp+13*16], xmm13
    movups [rsp+14*16], xmm14
    movups [rsp+15*16], xmm15
    mov rax, [rsp+400]
    mov [rsp+384], rax
    .endm

    .macro RESTORE_XMM
    movups xmm0, [rsp+0*16]
    movups xmm1, [rsp+1*16]
    movups xmm2, [rsp+2*16]
    movups xmm3, [rsp+3*16]
    movups xmm4, [rsp+4*16]
    movups xmm5, [rsp+5*16]
    movups xmm6, [rsp+6*16]
    movups xmm7, [rsp+7*16]
    movups xmm8, [rsp+8*16]
    movups xmm9, [rsp+9*16]
    movups xmm10, [rsp+10*16]
    movups xmm11, [rsp+11*16]
    movups xmm12, [rsp+12*16]
    movups xmm13, [rsp+13*16]
    movups xmm14, [rsp+14*16]
    movups xmm15, [rsp+15*16]
    .endm

    .macro RESTORE_GPR_NO_R11
    mov rax, [rsp+256+0*8]
    mov rcx, [rsp+256+1*8]
    mov rdx, [rsp+256+2*8]
    mov rbx, [rsp+256+3*8]
    mov rbp, [rsp+256+5*8]
    mov rsi, [rsp+256+6*8]
    mov rdi, [rsp+256+7*8]
    mov r8, [rsp+256+8*8]
    mov r9, [rsp+256+9*8]
    mov r10, [rsp+256+10*8]
    mov r12, [rsp+256+12*8]
    mov r13, [rsp+256+13*8]
    mov r14, [rsp+256+14*8]
    mov r15, [rsp+256+15*8]
    .endm

    .globl ts_entry
ts_entry:
    pushfq
    sub rsp, 400
    SAVE_CTX
    lea rax, [rsp+400+8]
    mov [rsp+256+4*8], rax
    mov rcx, r11
    mov rdx, rsp
    /* Mid-function hooks need not arrive at Win64's function-entry stack alignment. r12 is
       already saved in Ctx and is callee-preserved, so keep the context base while aligning. */
    mov r12, rsp
    and rsp, -16
    sub rsp, 32
    call ts_on_pre
    mov rsp, r12
    mov r11, rax
    RESTORE_XMM
    RESTORE_GPR_NO_R11
    add rsp, 400
    popfq
    jmp r11

/* ts_exit: the hooked function returned here (its return address was replaced).
   ts_on_post(Ctx*) records and returns the real return address. */
    .globl ts_exit
ts_exit:
    push rax
    pushfq
    sub rsp, 400
    SAVE_CTX
    lea rax, [rsp+400+16]
    mov [rsp+256+4*8], rax
    mov rcx, rsp
    mov r12, rsp
    and rsp, -16
    sub rsp, 32
    call ts_on_post
    mov rsp, r12
    mov [rsp+400+8], rax
    RESTORE_XMM
    RESTORE_GPR_NO_R11
    mov r11, [rsp+256+11*8]
    add rsp, 400
    popfq
    ret
