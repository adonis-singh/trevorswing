// Original CPhysics entity passes on the same guest stack; called systems are controlled, not replaced in runtime.
#include <array>
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include "../../tests/math/pe.h"
#include "../../tests/math/site.h"
#include "gta_dump.h"
#include "tse/ambient_audio.h"
#include "../../tests/common/recording.h"
#include "tse/physics_update.h"
#include "tse/physics_simulator.h"
#include "tse/traffic.h"
#include "tse/world_process.h"
#include "tse/euphoria.h"
#include "tse/native_teb.h"
#include "../src/core/lifted/runtime.h"
#include "../src/boot/boot.h"
extern "C" {
LiftCpu entityInput{},entityOutput{},entityCallCpu{};
uint64_t entityHostRsp{},entityTarget{},entityServiceRsp{};
uint32_t entityNativeServiceTarget{};
void entityNativeInvoke();void entityNativeCall();void entityServiceBody();
void entityNativeMathPow();void entityNativeMathSin();
void entityNativeMaterialTail();
void entityNativePredicateTail();void entityNativeSourceTail();
void entityNativeResponseTailA();void entityNativeResponseTailB();void entityNativeReference();
void entityNativeRegistryLock();void entityNativeRegistryUnlock();
}
asm(R"ASM(
.text
.global entityNativeRegistryLock
entityNativeRegistryLock:
movl $0x1388f0,entityNativeServiceTarget(%rip)
jmp entityNativeCall
.global entityNativeRegistryUnlock
entityNativeRegistryUnlock:
movl $0x138920,entityNativeServiceTarget(%rip)
jmp entityNativeCall
.global entityNativeInvoke
entityNativeInvoke:
push %rbx
push %rbp
push %r12
push %r13
push %r14
push %r15
mov %rsp,entityHostRsp(%rip)
movdqu entityInput+0(%rip),%xmm0
movdqu entityInput+16(%rip),%xmm1
movdqu entityInput+32(%rip),%xmm2
movdqu entityInput+48(%rip),%xmm3
movdqu entityInput+64(%rip),%xmm4
movdqu entityInput+80(%rip),%xmm5
movdqu entityInput+96(%rip),%xmm6
movdqu entityInput+112(%rip),%xmm7
movdqu entityInput+128(%rip),%xmm8
movdqu entityInput+144(%rip),%xmm9
movdqu entityInput+160(%rip),%xmm10
movdqu entityInput+176(%rip),%xmm11
movdqu entityInput+192(%rip),%xmm12
movdqu entityInput+208(%rip),%xmm13
movdqu entityInput+224(%rip),%xmm14
movdqu entityInput+240(%rip),%xmm15
mov entityInput+256(%rip),%rax
mov entityInput+264(%rip),%rcx
mov entityInput+272(%rip),%rdx
mov entityInput+280(%rip),%rbx
mov entityInput+288(%rip),%rsp
mov entityInput+296(%rip),%rbp
mov entityInput+304(%rip),%rsi
mov entityInput+312(%rip),%rdi
mov entityInput+320(%rip),%r8
mov entityInput+328(%rip),%r9
mov entityInput+336(%rip),%r10
mov entityInput+344(%rip),%r11
mov entityInput+352(%rip),%r12
mov entityInput+360(%rip),%r13
mov entityInput+368(%rip),%r14
mov entityInput+376(%rip),%r15
add $8,%rsp
call *entityTarget(%rip)
movdqu %xmm0,entityOutput+0(%rip)
movdqu %xmm1,entityOutput+16(%rip)
movdqu %xmm2,entityOutput+32(%rip)
movdqu %xmm3,entityOutput+48(%rip)
movdqu %xmm4,entityOutput+64(%rip)
movdqu %xmm5,entityOutput+80(%rip)
movdqu %xmm6,entityOutput+96(%rip)
movdqu %xmm7,entityOutput+112(%rip)
movdqu %xmm8,entityOutput+128(%rip)
movdqu %xmm9,entityOutput+144(%rip)
movdqu %xmm10,entityOutput+160(%rip)
movdqu %xmm11,entityOutput+176(%rip)
movdqu %xmm12,entityOutput+192(%rip)
movdqu %xmm13,entityOutput+208(%rip)
movdqu %xmm14,entityOutput+224(%rip)
movdqu %xmm15,entityOutput+240(%rip)
mov %rax,entityOutput+256(%rip)
mov %rcx,entityOutput+264(%rip)
mov %rdx,entityOutput+272(%rip)
mov %rbx,entityOutput+280(%rip)
mov %rsp,entityOutput+288(%rip)
mov %rbp,entityOutput+296(%rip)
mov %rsi,entityOutput+304(%rip)
mov %rdi,entityOutput+312(%rip)
mov %r8,entityOutput+320(%rip)
mov %r9,entityOutput+328(%rip)
mov %r10,entityOutput+336(%rip)
mov %r11,entityOutput+344(%rip)
mov %r12,entityOutput+352(%rip)
mov %r13,entityOutput+360(%rip)
mov %r14,entityOutput+368(%rip)
mov %r15,entityOutput+376(%rip)
mov entityHostRsp(%rip),%rsp
pop %r15
pop %r14
pop %r13
pop %r12
pop %rbp
pop %rbx
ret
.global entityNativeReference
entityNativeReference:
movl $0x33e90,entityNativeServiceTarget(%rip)
jmp entityNativeCall
.global entityNativeSourceTail
entityNativeSourceTail:
movl $0x6260,entityNativeServiceTarget(%rip)
jmp entityNativeCall
.global entityNativePredicateTail
entityNativePredicateTail:
movl $0x15efa0,entityNativeServiceTarget(%rip)
jmp entityNativeCall
.global entityNativeResponseTailA
entityNativeResponseTailA:
movl $0x1dc2d40,entityNativeServiceTarget(%rip)
jmp entityNativeCall
.global entityNativeResponseTailB
entityNativeResponseTailB:
movl $0x1dc2ff0,entityNativeServiceTarget(%rip)
jmp entityNativeCall
.global entityNativeMaterialTail
entityNativeMaterialTail:
movl $0xa12ae0,entityNativeServiceTarget(%rip)
jmp entityNativeCall
.global entityNativeMathPow
entityNativeMathPow:
movl $0x51226d4,entityNativeServiceTarget(%rip)
jmp entityNativeCall
.global entityNativeMathSin
entityNativeMathSin:
movl $0x51226e4,entityNativeServiceTarget(%rip)
jmp entityNativeCall
.global entityNativeCall
entityNativeCall:
movdqu %xmm0,entityCallCpu+0(%rip)
movdqu %xmm1,entityCallCpu+16(%rip)
movdqu %xmm2,entityCallCpu+32(%rip)
movdqu %xmm3,entityCallCpu+48(%rip)
movdqu %xmm4,entityCallCpu+64(%rip)
movdqu %xmm5,entityCallCpu+80(%rip)
movdqu %xmm6,entityCallCpu+96(%rip)
movdqu %xmm7,entityCallCpu+112(%rip)
movdqu %xmm8,entityCallCpu+128(%rip)
movdqu %xmm9,entityCallCpu+144(%rip)
movdqu %xmm10,entityCallCpu+160(%rip)
movdqu %xmm11,entityCallCpu+176(%rip)
movdqu %xmm12,entityCallCpu+192(%rip)
movdqu %xmm13,entityCallCpu+208(%rip)
movdqu %xmm14,entityCallCpu+224(%rip)
movdqu %xmm15,entityCallCpu+240(%rip)
mov %rax,entityCallCpu+256(%rip)
mov %rcx,entityCallCpu+264(%rip)
mov %rdx,entityCallCpu+272(%rip)
mov %rbx,entityCallCpu+280(%rip)
mov %rsp,entityCallCpu+288(%rip)
mov %rbp,entityCallCpu+296(%rip)
mov %rsi,entityCallCpu+304(%rip)
mov %rdi,entityCallCpu+312(%rip)
mov %r8,entityCallCpu+320(%rip)
mov %r9,entityCallCpu+328(%rip)
mov %r10,entityCallCpu+336(%rip)
mov %r11,entityCallCpu+344(%rip)
mov %r12,entityCallCpu+352(%rip)
mov %r13,entityCallCpu+360(%rip)
mov %r14,entityCallCpu+368(%rip)
mov %r15,entityCallCpu+376(%rip)
mov entityServiceRsp(%rip),%rsp
call entityServiceBody
movdqu entityCallCpu+0(%rip),%xmm0
movdqu entityCallCpu+16(%rip),%xmm1
movdqu entityCallCpu+32(%rip),%xmm2
movdqu entityCallCpu+48(%rip),%xmm3
movdqu entityCallCpu+64(%rip),%xmm4
movdqu entityCallCpu+80(%rip),%xmm5
movdqu entityCallCpu+96(%rip),%xmm6
movdqu entityCallCpu+112(%rip),%xmm7
movdqu entityCallCpu+128(%rip),%xmm8
movdqu entityCallCpu+144(%rip),%xmm9
movdqu entityCallCpu+160(%rip),%xmm10
movdqu entityCallCpu+176(%rip),%xmm11
movdqu entityCallCpu+192(%rip),%xmm12
movdqu entityCallCpu+208(%rip),%xmm13
movdqu entityCallCpu+224(%rip),%xmm14
movdqu entityCallCpu+240(%rip),%xmm15
mov entityCallCpu+256(%rip),%rax
mov entityCallCpu+264(%rip),%rcx
mov entityCallCpu+272(%rip),%rdx
mov entityCallCpu+280(%rip),%rbx
mov entityCallCpu+288(%rip),%rsp
mov entityCallCpu+296(%rip),%rbp
mov entityCallCpu+304(%rip),%rsi
mov entityCallCpu+312(%rip),%rdi
mov entityCallCpu+320(%rip),%r8
mov entityCallCpu+328(%rip),%r9
mov entityCallCpu+336(%rip),%r10
mov entityCallCpu+344(%rip),%r11
mov entityCallCpu+352(%rip),%r12
mov entityCallCpu+360(%rip),%r13
mov entityCallCpu+368(%rip),%r14
mov entityCallCpu+376(%rip),%r15
ret
)ASM");
namespace {
uint64_t base,rootRsp,registryLockAddress,activationOwner;unsigned scenario,cursor,bodyCalls;uint32_t currentRoot;
uint32_t bodyTarget(uint32_t r) {return r==0x2116df0?0x2116e00:r==0x2116fc0?0x2116fd0:r==0x1dbeee0?0x33e90:r;}
struct Site {uint32_t after,target;};
constexpr Site sites[]={{0xa87576,0xa87810},{0xa877d6,0xa839b0},{0xa877e4,0xa83ae0},{0x1db92d9,0x33580},{0x1db9319,0x33580},{0x1db9358,0x33580},{0x1db9371,0x33580},{0x1db93a9,0x33580},{0x1db93e9,0x33580},{0x1db9429,0x33580},{0x1db9468,0x33580},{0x1db9481,0x33580},{0x1db949d,0x1fabcc0},{0x20e7ad9,0xa84250},{0x20e7aed,0xa9c120},{0x11093c4,0x61e0},{0x11093d2,0x61e0},{0x20e8477,0xa84dd0},{0x20e8482,0x20e7ef0},{0x20e84c0,0xa80f50},{0x20e84cf,0x20e84f0},{0x20e85af,0xa91950},{0x1dc307e,0x51226fc},{0x1dc30e0,0x51226fc},{0x1dc3147,0x51226fc},{0x1dc32c8,0xa9b510},{0x1dc332a,0x33e90},{0x1dc338a,0x784030},{0x1dc2d8b,0xa8cbf0},{0x1dc2ef1,0x33e90},{0x1dc2fb7,0x33e90},{0x1dbdf28,0x2a9ab0},{0x1dbe193,0xa84e90},{0x1dbe1a4,0xa84ed0},{0x1dbe1d9,0xa97770},{0x1dbe1e6,0xa84e90},{0x1dbe200,0xa84ed0},{0x1dbe233,0xa85280},{0x1dbe239,0x51226a4},{0x1dbe275,0xa84e90},{0x1dbe283,0xa84ed0},{0x1dbe2a6,0xa85280},{0x1dbe35c,0xa85280},{0x1dbe362,0x51226a4},{0x1dbe39a,0xa97770},{0x1dbe3a7,0xa84e90},{0x1dbe3bc,0xa84ed0},{0x1dbe3f2,0xa85280},{0x1dbe411,0xc1ac90},{0x1dbc0bf,0xa4b5b0},{0x1dbc16d,0xa9cc10},{0x1dbc1d7,0x132ff90},{0x1dbc1e7,0x6280},{0x1dbc21e,0x51226fc},{0x1dbc250,0xa859e0},{0x1dbc267,0xa9cc30},{0x1dbc279,0xa9ccc0},{0x1dbc3ba,0xc1ea30},{0x1dbc3d7,0x20e8370},{0x1dbc413,0xa9c320},{0x1dbc458,0xa9c290},{0x1dbc473,0x62a0},{0x1dbc494,0x1fab960},{0x1dbc4b3,0x1fabcc0},{0x1dbc54a,0x6280},{0x1dbc5ba,0x55e0a0},{0x1dbfaf8,0x1dbe4f0},{0x1dbfbc9,0x7220},{0x1dbfc0d,0xa31cf0},{0x1dbfc37,0x7220},{0x1dbfc82,0xa31cf0},{0x1dbfdd4,0x97f9f0},{0x1dbfde9,0x9777c0},{0x1dbfe3f,0x1b38870},{0x1dbfe9a,0x1dbe8f0},{0x1dbffb7,0x9728f0},{0x1dbffbf,0x97e250},{0x1dc000b,0x2a9ab0},{0x1dc0039,0x9fffb0},{0x1dc014a,0x1dbddb0},{0x1dc0240,0x966a80},{0x1dc03a2,0x966a80},{0x1dc03dd,0xa821c0},{0x1dc04ac,0x20e84a0},{0x1dc04c9,0x783ef0},{0x1dc04e7,0x20e84a0},{0x1dc0507,0x783ef0},{0x1dc05c2,0x51226d4},{0x1dc060e,0xcccb10},{0x1dc0624,0x18a0},{0x1dbc8f5,0x1da2f30},{0x1dbc90b,0xa917e0},{0x1dbc9e9,0x93f540},{0x1dbca24,0xc1eab0},{0x1dbca48,0xc6fd40},{0x1dbca59,0x1da2f30},{0x1dbca75,0xc67000},{0x1dbca7f,0xa917e0},{0x1dbcb5d,0x93f540},{0x1dbcb97,0x1dc1d10},{0x1dc1d46,0x93f560},{0x1dc1d7a,0x1e1e800},{0x966aa2,0x1b5f3d0},{0x1dbe54e,0x966a80},{0x1dbe56a,0xc1ea30},{0x1dbe580,0xc1ea30},{0x1dbe5a8,0x1dbc870},{0x1dbe5cb,0x1dbc870},{0x1dbe98e,0xa84e90},{0x1dbe99c,0xa84ed0},{0x1dbe9b7,0xa85280},{0x1dbe9f3,0xa84e90},{0x1dbea01,0xa84ed0},{0x1dbea36,0xa85280},{0x1dc33f0,0x1dbddb0},{0x1dc3402,0x1dbddb0},{0x1dc35fb,0x97e1a0},{0x1dc3653,0x97e160},{0x1dc36c3,0xa97770},{0x1dc3703,0xa97770},{0x1dc370b,0x2a9ab0},{0x1dc3757,0xa97770},{0x1dc377b,0xa97770},{0x1dc379f,0xa97770},{0x1dc37c2,0xa97770},{0x1dc37ee,0xa97770},{0x1dc3838,0x1dbcf10},{0x1dc3a04,0x72120},{0x1dc3a0e,0x11a530},{0x1dc3a22,0xa97770},{0x1dc3a3e,0xa97770},{0x1dc3a74,0xa97770},{0x1dc33f0,0x1dbddb0},{0x1dc3402,0x1dbddb0},{0x1dc35fb,0x97e1a0},{0x1dc3653,0x97e160},{0x1dc36c3,0xa97770},{0x1dc3703,0xa97770},{0x1dc370b,0x2a9ab0},{0x1dc3757,0xa97770},{0x1dc377b,0xa97770},{0x1dc379f,0xa97770},{0x1dc37c2,0xa97770},{0x1dc37ee,0xa97770},{0x1dc3838,0x1dbcf10},{0x1dc3a04,0x72120},{0x1dc3a0e,0x11a530},{0x1dc3a22,0xa97770},{0x1dc3a3e,0xa97770},{0x1dc3a74,0xa97770},{0x1dc344b,0x6120},{0x1dc347d,0x6120},{0x1dbce4f,0xa977d0},{0x1dbddfc,0x132ff90},{0x1dbde1a,0x61e0},{0x1dbde2f,0x61e0},{0x1dbde50,0x10079e0},{0x1dbde8a,0xff1b00},{0x1dbde9b,0x1dbce10},{0x1dc1e4b,0x98c610},{0x1dc1e77,0x98c610},{0x1dc3c7a,0x33580},{0x1dc3c97,0x33580},{0x1dbed5f,0x132ff90},{0x1dbed6d,0x132ff90},{0x1dbed7e,0x1dbedb0},{0x1dbee7c,0x1fabcc0},{0x1dbeea9,0xa9cc10},{0x1db95cf,0xcd1a60},{0x1db9749,0xa4b5b0},{0x1db976b,0xa84ed0},{0x1db977d,0xa84ed0},{0x1db97a0,0x6120},{0x1db97ac,0x6180},{0x1db97cb,0x6120},{0x1db97d7,0x6180},{0x1db97f6,0x6120},{0x1db9802,0x6180},{0x1db9821,0x6120},{0x1db982d,0x6180},{0x1db9869,0x18b0},{0x1db98fd,0x47b70},{0x1db9907,0x11a530},{0x1db9917,0xa97770},{0x1db99e9,0xa97770},{0x1db9a02,0xa84ed0},{0x1db9a14,0xa84ed0},{0x1db9a26,0xa84ed0},{0x1db9a38,0xa84ed0},{0x1db9a4a,0xa84ed0},{0x1db9a5c,0xa84ed0},{0x1db9a6e,0xa84ed0},{0x1db9a80,0xa84ed0},{0x1db9a92,0xa84ed0},{0x1db9aa4,0xa84ed0},{0x1db9ab6,0xa84ed0},{0x1db9ac8,0xa84ed0},{0x1db9ada,0xa84ed0},{0x1db9aec,0xa84ed0},{0x1db9afe,0xa84ed0},{0x1db9b10,0xa84ed0},{0x1db9b22,0xa84ed0},{0x1db9b34,0xa84ed0},{0x1db9b46,0xa84ed0},{0x1db9b5d,0xa821c0},{0x1db9b71,0xa821c0},{0x1db9b85,0xa821c0},{0x1db9b9f,0xa97770},{0x1db9bb9,0xa97770},{0x1db9bd3,0xa97770},{0x1db9bed,0xa80f50},{0x1dc2031,0x51226fc},{0x1dc208c,0x51226fc},{0x1dc20f2,0x1dc2d40},{0x1dc21cd,0x1dbcf10},{0x1dc21e7,0x1dbcf10},{0x1dc21ff,0x1b660c0},{0x1dc2241,0x1b660c0},{0x1dc2280,0xd45050},{0x1dc228e,0x2e4210},{0x1dc22e1,0x97e880},{0x1dc2302,0x1109390},{0x1dc230f,0x1109390},{0x1dc233a,0xd45050},{0x1dc2348,0x2e4210},{0x1dc23a1,0x97e880},{0x1dc23c5,0x61e0},{0x1dc23d1,0x61e0},{0x1dc24e9,0xa12360},{0x1dc24f1,0x1dbddb0},{0x1dc2512,0x1dbed40},{0x1dc251d,0x1dbed40},{0x1dc253f,0x6e60},{0x1dc25b4,0x6e60},{0x1dc26d3,0xa4b5b0},{0x1dc26e0,0xa4b5b0},{0x1dc2734,0x1dbcf10},{0x1dc274e,0x1dbcf10},{0x1dc27c9,0x33e90},{0x1dc27d9,0x33e90},{0x1dc28b5,0xa12360},{0x1dc28bd,0x1dbddb0},{0x1dc28dd,0x1109390},{0x1dc28ee,0x1109390},{0x1dc2953,0x1dc2ff0},{0x1dc29cf,0x1dbecb0},{0x1dc2a25,0x1dbefc0},{0x1dc2a50,0x33e90},{0x1dc2a5f,0x33e90},{0x1dc2ac2,0x1dc33a0},{0x1dc2af9,0x1dbfa30},{0x1dc2b12,0x1dc3c10},{0x1dc2b54,0x1dbfa30},{0x1dc2b61,0x1dc1eb0},{0x1dc2bfd,0x1dbdec0},{0x1dc2c0b,0x97f5b0},{0x1dc2c13,0x97f5a0},{0x1dc2c90,0x1dbdec0},{0x1dc2c9e,0x97f5b0},{0x1dc2ca6,0x97f5a0},{0x1dc2cb3,0x1dc3bc0},{0x1dc2cf5,0x1dbfa30},{0x1dc2d1a,0x1dc1de0},{0x1dc2d33,0x1dc3c60},{0x1dbefbe,0x33e90},{0x104bc38,0x104c0b0},{0x104bdd4,0xc45f10},{0x104be39,0xb5ba80},{0x104be45,0x104bf30},{0x104be58,0x69c0},{0x104be92,0xb5ba80},{0x104beb4,0x104bf30},{0x104bf21,0x69c0},{0x104c148,0xc1c460},{0x104c181,0xc1c460},{0x104bfc0,0xb9e900},{0x104c06f,0xb9e970},{0x1071e7a,0x1caf430},{0x1071f17,0x6160},{0x1071f44,0x6160},{0x1071f67,0x61a0},{0x1071f95,0x1caf430},{0x1071fc5,0x61a0},{0x104b3b7,0x71a0},{0x104b3de,0x71a0},{0x104b471,0x1071d60},{0x104b573,0x6f40},{0x104b62b,0x6f40},{0x104b6a8,0x1035640},{0x104b6fc,0x1035640},{0x104b727,0x6120},{0x104b73a,0x2e4210},{0x104b77e,0x6120},{0x104b79b,0x2e4210},{0x104b872,0x1dbeee0},{0x104b8c6,0x1dbeee0},{0x104b8e6,0x6120},{0x104b91d,0x6120},{0x104b9a7,0x6120},{0x104b9d0,0x6120},{0x104baad,0x1071e10},{0x104bbe9,0x104bc10},{0x104bc05,0x1dc1f50},{0x104ad0e,0x1074260},{0x104ad24,0x104af80},{0x104ad9a,0x1074260},{0x104adb5,0x104af80},{0x1079bc4,0x6160},{0x1003fba,0x1ef7b50},{0x13bf545,0x13bd360},{0x13bf552,0x13bd360},{0x13bf55f,0x13bd360},{0x13bf56c,0x13bd360},{0x13bf579,0x13bd360},{0x13bf586,0x13bd360},{0x13bf593,0x13bd360},{0x13bf5a0,0x13bd360},{0x13bf5ad,0x13bd360},{0x13bf5ba,0x13bd360},{0x13bf5c7,0x13bd360},{0x13bf5d4,0x13bd360},{0x13bf5e1,0x13bd360},{0x13bf5ee,0x13bd360},{0x13bf5fb,0x13bd360},{0x13bf608,0x13bd360},{0x13bf615,0x13bd360},{0x13bf622,0x13bd360},{0x13bf62f,0x13bd360},{0x13bf63c,0x13bd360},{0x13bf649,0x13bd360},{0x13bf656,0x13bd360},{0x13bf663,0x13bd360},{0x10485da,0xc1c3b0},{0x10485eb,0xc1c3b0},{0x1079b74,0x6140},{0x1034ba5,0x1ec9220},{0x1034bcc,0x1ec9250},{0x1047f25,0x1047d90},{0x1047f44,0x13bf4f0},{0x1047f88,0xebb710},{0x1047f9f,0x241aa30},{0x1047fb5,0xebb710},{0x1047fcc,0x241aa30},{0x1047feb,0xfed690},{0x104807b,0x10485c0},{0x10480b2,0x7142e0},{0x10480cd,0x66e0},{0x10480e1,0x7142e0},{0x10480f2,0x60c0},{0x1048119,0x6ee0},{0x1048166,0x7142e0},{0x1048185,0x66e0},{0x104819d,0x7142e0},{0x10481ae,0x60c0},{0x104821b,0x6f00},{0x1048230,0x10485c0},{0x104826c,0x7142e0},{0x1048287,0x66e0},{0x104829f,0x7142e0},{0x10482b0,0x60c0},{0x1048303,0x6f20},{0x1048319,0x10485c0},{0x1048357,0x7142e0},{0x1048373,0x66e0},{0x104838b,0x7142e0},{0x104839c,0x60c0},{0x10483ed,0x6ee0},{0x104841e,0x7142e0},{0x1048439,0x66e0},{0x1048451,0x7142e0},{0x1048462,0x60c0},{0x104847e,0x2116df0},{0x1048495,0x1079b40},{0x10484fc,0x105e610},{0x1048553,0x33580},{0x1048572,0x1034b90},{0x10485a0,0x1448b0},{0x1049b46,0x241aa30},{0x1049bb9,0x1ec9220},{0x1049c40,0x1ec9250},{0x1049d2e,0xe869a0},{0x1049d43,0xdb2000},{0x1049d6a,0x76a0},{0x1049d88,0x7220},{0x1049e49,0xd45110},{0x1049ec6,0xe08af0},{0x1049f16,0xde5620},{0x1049f79,0xa15340},{0x1049fc1,0xdd2960},{0x1049ff2,0xc1c460},{0x104a003,0x61c0},{0x104a07e,0x12cd100},{0x104a0cd,0xd47b80},{0x104a16d,0xe1eae0},{0x104a19c,0xc1c3b0},{0x104a1c6,0xc1c3b0},{0x104a239,0x6120},{0x104a250,0x6120},{0x104a2f9,0x66c0},{0x104a31a,0x66c0},{0x104a397,0x61a0},{0x104a3ac,0x6180},{0x104a3e0,0xd45110},{0x104a435,0xa000},{0x104a4f2,0xe1eae0},{0x104a522,0xe1eae0},{0x104a537,0xc1c460},{0x104a548,0x61c0},{0x104a583,0xc45300},{0x104a5bd,0xc1c3b0},{0x104a5d2,0xc1c3b0},{0x104a61f,0xc45300},{0x104a65c,0xff8440},{0x104a689,0xdce9d0},{0x104a6c3,0xe1eae0},{0x104a762,0x1b450c0},{0x104a791,0x6320},{0x104a7b2,0x21187d0},{0x104a7cc,0x21134c0},{0x104a7ea,0x2112c50},{0x104a815,0x7300},{0x104a83d,0x241aa30},{0x104a99d,0x7142e0},{0x104a9b9,0x66e0},{0x104a9cd,0x7142e0},{0x104a9de,0x6160},{0x104aa0a,0x6dc0},{0x104aa47,0x6de0},{0x104aa8a,0x33e90},{0x104aaa2,0xc1c140},{0x104aaba,0x1115a50},{0x104aad7,0x2116fc0},{0x104aae0,0x1831730},{0x104aaf0,0xe53fd0},{0x104ab32,0x1b42350}};
// Native explosion-wave service call return sites; queue producer calls remain unpatched.
constexpr Site waveSites[]={{0x1827741,0x111d700},{0x18278b4,0x1827e40},
    {0x1827950,0x33e90},{0x18279c8,0x1828000},{0x18279fb,0xb846d0},
    {0x1827a0d,0x33580},{0x1827b10,0xe90c30},{0x1827b1c,0xe7f760}};
struct Global {uint32_t rva,size;};
constexpr Global globals[]={{0x289dc90,8},{0x4f1c8e8,0x50},{0x3fa05a8,8},{0x2947200,1},{0x3fa37b9,1},{0x3fa02a4,4},{0x3f89650,8},{0x3fa3280,12},{0x3fa37bc,8},{0x3fa02a8,1},{0x3fa0514,4},{0x4f1c8f8,4},{0x4f33f10,8},{0x4f3ff30,0x400},{0x4f40330,4},{0x3fa3278,8},{0x49aef30,0x1e20},{0x3fa0400,0x78},{0x3fa3180,8},{0x4f3ff20,4},{0x4f33f20,0xc000},{0x2943e84,4},{0x289c230,8},{0x4f2eb00,4},{0x499c6c0,4},{0x4992ac0,0x9c00},{0x49f09b7,1},{0x2943efc,4},{0x2943e34,1},{0x47125d8,4},{0x51226a4,8},{0x51226e4,8},{0x4f1c920,8},{0x4f1c8fc,4},{0x2943de4,4},{0x2943df0,4},{0x2943df8,1},{0x2943e10,4},{0x2943e14,4},{0x49aedf0,1},{0x49aedf4,4},{0x49aef08,8},{0x51226d4,8},{0x3f4afe0,8},{0x434a958,8},{0x3e31f28,1},{0x2943c50,2},{0x2943e40,8},{0x2943e48,8},{0x2943e50,8},{0x2943e58,8},{0x2943e60,8},{0x3f3de80,8},{0x3f9fee0,8},{0x499df18,2},{0x499df1a,2},{0x49aee08,8},{0x49aee10,8},{0x49aee18,8},{0x49aee20,8},{0x49aee28,4},{0x49aef10,8},{0x49aef18,8},{0x49aef20,8},{0x499df10,8},{0x2943dc8,4},{0x2943dcc,4},{0x2943dd4,1},{0x2943de8,4},{0x49aedf1,1},{0x499e3e0,0xf000},{0x3fa02a0,4},{0x4ef0ac0,8},{0x3d73d58,8},{0x3d73d60,8},{0x4454660,8},{0x4efab50,16},{0x4efaba4,8},{0x3e31acc,4},{0x2e97268,4},{0x2e97270,4},{0x4469f18,8},{0x4714314,4},{0x47143b4,4},{0x47148e4,4},{0x4714944,4},{0x4714014,4},{0x47140b4,4},{0x4714824,4},{0x2e9726c,1},{0x4ef0468,8},{0x4f45dd8,8},{0x28d4b60,4},{0x28efec8,1},{0x2926200,8},{0x2927080,8},{0x2e977e0,8},{0x2e9829c,4},{0x4359a30,8},{0x4455ef0,384},{0x4468af0,4},{0x4468b00,4},{0x4468c90,32},{0x4468dd0,4},{0x44696b8,8},{0x44696c0,8},{0x44696f0,8},{0x446971d,1},{0x4469720,1},{0x4469724,4},{0x4728790,1},{0x481dd50,8},{0x481dd50,16},{0x4ef0ab8,8},{0x4f45e08,8},{0x51226fc,8}};
struct Heap {
    alignas(16) std::array<std::array<uint8_t,0x1800>,32> entities{};
    alignas(16) std::array<std::array<uint8_t,0x200>,32> components{};
    alignas(16) std::array<std::array<uint8_t,0x90>,32> animation{},instances{};
    std::array<std::array<uint8_t,0x600>,32> models{};
    alignas(16) std::array<uint8_t,0x900> level{};
    alignas(16) std::array<uint8_t,0x200> intelligence{};
    alignas(16) std::array<uint8_t,0x11000> manager{};
    std::array<std::array<uint64_t,32>,2> callbacks{};
    alignas(16) std::array<std::array<uint8_t,0x100>,32> manifolds{};
    alignas(16) std::array<std::array<std::array<uint8_t,0x100>,4>,32> children{};
    std::array<std::array<uint8_t,0x130>,32> groups{};
    std::array<std::array<uint64_t,2>,32> contactEntries{};
    std::array<uint8_t,16> contactHeader{};
    std::array<uint16_t,32> generations{};
    std::array<uint64_t,32> owners{};
    alignas(16) std::array<uint8_t,0x90> physics{};
    alignas(16) std::array<uint8_t,0x30> fragmentConfig{};
    alignas(16) std::array<std::array<uint8_t,0x100>,2> bounds{};
    alignas(16) std::array<std::array<uint8_t,0x100>,2> bodies{};
    alignas(16) std::array<std::array<float,16>,2> contactMatrices{};
    alignas(16) std::array<float,4> contactVelocity{};
    alignas(16) std::array<uint8_t,0x240> materialManager{};
    std::array<std::array<uint8_t,0x40>,8> materialRows{};
    alignas(16) std::array<std::array<uint8_t,0x100>,2> physicsModels{};
    std::array<std::array<uint64_t,4>,2> materialFlags{};
    alignas(16) std::array<std::array<float,4>,2> thresholds{};
    alignas(16) std::array<uint8_t,0xd0> contactPacket{};
    std::array<uint64_t,256> contactMaterials{};
    alignas(16) std::array<std::array<std::array<float,16>,4>,2> boundTransforms{};
    std::array<std::array<uint64_t,4>,2> boundChildren{};
    std::array<uint8_t,0x28> extraHeader{};
    std::array<std::array<uint64_t,3>,3> extras{};
    std::array<std::array<uint8_t,0x30>,32> slots{};
    std::array<uint16_t,32> active{};
    std::array<uint64_t,0x100> vtable{};
    std::array<uint8_t,0x40> camera{};
    // Random SIMD words include NaNs and signed zero; state comparison is byte-exact.
    std::array<uint64_t,32> sourceVtable{};
    alignas(16) std::array<std::array<uint8_t,0x83d0>,3> reactionSourceTable{};
    alignas(16) std::array<std::array<uint8_t,0x100>,3> reactionParameters{};
    alignas(16) std::array<uint8_t,0xa0> contactCurveKnots{};
    alignas(16) std::array<uint32_t,3> materialResponseOutputs{};
    bool operator==(const Heap& other) const {return std::memcmp(this,&other,sizeof *this)==0;}
} heap;
template<class T> uint64_t ptr(T& v) {return reinterpret_cast<uint64_t>(&v);}
struct Event {
    uint64_t target;std::array<uint64_t,16> g;std::array<uint8_t,256> x;std::array<uint8_t,0xc0> payload{};
    bool operator==(const Event&) const=default;
};
std::vector<Event> events;
struct WaveCompletionEvent {
    uint64_t kind,object,offset;
    uint32_t count,used;
    uint16_t capacity;
    uint8_t owned,active;
    std::array<uint8_t,1024> entries;
    bool operator==(const WaveCompletionEvent&) const=default;
};
std::vector<WaveCompletionEvent> waveCompletionEvents;
void observeWaveCompletion(uint64_t kind,uint64_t object,uint64_t records,uint32_t count,uint64_t batch) {
    WaveCompletionEvent event{};event.kind=kind;event.object=object;
    event.offset=records?records-(base+0x47ca660):0;event.count=count;
    event.used=rd<uint32_t>(batch+4);event.capacity=rd<uint16_t>(batch);event.owned=rd<uint8_t>(batch+2);
    event.active=rd<uint8_t>(base+0x47cbd14);
    std::memcpy(event.entries.data(),reinterpret_cast<void*>(rd<uint64_t>(batch+8)),event.entries.size());
    waveCompletionEvents.push_back(event);
    if(kind==0) {
        // Declared reaction boundary only; actual queue keys/instances are produced by the native writers.
        wr<uint32_t>(batch+4,(event.used+1)%5);wr<uint8_t>(batch+2,scenario&1);
        wr<uint64_t>(rd<uint64_t>(batch+8)+(object%16)*64,object^count);
        wr<uint32_t>(base+0x47cbd64,rd<uint32_t>(base+0x47cbd64)+count);
    }
}
void __attribute__((ms_abi)) waveProcessGroup(uint64_t object,uint64_t records,uint32_t count,uint64_t batch) {
    observeWaveCompletion(0,object,records,count,batch);
}
void __attribute__((ms_abi)) waveSubmit(uint64_t manager,uint64_t batch) {observeWaveCompletion(1,manager,0,0,batch);}
void __attribute__((ms_abi)) waveRelease(uint64_t batch) {observeWaveCompletion(2,0,0,0,batch);}
struct WaveCompletionHost final:tse::physics::CompletionServices {
    uint64_t entryRsp=0,calls=0;
    void entry(uint64_t rsp,uint32_t a,uint32_t b=0) {
        if(rsp!=entryRsp-0x460||(rd<uint64_t>(rsp)!=base+a&&(!b||rd<uint64_t>(rsp)!=base+b)))std::abort();++calls;
    }
    void processGroup(uint64_t rsp,uint64_t object,uint64_t records,uint32_t count,uint64_t batch) override {
        entry(rsp,0x18283f1,0x1828483);waveProcessGroup(object,records,count,batch);
    }
    void submit(uint64_t rsp,uint64_t manager,uint64_t batch) override {entry(rsp,0x182840a);waveSubmit(manager,batch);}
    void release(uint64_t rsp,uint64_t batch) override {entry(rsp,0x182841b);waveRelease(batch);}
};

struct RecordInputs {
    std::array<uint8_t,0x21e60> controller{};
    std::array<uint32_t,8> clock{};
    bool operator==(const RecordInputs&) const=default;
};
void prepareRecordInputs(RecordInputs& inputs,unsigned caseIndex,uint64_t descriptor) {
    const uint32_t ring=caseIndex%4;
    const std::array<uint32_t,4> lanes{caseIndex%2?ring:(ring+1)%4,(ring+3)%4,ring,(ring+1)%4};
    std::memcpy(reinterpret_cast<void*>(descriptor),lanes.data(),16);
    wr<uint8_t>(base+0x3fa37b9,caseIndex%7==0);wr<uint32_t>(base+0x3fa37bc,caseIndex%5?ring:(ring+1)%4);
    wr<uint64_t>(base+0x3f89650,ptr(inputs.controller));wr<uint8_t>(ptr(inputs.controller)+0x21e50,caseIndex%11==0);
    wr<float>(base+0x3fa02a4,caseIndex%3?1.0f:1000.0f);
    constexpr std::array<std::array<uint32_t,4>,5> epochs{{{100,101,102,1100},{0xfffffff0,0xfffffff1,0,1},{1000,2000,2001,2002},{1000,1001,2001,2002},{100,101,102,1101}}};
    inputs.clock={0,0,1+caseIndex%2,(ring+1)%4,0,0,0,0};
    std::copy(epochs[caseIndex%epochs.size()].begin(),epochs[caseIndex%epochs.size()].end(),inputs.clock.begin()+4);
}
struct Services:tse::traffic::TrafficServices,tse::audio::AmbientMathServices {
    bool explosionWave=false;
    uint64_t waveQueries=0,wavePredicates=0,wavePassengers=0,waveInstances=0;
    bool constructedManager=false;
    bool actualRegistry=false;
    bool registryActivation=false;
    bool registryLifetime=false;
    bool registryUpdate=false;
    bool registrySources=false;
    bool registrySmallLeaves=false;
    bool registryPose=false;
    bool registryBanks=false;
    bool registryStartup=false;
    std::array<uint64_t,2> registryStartupBacking{};
    uint64_t registryStartupCounter=0;
    uint64_t registryBankBacking=0,registryBankRows=0,registryBankLocks=0,registryBankCounters=0;
    uint64_t registryBankBackingCapacity=0,registryBankRowsCapacity=0,registryBankLockCapacity=0;

    bool registryRecords=false;
    bool registryActualRecords=false;
    RecordInputs* registryRecordInputs=nullptr;
    std::array<uint64_t,2> registryRecordCalls{};
    std::array<uint32_t,4> registryPoseVector{};
    uint64_t registryPoseIdentity=0;
    std::array<uint64_t,3> registrySmallLeafCalls{};
    uint64_t registrySourceParent=0;
    std::array<uint32_t,4> registryUpdateTargets{};
    uint64_t maintenanceCurves=0,maintenanceRamps=0,maintenanceMathImports=0;
    uint64_t materialResponseCurves=0,materialResponseMetadata=0,materialResponseTails=0;
    uint64_t receiverQueries=0,receiverReferences=0;
    uint64_t responseReceiverCalls=0,responseMotionCalls=0;
    uint64_t responseMotionHits=0,responseMotionMisses=0,responseMotionQueued=0;
    uint64_t responseRecordCalls=0,responseRecordFlags=0;
    uint64_t responseMaterialCalls=0,responseMaterialPositive=0,responseMaterialZero=0;
    uint64_t responseMaterialCurves=0,responseMaterialTails=0;
    uint64_t responseSourceQueries=0,responseSourceHits=0,responseSourceMissing=0;
    uint64_t responseReactionCalls=0,responseReactionYes=0,responseReactionNo=0;
    uint64_t responseReactionEvents=0,responseReactionAllocations=0,responseReactionRetained=0;
    std::array<uint64_t,2> responseLimitCalls{},responseLimitYes{},responseLimitNo{};
    uint64_t motionQueries=0,motionReferences=0,motionEvents=0,motionMathImports=0;
    uint64_t motionQueryHits=0,motionQueryMisses=0;
    uint64_t contactSourceLookups=0,contactSourceCreates=0,contactSourceFactory=0,contactSourceReferences=0;
    uint64_t contactSourceLookupHits=0,contactSourceLookupMisses=0;
    void call(tse::audio::AmbientRegisters registers,uint32_t importRva) override {
        LiftCpu cpu;std::memcpy(cpu.x,registers.x,sizeof cpu.x);std::memcpy(cpu.g,registers.g,sizeof cpu.g);
        call(cpu,base+importRva,true);
        std::memcpy(registers.x,cpu.x,sizeof cpu.x);std::memcpy(registers.g,cpu.g,sizeof cpu.g);
    }
    uint64_t checks=0,responseUpdates=0,responseTails=0,configAllocations=0,configFallbacks=0,modelReferences=0,recordReleases=0,childLookups=0,recordMaterialQueries=0,severityCurves=0,reactionSources=0,predicateTails=0,sourceAllocations=0,sourceBindings=0,sourceTails=0,reactionEvents=0,reactionAllocations=0;
    void call(LiftCpu& c,uint64_t target,bool import) override {
        const auto r=uint32_t(target-base);const auto sp=c.g[4];
        if(explosionWave) {
            if(import)std::abort();
            if(r==0x1827c80||r==0x1827ad0) {
                tse::physics::runSlicePhysics(c,target,reinterpret_cast<uint64_t>(gd::g_teb));return;
            }
            if(r==0x1b849c0) {
                tse::physics::runSimulatorPhysics(c,target,reinterpret_cast<uint64_t>(gd::g_teb),nullptr);++waveInstances;return;
            }
            if(r==0x1827de0||r==0xb81ef0||r==0x12cd100) {
                tse::boot::CallbackRegisters registers;
                std::memcpy(registers.xmm.data(),c.x,sizeof c.x);std::memcpy(registers.gpr.data(),c.g,sizeof c.g);
                tse::boot::runCallback(sp,target,registers);
                std::memcpy(c.x,registers.xmm.data(),sizeof c.x);std::memcpy(c.g,registers.gpr.data(),sizeof c.g);
                if(r==0x1827de0)++waveQueries;else if(r==0xb81ef0)++wavePredicates;else ++wavePassengers;return;
            }
            bool known=false;for(auto site:waveSites)known|=r==site.target&&rd<uint64_t>(sp)==base+site.after;
            if(!known)std::abort();
            Event event{};event.target=r;std::memcpy(event.g.data(),c.g,sizeof c.g);std::memcpy(event.x.data(),c.x,sizeof c.x);
            if(r==0xb846d0)std::memcpy(event.payload.data(),reinterpret_cast<void*>(c.g[2]),0x24);
            events.push_back(event);
            switch(r) {
            case 0x111d700:c.g[0]=(scenario/18)&1;break;
            case 0x1827e40:c.x[0]=simd::set_ss(float(1+scenario%7));break;
            case 0x1828000:c.x[0]=simd::set_ss(float(scenario%9)-2.0f);break;
            case 0x33e90:wr<uint64_t>(c.g[1],c.g[2]);break;
            case 0x33580:wr<uint64_t>(c.g[2],0);break;
            case 0xe90c30:c.g[0]=(scenario/6)&1;break;
            case 0xe7f760:c.g[0]=(scenario/12)&1;break;
            case 0xb846d0:break;
            default:std::abort();
            }
            return;
        }
        if(registryStartup) {
            if(import||r!=0x18a0)std::abort();
            const auto index=rd<uint32_t>(registryStartupCounter);
            if(index>=registryStartupBacking.size()||c.g[1]!=(currentRoot==0xa76ed0?0x60:0x600))std::abort();
            Event event{};event.target=r;std::memcpy(event.g.data(),c.g,sizeof c.g);std::memcpy(event.x.data(),c.x,sizeof c.x);events.push_back(event);
            c.g[0]=registryStartupBacking[index];wr<uint32_t>(registryStartupCounter,index+1);return;
        }
        if(registryBanks) {
            if(import)std::abort();
            if(r==0xa9a910){tse::traffic::WorldEntityHelper(c,target);return;}
            if(r==0x12c140) {
                Event event{};event.target=r;std::memcpy(event.g.data(),c.g,sizeof c.g);std::memcpy(event.x.data(),c.x,sizeof c.x);events.push_back(event);
                // The already-checked canonical lock initializer/provider is shared by both parent wrappers.
                tse::boot::CallbackRegisters registers;
                std::memcpy(registers.xmm.data(),c.x,sizeof c.x);std::memcpy(registers.gpr.data(),c.g,sizeof c.g);
                tse::boot::runCallback(sp,target,registers);
                std::memcpy(c.x,registers.xmm.data(),sizeof c.x);std::memcpy(c.g,registers.gpr.data(),sizeof c.g);return;
            }
            Event event{};event.target=r;std::memcpy(event.g.data(),c.g,sizeof c.g);std::memcpy(event.x.data(),c.x,sizeof c.x);
            if(r==0x6700) {
                auto index=rd<uint32_t>(registryBankCounters);wr<uint32_t>(registryBankCounters,index+1);
                if(index>=2||c.g[8]!=0x80||c.g[9]||(index?c.g[2]>registryBankRowsCapacity:c.g[2]>registryBankBackingCapacity))std::abort();
                c.g[0]=index?registryBankRows:registryBankBacking;
            }else if(r==0x18a0) {
                if(c.g[1]>registryBankLockCapacity)std::abort();
                wr<uint32_t>(registryBankCounters+4,rd<uint32_t>(registryBankCounters+4)+1);c.g[0]=registryBankLocks;
            }else {std::fprintf(stderr,"bank required target%x\n",r);std::abort();}
            events.push_back(event);return;
        }
        if(registryRecords&&!import&&(r==0x12c880||r==0x12c870)) {
            Event event{};event.target=r;std::memcpy(event.g.data(),c.g,sizeof c.g);std::memcpy(event.x.data(),c.x,sizeof c.x);
            auto& clock=registryRecordInputs->clock;
            if(r==0x12c880) {c.g[0]=clock[4+std::min(clock[0],3u)];++clock[0];}
            else {++clock[1];if(clock[1]>=clock[2])wr<uint32_t>(base+0x3fa37bc,clock[3]);c.g[0]=uint32_t(0xcafe0000u|scenario);}
            events.push_back(event);return;
        }
        if(registryPose) {
            if(registryActualRecords&&!import&&(r==0xa9c140||r==0xa9be90)) {
                ++registryRecordCalls[r==0xa9c140?0:1];tse::traffic::WorldEntityHelper(c,target);return;
            }
            if(import)std::abort();
            if(r==0xa9c290) {
                // Reuse the complete canonical setter, including its required full-CPU virtual tail.
                tse::boot::CallbackRegisters registers;
                std::memcpy(registers.xmm.data(),c.x,sizeof c.x);std::memcpy(registers.gpr.data(),c.g,sizeof c.g);
                tse::boot::runCallback(sp,target,registers);
                std::memcpy(c.x,registers.xmm.data(),sizeof c.x);std::memcpy(c.g,registers.gpr.data(),sizeof c.g);return;
            }
            Event event{};event.target=r;std::memcpy(event.g.data(),c.g,sizeof c.g);std::memcpy(event.x.data(),c.x,sizeof c.x);
            switch(r) {
            case 0x6400:case 0x6440:
                std::memcpy(reinterpret_cast<void*>(c.g[2]),registryPoseVector.data(),16);break;
            case 0x6420:case 0x6460:
                wr<uint64_t>(c.g[2],registryPoseIdentity);break;
            case 0x6480:case 0x64c0:case 0x64e0:
                wr<uint8_t>(c.g[1]+0x70,rd<uint8_t>(c.g[1]+0x70)^uint8_t(scenario+1));break;
            case 0x6500:
                std::memcpy(event.payload.data(),reinterpret_cast<void*>(c.g[8]),16);
                wr<uint8_t>(c.g[1]+0x71,rd<uint8_t>(c.g[1]+0x71)^uint8_t(scenario+3));break;
            case 0x64a0:
                wr<uint8_t>(c.g[1]+0x72,rd<uint8_t>(c.g[1]+0x72)^uint8_t(scenario+5));break;
            case 0xa9c140:
                wr<uint8_t>(c.g[1]+0x1b0,rd<uint8_t>(c.g[1]+0x1b0)^uint8_t(scenario+7));break;
            case 0xa9be90:
                std::memcpy(event.payload.data(),reinterpret_cast<void*>(c.g[8]),16);
                wr<uint8_t>(c.g[1]+0x1b1,rd<uint8_t>(c.g[1]+0x1b1)^uint8_t(scenario+9));break;
            default:std::fprintf(stderr,"source pose required target%x\n",r);std::abort();
            }
            events.push_back(event);c.g[0]=uint32_t(0xbeef0000u|scenario);
            c.x[0]=simd::set_ss(std::bit_cast<float>(uint32_t(scenario*0x10203u)));return;
        }
        if(registrySources) {
            if(registrySmallLeaves&&!import&&(r==0x1fabd50||r==0x1f9ce90||r==0x1fabc80)) {
                ++registrySmallLeafCalls[r==0x1fabd50?0:r==0x1f9ce90?1:2];
                tse::traffic::WorldEntityHelper(c,target);return;
            }
            if(!import&&(r==0x1388f0||r==0x138920)) {
                tse::boot::CallbackRegisters registers;
                std::memcpy(registers.xmm.data(),c.x,sizeof c.x);std::memcpy(registers.gpr.data(),c.g,sizeof c.g);
                tse::boot::runCallback(sp,target,registers);
                std::memcpy(c.x,registers.xmm.data(),sizeof c.x);std::memcpy(c.g,registers.gpr.data(),sizeof c.g);return;
            }
            if(import||(r!=0x1fabd50&&r!=0x1fac130&&r!=0x1f9ce90&&r!=0x1fabc80))std::abort();
            Event event{};event.target=r;std::memcpy(event.g.data(),c.g,sizeof c.g);std::memcpy(event.x.data(),c.x,sizeof c.x);
            if(r==0x1fac130)std::memcpy(event.payload.data(),reinterpret_cast<void*>(c.g[8]),16);
            // Mutating terminal services remain independent fixture inputs, not implementations of these leaves.
            wr<uint8_t>(c.g[1]+0x89,rd<uint8_t>(c.g[1]+0x89)^uint8_t(scenario+1));
            events.push_back(event);c.g[0]=r==0x1f9ce90?registrySourceParent:uint32_t(0xface0000u|scenario);
            c.x[0]=simd::set_ss(std::bit_cast<float>(uint32_t(scenario*0x10203u)));return;
        }
        if(registryUpdate) {
            if(!import&&(r==0x1388f0||r==0x138920)) {
                tse::boot::CallbackRegisters registers;
                std::memcpy(registers.xmm.data(),c.x,sizeof c.x);std::memcpy(registers.gpr.data(),c.g,sizeof c.g);
                tse::boot::runCallback(sp,target,registers);
                std::memcpy(c.x,registers.xmm.data(),sizeof c.x);std::memcpy(c.g,registers.gpr.data(),sizeof c.g);return;
            }
            if(import)std::abort();
            const auto after=rd<uint64_t>(sp)-base;
            Event event{};event.target=r;std::memcpy(event.g.data(),c.g,sizeof c.g);std::memcpy(event.x.data(),c.x,sizeof c.x);
            std::memcpy(event.payload.data()+0xb8,&after,sizeof after);
            if(r==0xa83720||r==0xa83d40) {
                if(c.g[1]!=activationOwner)std::abort();
                if(r==0xa83d40)std::memcpy(event.payload.data(),reinterpret_cast<void*>(c.g[9]),16);
                wr<uint8_t>(c.g[2]+0xe,rd<uint8_t>(c.g[2]+0xe)^uint8_t(scenario+1));
            } else if(after==0xa83a8d&&r==registryUpdateTargets[0]) {
                wr<uint64_t>(c.g[1]+0x18,rd<uint64_t>(c.g[1]+0x18)+uint32_t(c.g[2])+1);
                wr<uint32_t>(base+0x3fa37c0,rd<uint32_t>(base+0x3fa37c0)+scenario+1);
            } else if(after==0xa83abb&&r==registryUpdateTargets[1]) {
                c.g[0]=0xface0000u|uint32_t((scenario+rd<uint32_t>(c.g[1]+0x10))%3!=0);
                events.push_back(event);return;
            } else if(after==0xa83b37&&r==registryUpdateTargets[2]) {
                if(c.g[2]!=1)std::abort();
                wr<uint64_t>(c.g[1]+0x68,rd<uint64_t>(c.g[1]+0x68)+1);
            } else if(after==0xa83c72&&r==registryUpdateTargets[3]) {
                std::memcpy(event.payload.data(),reinterpret_cast<void*>(c.g[1]+0x1008),4);
                wr<uint32_t>(base+0x3fa37bc,rd<uint32_t>(base+0x3fa37bc)^uint32_t(scenario+1));
            } else {
                std::fprintf(stderr,"unhandled registry update%x after%llx\n",r,(unsigned long long)after);std::abort();
            }
            events.push_back(event);c.g[0]=uint32_t(0xbad00000u|scenario);
            c.g[2]^=scenario;c.g[8]^=r;c.g[9]^=scenario+1;
            c.x[0]=simd::set_ss(std::bit_cast<float>(uint32_t(scenario*0x10203u)));return;
        }
        if(registryLifetime) {
            if(!import&&(r==0xa84250||r==0xa9c120)) {
                tse::traffic::WorldEntityHelper(c,target);return;
            }
            if(!import&&(r==0x1388f0||r==0x138920)) {
                // Actual optional-lock bodies, using the native NULL-lock guard in this serialized fixture.
                tse::boot::CallbackRegisters registers;
                std::memcpy(registers.xmm.data(),c.x,sizeof c.x);std::memcpy(registers.gpr.data(),c.g,sizeof c.g);
                tse::boot::runCallback(sp,target,registers);
                std::memcpy(c.x,registers.xmm.data(),sizeof c.x);std::memcpy(c.g,registers.gpr.data(),sizeof c.g);return;
            }
            std::fprintf(stderr,"unhandled constructed registry lifetime%x\n",r);std::abort();
        }
        if(registryActivation) {
            if(import||(r!=0xa87810&&r!=0xa839b0&&r!=0xa83ae0))std::abort();
            Event event{};event.target=r;std::memcpy(event.g.data(),c.g,sizeof c.g);std::memcpy(event.x.data(),c.x,sizeof c.x);
            if(r==0xa87810) {
                if(c.g[1]!=base+0x3f9fee0)std::abort();
                std::memcpy(event.payload.data(),reinterpret_cast<void*>(sp+0x28),20);
                if(scenario%13==0)wr<uint8_t>(activationOwner+0xd078,0xff);
            } else {
                if(c.g[1]!=activationOwner)std::abort();
                if(r==0xa839b0)wr<uint32_t>(base+0x3fa0514,rd<uint32_t>(base+0x3fa0514)+scenario+1);
            }
            events.push_back(event);c.g[0]=uint32_t(scenario%5?0xface007f:0xface0000);
            c.g[2]^=uint32_t(scenario);c.g[8]^=r;c.g[9]^=uint32_t(scenario+1);
            c.x[0]=simd::set_ss(std::bit_cast<float>(uint32_t(scenario*0x10203u)));return;
        }
        if(actualRegistry) {
            if(!import&&(r==0xa84250||r==0xa9c120)) {
                tse::traffic::WorldEntityHelper(c,target);return;
            }
            if(!import&&(r==0x1388f0||r==0x138920)) {
                if(c.g[1]!=registryLockAddress)std::abort();
                Event event{};event.target=r;std::memcpy(event.g.data(),c.g,sizeof c.g);
                std::memcpy(event.x.data(),c.x,sizeof c.x);events.push_back(event);
                return; // Identical single-thread lock leaves; native helper bodies stay unpatched.
            }
            std::fprintf(stderr,"unhandled actual registry service%x\n",r);std::abort();
        }
        if(import&&r!=0x51226fc&&r!=0x51226d4&&r!=0x51226e4&&r!=0x51226a4)std::abort();
        if(r==0xa859e0) {++maintenanceCurves;tse::audio::interpolateCurve({c.x,c.g},this);return;}
        if(r==0xa9ccc0) {++maintenanceRamps;tse::audio::updateLinearRamp({c.x,c.g});return;}
        if(constructedManager&&currentRoot==0x1db9580&&r==0xa4b5b0) {
            // The constructed-manager test reuses boot's actual record initializer, including NULL reference guards.
            tse::boot::CallbackRegisters registers;
            std::memcpy(registers.xmm.data(),c.x,sizeof c.x);std::memcpy(registers.gpr.data(),c.g,sizeof c.g);
            tse::boot::runCallback(sp,target,registers);
            std::memcpy(c.x,registers.xmm.data(),sizeof c.x);std::memcpy(c.g,registers.gpr.data(),sizeof c.g);return;
        }
        if(constructedManager&&(currentRoot==0x1db9290||currentRoot==0x1db94b0)) {
            if(r==0x1db9290) {
                tse::physics::destroyContactManager(c,reinterpret_cast<uint64_t>(tse::nativeTeb()));return;
            }
            if(r==0x20e7a30) {
                tse::traffic::WorldEntityHelper(c,target);return;
            }
        }
        if(currentRoot==0x20e84a0&&r==0x20e84f0) {
            tse::physics::runSlicePhysics(c,target,reinterpret_cast<uint64_t>(tse::nativeTeb()));return;
        }
        if(currentRoot==0x20e84a0&&r==0xa80f50) {
            ++contactSourceLookups;const auto output=c.g[2];tse::boot::CallbackRegisters registers;
            std::memcpy(registers.xmm.data(),c.x,sizeof c.x);std::memcpy(registers.gpr.data(),c.g,sizeof c.g);
            tse::boot::runCallback(sp,target,registers);
            std::memcpy(c.x,registers.xmm.data(),sizeof c.x);std::memcpy(c.g,registers.gpr.data(),sizeof c.g);
            contactSourceLookupHits+=rd<uint32_t>(output)!=0xffffffff;
            contactSourceLookupMisses+=rd<uint32_t>(output)==0xffffffff;return;
        }
        if(currentRoot==0x1dc1f50&&r==0x1dc2d40) {
            ++responseReceiverCalls;
            tse::physics::runSlicePhysics(c,target,reinterpret_cast<uint64_t>(tse::nativeTeb()));return;
        }
        if(currentRoot==0x1dc1f50&&r==0x1dc2ff0) {
            ++responseMotionCalls;const auto count=rd<uint32_t>(base+0x499c6c0);
            tse::physics::runSlicePhysics(c,target,reinterpret_cast<uint64_t>(tse::nativeTeb()));
            responseMotionQueued+=rd<uint32_t>(base+0x499c6c0)!=count;return;
        }
        if(currentRoot==0x1dc1f50&&(r==0x1dc3bc0||r==0x1dc3c10)) {
            const unsigned index=r==0x1dc3c10;++responseLimitCalls[index];
            tse::physics::runSlicePhysics(c,target,reinterpret_cast<uint64_t>(tse::nativeTeb()));
            if(c.g[0]&0xff)++responseLimitYes[index];else ++responseLimitNo[index];return;
        }
        if(currentRoot==0x1dc1f50&&r==0x1dc33a0) {
            ++responseRecordCalls;const auto record=c.g[2];const auto flags=rd<uint8_t>(record+0xa6);
            tse::physics::runSlicePhysics(c,target,reinterpret_cast<uint64_t>(tse::nativeTeb()));
            responseRecordFlags+=rd<uint8_t>(record+0xa6)!=flags;return;
        }
        if(currentRoot==0x1dc1f50&&r==0x1dbdec0) {
            ++responseMaterialCalls;const auto output=c.g[9];
            tse::physics::runSlicePhysics(c,target,reinterpret_cast<uint64_t>(tse::nativeTeb()));
            if(rd<uint32_t>(output))++responseMaterialPositive;else ++responseMaterialZero;return;
        }
        if(currentRoot==0x1dc1f50&&r==0x1109390) {
            ++responseSourceQueries;tse::traffic::WorldEntityHelper(c,target);
            if(c.g[0])++responseSourceHits;else ++responseSourceMissing;return;
        }
        if(currentRoot==0x1dc1f50&&r==0x1dbfa30) {
            ++responseReactionCalls;const auto record=c.g[2];
            const auto first=rd<uint64_t>(record+0x20),second=rd<uint64_t>(record+0x28);
            const auto priorEvents=reactionEvents,priorAllocations=reactionAllocations;
            tse::physics::runSlicePhysics(c,target,reinterpret_cast<uint64_t>(tse::nativeTeb()));
            if(c.g[0]&0xff)++responseReactionYes;else ++responseReactionNo;
            responseReactionEvents+=reactionEvents-priorEvents;
            responseReactionAllocations+=reactionAllocations-priorAllocations;
            responseReactionRetained+=(first||second)&&first==rd<uint64_t>(record+0x20)&&second==rd<uint64_t>(record+0x28);
            return;
        }
        if((currentRoot==0x20e84a0||currentRoot==0x20e84f0)&&r==0xa91950) {
            ++contactSourceReferences;tse::audio::retainSound({c.x,c.g});return;
        }
        if((currentRoot==0x1dc2ff0||currentRoot==0x1dc1f50)&&r==0xa9b510) {
            // Reuse the boot-owned packed-key body; the native caller executes its unpatched original.
            ++motionQueries;const auto output=c.g[2];tse::boot::CallbackRegisters registers;
            std::memcpy(registers.xmm.data(),c.x,sizeof c.x);std::memcpy(registers.gpr.data(),c.g,sizeof c.g);
            tse::boot::runCallback(sp,target,registers);
            std::memcpy(c.x,registers.xmm.data(),sizeof c.x);std::memcpy(c.g,registers.gpr.data(),sizeof c.g);
            motionQueryHits+=rd<uint32_t>(output)!=0xffffffff;motionQueryMisses+=rd<uint32_t>(output)==0xffffffff;
            if(currentRoot==0x1dc1f50) {
                responseMotionHits+=rd<uint32_t>(output)!=0xffffffff;
                responseMotionMisses+=rd<uint32_t>(output)==0xffffffff;
            }
            return;
        }
        const auto continuation=rd<uint64_t>(sp),returnRva=continuation-base;
        const bool motionSqrt=r==0x51226fc&&(currentRoot==0x1dc2ff0||
            (currentRoot==0x1dc1f50&&(returnRva==0x1dc307e||returnRva==0x1dc30e0||returnRva==0x1dc3147)));
        if(motionSqrt||((r==0x51226d4||r==0x51226e4)&&returnRva>=0xa85280&&returnRva<0xa8599c)) {
            Event event{};event.target=r;std::memcpy(event.g.data(),c.g,sizeof c.g);std::memcpy(event.x.data(),c.x,sizeof c.x);events.push_back(event);
            // Actual installed CRT is an oracle dependency; production must supply its full CALL effects.
            site::Ctx input{},output{};std::memcpy(input.xmm,c.x,sizeof c.x);std::memcpy(input.gpr,c.g,sizeof c.g);
            site::Patch returned(continuation);site::run(gd::g_ucrt.export_va(motionSqrt?"sqrtf":r==0x51226d4?"powf":"sinf"),input,output);
            if(output.gpr[site::RSP]!=sp+8)std::abort();output.gpr[site::RSP]-=8;
            std::memcpy(c.x,output.xmm,sizeof c.x);std::memcpy(c.g,output.gpr,sizeof c.g);
            ++checks;if(motionSqrt)++motionMathImports;else ++maintenanceMathImports;return;
        }
        if(r==0x1074260||r==0x1ef7b50||r==0x1071d60||r==0x1071e10||r==0x104bc10||r==0x104c0b0||r==0x104bf30||r==0x1dbeee0||r==0x1dc1f50||r==0x1dbecb0||r==0x1dbefc0||r==0x1dbed40||r==0x1dbedb0||r==0x1dc1eb0||r==0x1dc1de0||r==0x1dc3c60||r==0x98c610||r==0x1dbddb0||r==0x1dbce10||r==0x966a80||r==0x1dc1d10||r==0x1dbe4f0||r==0x1dbe8f0||r==0x97f9f0||r==0xa31cf0||r==0x97e250) {
            tse::physics::runSlicePhysics(c,target,reinterpret_cast<uint64_t>(tse::nativeTeb()));return;
        }
        if(r==0x2116df0||r==0x2116fc0) {tse::euphoria::runPhysics(c,target);return;}
        const bool responseTail=r==0x1dc2d40||r==0x1dc2ff0;
        const auto after=rd<uint64_t>(sp)-base;
        const bool response=currentRoot==0x1dc1f50||responseTail||(after>=0x1dc1f50&&after<=0x1dc2d33);
        bool known=responseTail&&(sp==rootRsp||after==0x104bc05);
        known|=constructedManager&&(currentRoot==0x1db9290||currentRoot==0x1db94b0)&&
            (r==0x33580||r==0x1fabcc0||r==0xa84250||r==0xa9c120);
        known|=sp==rootRsp&&(r==0x2116e00||r==0x2116fd0);
        known|=sp==rootRsp&&currentRoot==0x13bf4f0&&r==0x13bd360;
        known|=r==0x6260&&sp==rootRsp&&currentRoot==0x1dbc870;
        known|=r==0xa12ae0&&sp==rootRsp&&currentRoot==0x1dbdec0;
        known|=r==0xa12ae0&&currentRoot==0x1dc1f50&&(after==0x1dc2bfd||after==0x1dc2c90);
        known|=r==0x15efa0&&((sp==rootRsp&&currentRoot==0x966a80)||after==0x1dbe54e||after==0x1dc0240||after==0x1dc03a2);
        known|=sp==rootRsp&&currentRoot==0x1dbeee0&&r==0x33e90;
        known|=r==0x33e90&&((sp==rootRsp&&currentRoot==0x1dbed40)||after==0x1dc2512||after==0x1dc251d);
        for(auto s:sites)known|=rd<uint64_t>(sp)==base+s.after && r==bodyTarget(s.target);
        if(!known){std::fprintf(stderr,"unknown entity service%x return%llx\n",r,(unsigned long long)(rd<uint64_t>(sp)-base));std::abort();}
        ++checks;
        Event event{};event.target=r;std::memcpy(event.g.data(),c.g,sizeof c.g);std::memcpy(event.x.data(),c.x,sizeof c.x);if(r==0x783ef0)std::memcpy(event.payload.data(),reinterpret_cast<void*>(c.g[2]),event.payload.size());
        if(r==0x784030) {std::memcpy(event.payload.data(),reinterpret_cast<void*>(c.g[8]),16);std::memcpy(event.payload.data()+16,reinterpret_cast<void*>(sp+0x20),24);}
        if(r==0xa84dd0)std::memcpy(event.payload.data(),reinterpret_cast<void*>(rd<uint64_t>(sp+0x28)),0xab);
        if(r==0x20e7ef0)std::memcpy(event.payload.data(),reinterpret_cast<void*>(c.g[8]),0xab);
        events.push_back(event);
        const auto a=c.g[1],b=c.g[2];unsigned index=0;
        for(unsigned i=0;i<heap.entities.size();++i)if(a==ptr(heap.entities[i])||a==ptr(heap.components[i])||a==ptr(heap.animation[i]))index=i;
        if(r==0x241aa30)return; // Native stack probe: caller reserves the actual bytes, RAX retained.
        c.g[0]=0;
        if(constructedManager&&(currentRoot==0x1db9290||currentRoot==0x1db94b0)) {
            // Required registry/source services are controlled; manager and base bodies stay actual.
            if(r==0x33580) {
                if(rd<uint64_t>(b)!=a)std::abort();
                wr<uint32_t>(a+0x148,rd<uint32_t>(a+0x148)+1);return;
            }
            if(r==0x1fabcc0) {
                if(b)std::abort();wr<uint32_t>(a+0x148,rd<uint32_t>(a+0x148)+1);return;
            }
            if(r==0xa84250) {
                if(a!=ptr(heap.components[29]))std::abort();
                wr<uint32_t>(a+0x148,rd<uint32_t>(a+0x148)+1);return;
            }
            if(r==0xa9c120) {
                wr<uint32_t>(ptr(heap.components[28])+0x148,rd<uint32_t>(ptr(heap.components[28])+0x148)+1);return;
            }
            std::fprintf(stderr,"unhandled constructed teardown service%x\n",r);std::abort();
        }
        if(currentRoot==0x1dbbff0) {
            if(r==0xa4b5b0) {std::memset(reinterpret_cast<void*>(a),0,0xb0);return;}
            if(r==0xa9cc10) {wr<float>(a,simd::cvtss_f32(c.x[1]));return;}
            if(r==0x132ff90) {c.g[0]=ptr(heap.models[31]);return;}
            if(r==0x6280) {c.g[0]=ptr(heap.contactVelocity);return;}
            if(r==0x51226fc) {c.x[0]=simd::set_ss(scenario%3?0.5f:0.0f);return;}
            if(r==0xa9cc30) {wr<uint32_t>(a+4,scenario);return;}
            if(r==0xc1ea30) {c.g[0]=scenario%3?ptr(heap.components[0]):0;return;}
            if(r==0x20e8370) {wr<uint64_t>(c.g[8],scenario%4?ptr(heap.components[30]):0);return;}
            if(r==0xa9c320) {wr<float>(a,simd::cvtss_f32(c.x[1]));return;}
            if(r==0xa9c290) {std::memcpy(reinterpret_cast<void*>(a+0x10),reinterpret_cast<void*>(b),16);return;}
            if(r==0x62a0) {wr<uint32_t>(a+0x90,uint32_t(c.g[2]));return;}
            if(r==0x1fab960) {wr<uint8_t>(a+0x81,1);return;}
            if(r==0x1fabcc0) {wr<uint8_t>(a+0x81,0);return;}
            if(r==0x55e0a0) {wr<uint32_t>(b+0x1c,uint32_t(scenario));return;}
            std::fprintf(stderr,"unhandled manager maintenance service%x\n",r);std::abort();
        }
        if(currentRoot==0x20e8370) {
            if(r==0xa84dd0) {
                ++contactSourceCreates;const auto source=ptr(heap.components[1]);
                wr<uint64_t>(c.g[9],scenario%3?source:0);c.g[0]=source;c.g[1]=source;return;
            }
            if(r==0x20e7ef0) {
                ++contactSourceFactory;wr<uint32_t>(a+0x10,rd<uint32_t>(a+0x10)+1);return;
            }
            std::fprintf(stderr,"unhandled contact source creator service%x\n",r);std::abort();
        }
        if(currentRoot==0x1dc2ff0||(currentRoot==0x1dc1f50&&(after==0x1dc332a||after==0x1dc338a))) {
            if(r==0x33e90) {++motionReferences;wr<uint64_t>(a,b);return;}
            if(r==0x784030) {++motionEvents;c.g[0]=scenario^0x86618e11;return;}
            std::fprintf(stderr,"unhandled contact motion service%x\n",r);std::abort();
        }
        if(currentRoot==0x1dc2d40||(currentRoot==0x1dc1f50&&(after==0x1dc2d8b||after==0x1dc2ef1||after==0x1dc2fb7))) {
            if(r==0xa8cbf0) {
                ++receiverQueries;
                constexpr uint32_t values[]={0,0x80000000,1,0x00800000,0x3f800000,0xbf800000,0x7f800000,0xff800000,0x7fc00000};
                c.x[0]=simd::set_ss(std::bit_cast<float>(values[scenario%std::size(values)]));return;
            }
            if(r==0x33e90) {++receiverReferences;wr<uint64_t>(a,b);return;}
            std::fprintf(stderr,"unhandled contact receiver history service%x\n",r);std::abort();
        }
        if(currentRoot==0x1dbdec0||(currentRoot==0x1dc1f50&&
            ((after>=0x1dbdf28&&after<=0x1dbe411)||
             (r==0xa12ae0&&(after==0x1dc2bfd||after==0x1dc2c90))))) {
            if(r==0x2a9ab0||r==0xc1ac90) {c.g[0]=scenario%3!=0;return;}
            if(r==0xa12ae0) {
                responseMaterialTails+=currentRoot==0x1dc1f50;
                ++materialResponseTails;wr<uint32_t>(c.g[9],scenario%17);
                wr<float>(rd<uint64_t>(sp+0x28),float(scenario%9));wr<float>(rd<uint64_t>(sp+0x30),float(scenario%7));return;
            }
            if(r==0xa84e90) {wr<uint64_t>(a,0);wr<uint8_t>(a+0x2a,0);return;}
            if(r==0xa84ed0) {wr<uint32_t>(a,uint32_t(b));wr<uint64_t>(a+8,ptr(heap.models[b%32]));c.g[0]=(scenario+b)%3!=0;return;}
            if(r==0xa97770) {++materialResponseMetadata;c.g[0]=scenario%5?ptr(heap.models[b%32]):0;return;}
            if(r==0xa85280) {
                responseMaterialCurves+=currentRoot==0x1dc1f50;
                ++materialResponseCurves;
                constexpr uint32_t values[]={0,0x80000000,1,0x80000001,0x00800000,0x80800000,0x3f800000,0xbf800000,0x7f800000,0xff800000,0x7fc00000,0x7fa12345,0x41200000,0x3e800000};
                c.x[0]=simd::set_ss(std::bit_cast<float>(scenario%24<std::size(values)?values[(scenario+uint32_t(after==0x1dbe3f2))%std::size(values)]:scenario*0x40000013u));return;
            }
            if(r==0x51226a4) {c.x[0]=simd::set_ss(float(scenario%9)/4);return;}
            std::fprintf(stderr,"unhandled material response service%x\n",r);std::abort();
        }
        if(currentRoot==0x1db9580) {
            // Native helpers/resource services are controlled identically on both sides.
            // This proves the caller's state/order, not asset loading or1db8850 construction.
            if(r==0xcd1a60)return;
            if(r==0xa4b5b0) {std::memset(reinterpret_cast<void*>(a),0,0xb0);return;}
            if(r==0xa84ed0) {
                wr<uint32_t>(a,uint32_t(b));wr<uint64_t>(a+8,ptr(heap.models[b%32]));return;
            }
            if(r==0x6120) {c.g[0]=ptr(heap.materialRows[(b+scenario)%8]);return;}
            if(r==0x6180) {c.g[0]=b+0x10;return;}
            if(r==0x18b0) {++configAllocations;c.g[0]=ptr(heap.contactMaterials);return;}
            if(r==0x47b70) {
                wr<uint32_t>(a,uint32_t(c.g[9]>>4)^scenario);wr<uint64_t>(a+8,c.g[9]);c.g[0]=a;return;
            }
            if(r==0x11a530) {c.g[0]=rd<uint32_t>(a);return;}
            if(r==0xa97770||r==0xa821c0) {
                c.g[0]=(scenario+b)%7?ptr(heap.models[b%32]):0;
                configFallbacks+=r==0xa97770&&c.g[0]==0&&rd<uint64_t>(sp)==base+0x1db9917;
                return;
            }
            if(r==0xa80f50) {wr<uint32_t>(b,uint32_t(c.g[8]^scenario));c.g[0]=scenario&1;return;}
            std::fprintf(stderr,"unhandled contact configuration service%x\n",r);std::abort();
        }
        if(r==0x33580) {
            if(after==0x1dc3c7a||after==0x1dc3c97)++recordReleases;
            wr<uint64_t>(b,0);return;
        }
        if(r==0x132ff90) {
            const unsigned model=a==ptr(heap.models[1]);
            c.g[0]=(scenario+model)%5?ptr(heap.physicsModels[model]):0;return;
        }
        if(r==0x61e0&&(after==0x1dbde1a||after==0x1dbde2f)) {
            const bool missing=after==0x1dbde1a?scenario%4==0:scenario%4==2;
            c.g[0]=missing?0:ptr(heap.groups[index%2]);return;
        }
        if(r==0x61e0&&(after==0x11093c4||after==0x11093d2)) {
            // Native active-source query requires the actual model-vf78 result, not the response body's query.
            c.g[0]=(scenario/29+index)%4?ptr(heap.models[26+index%2]):0;return;
        }
        if(r==0x10079e0) {c.g[0]=ptr(heap.entities[a==ptr(heap.intelligence)?11:10]);return;}
        if(r==0xff1b00) {c.g[0]=(scenario+b)%3==0;return;}
        if(r==0xa977d0) {
            if(a!=base+0x3f3de80||c.g[8]!=0x34)std::abort();
            ++childLookups;c.g[0]=(scenario+b)%7?ptr(heap.physicsModels[b%2]):0;return;
        }
        if(r==0x1fabcc0) {wr<uint32_t>(a+0x148,rd<uint32_t>(a+0x148)+1);return;}
        if(r==0xa9cc10) {wr<float>(a,simd::cvtss_f32(c.x[1]));wr<uint32_t>(a+4,scenario);return;}
        if(r==0x33e90) {
            wr<uint64_t>(a,b);
            modelReferences+=currentRoot==0x1dbed40||after==0x1dc2512||after==0x1dc251d;
            return;
        } // Same controlled reference setter in native tail and port.
        if(r==0x93f560) {c.g[0]=scenario%4!=0;return;}
        if(r==0x1e1e800) {
            ++sourceBindings;wr<uint64_t>(c.g[8],scenario%5?ptr(heap.models[29]):0);
            wr<uint64_t>(c.g[9],scenario%7?ptr(heap.models[30]):0);return;
        }
        if(currentRoot==0x1dbc870) {
            if(r==0x6260) {++sourceTails;c.g[0]=scenario%5?ptr(heap.components[31]):0;return;}
            if(r==0x1da2f30) {++sourceAllocations;c.g[0]=scenario%5?ptr(heap.components[31]):0;return;}
            if(r==0xa917e0) {wr<uint64_t>(a,ptr(heap.sourceVtable));wr<uint32_t>(a+0xf4,scenario*0x01010101u);return;}
            if(r==0x93f540) {wr<uint32_t>(a,0xfffcffff);return;}
            if(r==0xc1eab0) {wr<uint32_t>(b,scenario*0x08040021u);return;}
            if(r==0xc6fd40) {c.g[0]=scenario%3?ptr(heap.models[28]):0;return;}
            if(r==0xc67000) {wr<uint32_t>(a,scenario*0x40010013u);c.g[0]=a;return;}
            std::fprintf(stderr,"unhandled source lifetime service%x\n",r);std::abort();
        }
        if(r==0x1b5f3d0) {c.g[0]=scenario%3!=0;return;}
        if(r==0x15efa0) {++predicateTails;c.g[0]=scenario&1;return;}
        if(currentRoot==0x1dbe4f0||after==0x1dbe56a||after==0x1dbe580||after==0x1dbe5a8||after==0x1dbe5cb) {
            if(r==0xc1ea30) {c.g[0]=scenario%4==0?ptr(heap.models[(scenario+index)%32]):0;return;}
            if(r==0x1dbc870) {
                ++reactionSources;c.g[0]=c.g[8]&&(scenario+index)%5?ptr(heap.models[(scenario+index)%32]):0;return;
            }
            std::fprintf(stderr,"unhandled reaction source service%x\n",r);std::abort();
        }
        if(currentRoot==0x1dbe8f0||(after>=0x1dbe98e&&after<=0x1dbea36)) {
            if(r==0xa84e90) {wr<uint64_t>(a,0);wr<uint8_t>(a+0x2a,0);return;}
            if(r==0xa84ed0) {
                wr<uint32_t>(a,uint32_t(b));wr<uint64_t>(a+8,ptr(heap.models[b%32]));c.g[0]=(scenario+b)%3!=0;return;
            }
            if(r==0xa85280) {
                ++severityCurves;
                constexpr uint32_t edges[]={0,0x80000000,1,0x80000001,0x00800000,0x80800000,0x3f800000,0xbf800000,0x7f800000,0xff800000,0x7fc00000,0x7fa12345,0x41200000,0x3e800000};
                const auto v=currentRoot==0x1dbfa30?std::bit_cast<uint32_t>(0.5f+float(scenario%13)/4.0f):scenario%24<std::size(edges)?edges[(scenario+uint32_t(after==0x1dbea36))%std::size(edges)]:scenario*0x40000013u;
                c.x[0]=simd::set_ss(std::bit_cast<float>(v));return;
            }
            std::fprintf(stderr,"unhandled severity service%x\n",r);std::abort();
        }
        if(currentRoot==0x1dbfa30||(currentRoot==0x1dc1f50&&after>=0x1dbfaf8&&after<=0x1dc0624)) {
            if(r==0x7220) {c.g[0]=scenario%3;return;}
            if(r==0x9777c0||r==0x1b38870||r==0x2a9ab0) {c.g[0]=scenario%3!=0;return;}
            if(r==0x9728f0||r==0x9fffb0) {wr<uint32_t>(a+0x10,uint32_t(scenario)^uint32_t(b));return;}
            if(r==0xa821c0) {c.g[0]=scenario%7?ptr(heap.models[27]):0;return;}
            if(r==0x20e84a0) {wr<uint32_t>(c.g[8]+0x28,uint32_t(b)^scenario);return;}
            if(r==0x783ef0) {++reactionEvents;return;}
            if(r==0x51226d4) {c.x[0]=simd::set_ss(1.0f+float(scenario%4)/8.0f);return;}
            if(r==0xcccb10) {c.g[0]=scenario%3==0;return;}
            if(r==0x18a0) {++reactionAllocations;c.g[0]=ptr(heap.groups[16+events.size()%16]);return;}
            std::fprintf(stderr,"unhandled contact reaction service%x\n",r);std::abort();
        }
        if(currentRoot==0x1dc33a0||(currentRoot==0x1dc1f50&&after>=0x1dc33f0&&after<=0x1dc3a74)) {
            // Actual record body calls are selected by their return RVA inside either legal-owner caller.
            if(r==0x6120) {c.g[0]=scenario%8;return;}
            if(r==0x97e1a0||r==0x2a9ab0) {c.g[0]=scenario&1;return;}
            if(r==0x97e160||r==0x1dbcf10) {c.g[0]=scenario%4?ptr(heap.models[(scenario+index)%32]):0;return;}
            if(r==0xa97770) {
                ++recordMaterialQueries;c.g[0]=(scenario+b)%7?ptr(heap.models[b%32]):0;return;
            }
            if(r==0x72120) {wr<uint32_t>(a,scenario^uint32_t(b));return;}
            if(r==0x11a530) {c.g[0]=rd<uint32_t>(a);return;}
            std::fprintf(stderr,"unhandled contact record service%x\n",r);std::abort();
        }
        if(response) {
            // The same ordered reaction/lookup/allocation boundary answers drive the native and port.
            if(r==0x51226fc) {c.x[0]=simd::sqrt_ss(c.x[0]);return;}
            if(r==0x1dbcf10)c.g[0]=(scenario+index)%4?ptr(heap.bodies[index%2]):0;
            else if(r==0x1b660c0)c.g[0]=scenario%7?0:ptr(heap.entities[1-index%2]);
            else if(r==0xd45050)c.g[0]=scenario%13==0;
            else if(r==0x2e4210)c.x[0]=simd::set_ss(scenario%5?0.0f:1.0f);
            else if(r==0x1109390)c.g[0]=scenario%3?ptr(heap.components[index]):0;
            else if(r==0x97e880)c.x[0]=simd::mul_ss(c.x[1],simd::set_ss(0.5f));
            else if(r==0x61e0)c.g[0]=(scenario+index)%4?ptr(heap.bodies[index%2]):0;
            else if(r==0x6e60)c.g[0]=ptr(heap.contactMatrices[index%2]);
            else if(r==0xa12360)c.g[0]=ptr(heap.entities[2+index%2]);
            else if(r==0xa4b5b0) {
                wr<uint64_t>(a+0x20,0);wr<uint64_t>(a+0x28,0);
                // Native a4b609/a4b673 clear both retained materials before either side is refreshed.
                wr<uint64_t>(a+0x80,0);wr<uint64_t>(a+0x88,0);
            }
            else if(r==0x1dc33a0) {
                ++responseUpdates;wr<uint32_t>(b+0x30,rd<uint32_t>(b+0x30)+1);
            } else if(r==0x1dbfa30) {wr<uint64_t>(b+0x20,0);wr<uint64_t>(b+0x28,0);}
            // Earlier packet fixtures retain their required predicate provider; direct835 uses actual bodies above.
            else if(r==0x1dc3c10||r==0x1dc3bc0)c.g[0]=scenario%3!=0;
            else if(r==0x1dbdec0) {
                wr<float>(c.g[9],1.0f);wr<float>(rd<uint64_t>(sp+0x28),-2.0f);wr<float>(rd<uint64_t>(sp+0x30),3.0f);
            } else if(r==0x97f5b0)wr<uint32_t>(a+0x10,std::bit_cast<uint32_t>(simd::cvtss_f32(c.x[1])));
            else if(r==0x97f5a0)wr<uint32_t>(a+0x14,rd<uint32_t>(a+0x14)+1);
            else if(responseTail) {++responseTails;if(b)wr<uint32_t>(b+0x1500,rd<uint32_t>(b+0x1500)+1);}
            else {std::fprintf(stderr,"unhandled response service%x\n",r);std::abort();}
            return;
        }
        if((currentRoot==0x104af80||currentRoot==0x104bc10||currentRoot==0x104c0b0||currentRoot==0x104bf30)&&
            (r==0xc1c460||r==0xc45f10||r==0xb5ba80||r==0xb9e900||r==0xb9e970||r==0x69c0)) {
            if(r==0xc1c460)c.g[0]=scenario%3?ptr(heap.models[index]):0;
            if(r==0xc45f10) {const float value[]={1.0f,-2.0f,3.0f};std::memcpy(reinterpret_cast<void*>(b),value,12);}
            if(r==0xb9e900||r==0xb9e970)c.g[0]=(scenario+c.g[2]+c.g[8])%5?ptr(heap.thresholds[r==0xb9e970]):0;
            if(r==0xb5ba80)wr<uint32_t>(ptr(heap.manager)+0x18,rd<uint32_t>(ptr(heap.manager)+0x18)+1);
            if(r==0x69c0) {wr<uint32_t>(a+0x1500,rd<uint32_t>(a+0x1500)+1);wr<float>(b+0xc4,rd<float>(b+0xc4)*0.5f);}
            return;
        }
        if((currentRoot==0x104af80||currentRoot==0x1071e10)&&(r==0x1caf430||r==0x6160||r==0x61a0)) {
            constexpr float velocities[][4]={{1,-2,3,0},{-4,5,-6,0},{0,0,0,0}};
            unsigned j=a==ptr(heap.bodies[1])||a==ptr(heap.instances[1]);
            std::memcpy(reinterpret_cast<void*>(b),velocities[(scenario+j)%3],16);
            c.g[0]=b;return; // Required articulated/instance velocity query.
        }
        if(currentRoot==0x104af80) {
            ++bodyCalls;
            if(r==0x71a0)c.g[0]=scenario&1; // Owner virtual468 predicate.
            if(r==0x6120) { // Instance virtual48 type query, including ped/fragment types.
                constexpr unsigned types[]={4,6,9,12,14,19};
                c.g[0]=types[(scenario+(a==ptr(heap.instances[1])))%std::size(types)];
            }
            if(r==0x2e4210)c.x[0]=simd::set_ss(scenario%3==0?0.0f:scenario%3==1?1.0f:-1.0f);
            return;
        }
        if(currentRoot==0x10485c0&&r==0xc1c3b0)c.g[0]=scenario%7?ptr(heap.components[index]):0;
        if((currentRoot==0x1079b40&&r==0x6140)||(currentRoot==0x1079b90&&r==0x6160)) {
            ++bodyCalls;
            if(scenario%4==0)wr<uint16_t>(ptr(heap.level)+0x890,uint16_t(bodyCalls));
            else if(scenario%4==1)wr<uint16_t>(ptr(heap.level)+0x890,17);
            wr<uint64_t>(ptr(heap.level)+0x888,ptr(heap.callbacks[bodyCalls&1]));
            wr<uint32_t>(a+0x1500,rd<uint32_t>(a+0x1500)+1);
        }
        if(currentRoot==0x104acd0&&r==0x104af80) {
            ++bodyCalls;wr<uint32_t>(a+0xec,rd<uint32_t>(a+0xec)+1);
            wr<int32_t>(ptr(heap.contactHeader)+8,int32_t(bodyCalls%2?0:20));
            if(scenario%4==0)for(unsigned j=0;j<32;++j)for(unsigned k=0;k<4;++k)
                if(a==ptr(heap.children[j][k]))heap.manifolds[j][0xfb]=uint8_t(bodyCalls%3?4:1);
        }
        if(currentRoot==0x13bf4f0&&r==0x13bd360) {
            auto cell=ptr(heap.manager)+0x20+(a%24)*4;wr<uint32_t>(cell,rd<uint32_t>(cell)+1);
        }
        if(r==0xebb710)c.g[0]=32;
        if(r==0xfed690) {
            const unsigned n=scenario%9;
            wr<uint32_t>(b+0x190,n);for(unsigned i=0;i<n;++i)wr<uint64_t>(b+i*8,ptr(heap.entities[i]));
            const unsigned initial=n?scenario%3:0;
            for(unsigned i=0;i<initial;++i) {
                wr<uint64_t>(rd<uint64_t>(b+0x330)+i*8,ptr(heap.entities[i]));
                wr<uint64_t>(rd<uint64_t>(b+0x340)+i*8,ptr(heap.entities[i]));
                wr<uint64_t>(b+0x198+i*8,ptr(heap.entities[i]));
            }
            wr<uint32_t>(b+0x328,initial);wr<uint32_t>(b+0x338,initial);wr<uint32_t>(b+0x348,initial);
        }
        if(r==0x10485c0)c.g[0]=(scenario+index)%2;
        if(r==0x7142e0)c.g[0]=(scenario+index)%5?ptr(heap.animation[index]):0;
        if(r==0x66e0)c.g[0]=(scenario+index)%3!=0;
        if(r==0x6ee0)c.g[0]=(scenario+index)%3==0?3:1;
        if(r==0x6f00)c.g[0]=(scenario+index)%3==1?4:1;
        if(r==0x6ee0||r==0x6f00||r==0x6f20||r==0x6dc0||r==0x6de0) {
            auto p=ptr(heap.entities[index])+0x1500;wr<uint32_t>(p,rd<uint32_t>(p)+1);
            if(r==0x6dc0)wr<uint32_t>(a+0x60,rd<uint32_t>(a+0x60)^0x80000000u);
        }
        if(r==0x60c0||r==0x6160)wr<uint32_t>(a+0x80,rd<uint32_t>(a+0x80)+1);
        if(r==0x7220)c.g[0]=ptr(heap.animation[index]);
        if(r==0x1ec9220){cursor=0;c.g[0]=scenario%33?0:0xffff;}
        if(r==0x1ec9250)c.g[0]=++cursor<scenario%33?cursor:0xffff;
        if(r==0x2116e00||r==0x2116fd0){++bodyCalls;wr<uint32_t>(ptr(heap.manager)+0x10,rd<uint32_t>(ptr(heap.manager)+0x10)+1);}

        if(r==0xc1c140)c.g[0]=(scenario+index)&1;
        if(r==0x1b42350 && scenario%7==0)wr<int32_t>(base+0x4468dd0,0);
    }
} services;
void patch(uint64_t p,uint64_t target) {wr<uint16_t>(p,0x25ff);wr<uint32_t>(p+2,0);wr<uint64_t>(p+6,target);}
void setup() {
    heap=Heap{};cursor=bodyCalls=0;services.responseUpdates=services.responseTails=services.configAllocations=services.configFallbacks=services.modelReferences=services.recordReleases=services.childLookups=services.recordMaterialQueries=services.severityCurves=services.reactionSources=services.predicateTails=services.sourceAllocations=services.sourceBindings=services.sourceTails=services.reactionEvents=services.reactionAllocations=0;
    wr<uint32_t>(base+0x3fa02a0,scenario);
    wr<uint64_t>(base+0x3f4afe0,ptr(heap.manager));
    wr<uint8_t>(base+0x3e31f28,uint8_t(scenario));
    wr<uint64_t>(base+0x434a958,ptr(heap.materialManager));
    wr<uint64_t>(ptr(heap.materialManager)+8,ptr(heap.entities[0]));
    wr<uint64_t>(base+0x499df10,ptr(heap.contactMaterials));
    for(unsigned j=0;j<256;++j)heap.contactMaterials[j]=ptr(heap.bodies[j%2]);
    wr<float>(base+0x2943dc8,0.1f);wr<uint32_t>(base+0x2943dcc,scenario%11+1);
    wr<uint8_t>(base+0x2943dd4,uint8_t(scenario&1));wr<uint32_t>(base+0x2943de8,scenario%7);
    wr<uint8_t>(base+0x49aedf1,uint8_t(scenario&2));
    // 104b866 passes the embedded global499e3e0 by LEA, not the pointer3d73d58.
    // Initialize and restore that actual state too, so native/port see the same free list.
    std::memset(reinterpret_cast<void*>(base+0x499e3e0),0,0xf000);
    for(auto manager:{ptr(heap.manager),base+0x499e3e0}) {
        wr<uint16_t>(manager+0xcec0,0);
        for(unsigned i=0;i<300;++i)wr<uint16_t>(manager+0xcec2+i*2,uint16_t(i+1));
        wr<uint16_t>(manager+0xdd68,0);
        for(unsigned i=0;i<32;++i)wr<uint16_t>(manager+0xdd6a+i*2,uint16_t(i+1));
        wr<uint16_t>(manager+0xd720,0);
        for(unsigned i=0;i<32;++i)wr<uint16_t>(manager+0xd722+i*2,uint16_t(i+1));
    }
    for(unsigned i=0;i<heap.vtable.size();++i)heap.vtable[i]=base+0x6000+i*32;
    const unsigned n=scenario%33;
    for(unsigned i=0;i<heap.entities.size();++i) {
        auto e=ptr(heap.entities[i]),co=ptr(heap.components[i]),an=ptr(heap.animation[i]),inst=ptr(heap.instances[i]);
        wr<uint64_t>(e,ptr(heap.vtable));wr<uint64_t>(co,ptr(heap.vtable));wr<uint64_t>(an,ptr(heap.vtable));
        wr<uint64_t>(e+0x20,ptr(heap.models[i]));heap.models[i][0x58d]=uint8_t((scenario+i)&2);
        wr<uint8_t>(e+0x28,2+i%5);wr<uint64_t>(e+0xd0,co);wr<uint8_t>(co+0x4b,uint8_t((i+scenario)%3));
        wr<uint64_t>(e+0x1430,inst);wr<uint32_t>(e+0xc28,i%3?7:11);
        wr<uint8_t>(e+0x1405,uint8_t(scenario&1));wr<uint32_t>(e+0x2d4,uint32_t(scenario&2));
        wr<uint64_t>(e+0x10a0,ptr(heap.intelligence));
        wr<uint8_t>(inst+0x1b,uint8_t((i+scenario)%4?2:0));
        wr<uint32_t>(inst+0x4c,uint32_t(e>>32));wr<uint32_t>(inst+0x5c,uint32_t(e));
        wr<uint64_t>(ptr(heap.slots[i])+0x20,(i+scenario)%7?inst|3:0);
        heap.active[i]=uint16_t(i);
        wr<uint32_t>(e+0x60,std::bit_cast<uint32_t>(float(i)-3.0f));
    }
    wr<uint64_t>(ptr(heap.level)+0x50,ptr(heap.slots));wr<uint16_t>(ptr(heap.level)+0x14,uint16_t(n));
    wr<uint64_t>(ptr(heap.level)+0x78,ptr(heap.active));
    wr<uint64_t>(ptr(heap.level)+0x180,ptr(heap.extraHeader));
    wr<uint64_t>(ptr(heap.extraHeader)+8,ptr(heap.extras));wr<int32_t>(ptr(heap.extraHeader)+0x10,3);
    for(unsigned i=0;i<3;++i)heap.extras[i][1]=i%2?ptr(heap.entities[i]):0;
    wr<uint64_t>(base+0x44696b8,ptr(heap.level));wr<uint64_t>(base+0x44696c0,ptr(heap.level));
    wr<uint64_t>(base+0x4469728,ptr(heap.manager));wr<uint64_t>(base+0x4f45e08,ptr(heap.manager));wr<uint64_t>(base+0x4f45dd8,ptr(heap.manager)+(scenario%4)*32);
    wr<uint64_t>(base+0x44696e8,ptr(heap.camera));
    wr<uint8_t>(base+0x28efec8,uint8_t(scenario&1));wr<uint8_t>(base+0x4728790,uint8_t(scenario&2));
    wr<uint8_t>(base+0x4469720,uint8_t(scenario&4));wr<int32_t>(base+0x4469724,int32_t(scenario%4));
    wr<int32_t>(base+0x4468af0,int32_t(scenario%4));wr<uint32_t>(base+0x4468b00,uint32_t(scenario));
    for(unsigned i=0;i<3;++i)wr<uint64_t>(base+0x4455ef0+i*0x80,i%2?ptr(heap.entities[i]):0);
    wr<int32_t>(base+0x4468dd0,int32_t(scenario%4));
    for(unsigned i=0;i<3;++i)wr<uint64_t>(base+0x4468c90+i*8,i%2?ptr(heap.entities[i]):0);
    wr<uint32_t>(base+0x28d4b60,2);wr<int32_t>(base+0x2e9829c,2);
    wr<uint64_t>(base+0x2e977e0+0xab8+16,ptr(heap.camera));
    auto materials=ptr(heap.materialManager);wr<uint64_t>(base+0x4ef0ac0,materials);wr<uint64_t>(base+0x4ef0ab8,materials);wr<uint64_t>(base+0x3d73d58,ptr(heap.manager));
    wr<uint64_t>(materials+0x10,0x1ff);wr<uint32_t>(materials+0x18,8);wr<uint32_t>(materials+0x1c,0x40);
    wr<uint64_t>(materials+0x20,ptr(heap.materialRows));
    constexpr unsigned fields[]={0x1e0,0x1e8,0x1f0,0x1f8,0x228};
    for(unsigned j=0;j<std::size(fields);++j)wr<uint64_t>(materials+fields[j],0x101*(j+1));
    for(unsigned j=0;j<8;++j) {
        wr<uint32_t>(ptr(heap.materialRows[j])+0x30,20+j);
        wr<uint8_t>(ptr(heap.materialRows[j])+4,uint8_t((scenario+j)%4?0x10:0));
    }
    // Native physics-model layout consumed by1dbed40/1dbddb0; resource queries are controlled.
    for(unsigned j=0;j<2;++j) {
        auto model=ptr(heap.physicsModels[j]);
        wr<uint8_t>(model+4,uint8_t((scenario+j)%4?0x10:0));
        wr<uint8_t>(model+0x40,uint8_t((scenario+j)%5));wr<uint8_t>(model+0x41,uint8_t((scenario+j)%4));
        for(unsigned k=0;k<4;++k)wr<int32_t>(model+0x44+k*8,scenario%17==0?-1:int32_t((scenario+j+k)%8));
        // The selected inline child array overlaps inactive variants; initialize only the active one.
        const auto active=rd<uint8_t>(model+0x41);
        for(unsigned k=0;k<8;++k) {
            constexpr uint32_t hashes[]={0,UINT32_MAX,0xfffffffe,0x80000000,1,0x12345678};
            wr<uint32_t>(model+0x48+active*8+k*4,hashes[(scenario+j+k)%std::size(hashes)]);
        }
    }
    for(unsigned j=0;j<2;++j) {
        wr<uint64_t>(ptr(heap.groups[j])+0x78,ptr(heap.entities[8+j]));
        wr<uint64_t>(ptr(heap.entities[8+j])+0xf0,j?ptr(heap.intelligence):ptr(heap.level));
        wr<uint32_t>(ptr(heap.groups[j])+0xb8,scenario%8);
        wr<uint64_t>(ptr(heap.entities[10+j])+0xe8,ptr(heap.models[3+j]));
        const auto count=rd<uint32_t>(ptr(heap.physicsModels[j])+0x44+((scenario+j)%4)*8);
        // Vehicle-type cases are scenario%6==3; an independent mismatch selector exercises both paths.
        wr<uint16_t>(ptr(heap.models[3+j])+0xa2,uint16_t(scenario%11?count:count+1));
    }
    for(unsigned j=0;j<2;++j) {heap.thresholds[j][1]=float(scenario%11)-3.0f;heap.thresholds[j][3]=float((scenario+j)%7)-2.0f;}
}
std::vector<uint8_t> saveGlobals(){std::vector<uint8_t> v;for(auto g:globals){auto p=(uint8_t*)(base+g.rva);v.insert(v.end(),p,p+g.size);}return v;}
void restoreGlobals(const std::vector<uint8_t>& v){size_t offset=0;for(auto g:globals){std::memcpy((void*)(base+g.rva),v.data()+offset,g.size);offset+=g.size;}}
constexpr uint32_t motionSpeeds[]={0,0x80000000,1,0x80000001,0x3f000000,0xbf000000,0x40000000,0xc0000000,0x41200000,0xc1200000,0x42c80000,0xc2c80000,0x7f800000,0xff800000,0x7fc00000,0x7fa12345};
void setupMotionSource(uint64_t source,uint64_t owner,unsigned tableIndex,unsigned tableCase,std::mt19937& random) {
    const auto table=ptr(heap.reactionParameters[tableIndex]);
    for(unsigned off=0;off<heap.reactionParameters[tableIndex].size();off+=4)wr<uint32_t>(table+off,random());
    constexpr uint32_t keys[]={0,1,0x7fffffff,0x80000000,0x86618e10,0x86618e11,0x86618e12,0xffffffff};
    constexpr uint32_t ids[]={0,0xffffffff,0xfffffffe,1,2,7,0x7fffffff};
    constexpr int32_t tableCounts[]={-1,0,4,8};
    wr<uint64_t>(source+0x68,scenario%11?table:0);
    wr<int32_t>(table+5,tableCounts[tableCase%std::size(tableCounts)]);
    for(unsigned index=0;index<std::size(keys);++index) {
        wr<uint32_t>(table+9+index*8,keys[index]);
        wr<uint32_t>(table+0xd+index*8,ids[(scenario/13+index)%std::size(ids)]);
    }
    constexpr uint32_t clocks[]={0,1,999,1000,1001,0x7fffffff,0xfffffffe,0xffffffff};
    wr<uint32_t>(source+0xd4,clocks[(scenario/8)%std::size(clocks)]);
    wr<uint32_t>(owner+0x584,motionSpeeds[scenario%std::size(motionSpeeds)]);
    wr<uint32_t>(owner+0x588,motionSpeeds[(scenario/16)%std::size(motionSpeeds)]);
    wr<uint8_t>(owner+0x5e0,uint8_t(scenario%2?0x40:0));
}
void setupMotionQueue(std::mt19937& random) {
    wr<uint32_t>(base+0x2943e84,uint32_t(scenario%4)*100);
    for(unsigned off=0;off<0x9c00;off+=4)wr<uint32_t>(base+0x4992ac0+off,random());
    constexpr uint32_t counts[]={0,1,190,191,192};wr<uint32_t>(base+0x499c6c0,counts[scenario%std::size(counts)]);
    wr<uint32_t>(base+0x4f2eb00,scenario%3?0:uint32_t(scenario%7));
    wr<uint32_t>(base+0x289c230,motionSpeeds[(scenario/5)%std::size(motionSpeeds)]);
    wr<uint32_t>(base+0x289c234,motionSpeeds[(scenario/7)%std::size(motionSpeeds)]);
}
constexpr uint32_t recordModelHashes[]={0,0x9563221d,0x97207223,0xb11bab56,0xc3b52966,0xdfb55c81,0xfcfa9e1e,0x1250d7ba,0x573201b8,0x644ac75e,0x6d362854,0xad7844bb};
void setupRecordModels() {
    for(unsigned j=0;j<32;++j) {
        auto model=ptr(heap.models[j]);
        wr<uint32_t>(model+0x3c,scenario+j);wr<uint32_t>(model+0x78,scenario+j+1);
        wr<uint32_t>(model+0x98,scenario+j+2);wr<uint32_t>(model+0xc4,scenario+j+3);wr<uint32_t>(model+0xc8,scenario+j+4);
        wr<uint32_t>(model+0xd4,(scenario+j)%7?scenario:0xe38fcf16);
        wr<uint32_t>(model+0xd8,scenario+j+5);wr<uint32_t>(model+0xdc,scenario+j+6);
    }
}
void setupLeaf(LiftCpu& input) {
    if(currentRoot==0x10485c0) {
        const auto index=scenario%32;
        std::mt19937 rng(scenario^currentRoot);const auto model=uint16_t(rng());const auto selected=rng()%8;
        input.g[1]=ptr(heap.entities[index]);wr<uint32_t>(base+0x28d4b60,rng()%3);
        constexpr uint32_t hashes[]={0x4714314,0x47143b4,0x47148e4,0x4714944,0x4714014,0x47140b4,0x4714824};
        for(unsigned j=0;j<7;++j)wr<uint32_t>(base+hashes[j],selected==j?model:0xffff);
        wr<uint16_t>(ptr(heap.models[index])+0x6c,model);
        wr<uint32_t>(ptr(heap.components[index])+0x10,rng()%5);
        wr<uint8_t>(ptr(heap.entities[index])+0x188,uint8_t(rng()));
        wr<uint8_t>(ptr(heap.components[index])+0x1c4,uint8_t(rng()));
        if(scenario%9==0)wr<uint64_t>(ptr(heap.entities[index])+0xd0,0);
        wr<uint8_t>(base+0x2e9726c,uint8_t(rng()));
    } else if(currentRoot==0x1079b40||currentRoot==0x1079b90) {
        input.g[1]=ptr(heap.level);
        wr<uint16_t>(ptr(heap.level)+0x890,uint16_t(scenario%17));
        for(unsigned j=0;j<32;++j)for(unsigned k=0;k<2;++k)heap.callbacks[k][j]=ptr(heap.entities[(j+k)%32]);
        wr<uint64_t>(ptr(heap.level)+0x888,ptr(heap.callbacks[0]));
    } else if(currentRoot==0x1034b90) {
        wr<uint64_t>(base+0x4ef0468,ptr(heap.level));
        for(unsigned j=0;j<32;++j) {
            for(unsigned k=0x290;k<0x2df;++k)heap.entities[j][k]=uint8_t(scenario+j+k);
            wr<uint32_t>(ptr(heap.entities[j])+0x2d4,uint32_t((scenario+j)&1?scenario:scenario+1));
        }
    } else if(currentRoot==0x104acd0||currentRoot==0x1074260) {
        std::mt19937 rng(scenario^currentRoot);
        wr<uint64_t>(ptr(heap.level)+0x40,ptr(heap.contactHeader));
        wr<uint64_t>(ptr(heap.contactHeader),ptr(heap.contactEntries));
        wr<int32_t>(ptr(heap.contactHeader)+8,int32_t(scenario%15)-2);
        wr<uint64_t>(base+0x4ef0468,ptr(heap.level));
        wr<uint64_t>(ptr(heap.level)+0x58,ptr(heap.generations));
        wr<uint64_t>(ptr(heap.level)+0x70,ptr(heap.owners));
        wr<uint64_t>(base+0x4469f18,ptr(heap.physics));wr<uint64_t>(ptr(heap.physics)+8,ptr(heap.level));
        for(auto& generation:heap.generations)generation=uint16_t(rng());
        for(unsigned j=0;j<32;++j) {
            auto m=ptr(heap.manifolds[j]);heap.owners[j]=ptr(heap.instances[j]);
            heap.contactEntries[j][1]=rng()%7?m:0;
            heap.manifolds[j][0xff]=uint8_t(rng()%4==0?8:0);
            wr<uint64_t>(m+0x90,rng()%2?ptr(heap.groups[j]):0);
            heap.manifolds[j][0xfb]=uint8_t(rng()%5);heap.manifolds[j][0xfc]=uint8_t(rng()%2);
            const auto a=uint16_t(rng()%32),b=uint16_t(rng()%32);
            wr<uint16_t>(m+0xf0,rng()%5?a:0xffff);wr<uint16_t>(m+0xf2,rng()%5?b:0xffff);
            wr<uint16_t>(m+0xf4,heap.generations[a]);wr<uint16_t>(m+0xf6,heap.generations[b]);
            if(rng()%4==0)wr<uint16_t>(m+0xf4,uint16_t(heap.generations[a]+1));
            wr<uint64_t>(m+0xa0,rng()%3?ptr(heap.instances[a]):0);
            wr<uint64_t>(m+0xa8,rng()%3?ptr(heap.instances[b]):0);
            for(unsigned k=0;k<4;++k) {
                wr<uint64_t>(ptr(heap.groups[j])+0xa8+k*8,ptr(heap.children[j][k]));
                heap.children[j][k][0xfc]=uint8_t(rng()%2);
            }
        }
        if(currentRoot==0x1074260)input.g[1]=ptr(heap.manifolds[scenario%32]);
    } else if(currentRoot==0x1003f60||currentRoot==0x1ef7b50) {
        std::mt19937 rng(scenario^currentRoot);
        input.g[1]=ptr(heap.manager);wr<uint64_t>(base+0x3d73d60,scenario%4?ptr(heap.fragmentConfig):0);
        wr<uint32_t>(ptr(heap.fragmentConfig)+0x28,uint32_t(rng()));
        wr<uint64_t>(base+0x4454660,ptr(heap.level));wr<uint64_t>(ptr(heap.level)+0x1b0,ptr(heap.manager));
        for(unsigned j=0x180;j<0x198;++j)heap.level[j]=uint8_t(rng());
        if(currentRoot==0x1ef7b50)input.g[1]=ptr(heap.level)+0x180;
    } else if(currentRoot==0x104af80) {
        std::mt19937 rng(scenario^currentRoot);
        auto m=ptr(heap.manifolds[0]);input.g[1]=m;
        input.g[2]=scenario%7?ptr(heap.entities[0]):0;
        input.g[8]=scenario%5?ptr(heap.entities[scenario%11==0?0:1]):0;
        input.g[9]=ptr(heap.instances[0]);wr<uint64_t>(rootRsp+0x28,ptr(heap.instances[1]));
        wr<uint8_t>(m+0xfc,uint8_t(scenario%5));
        wr<uint8_t>(m+0xf8,uint8_t(scenario%6));wr<uint8_t>(m+0xf9,uint8_t((scenario/6)%6));
        wr<uint64_t>(m+0xa0,scenario%7?ptr(heap.instances[0]):0);
        wr<uint64_t>(m+0xa8,scenario%5?ptr(heap.instances[1]):0);
        for(unsigned j=0;j<2;++j) {
            auto e=ptr(heap.entities[j]),inst=ptr(heap.instances[j]),model=ptr(heap.models[j]),bound=ptr(heap.bounds[j]);
            wr<uint8_t>(e+0x28,uint8_t(2+(scenario+j)%6));
            wr<uint8_t>(e+0x144c,uint8_t(rng()));wr<uint8_t>(e+0x1090,uint8_t(rng()));wr<uint8_t>(e+0xc0,uint8_t(rng()));
            wr<uint64_t>(inst,ptr(heap.vtable));wr<uint64_t>(inst+0x10,model);
            wr<uint16_t>(inst+0x18,scenario%13==0?0xffff:3);wr<uint8_t>(inst+0x1a,uint8_t(rng()));
            wr<uint64_t>(model+0x20,bound);wr<uint32_t>(model+0x28,scenario%3?0:0x4000000);
            auto body=ptr(heap.bodies[j]);wr<uint64_t>(m+0xb0+j*8,(scenario+j)%4?body:0);
            wr<uint32_t>(body+0x10,j);wr<float>(body+0x3c,float(j+1));
            for(unsigned k=0x70;k<0xa0;k+=4)wr<float>(body+k,float(int(rng()%20)-10)/4.0f);
            wr<uint8_t>(bound+0x10,scenario%4==j?10:3);wr<uint16_t>(bound+0xa0,4);
            wr<uint64_t>(bound+0x90,ptr(heap.materialFlags[j]));
            for(unsigned k=0;k<4;++k)heap.materialFlags[j][k]=(scenario+j+k)%3?0:0x02000000;
            wr<uint64_t>(bound+0x70,ptr(heap.boundChildren[j]));wr<uint64_t>(bound+0x78,ptr(heap.boundTransforms[j]));
            for(unsigned k=0;k<4;++k) {
                heap.boundChildren[j][k]=(scenario+k)%5?ptr(heap.components[k]):0;
                for(unsigned l=0;l<16;++l)heap.boundTransforms[j][k][l]=float(int(rng()%200)-100)/16.0f;
            }
            for(unsigned k=0x20;k<0x60;k+=4)wr<float>(inst+k,float(int(rng()%200)-100)/16.0f);
        }
        for(unsigned j=0;j<4;++j) {
            auto point=ptr(heap.children[0][j]);wr<uint64_t>(m+0x60+j*8,point);
            for(unsigned k=0x10;k<0x30;k+=4)wr<float>(point+k,float(int(rng()%200)-100)/8.0f);
            for(unsigned k=0x30;k<0xa0;k+=4)wr<float>(point+k,float(int(rng()%200)-100)/8.0f);
            wr<float>(point+0x80,scenario%3?float(j+1):0.0f);
            wr<uint16_t>(point+0xc4,uint16_t((scenario+j)%3));wr<uint8_t>(point+0xc6,uint8_t((scenario+j)%4!=0));
            wr<uint8_t>(point+0xc7,uint8_t(rng()));
        }
    } else if(currentRoot==0x1071d60||currentRoot==0x1071e10) {
        std::mt19937 rng(scenario^currentRoot);auto m=ptr(heap.manifolds[0]),point=ptr(heap.children[0][0]);
        for(unsigned k=0;k<2;++k)for(auto& v:heap.contactMatrices[k])v=std::bit_cast<float>(uint32_t(rng()));
        for(unsigned k=0;k<0x100;k+=4)wr<uint32_t>(point+k,rng());
        wr<uint8_t>(m+0xfa,uint8_t(scenario%6));
        input.g[1]=currentRoot==0x1071d60?point:ptr(heap.contactVelocity);
        input.g[2]=ptr(heap.contactMatrices[0]);input.g[8]=ptr(heap.contactMatrices[1]);input.g[9]=m;
        for(unsigned j=0;j<2;++j) {
            auto body=ptr(heap.bodies[j]),inst=ptr(heap.instances[j]);
            for(unsigned k=0;k<0x100;k+=4)wr<uint32_t>(body+k,rng());
            wr<uint32_t>(body+0x10,uint32_t((scenario+j)%3));
            wr<uint64_t>(inst,ptr(heap.vtable));wr<uint8_t>(inst+0x1a,uint8_t((scenario+j)%4?0x40:0));
            wr<uint64_t>(m+0xa0+j*8,(scenario+j)%5?inst:0);
            wr<uint64_t>(m+0xb0+j*8,(scenario+j)%4?body:0);
        }
    } else if(currentRoot==0x104bc10||currentRoot==0x104c0b0||currentRoot==0x104bf30) {
        std::mt19937 rng(scenario^currentRoot);auto packet=ptr(heap.contactPacket);
        for(unsigned k=0;k<0xd0;k+=4)wr<uint32_t>(packet+k,rng());
        input.g[1]=packet;input.g[2]=scenario%4;
        for(unsigned j=0;j<2;++j) {
            auto e=ptr(heap.entities[j]),model=ptr(heap.models[j]),bound=ptr(heap.bounds[j]);
            wr<uint64_t>(packet+j*8,currentRoot==0x104bc10&&(scenario+j)%13==0?0:e);
            wr<uint8_t>(e+0x28,uint8_t(2+(scenario+j)%5));wr<uint64_t>(e+0x320,scenario%9==0?ptr(heap.instances[j]):0);
            wr<uint8_t>(e+0x1579,uint8_t(rng()));
            wr<uint64_t>(e+0x50,(scenario+j)%5?ptr(heap.animation[j]):0);
            wr<uint64_t>(ptr(heap.animation[j])+0x48,(scenario+j)%3?ptr(heap.components[j]):0);
            wr<uint64_t>(ptr(heap.components[j]),ptr(heap.entities[(j+1)%2]));wr<uint8_t>(ptr(heap.components[j])+0x5c,uint8_t(scenario%3?0xe:0));
            wr<uint64_t>(model+0x20,(scenario+j)%7?bound:0);wr<uint8_t>(bound+0x10,scenario%3?10:4);
            wr<uint64_t>(bound+0x90,ptr(heap.materialFlags[j]));
            for(unsigned k=0;k<4;++k)heap.materialFlags[j][k]=(scenario+j+k)%3?0:0x02000000;
            wr<uint32_t>(packet+0x10+j*4,(scenario+j)%4);
            wr<uint64_t>(packet+0x18+j*8,(scenario+j)%5?ptr(heap.bodies[j]):0);
            wr<float>(ptr(heap.bodies[j])+0x3c,float(j+1));
            wr<uint64_t>(packet+0x80+j*8,scenario%9==j?0x101*(1+scenario%5):rng()%0x300);
        }
        for(unsigned k=0x30;k<0x80;k+=4)wr<float>(packet+k,float(int(rng()%80)-40)/16.0f);
        for(unsigned k=0;k<4;++k)wr<float>(packet+0x90+k*4,float(scenario%5)-2.0f);
        wr<float>(packet+0xc0,float(scenario%7)-2.0f);wr<float>(packet+0xc4,float(scenario%9)-2.0f);
    } else if(currentRoot==0x1dc1f50) {
        auto packet=ptr(heap.contactPacket),m=ptr(heap.manifolds[0]);
        setupRecordModels();
        // The native early tail writes this retained global, not the contact-record manager.
        const auto receiver=base+0x49aef30;std::mt19937 random(scenario^currentRoot);
        for(unsigned off=0;off<0x1e20;off+=4)wr<uint32_t>(receiver+off,random());
        for(auto& generation:heap.generations)generation=uint16_t(random());
        wr<uint64_t>(base+0x4ef0468,ptr(heap.level));wr<uint64_t>(ptr(heap.level)+0x58,ptr(heap.generations));
        for(unsigned slot=0;slot<10;++slot) {
            const auto row=receiver+0x50+slot*24;
            wr<uint64_t>(row,((scenario/13+slot)%3)?ptr(heap.entities[2+slot]):0);
            wr<uint32_t>(row+8,uint32_t((scenario+slot)%2)|(uint32_t(heap.generations[(scenario+slot)%2])<<16));
        }
        constexpr uint32_t historyCounts[]={0,8,9,10,0xffffffff};
        wr<uint32_t>(receiver+0x1e10,historyCounts[scenario%std::size(historyCounts)]);
        wr<uint8_t>(base+0x49f09b7,uint8_t((scenario/7)%2));wr<float>(base+0x2943efc,float(int(scenario%5)-2));
        wr<uint32_t>(base+0x2e97268,scenario*0x40000013u);
        // Native 1dc2b9f/1dc2c32 use mode49aedf1 before the per-owner D24 age gate.
        wr<uint8_t>(base+0x49aedf1,uint8_t(scenario%3));
        // Native710 reaction controls are independent of the parent material-response mode.
        wr<uint32_t>(base+0x2943de4,scenario%7);wr<uint8_t>(base+0x49aedf0,uint8_t(scenario%2));
        wr<uint8_t>(base+0x2943df8,uint8_t(scenario%2));wr<uint64_t>(base+0x49aef08,0);
        wr<float>(base+0x2943df0,0.25f);wr<float>(base+0x49aedf4,float(int(scenario%5)-2));
        wr<float>(base+0x2943e10,0.25f);wr<float>(base+0x2943e14,0.1f);
        constexpr uint32_t clockEdges[]={0,0xffff,0x10000,0xfffffffe,0xffffffff};
        wr<uint32_t>(base+0x3fa02a0,scenario%7<std::size(clockEdges)?clockEdges[scenario%7]:scenario*0x40000013u);
        input.g[1]=base+0x499e3e0;input.g[2]=packet;input.g[8]=m;input.g[9]=scenario%7==0;
        wr<uint8_t>(input.g[4]+0x28,uint8_t(scenario%11==0));
        const unsigned occupied=scenario%3?16:0;
        wr<uint32_t>(base+0x499e3e0+0x50,occupied?0xffff:0);
        wr<uint16_t>(base+0x499e3e0+0xcec0,uint16_t(occupied));
        wr<uint32_t>(m+0xe0,(occupied?scenario%4:0)|(uint32_t(scenario%7)<<16));wr<uint8_t>(m+0xff,uint8_t(scenario&1));
        for(unsigned j=0;j<2;++j) {
            auto e=ptr(heap.entities[j]),body=ptr(heap.bodies[j]);
            wr<uint16_t>(e+0x18,uint16_t(j));wr<uint16_t>(ptr(heap.instances[j])+0x18,uint16_t(j));
            wr<uint64_t>(packet+j*8,(scenario+j)%19?e:0);wr<uint8_t>(e+0x28,uint8_t(2+(scenario+j)%5));
            wr<uint64_t>(e+0x30,body);wr<uint64_t>(e+0x1430,scenario%9?ptr(heap.instances[j]):body);
            wr<uint64_t>(body,ptr(heap.vtable));wr<uint64_t>(e+0x1298,ptr(heap.instances[j]));
            wr<uint8_t>(ptr(heap.instances[j])+0xc,uint8_t((scenario/6+j)%6));
            wr<uint32_t>(e+0x1098,scenario%3?0x70000:0);
            wr<uint8_t>(e+0x1090,uint8_t((scenario/5+j)%4));
            // Both native owners may clear bit0; complementary bits would reject every curve branch.
            wr<uint8_t>(e+0x188,uint8_t((scenario/7+j)%3==0));
            wr<uint8_t>(e+0xc0,uint8_t((scenario+j)%2?0x80:0));
            constexpr uint32_t responseAges[]={0,1,999,1000,0xffffffff};
            wr<uint32_t>(e+0xd24,rd<uint32_t>(base+0x3fa02a0)-responseAges[(scenario/2+j)%std::size(responseAges)]);
            const auto model=ptr(heap.models[j]);
            wr<uint8_t>(model+0x9d,uint8_t(scenario%5?5:0));wr<uint32_t>(model+0x340,(scenario/6+j)%17);
            wr<uint32_t>(model+0x4e4,scenario%4?0:scenario);wr<uint32_t>(model+0x18,recordModelHashes[(scenario/6+j)%std::size(recordModelHashes)]);
            wr<uint16_t>(body+0x18,uint16_t((scenario+j)%13?j:0xffff));
            wr<float>(body+0x68,float((scenario+j)%7));
            wr<uint64_t>(e+0x50,(scenario+j)%5?ptr(heap.animation[j]):0);
            wr<uint64_t>(ptr(heap.animation[j])+0x48,(scenario+j)%3?ptr(heap.components[j]):0);
            wr<uint64_t>(ptr(heap.components[j]),ptr(heap.entities[1-j]));wr<uint8_t>(ptr(heap.components[j])+0x5c,uint8_t(scenario%3?0:0xe));
            wr<uint64_t>(e+0x998,ptr(heap.entities[j+2]));wr<uint32_t>(ptr(heap.entities[j+2])+0x794,scenario%4);
            wr<float>(ptr(heap.entities[j+2])+0x7b0,float(scenario%7));
            const auto child=ptr(heap.components[16+j]);
            wr<uint64_t>(e+0x320,(scenario/5+j)%3?child:0);
            wr<uint8_t>(child+0xcf,uint8_t((scenario/7+j)%2));
            wr<uint32_t>(child+0xb4,rd<uint32_t>(base+0x2e97268)-(scenario/11+j)%11);
            wr<uint8_t>(e+0x2e,uint8_t((scenario/13+j)%2?2:0));
            // Native97f9f0 receives owner+880; its558 field is the owner'sDD8 pointer.
            wr<uint64_t>(e+0xdd8,(scenario/17+j)%3?ptr(heap.components[30+j]):0);
            wr<uint8_t>(ptr(heap.components[30+j])+0x188,uint8_t((scenario/19+j)%2));
            wr<uint64_t>(ptr(heap.entities[j+2])+0x6d8,scenario%4?ptr(heap.entities[j+4]):0);
            wr<uint64_t>(ptr(heap.entities[j+4])+0x20,ptr(heap.models[j]));wr<uint32_t>(ptr(heap.models[j])+0x18,scenario%3?uint32_t(scenario):0x3329757e);
            wr<float>(e+0x280,scenario%3?0.0f:1.0f);
            // Native22f0/23ac flag eligibility must vary independently of1109390 source availability.
            wr<uint8_t>(e+0x2f8,uint8_t((scenario/3+j)%2?2:0));
            // Native1109390 returns the embedded source only after its status/model/list guards.
            const auto status=ptr(heap.models[24+j]),modelQuery=ptr(heap.models[26+j]);
            const auto modelData=ptr(heap.models[28+j]),list=ptr(heap.groups[28+j]);
            wr<uint8_t>(e+0x574,uint8_t((scenario/3+j)%3!=0));
            wr<uint64_t>(e+0x560,(scenario/7+j)%3?status:0);
            wr<uint64_t>(status+0xb0,(scenario/11+j)%4==0?ptr(heap.entities[28+j]):0);
            wr<uint64_t>(modelQuery+0x68,(scenario/13+j)%4?modelData:0);
            wr<uint64_t>(modelData+0x160,(scenario/17+j)%4?list:0);
            wr<uint64_t>(list,ptr(heap.materialFlags[j]));
            constexpr uint16_t sourceCounts[]={0,1,4,8};
            wr<uint16_t>(list+8,sourceCounts[(scenario/19+j)%std::size(sourceCounts)]);
            for(unsigned entry=0;entry<8;++entry)
                wr<uint32_t>(ptr(heap.materialFlags[j])+entry*4,(scenario/23+j)%10==entry?uint32_t(scenario|1):0);
            setupMotionSource(e+0x450,e,j,scenario/7+j,random);
            wr<uint32_t>(packet+0x10+j*4,scenario%4);wr<uint64_t>(packet+0x18+j*8,scenario%11?body:0);
            wr<uint64_t>(packet+0x80+j*8,scenario%256);wr<uint64_t>(m+0xa0+j*8,ptr(heap.instances[j]));
            for(unsigned k=0;k<16;++k)heap.contactMatrices[j][k]=float(int((scenario+j+k)%19)-9)/4.0f;
        }
        setupMotionQueue(random);
        constexpr uint32_t reactionHistoryMasks[]={0,1,3,0xffffffff};
        wr<uint32_t>(input.g[1]+0xd11c,reactionHistoryMasks[(scenario/5)%std::size(reactionHistoryMasks)]);
        for(unsigned slot=0;slot<32;++slot) {
            const auto history=input.g[1]+0xd120+slot*0x30;
            wr<uint64_t>(history+0x10,(scenario+slot)%3?ptr(heap.entities[slot%2]):0);
            wr<uint32_t>(history+0x18,rd<uint32_t>(base+0x3fa02a0)-slot);
            wr<float>(history+0x1c,float(slot%7));wr<uint8_t>(history+0x22,uint8_t((scenario+slot)%2));
        }
        for(unsigned slot=0;slot<heap.models.size();++slot) {
            const auto material=ptr(heap.models[slot]);
            constexpr uint32_t flags[]={0,1,0x4000,0xc000};
            wr<uint32_t>(material+4,flags[(scenario/3+slot)%std::size(flags)]);
            wr<float>(material+0x4c,float((scenario/5+slot)%7)/4.0f);
            wr<float>(material+0x50,float((scenario/7+slot)%5));
            wr<uint16_t>(material+0x54,uint16_t((scenario+slot)%80+1));
            wr<uint32_t>(material+0xf8,(scenario+slot)%3);
            wr<uint32_t>(material+0xfc,(scenario/11+slot)%4+1);wr<float>(material+0x100,-0.25f);
        }
        for(unsigned k=0x30;k<0x80;k+=4)wr<float>(packet+k,float(int((scenario+k)%25)-12)/4.0f);
        wr<float>(packet+0xc0,scenario%4?0.25f:2.0f);wr<float>(packet+0xc4,float(scenario%5)/2.0f);
        for(unsigned k=0;k<4;++k)wr<float>(packet+0xb0+k*4,float(scenario%5)/3.0f);
        constexpr uint32_t materialValues[]={0,0x80000000,1,0x80000001,0x00800000,0x80800000,0x3f800000,0xbf800000,0x7f800000,0xff800000,0x7fc00000,0x7fa12345};
        for(unsigned side=0;side<2;++side) {
            wr<uint32_t>(ptr(heap.models[20+side])+0x60,materialValues[(scenario+side)%std::size(materialValues)]);
            wr<uint32_t>(ptr(heap.models[20+side])+0x6c,materialValues[(scenario/3+side)%std::size(materialValues)]);
        }
        for(unsigned j=0;j<32;++j) {
            auto record=base+0x499e3e0+0x80+j*0xb0;
            for(unsigned side=0;side<2;++side)
                wr<uint64_t>(record+0x80+side*8,(scenario+j+side)%5?ptr(heap.models[20+side]):0);
            if(j>=16)continue;
            wr<uint64_t>(record+0x20,ptr(heap.entities[scenario%2]));wr<uint64_t>(record+0x28,ptr(heap.entities[1-scenario%2]));
            wr<uint8_t>(record+0xa4,uint8_t(scenario%4));wr<uint16_t>(record+0xa0,uint16_t(j));
        }
    } else if(currentRoot==0x1dc1eb0||currentRoot==0x1dc1de0) {
        std::mt19937 rng(scenario^currentRoot);auto record=ptr(heap.manager)+0x80;
        for(unsigned j=0;j<0xb0;j+=4)wr<uint32_t>(record+j,rng());
        input.g[1]=ptr(heap.manager);input.g[2]=record;
        for(unsigned j=0;j<2;++j) {
            wr<uint64_t>(record+0x20+j*8,(scenario+j)%5?ptr(heap.entities[j]):0);
            wr<uint8_t>(ptr(heap.entities[j])+0x28,uint8_t(2+(scenario+j)%6));
            wr<uint64_t>(record+0x40+j*8,(scenario+j)%4?0:ptr(heap.bodies[j]));
            wr<uint64_t>(record+0x30+j*8,(scenario+j)%3?0:ptr(heap.bodies[j]));
            wr<uint64_t>(ptr(heap.entities[j])+0x998,ptr(heap.entities[j+2]));
            wr<uint64_t>(ptr(heap.entities[j+2])+0x6d8,scenario%4?ptr(heap.entities[j+4]):0);
            wr<uint64_t>(ptr(heap.entities[j+4])+0x20,ptr(heap.models[j]));wr<uint32_t>(ptr(heap.models[j])+0x18,scenario%3?uint32_t(scenario):0x3329757e);
            constexpr uint16_t codes[]={0,3,6,0x23,0xffff};
            wr<uint16_t>(record+0x9c+j*2,codes[(scenario+j)%std::size(codes)]);
        }
    } else if(currentRoot==0x20e8370||currentRoot==0x20e84a0||currentRoot==0x20e84f0) {
        std::mt19937 random(scenario^currentRoot);const auto source=ptr(heap.components[0]),config=ptr(heap.contactPacket);
        for(unsigned off=0;off<0xd0;off+=4)wr<uint32_t>(config+off,random());
        wr<uint64_t>(config+0x50,scenario%5?ptr(heap.models[0]):0);
        wr<uint16_t>(ptr(heap.models[0])+8,uint16_t(scenario%3?scenario:0xffff));
        const auto retained=ptr(heap.components[2])+scenario%4;
        wr<uint64_t>(config+0x68,scenario%3?retained:0);
        wr<uint32_t>(retained+0x50,scenario%7?scenario:0xffffffff);
        wr<uint16_t>(source+8,uint16_t(scenario%7?scenario:0xffff));
        for(unsigned off=0;off<0xc000;off+=4)wr<uint32_t>(base+0x4f33f20+off,random());
        constexpr uint32_t counts[]={0,1,254,255,256};wr<uint32_t>(base+0x4f3ff20,counts[scenario%std::size(counts)]);
        wr<uint32_t>(base+0x4f2eb00,scenario%3?0:uint32_t(scenario%7));
        wr<uint64_t>(base+0x3fa3180,ptr(heap.materialManager));
        constexpr uint32_t ids[]={0,0xffffffff,0xfffffffe,1,2,7,0x7fffffff};
        input.g[1]=source;input.g[2]=ids[scenario%std::size(ids)];input.g[8]=scenario%4?config:0;
        if(currentRoot==0x20e84a0) {
            // Native20e84af LEA selects embedded3fa0400; +40=0 takes the optional-lock return.
            const auto metadata=base+0x3fa0400,chunks=ptr(heap.materialManager),buckets=ptr(heap.contactMaterials);
            std::memset(reinterpret_cast<void*>(metadata),0,0x78);
            wr<uint64_t>(metadata,chunks);wr<uint16_t>(metadata+8,uint16_t(scenario%4));
            const bool bucketed=(scenario/4)%2;wr<uint8_t>(metadata+0x74,uint8_t(bucketed));
            std::array<uint32_t,7> keys={0,1,2,7,0x7fffffff,0xfffffffe,0xffffffff};
            if(bucketed)std::sort(keys.begin(),keys.end(),[](uint32_t a,uint32_t b) {
                return uint8_t(a)!=uint8_t(b)?uint8_t(a)<uint8_t(b):a<b;
            });
            for(unsigned bucket=0;bucket<256;++bucket) {
                unsigned first=0,count=0;
                for(unsigned index=0;index<keys.size();++index)if(uint8_t(keys[index])==bucket) {if(!count)first=index;++count;}
                wr<uint32_t>(buckets+bucket*8,first);wr<uint32_t>(buckets+bucket*8+4,count);
            }
            constexpr uint32_t offsets[]={0,1,2,7,0xffffff,0x1000000,0x7fffffff,0xfffffffe};
            for(unsigned chunk=0;chunk<3;++chunk) {
                const auto record=chunks+chunk*0x78,indexTable=ptr(heap.models[28+chunk]);
                for(unsigned off=0;off<0x78;off+=4)wr<uint32_t>(record+off,random());
                const uint32_t count=(scenario/8+chunk)%5==0?0:(scenario/8+chunk)%5==1?0xffffffff:uint32_t(keys.size());
                wr<uint32_t>(record+0x1c,count);wr<uint64_t>(record+0x20,indexTable);wr<uint64_t>(record+0x28,buckets);
                wr<uint8_t>(record+0x71,uint8_t((scenario/40+chunk)%3?0xff:0));
                for(unsigned index=0;index<keys.size();++index) {
                    wr<uint32_t>(indexTable+index*8,offsets[(scenario/13+index+chunk)%std::size(offsets)]);
                    wr<uint32_t>(indexTable+index*8+4,keys[index]);
                }
            }
        }
        if(currentRoot==0x20e8370) {
            input.g[2]=scenario%5?uint32_t(random()):0xe38fcf16;
            input.g[8]=scenario%11?ptr(heap.contactHeader):rootRsp+0x28;
            wr<uint64_t>(input.g[8],random());input.g[9]=scenario%4?config:0;
        }
    } else if(currentRoot==0x1dc2ff0) {
        std::mt19937 random(scenario^currentRoot);const auto source=ptr(heap.components[0]),owner=ptr(heap.entities[0]);
        for(unsigned off=0;off<0x100;off+=4)wr<uint32_t>(source+off,random());
        constexpr uint32_t clocks[]={0,1,999,1000,1001,0x7fffffff,0xfffffffe,0xffffffff};
        wr<uint32_t>(base+0x3fa02a0,clocks[scenario%std::size(clocks)]);
        setupMotionSource(source,owner,0,scenario/3,random);
        for(unsigned lane=0;lane<4;++lane)wr<uint32_t>(ptr(heap.contactVelocity)+lane*4,random());
        setupMotionQueue(random);
        input.g[1]=source;input.g[2]=owner;input.g[8]=ptr(heap.contactVelocity);
    } else if(currentRoot==0x1dc2d40) {
        std::mt19937 random(scenario^currentRoot);const auto receiver=ptr(heap.manager),body=ptr(heap.entities[0]);
        for(unsigned off=0;off<0x1e20;off+=4)wr<uint32_t>(receiver+off,random());
        const auto index=scenario%32;for(auto& generation:heap.generations)generation=uint16_t(random());
        const uint32_t handle=index|(uint32_t(heap.generations[index])<<16);
        wr<uint16_t>(body+0x18,uint16_t(index));wr<uint64_t>(base+0x4ef0468,ptr(heap.level));wr<uint64_t>(ptr(heap.level)+0x58,ptr(heap.generations));
        for(unsigned lane=0;lane<4;++lane)wr<uint32_t>(body+0x50+lane*4,random());
        for(unsigned slot=0;slot<10;++slot) {
            const auto row=receiver+0x50+slot*24;
            wr<uint64_t>(row,scenario%13==0||((scenario/13+slot)%3)?ptr(heap.entities[1+slot]):0);
            wr<uint32_t>(row+8,scenario%12==slot?handle:handle^uint32_t(1+slot));
            wr<uint32_t>(row+0x10,uint32_t(random()));wr<uint16_t>(row+0x14,uint16_t(random()));
        }
        constexpr uint32_t count[]={0,8,9,10,0xffffffff};wr<uint32_t>(receiver+0x1e10,count[scenario%std::size(count)]);
        constexpr uint32_t values[]={0,0x80000000,1,0x80000001,0x00800000,0x80800000,0x3f800000,0xbf800000,0x7f800000,0xff800000,0x7fc00000,0x7fa12345};
        input.g[1]=receiver;input.g[2]=scenario%11?ptr(heap.entities[16]):0;input.g[9]=body;
        input.x[2]=simd::move_ss(input.x[2],simd::set_ss(std::bit_cast<float>(values[scenario%std::size(values)])));
        wr<uint8_t>(base+0x49f09b7,uint8_t((scenario/7)%2));wr<float>(base+0x2943efc,float(int(scenario%5)-2));
        wr<uint32_t>(base+0x2e97268,scenario*0x40000013u);
    } else if(currentRoot==0x1dbdec0) {
        std::mt19937 random(scenario^currentRoot);auto record=ptr(heap.manager)+0x80;
        for(unsigned byte=0;byte<0xb0;byte+=4)wr<uint32_t>(record+byte,random());
        const unsigned side=scenario%2;input.g[1]=ptr(heap.manager);input.g[2]=record;input.g[8]=side;
        input.g[9]=ptr(heap.materialResponseOutputs[0]);
        wr<uint64_t>(input.g[4]+0x28,ptr(heap.materialResponseOutputs[1]));wr<uint64_t>(input.g[4]+0x30,ptr(heap.materialResponseOutputs[2]));
        for(auto& output:heap.materialResponseOutputs)output=uint32_t(random());
        constexpr uint32_t values[]={0,0x80000000,1,0x80000001,0x00800000,0x80800000,0x3f800000,0xbf800000,0x7f800000,0xff800000,0x7fc00000,0x7fa12345,0x41200000,0x3e800000};
        for(unsigned j=0;j<2;++j) {
            auto owner=ptr(heap.entities[j]),material=ptr(heap.models[j+20]);
            // The original immediately dereferences the opposite owner; that caller contract is mandatory.
            wr<uint64_t>(record+0x20+j*8,(j!=side||scenario%7)?owner:0);
            wr<uint8_t>(owner+0x28,uint8_t((scenario/2+j)%12));wr<uint8_t>(owner+0x188,uint8_t((scenario/5+j)%2));
            wr<uint8_t>(owner+0x1090,uint8_t((scenario+j)%4));wr<uint8_t>(owner+0xc0,uint8_t((scenario+j)%2?0x80:0));
            wr<uint64_t>(owner+0x998,ptr(heap.entities[j+2]));wr<uint32_t>(ptr(heap.models[j])+0x180,uint32_t(scenario+j));
            wr<uint64_t>(record+0x80+j*8,(scenario+j)%5?material:0);wr<uint32_t>(material+4,uint32_t((scenario+j)%4)<<16);
            for(unsigned off=0x58;off<0x60;off+=4)wr<uint32_t>(material+off,values[(scenario+j+off)%std::size(values)]);
            wr<uint32_t>(material+0x9c,uint32_t(scenario+j));wr<uint32_t>(material+0xa0,uint32_t(scenario+j+1));
            wr<uint32_t>(record+0x58+j*4,values[(scenario+j)%std::size(values)]);
        }
        wr<uint8_t>(record+0xa6,uint8_t(scenario));
        wr<uint8_t>(base+0x2943e34,uint8_t((scenario/9)%2));wr<float>(base+0x47125d8,scenario%3?0.5f:0);
    } else if(currentRoot==0x1dc3bc0||currentRoot==0x1dc3c10) {
        std::mt19937 random(scenario^currentRoot);auto record=ptr(heap.manager)+0x80;
        for(unsigned byte=0;byte<0xb0;byte+=4)wr<uint32_t>(record+byte,random());
        input.g[2]=record;
        constexpr uint32_t edges[]={0,0x80000000,1,0x80000001,0x00800000,0x80800000,0x3f800000,0xbf800000,0x7f800000,0xff800000,0x7fc00000,0x7fa12345};
        const uint32_t threshold=scenario%19<std::size(edges)?edges[scenario%19]:uint32_t(random());
        input.x[2]=simd::move_ss(input.x[2],simd::set_ss(std::bit_cast<float>(threshold)));
        for(unsigned side=0;side<2;++side) {
            auto owner=ptr(heap.entities[side]),material=ptr(heap.models[side]);
            wr<uint64_t>(record+0x20+side*8,(scenario+side)%7?owner:0);
            wr<uint8_t>(owner+0x28,uint8_t((scenario/3+side)%12));
            wr<uint64_t>(record+0x80+side*8,(scenario+side)%5?material:0);
            const auto value=scenario%3==0?threshold:scenario%19<std::size(edges)?edges[(scenario+side+1)%std::size(edges)]:random();
            wr<uint32_t>(material+(currentRoot==0x1dc3bc0?0x60:0x6c),value);
        }
    } else if(currentRoot==0xa31cf0||currentRoot==0x97e250) {
        std::mt19937 random(scenario^currentRoot);auto source=ptr(heap.entities[0]);
        for(unsigned byte=0;byte<0x500;byte+=4)wr<uint32_t>(source+byte,random());
        input.g[1]=source;
        constexpr uint32_t clocks[]={0,1,999,1000,1001,0x7fffffff,0xfffffffe,0xffffffff};
        const auto clock=scenario%13<std::size(clocks)?clocks[scenario%13]:scenario*0x40000013u;
        wr<uint32_t>(base+0x2e97268,clock);wr<uint32_t>(base+0x3fa02a0,clock);
        constexpr uint32_t ages[]={0,999,1000,1001,0xffffffff};
        wr<uint32_t>(source+0x4e8,clock-ages[scenario%std::size(ages)]);
    } else if(currentRoot==0x1dbbff0) {
        std::mt19937 random(scenario^currentRoot);auto manager=ptr(heap.manager);
        input.g[1]=manager;
        for(unsigned byte=0;byte<0x10a10;byte+=4)wr<uint32_t>(manager+byte,random());
        // Native327 supplies this retained authored curve to the canonical ambient evaluator.
        const auto curve=manager+0x107d0,knots=ptr(heap.contactCurveKnots);
        wr<uint64_t>(curve,scenario%5?knots:0);wr<uint32_t>(knots+0x10,2+scenario%14);
        for(unsigned k=0;k<16;++k) {wr<float>(knots+0x14+k*8,float(k)/4);wr<float>(knots+0x18+k*8,float(1+(scenario+k)%9)/4);}
        for(unsigned offset=8;offset<0x20;offset+=4)wr<float>(curve+offset,float(1+(scenario+offset)%9)/4);
        wr<float>(curve+0x20,-0.5f);wr<float>(curve+0x24,1.5f);
        wr<uint8_t>(curve+0x28,uint8_t(scenario%16));wr<uint8_t>(curve+0x29,uint8_t((scenario>>4)&1));wr<uint8_t>(curve+0x2a,uint8_t((scenario>>5)&1));
        wr<float>(ptr(heap.models[31])+0x28,float(1+scenario%7));wr<float>(ptr(heap.models[31])+0x2c,float(1+scenario%9));
        for(unsigned word=0;word<10;++word)wr<uint32_t>(manager+0x50+word*4,word?0:0xffff);
        wr<uint16_t>(manager+0xcec0,16);
        for(unsigned slot=0;slot<300;++slot)wr<uint16_t>(manager+0xcec2+slot*2,uint16_t(slot+1));
        for(unsigned slot=0;slot<16;++slot)for(unsigned field=0;field<4;++field)
            wr<uint64_t>(manager+0x80+slot*0xb0+0x30+field*8,(scenario+slot+field)%5==0?ptr(heap.components[field]):0);
        wr<uint32_t>(manager+0xd764,scenario%4?0xff:0);wr<uint32_t>(manager+0xd11c,scenario%5?0xff:0);
        wr<uint16_t>(manager+0xdd68,8);wr<uint16_t>(manager+0xd720,8);
        for(unsigned slot=0;slot<32;++slot) {wr<uint16_t>(manager+0xdd6a+slot*2,uint16_t(slot+1));wr<uint16_t>(manager+0xd722+slot*2,uint16_t(slot+1));}
        heap.vtable[0x388/8]=base+0x6280;heap.sourceVtable[1]=base+0x62a0;
        auto source=ptr(heap.components[30]);wr<uint64_t>(source,ptr(heap.sourceVtable));wr<uint16_t>(source+0x62,uint16_t(scenario%3));wr<uint8_t>(source+0x80,uint8_t(scenario%4));
        wr<uint64_t>(base+0x4f1c920,ptr(heap.reactionSourceTable));wr<uint32_t>(base+0x4f1c8fc,0x40);
        for(unsigned group=0;group<3;++group)wr<uint64_t>(ptr(heap.reactionSourceTable[group])+0x83c0,ptr(heap.reactionParameters[group]));
        wr<uint64_t>(base+0x434a958,ptr(heap.contactHeader));wr<uint64_t>(ptr(heap.contactHeader)+8,scenario%3?ptr(heap.entities[31]):0);
        constexpr uint32_t edges[]={0,0x80000000,1,0x00800000,0x3f800000,0x41200000,0x7f800000,0xff800000,0x7fc00000};
        for(unsigned lane=0;lane<4;++lane)heap.contactVelocity[lane]=std::bit_cast<float>(edges[(scenario+lane)%std::size(edges)]);
        for(unsigned slot=0;slot<8;++slot) {
            auto model=manager+0xd768+slot*0x30,owner=manager+0xd120+slot*0x30,actor=ptr(heap.entities[slot]);
            wr<uint64_t>(actor,ptr(heap.vtable));wr<uint64_t>(actor+0x20,ptr(heap.models[slot]));wr<uint8_t>(actor+0x28,uint8_t(2+(scenario+slot)%6));
            wr<uint64_t>(model,(scenario+slot)%3?source:0);wr<uint64_t>(model+8,(scenario+slot)%5?actor:0);
            wr<uint32_t>(model+0x10,rd<uint32_t>(base+0x3fa02a0)-slot);wr<uint32_t>(model+0x14,rd<uint32_t>(base+0x3fa02a0)-scenario%13);
            wr<float>(model+0x1c,float(1+(scenario+slot)%4)/16);wr<float>(model+0x20,float((scenario+slot)%7)/4);
            wr<uint32_t>(model+0x24,uint32_t((scenario+slot)%13));wr<uint8_t>(model+0x28,uint8_t((scenario+slot)%8));
            wr<uint64_t>(owner+0x10,(scenario+slot)%5?actor:0);wr<uint32_t>(owner+0x18,rd<uint32_t>(base+0x3fa02a0)-scenario*0x40000013u);
            wr<uint8_t>(owner+0x22,uint8_t(scenario%2));wr<float>(owner+0x1c,float(scenario%7));
        }
    } else if(currentRoot==0x1dbfa30) {
        std::mt19937 rng(scenario^currentRoot);auto manager=ptr(heap.manager),record=manager+0x80;
        for(unsigned k=0;k<0xb0;k+=4)wr<uint32_t>(record+k,rng());
        input.g[1]=manager;input.g[2]=record;input.g[8]=(input.g[8]&~0xffull)|(scenario%2);
        wr<uint32_t>(base+0x2943de4,scenario%7);wr<uint8_t>(base+0x49aedf0,uint8_t(scenario%2));
        wr<uint8_t>(base+0x2943df8,uint8_t(scenario%2));wr<uint64_t>(base+0x49aef08,0);
        wr<float>(base+0x2943df0,0.25f);wr<float>(base+0x49aedf4,float(int(scenario%5)-2));
        wr<float>(base+0x2943e10,0.25f);wr<float>(base+0x2943e14,0.1f);
        wr<uint8_t>(record+0xa5,uint8_t(scenario));wr<float>(record+0x68,scenario%5?0.0f:-0.5f);
        constexpr uint8_t types[]={2,3,4,5,6,8};
        wr<uint32_t>(manager+0xd11c,scenario%3?3:0);
        for(unsigned j=0;j<2;++j) {
            auto owner=ptr(heap.entities[j]),material=ptr(heap.models[j+20]),receiver=ptr(heap.entities[j+8]),child=ptr(heap.components[j]);
            wr<uint64_t>(record+0x20+j*8,(scenario+j)%7?owner:0);
            // Native reaction dereferences the selected owner when a material exists.
            wr<uint64_t>(record+0x80+j*8,(scenario+j)%5&&(scenario+j)%7?material:0);
            wr<uint8_t>(owner+0x28,types[(scenario/3+j)%std::size(types)]);
            wr<uint8_t>(owner+0x2e,uint8_t(scenario));wr<uint8_t>(owner+0x2f8,uint8_t(scenario>>1));
            wr<uint8_t>(owner+0x574,scenario%2?1:7);wr<uint8_t>(owner+0x1090,uint8_t(scenario));
            wr<uint32_t>(owner+0x1098,scenario%3?0x70000:0);
            wr<uint64_t>(owner+0x320,scenario%5?child:0);wr<uint8_t>(child+0xcf,uint8_t(scenario%2));
            wr<uint32_t>(child+0xb4,rd<uint32_t>(base+0x2e97268)-scenario%11);
            wr<uint64_t>(owner+0x998,scenario%4?receiver:0);wr<float>(receiver+0x7b0,float(scenario%7));
            wr<uint64_t>(owner+0xdd8,scenario%3?ptr(heap.components[31]):0);
            wr<uint8_t>(ptr(heap.components[31])+0x188,uint8_t(scenario));
            wr<uint64_t>(owner+0x30,scenario%3?rd<uint64_t>(owner+0x1430):0);wr<uint8_t>(owner+0x188,uint8_t(scenario));
            wr<uint64_t>(record+0x70+j*8,rng()%256);wr<uint16_t>(record+0x9c+j*2,uint16_t(rng()));
            wr<float>(record+0x50+j*4,float(scenario%19)/4.0f);
            for(unsigned k=0;k<0x600;k+=4)wr<uint32_t>(material+k,rng());
            wr<uint32_t>(material+4,scenario%4==0?1:0x4000);wr<float>(material+0x4c,float(scenario%7)/4.0f);
            wr<float>(material+0x50,float(scenario%5));wr<uint16_t>(material+0x54,uint16_t(scenario%80+1));
            wr<uint32_t>(material+0xf8,scenario%3);wr<uint32_t>(material+0xfc,scenario%4+1);wr<float>(material+0x100,-0.25f);
            wr<uint64_t>(manager+0xd120+j*0x30+0x10,owner);
        }
        // Native1dc01b9/e2 uses material0 directly for flag2/4 overrides.
        if(!rd<uint64_t>(record+0x80))wr<uint8_t>(record+0xa5,rd<uint8_t>(record+0xa5)&~6);
    } else if(currentRoot==0x1dc1d10) {
        std::mt19937 rng(scenario^currentRoot);auto source=ptr(heap.components[31]);
        for(unsigned k=0;k<0x200;k+=4)wr<uint32_t>(source+k,rng());
        for(unsigned k=0;k<0x600;k+=4)wr<uint32_t>(ptr(heap.models[30])+k,rng());
        input.g[1]=source;input.g[2]=(uint64_t(rng())<<32)|uint32_t(rng());
        if(scenario%3==0)wr<uint32_t>(source+0xf4,uint32_t(input.g[2]));
    } else if(currentRoot==0x1dbc870) {
        std::mt19937 rng(scenario^currentRoot);auto owner=ptr(heap.entities[0]),child=ptr(heap.components[0]);
        for(unsigned k=0;k<0x200;k+=4)wr<uint32_t>(ptr(heap.components[31])+k,rng());
        for(unsigned k=0;k<0x100;k+=4)wr<uint32_t>(ptr(heap.manifolds[0])+k,rng());
        for(unsigned k=0;k<0x600;k+=4)wr<uint32_t>(ptr(heap.models[30])+k,rng());
        heap.sourceVtable[0xc8/8]=base+0x6260;
        wr<uint64_t>(owner+0x998,child);wr<uint64_t>(child,ptr(heap.sourceVtable));
        wr<uint64_t>(owner+0x880,ptr(heap.sourceVtable));wr<uint8_t>(owner+0x28,uint8_t(scenario%12));
        input.g[1]=ptr(heap.manager);input.g[2]=ptr(heap.manifolds[0]);input.g[8]=scenario%13?owner:0;
        input.g[9]=(uint64_t(rng())<<32)|uint32_t((rng()&~0x1f0000u)|((scenario%32)<<16));
    } else if(currentRoot==0x1dbe4f0) {
        std::mt19937 rng(scenario^currentRoot);auto record=ptr(heap.manager)+0x80;
        for(unsigned k=0;k<0xb0;k+=4)wr<uint32_t>(record+k,rng());
        input.g[1]=ptr(heap.manager);input.g[2]=record;
        for(unsigned j=0;j<2;++j) {
            auto owner=ptr(heap.entities[j]);wr<uint64_t>(record+0x20+j*8,(scenario+j)%7?owner:0);
            wr<uint8_t>(owner+0x28,uint8_t(2+(scenario+j)%6));wr<uint8_t>(owner+0x1090,uint8_t(rng()));
            wr<uint64_t>(record+0x70+j*8,rng()%256);
        }
    } else if(currentRoot==0x966a80) {
        std::mt19937 rng(scenario^currentRoot);
        input.g[1]=scenario%7?ptr(heap.entities[0]):0;
        input.g[2]=rng();input.g[8]=rng();input.g[9]=rng();
        wr<uint8_t>(input.g[4]+0x28,uint8_t(rng()));wr<uint8_t>(input.g[4]+0x30,uint8_t(rng()));
    } else if(currentRoot==0x1dbe8f0) {
        std::mt19937 rng(scenario^currentRoot);auto record=ptr(heap.manager)+0x80;
        const unsigned side=scenario%2;auto resource=ptr(heap.models[side]);
        input.g[1]=ptr(heap.manager);input.g[2]=record;input.g[8]=(input.g[8]&0xffffffff00000000ull)|side;input.g[9]=ptr(heap.contactVelocity);
        const auto output=scenario%5?ptr(heap.contactVelocity)+4:input.g[9];
        wr<uint64_t>(input.g[4]+0x28,output);wr<uint8_t>(input.g[4]+0x30,uint8_t(scenario&1));
        wr<uint64_t>(record+0x80+side*8,scenario%7?resource:0);
        wr<float>(record+0x50+side*4,float(int(rng()%100)-20)/8.0f);
        wr<uint32_t>(resource+4,uint32_t(scenario%4)<<16);wr<uint16_t>(resource+0x54,uint16_t(rng()));
        wr<float>(resource+0x4c,float(int(rng()%100)-20)/16.0f);
        constexpr uint32_t divisors[]={0,0x80000000,0x3f800000,0xbf800000,0x7f800000,0x7fc00000,1};
        wr<uint32_t>(resource+0x50,scenario%11<std::size(divisors)?divisors[scenario%11]:uint32_t(rng()));
        wr<uint32_t>(resource+0x94,rng());wr<uint32_t>(resource+0x98,rng());
        for(auto& v:heap.contactVelocity)v=std::bit_cast<float>(uint32_t(rng()));
    } else if(currentRoot==0x97f9f0) {
        std::mt19937 rng(scenario^currentRoot);auto owner=ptr(heap.entities[0]);
        const auto component=scenario%3?ptr(heap.entities[1]):owner;
        input.g[1]=owner;wr<uint64_t>(owner+0x558,scenario%7?component:0);
        wr<uint8_t>(component+0x188,uint8_t(rng()));
    } else if(currentRoot==0x1dc33a0) {
        std::mt19937 rng(scenario^currentRoot);auto record=ptr(heap.manager)+0x80;
        for(unsigned k=0;k<0xb0;k+=4)wr<uint32_t>(record+k,rng());
        input.g[1]=ptr(heap.manager);input.g[2]=record;input.g[8]=ptr(heap.contactPacket);
        input.x[3]=simd::set_ss(scenario%13?float(int(rng()%200)-100)/16.0f:std::bit_cast<float>(uint32_t(rng())));
        wr<float>(input.g[4]+0x28,float(int(rng()%100)-50)/16.0f);
        wr<float>(input.g[4]+0x30,float(int(rng()%100)-50)/16.0f);wr<uint8_t>(input.g[4]+0x38,uint8_t(scenario%2));
        wr<uint8_t>(record+0xa4,uint8_t(scenario%4));
        setupRecordModels();
        for(unsigned j=0;j<2;++j) {
            auto owner=ptr(heap.entities[j]),model=ptr(heap.models[j]),body=ptr(heap.bodies[j]);
            // The original1dc3840 dereferences each owner before its late null test.
            wr<uint64_t>(record+0x20+j*8,owner);wr<uint8_t>(owner+0x28,uint8_t(2+(scenario+j)%6));
            wr<uint64_t>(owner+0x30,(scenario+j)%5?body:0);wr<uint64_t>(body,ptr(heap.vtable));
            wr<uint64_t>(owner+0x1298,ptr(heap.instances[j]));wr<uint8_t>(ptr(heap.instances[j])+0xc,uint8_t((scenario/6+j)%6));
            wr<uint32_t>(owner+0x1098,scenario%3?0x70000:0);wr<float>(owner+0x280,float(int(scenario%9)-4));
            wr<uint32_t>(owner+0x2f8,uint32_t((scenario+j)%2)<<24);
            wr<uint8_t>(model+0x9d,uint8_t(scenario%5?5:0));wr<uint32_t>(model+0x340,(scenario/6+j)%17);
            wr<uint32_t>(model+0x4e4,scenario%4?0:scenario);wr<uint32_t>(model+0x18,recordModelHashes[(scenario/6+j)%std::size(recordModelHashes)]);
            // Native compares both retained material refs before the second side is refreshed.
            wr<uint64_t>(record+0x80+j*8,(scenario+j)%5?ptr(heap.models[j+2]):0);
            wr<uint16_t>(record+0x9c+j*2,uint16_t((scenario+j)%16));
            wr<uint64_t>(ptr(heap.contactPacket)+0x80+j*8,(scenario+j)%256);
            for(unsigned k=0x50+j*4;k<=0x60+j*4;k+=8)wr<float>(record+k,float(int(rng()%100)-50)/16.0f);
        }
    } else if(currentRoot==0x1dbce10) {
        constexpr uint32_t indices[]={0,1,3,7,8,UINT32_MAX};
        input.g[1]=scenario%11?ptr(heap.physicsModels[scenario%2]):0;
        input.g[2]=indices[(scenario/2)%std::size(indices)];
        // Only the native BL low byte controls fallback; retain independent high bits.
        input.g[8]=(input.g[8]&~0xffull)|(scenario%2);
    } else if(currentRoot==0x1dbddb0) {
        input.g[1]=ptr(heap.manager);input.g[2]=scenario%13?ptr(heap.entities[scenario%32]):0;
        auto owner=ptr(heap.entities[scenario%32]);
        wr<uint8_t>(owner+0x28,uint8_t(2+scenario%6));
        wr<uint64_t>(owner+0x20,scenario%7?ptr(heap.models[scenario%2]):0);
    } else if(currentRoot==0x98c610) {
        std::mt19937 rng(scenario^currentRoot);auto owner=ptr(heap.entities[scenario%32]);
        const auto child=scenario%9?ptr(heap.entities[(scenario+1)%32]):owner;
        input.g[1]=owner;wr<uint64_t>(owner+0x6d8,scenario%7?child:0);
        wr<uint64_t>(child+0x20,ptr(heap.models[scenario%32]));
        wr<uint32_t>(ptr(heap.models[scenario%32])+0x18,scenario%3?rng():UINT32_MAX);
    } else if(currentRoot==0x1dc3c60) {
        std::mt19937 rng(scenario^currentRoot);auto record=ptr(heap.manager)+0x80;
        for(unsigned j=0;j<0xb0;j+=4)wr<uint32_t>(record+j,rng());
        input.g[1]=record;
        for(unsigned j=0;j<2;++j)wr<uint64_t>(record+0x20+j*8,(scenario+j)%4?ptr(heap.entities[j]):0);
    } else if(currentRoot==0x1dbed40||currentRoot==0x1dbedb0) {
        std::mt19937 rng(scenario^currentRoot);auto manager=ptr(heap.manager);
        uint32_t busy=scenario%5?uint32_t(rng()):UINT32_MAX;if(scenario%7==0)busy=0;
        wr<uint32_t>(manager+0xd764,busy);std::vector<unsigned> free;
        for(unsigned j=0;j<32;++j) {
            auto slot=manager+0xd768+j*0x30;
            for(unsigned k=0;k<0x30;k+=4)wr<uint32_t>(slot+k,rng());
            wr<uint64_t>(slot,((scenario+j)%3)?ptr(heap.models[j]):0);
            wr<uint64_t>(slot+8,ptr(heap.entities[j]));
            if(!(busy&(1u<<j)))free.push_back(j);
        }
        wr<uint16_t>(manager+0xdd68,uint16_t(free.empty()?32:free.front()));
        for(unsigned j=0;j<free.size();++j)wr<uint16_t>(manager+0xdd6a+free[j]*2,uint16_t(j+1==free.size()?32:free[j+1]));
        input.g[1]=manager;input.g[2]=scenario%2?ptr(heap.entities[scenario%32]):ptr(heap.components[scenario%32]);
        if(currentRoot==0x1dbed40) {
            const auto owner=ptr(heap.entities[scenario%32]);input.g[2]=scenario%13?owner:0;
            wr<uint64_t>(owner+0x20,scenario%7?ptr(heap.models[scenario%2]):0);
        }
    } else if(currentRoot==0x1db9580) {
        std::mt19937 rng(scenario^currentRoot);auto manager=ptr(heap.manager),materials=ptr(heap.materialManager);
        input.g[1]=manager;
        for(unsigned k=0;k<heap.manager.size();k+=4)wr<uint32_t>(manager+k,rng());
        wr<uint64_t>(materials,ptr(heap.vtable));
        const unsigned count=scenario%9;
        wr<uint32_t>(materials+0x18,count);wr<uint64_t>(materials+0x10,scenario%3?7:0xffff);
        for(unsigned j=0;j<8;++j) {
            wr<uint64_t>(ptr(heap.materialRows[j])+0x10,ptr(heap.models[j]));
            wr<uint32_t>(ptr(heap.materialRows[j])+0x30,(scenario+j)%4?20+j:0x40|(scenario&3));
        }
        // Native1db9847/9854 tests capacity499df1a;1db9887 writes length499df18.
        wr<uint16_t>(base+0x499df1a,uint16_t(scenario%3?8:0));
        wr<uint16_t>(base+0x499df18,uint16_t(rng()));
        wr<uint16_t>(base+0x2943c50,uint16_t(rng()));
        wr<uint64_t>(base+0x3f9fee0,scenario%4==0?UINT64_MAX:scenario%4==1?count+3:scenario%4==2?0:count/2);
        for(unsigned j=0;j<5;++j)wr<uint64_t>(base+0x2943e40+j*8,ptr(heap.models[(scenario+j)%32]));
    } else if(currentRoot==0x1dbecb0||currentRoot==0x1dbefc0) {
        auto manager=ptr(heap.manager);std::mt19937 rng(scenario^currentRoot);std::vector<unsigned> free;
        for(unsigned j=0;j<10;++j)wr<uint32_t>(manager+0x50+j*4,scenario%11==0?UINT32_MAX:scenario%9==0?0:rng());
        for(unsigned j=0;j<300;++j) {
            auto record=manager+0x80+j*0xb0;
            for(unsigned k=0;k<0xb0;k+=4)wr<uint32_t>(record+k,rng());
            wr<uint64_t>(record+0x20,ptr(heap.entities[j%32]));wr<uint64_t>(record+0x28,ptr(heap.components[(j+scenario)%32]));
            if(!(rd<uint32_t>(manager+0x50+(j/32)*4)&(1u<<(j%32))))free.push_back(j);
        }
        wr<uint16_t>(manager+0xcec0,uint16_t(free.empty()?300:free.front()));
        for(unsigned j=0;j<free.size();++j)wr<uint16_t>(manager+0xcec2+free[j]*2,uint16_t(j+1==free.size()?300:free[j+1]));
        input.g[1]=manager;
        if(currentRoot==0x1dbefc0)input.g[2]=scenario%3?ptr(heap.contactHeader):0;
        else {
            input.g[2]=scenario%5?ptr(heap.entities[scenario%32]):0;
            input.g[8]=scenario%3?ptr(heap.components[(2*scenario+(scenario&1))%32]):0;
            input.g[9]=ptr(heap.contactHeader);
        }
    } else if(currentRoot==0x1dbeee0) {
        std::mt19937 rng(scenario^currentRoot);auto manager=ptr(heap.manager);
        uint32_t busy=scenario%5?uint32_t(rng()):UINT32_MAX;
        if(scenario%7==0)busy=0;
        wr<uint32_t>(manager+0xd11c,busy);
        std::vector<unsigned> available;
        for(unsigned j=0;j<32;++j) {
            auto slot=manager+0xd120+j*0x30;
            for(unsigned k=0;k<0x30;k+=4)wr<uint32_t>(slot+k,rng());
            wr<uint64_t>(slot+0x10,ptr(heap.entities[j]));
            if(!(busy&(1u<<j)))available.push_back(j);
        }
        wr<uint16_t>(manager+0xd720,uint16_t(available.empty()?32:available.front()));
        for(unsigned j=0;j<available.size();++j)
            wr<uint16_t>(manager+0xd722+available[j]*2,uint16_t(j+1==available.size()?32:available[j+1]));
        input.g[1]=manager;
        input.g[2]=scenario%2?ptr(heap.entities[scenario%32]):ptr(heap.components[scenario%32]);
    } else if(currentRoot==0x13bf4f0) {
        wr<uint32_t>(base+0x3e31acc,scenario%4);wr<uint32_t>(base+0x2e97268,scenario);
        wr<uint32_t>(base+0x2e97270,scenario%3?scenario-1:scenario-32);
    }
}
}
extern "C" void entityServiceBody() {
    if(entityNativeServiceTarget) {
        const auto target=entityNativeServiceTarget;entityNativeServiceTarget=0;
        services.call(entityCallCpu,base+target,false);return;
    }
    const auto after=rd<uint64_t>(entityCallCpu.g[4])-base;
    if(services.explosionWave) {
        for(auto site:waveSites)if(after==site.after){services.call(entityCallCpu,base+site.target,false);return;}
        std::fprintf(stderr,"native wave callback after%llx\n",(unsigned long long)after);std::abort();
    }
    if(services.registryStartup) {
        if(after!=0xa76edf&&after!=0x20e7993)std::abort();
        services.call(entityCallCpu,base+0x18a0,false);return;
    }
    if(services.registryBanks) {
        uint32_t target=0;
        switch(after) {
        case 0xa9a9aa:case 0xa9a9ce:target=0x6700;break;
        case 0xa9a9e6:target=0x18a0;break;
        case 0xa9aa1d:target=0x12c140;break;
        default:std::fprintf(stderr,"native bank callback after%llx\n",(unsigned long long)after);std::abort();
        }
        services.call(entityCallCpu,base+target,false);return;
    }
    if(services.registryRecords) {
        uint32_t target=0;
        switch(after) {
        case 0xa9bec3:case 0xa9beca:case 0xa9bf15:target=0x12c880;break;
        case 0xa9bf0a:target=0x12c870;break;
        }
        if(target){services.call(entityCallCpu,base+target,false);return;}
    }
    if(services.registryPose) {
        uint32_t target=0;
        if(currentRoot==0x1fabc80&&entityCallCpu.g[4]==rootRsp)target=uint32_t(entityCallCpu.g[8]-base);
        else switch(after) {
        case 0x1fac1a5:target=0x6400;break;
        case 0x1fac1d1:target=0x6420;break;
        case 0x1fac1fb:target=0x6440;break;
        case 0x1fac218:target=0x6460;break;
        case 0x1fac239:target=0x6480;break;
        case 0x1fac266:target=0x64a0;break;
        case 0x1fac1c2:case 0x1fac206:target=0x6500;break;
        case 0x1fac241:target=0xa9c140;break;
        case 0x1fac273:target=0xa9be90;break;
        default:std::fprintf(stderr,"native source-pose callback after%llx\n",(unsigned long long)after);std::abort();
        }
        services.call(entityCallCpu,base+target,false);return;
    }
    if(services.registrySources) {
        uint32_t target=0;
        switch(after) {
        case 0xa838ca:case 0xa83ff6:target=0x1fabd50;break;
        case 0xa83de6:target=0x1fac130;break;
        case 0xa83e9f:target=0x1f9ce90;break;
        case 0xa83f6b:target=0x1fabc80;break;
        default:std::fprintf(stderr,"native source-list callback after%llx\n",(unsigned long long)after);std::abort();
        }
        services.call(entityCallCpu,base+target,false);return;
    }
    if(services.registryUpdate) {
        uint32_t target=0;
        switch(after) {
        case 0xa83a0a:case 0xa83a27:target=0xa83720;break;
        case 0xa83cf0:case 0xa83d15:target=0xa83d40;break;
        case 0xa83a8d:target=services.registryUpdateTargets[0];break;
        case 0xa83abb:target=services.registryUpdateTargets[1];break;
        case 0xa83b37:target=services.registryUpdateTargets[2];break;
        case 0xa83c72:target=services.registryUpdateTargets[3];break;
        default:std::fprintf(stderr,"native registry callback after%llx\n",(unsigned long long)after);std::abort();
        }
        services.call(entityCallCpu,base+target,false);return;
    }
    if(entityCallCpu.g[4]==rootRsp) {services.call(entityCallCpu,base+(currentRoot==0x13bf4f0?0x13bd360:bodyTarget(uint32_t(entityTarget-base))),false);return;}
    for(auto s:sites)if(s.after==after){services.call(entityCallCpu,base+bodyTarget(s.target),false);return;}
    std::fprintf(stderr,"native callback after%llx\n",(unsigned long long)after);std::abort();
}
uint64_t G(uint64_t r){return base+r;}uint64_t liftCode(uint64_t p){return p-base;}
[[noreturn]] void liftBadTarget(uint64_t s,uint64_t t){std::fprintf(stderr,"bad target%llx site%llx\n",(unsigned long long)t,(unsigned long long)s);std::abort();}
[[noreturn]] void liftUnreached(uint64_t r){liftBadTarget(r,r);}
// Uses ordinary call-time manager snapshots as inputs to the two complete pool leaves.
// Owner keys stay opaque: this does not replay1dc1f50 or dereference uncaptured owners.
namespace {
int contactManagerSnapshots(const char* session) {
    auto recording=ts::Recording::load(session,{"contact_response"});
    const auto calls=recording.calls("contact_response");
    if(calls.empty()) {std::fprintf(stderr,"contact manager: no paired input calls\n");return 2;}
    alignas(16) static std::array<uint8_t,0x10a10> manager{};
    alignas(16) static std::array<uint8_t,0x10000> stack{};
    rootRsp=ptr(stack)+stack.size()-0x108;
    uint16_t output{};
    uint64_t snapshots=0,lookups=0,hits=0,allocations=0,selected=0,checks=0,bad=0;
    std::mt19937_64 random(0x1dbecb01dbefc0);
    auto dump=[&](const ts::Call& call,const ts::CallRecord* phase,const char* label,size_t size)->const ts::Dump& {
        for(const auto& definition:call.hook->dumps)if(definition.label==label&&definition.phase==phase->phase)
            for(const auto& value:phase->dumps)if(value.id==definition.id) {
                if(!value.ok||value.kind!=0||value.data.size()!=size) {
                    std::fprintf(stderr,"contact manager seq%llu phase%u missing %s/%zu bytes\n",
                                 (unsigned long long)call.seq,phase->phase,label,size);std::abort();
                }
                return value;
            }
        std::fprintf(stderr,"contact manager: required dump %s absent\n",label);std::abort();
    };
    for(const auto& call:calls)for(const auto* phase:{call.pre,call.post}) {
        const auto& source=dump(call,phase,"manager",manager.size());
        const auto& teb=dump(call,phase,"teb",0x60);
        if(source.addr!=recording.image_base+0x499e3e0||call.pre_regs().rcx!=source.addr) {
            std::fprintf(stderr,"contact manager seq%llu: native input pointer mismatch\n",(unsigned long long)call.seq);return 2;
        }
        std::memcpy(manager.data(),source.data.data(),manager.size());++snapshots;
        tse::NativeTebScope thread(teb.data.data());
        LiftCpu context{};static_assert(sizeof context==384);
        std::memcpy(&context,&call.pre_regs(),sizeof context);
        auto run=[&](uint32_t root,uint64_t keyA,uint64_t keyB) {
            for(auto& byte:stack)byte=uint8_t(random());
            output=uint16_t(random());
            entityInput=context;entityInput.g[1]=ptr(manager);entityInput.g[4]=rootRsp;
            if(root==0x1dbecb0) {entityInput.g[2]=keyA;entityInput.g[8]=keyB;entityInput.g[9]=ptr(output);}
            else entityInput.g[2]=ptr(output);
            const auto before=manager;const auto stackBefore=stack;
            const auto indexBefore=output;const auto input=entityInput;const auto globalBefore=saveGlobals();
            entityTarget=base+root;entityNativeInvoke();entityOutput.g[4]-=8;
            const auto expected=manager;const auto expectedStack=stack;
            const auto indexExpected=output;const auto globalExpected=saveGlobals();
            manager=before;stack=stackBefore;output=indexBefore;restoreGlobals(globalBefore);
            // CALL writes its real return slot; both bodies use the same guest stack afterward.
            wr<uint64_t>(rootRsp,rd<uint64_t>(ptr(expectedStack)+stack.size()-0x108));
            auto actual=input;
            tse::physics::runSlicePhysics(actual,entityTarget,reinterpret_cast<uint64_t>(teb.data.data()));
            auto check=[&](bool pass,const char* what) {
                ++checks;if(!pass&&bad++<8)std::printf("contact manager seq%llu phase%u root%x %s differs\n",
                    (unsigned long long)call.seq,phase->phase,root,what);
            };
            check(manager==expected,"whole object");check(output==indexExpected,"index output");
            check(stack==expectedStack,"whole guest stack");check(saveGlobals()==globalExpected,"globals");
            for(unsigned lane=0;lane<16;++lane) {
                check(actual.g[lane]==entityOutput.g[lane],("g"+std::to_string(lane)).c_str());
                check(std::memcmp(&actual.x[lane],&entityOutput.x[lane],16)==0,("x"+std::to_string(lane)).c_str());
            }
            if(root==0x1dbecb0) {++lookups;hits+=actual.g[0]!=0;}
            else {++allocations;selected+=actual.g[0]!=0;}
            context=actual;
        };
        // Every occupied key pair comes from this actual snapshot, including null keys.
        for(unsigned slot=0;slot<300;++slot)if(rd<uint32_t>(ptr(manager)+0x50+slot/32*4)&(1u<<(slot%32))) {
            const auto record=ptr(manager)+0x80+slot*0xb0;
            const auto ownerA=rd<uint64_t>(record+0x20),ownerB=rd<uint64_t>(record+0x28);
            run(0x1dbecb0,ownerA,ownerB);run(0x1dbecb0,ownerB,ownerA);
        }
        const auto& packet=dump(call,phase,"packet",0xd0);
        run(0x1dbecb0,ts::at<uint64_t>(packet.data,0),ts::at<uint64_t>(packet.data,8));
        // Two allocations keep the first operation's actual manager writes and returned CPU.
        run(0x1dbefc0,0,0);run(0x1dbefc0,0,0);
    }
    std::printf("actual contact manager leaves: %llu paired calls/%llu snapshots/%llu lookups/%llu hits/%llu retained allocations/%llu selected/%llu wholeCPU-stack-object-global checks/%llu differences%s; no captured reaction replay\n",
        (unsigned long long)calls.size(),(unsigned long long)snapshots,(unsigned long long)lookups,
        (unsigned long long)hits,(unsigned long long)allocations,(unsigned long long)selected,
        (unsigned long long)checks,(unsigned long long)bad,bad?"":" PASS");
    return bad?1:0;
}
// Native a84250/20e7a30 use this retained registry layout, not captured replay pointers.
int contactRegistry() {
    struct alignas(16) Registry {
        std::array<uint8_t,0xd080> manager;
        std::array<std::array<uint8_t,0x83d0>,3> banks;
        std::array<std::array<std::array<uint8_t,0x200>,8>,3> nodes,records;
        std::array<uint64_t,4> references;
        std::array<uint32_t,32768> handles;
        std::array<uint8_t,0x30> owner;
    };
    static Registry state;
    alignas(16) static std::array<uint8_t,0x10000> stack{},hostStack{};
    rootRsp=ptr(stack)+stack.size()-0x108;entityServiceRsp=ptr(hostStack)+hostStack.size()-0x100;
    std::mt19937_64 random(0xa8425020e7a30);
    tse::traffic::TrafficServiceScope scope(services);services.actualRegistry=true;
    constexpr std::array<uint32_t,2> lockRoots{0x1388f0,0x138920};
    std::array<std::array<uint8_t,14>,2> savedLocks;
    for(unsigned index=0;index<lockRoots.size();++index) {
        std::memcpy(savedLocks[index].data(),reinterpret_cast<void*>(base+lockRoots[index]),14);
        patch(base+lockRoots[index],reinterpret_cast<uint64_t>(index?&entityNativeRegistryUnlock:&entityNativeRegistryLock));
    }
    uint64_t checks=0,bad=0,calls=0,slots=0,sources=0,nullOwners=0,handleReleases=0;
    uint64_t freeReturns=0,heads=0,nexts=0,priors=0,queued=0,scans=0;
    for(unsigned caseIndex=0;caseIndex<5000;++caseIndex)for(uint32_t target:{0xa84250u,0xa9c120u,0x20e7a30u}) {
        scenario=caseIndex;currentRoot=target;
        auto* bytes=reinterpret_cast<uint8_t*>(&state);
        for(size_t offset=0;offset<sizeof state;++offset)bytes[offset]=uint8_t(random());
        for(auto& byte:stack)byte=uint8_t(random());
        const auto manager=ptr(state.manager),owner=ptr(state.owner);
        const auto slot=uint16_t(caseIndex%128),next=uint16_t((slot+1)%128),prior=uint16_t((slot+127)%128);
        const bool hasNext=caseIndex%3!=0,hasPrior=caseIndex%5!=0,head=caseIndex%7!=0;
        const auto row=manager+0x2000+slot*16;
        wr<uint64_t>(row,owner);wr<uint16_t>(row+8,hasNext?next:0xffff);wr<uint16_t>(row+0xa,hasPrior?prior:0xffff);
        const unsigned chainLength=(caseIndex/3)%9;
        wr<uint16_t>(row+0xc,chainLength?0:0xffff);
        wr<uint16_t>(manager+0xd014,caseIndex%3?uint16_t(caseIndex%8):0xffff);
        wr<uint16_t>(manager+0xd070,head?slot:uint16_t((slot+3)%128));
        constexpr uint16_t freeCounts[]={0,1,127,2048};const auto freeCount=freeCounts[caseIndex%4];
        wr<uint16_t>(manager+0xd072,freeCount);
        wr<uint64_t>(base+0x4f1c920,ptr(state.banks));
        wr<uint32_t>(base+0x4f1c8f8,0x200);wr<uint32_t>(base+0x4f1c8fc,0x200);
        wr<uint64_t>(base+0x4f33f10,ptr(state.handles));wr<uint64_t>(base+0x3fa3278,manager);
        for(unsigned bank=0;bank<3;++bank) {
            wr<uint64_t>(ptr(state.banks[bank])+0x83b8,ptr(state.nodes[bank]));
            wr<uint64_t>(ptr(state.banks[bank])+0x83c0,ptr(state.records[bank]));
            for(unsigned index=0;index<8;++index) {
                const auto node=ptr(state.nodes[bank][index]);
                wr<uint8_t>(node+0x62,uint8_t((bank+index)%3));wr<uint8_t>(node+0x80,uint8_t((caseIndex+index)%8));
                wr<uint64_t>(node+0x28,(caseIndex+index)%3?ptr(state.references[(caseIndex+index)%4]):0);
            }
        }
        for(unsigned index=0;index<8;++index) {
            wr<uint16_t>(manager+index*4,index+1<chainLength?uint16_t(index+1):0xffff);
            wr<uint8_t>(manager+index*4+2,uint8_t(index%3));wr<uint8_t>(manager+index*4+3,uint8_t(index));
        }
        const bool registered=target!=0x20e7a30||caseIndex%3!=0;
        const bool handled=caseIndex%4!=0;
        wr<uint16_t>(owner+8,registered?slot:0xffff);wr<uint16_t>(owner+0xa,handled?uint16_t(caseIndex%32768):0xffff);
        constexpr uint32_t capacities[]={0,1,127,128};const auto oldCount=capacities[caseIndex%4];
        wr<uint32_t>(base+0x4f40330,oldCount);
        constexpr uint32_t sourceCounts[]={0,1,255,256};const auto sourceCount=sourceCounts[(caseIndex/4)%4];
        wr<uint32_t>(base+0x4f3ff20,sourceCount);
        for(unsigned index=0;index<128;++index)wr<uint64_t>(base+0x4f3ff30+index*8,random());
        for(unsigned index=0;index<256;++index)
            wr<uint64_t>(base+0x4f33f20+index*0xc0+0xb0,(caseIndex+index)%3?ptr(state.references):owner);
        for(auto& g:entityInput.g)g=random();
        for(auto& x:entityInput.x) {
            std::array<uint64_t,2> words{random(),random()};std::memcpy(&x,words.data(),16);
        }
        entityInput.g[4]=rootRsp;
        entityInput.g[1]=target==0xa84250?manager:target==0xa9c120?
            (caseIndex%3?uint64_t(caseIndex%32768):uint64_t(caseIndex&1?0xffffffffu:0x80000000u)):owner;
        entityInput.g[2]=target==0xa84250&&caseIndex%11==0?0:owner;
        registryLockAddress=manager+0xd020;
        const bool removeSlot=(target==0xa84250&&entityInput.g[2])||(target==0x20e7a30&&registered);
        const bool removeHandle=target==0xa9c120?int32_t(uint32_t(entityInput.g[1]))>=0:target==0x20e7a30&&handled;
        const auto handleIndex=target==0xa9c120?uint32_t(entityInput.g[1]):caseIndex%32768;
        const auto input=entityInput;const auto before=state;const auto beforeStack=stack;const auto beforeGlobals=saveGlobals();
        std::array<uint8_t,sizeof gd::g_tls_block> beforeTls{};std::memcpy(beforeTls.data(),gd::g_tls_block,beforeTls.size());
        events.clear();entityTarget=base+target;entityNativeInvoke();entityOutput.g[4]-=8;
        const auto expected=state;const auto expectedStack=stack;const auto expectedGlobals=saveGlobals();const auto expectedEvents=events;
        std::array<uint8_t,sizeof gd::g_tls_block> expectedTls{};std::memcpy(expectedTls.data(),gd::g_tls_block,expectedTls.size());
        state=before;stack=beforeStack;restoreGlobals(beforeGlobals);std::memcpy(gd::g_tls_block,beforeTls.data(),beforeTls.size());
        wr<uint64_t>(rootRsp,rd<uint64_t>(ptr(expectedStack)+stack.size()-0x108));
        auto actual=input;events.clear();tse::traffic::WorldEntityHelper(actual,base+target);
        auto check=[&](bool pass,const char* what) {
            ++checks;if(!pass&&bad++<8)std::printf("registry case%u root%x %s differs\n",caseIndex,target,what);
        };
        check(std::memcmp(&state,&expected,sizeof state)==0,"whole retained registry/pools/handles/padding");
        check(stack==expectedStack,"whole guest stack");check(saveGlobals()==expectedGlobals,"whole globals");
        check(events==expectedEvents,"fullCPU lock order");
        check(std::memcmp(gd::g_tls_block,expectedTls.data(),expectedTls.size())==0,"actual TLS");
        for(unsigned r=0;r<16;++r) {
            check(actual.g[r]==entityOutput.g[r],("g"+std::to_string(r)).c_str());
            check(std::memcmp(&actual.x[r],&entityOutput.x[r],16)==0,("x"+std::to_string(r)).c_str());
        }
        check(events.size()==unsigned(target==0xa9c120?0:removeSlot||target==0xa84250?2:0),"mandatory lock pair");
        if(removeSlot) {
            check(rd<uint64_t>(row)==0&&rd<uint32_t>(row+8)==0xffffffff,"removed actual slot/links");
            check(rd<uint16_t>(manager+0xd072)==uint16_t(freeCount?freeCount-1:0),"native free count");
            if(freeCount) {check(rd<uint16_t>(manager+0xa000+(freeCount-1)*2)==slot,"native free slot returned");++freeReturns;}
            if(freeCount&&head) {check(rd<uint16_t>(manager+0xd070)==(hasNext?next:0xffff),"native head unlinked");++heads;}
            if(freeCount&&hasNext) {check(rd<uint16_t>(manager+0x2000+next*16+0xa)==(hasPrior?prior:0xffff),"native next unlinked");++nexts;}
            if(freeCount&&hasPrior) {check(rd<uint16_t>(manager+0x2000+prior*16+8)==(hasNext?next:0xffff),"native prior unlinked");++priors;}
            ++slots;sources+=chainLength;
        } else if(target==0xa84250)++nullOwners;
        if(removeHandle) {check(state.handles[handleIndex]==uint32_t(before.handles[handleIndex]-1),"atomic native handle decrement");++handleReleases;}
        if(target==0x20e7a30) {
            check(rd<uint16_t>(owner+8)==0xffff&&rd<uint16_t>(owner+0xa)==0xffff,"base native handles cleared");
            check(rd<uint64_t>(owner)==base+0x272d5f0,"native base vtable");
            check(rd<uint64_t>(rootRsp-8)==base+0x46212,"protected actual stack write");
            if(registered&&oldCount<128) {check(rd<uint32_t>(base+0x4f40330)==oldCount+1,"native deferred queue advance");++queued;}
            else if(registered)++scans;
        }
        ++calls;
    }
    services.actualRegistry=false;
    for(unsigned index=0;index<lockRoots.size();++index)std::memcpy(reinterpret_cast<void*>(base+lockRoots[index]),savedLocks[index].data(),14);
    std::printf("actual contact registry: %llu roots/%llu slots/%llu source links/%llu null owners/%llu handles/%llu free returns/%llu heads/%llu next+%llu prior/%llu queued+%llu scans/%llu wholeCPU-stack-TLS-state-order checks/%llu differences%s\n",
        (unsigned long long)calls,(unsigned long long)slots,(unsigned long long)sources,(unsigned long long)nullOwners,
        (unsigned long long)handleReleases,(unsigned long long)freeReturns,(unsigned long long)heads,
        (unsigned long long)nexts,(unsigned long long)priors,(unsigned long long)queued,(unsigned long long)scans,
        (unsigned long long)checks,(unsigned long long)bad,bad?"":" PASS");
    return bad||calls!=15000||!slots||!sources||!nullOwners||!handleReleases||!freeReturns||!heads||!nexts||!priors||!queued||!scans?1:0;
}

// Original a87520 initializes the registry's retained free lists after mandatory metadata success.
int contactRegistrySources(bool smallLeaves=false) {
    struct State {
        std::array<uint8_t,0xd080> manager{};
        std::array<std::array<uint8_t,0x83d0>,3> banks{};
        std::array<std::array<std::array<uint8_t,0x200>,8>,3> nodes{},records{};
        std::array<std::array<uint8_t,0x80>,4> references{};
        std::array<uint64_t,4> externalReferences{};
        std::array<uint8_t,16> descriptor{};
        bool operator==(const State&) const=default;
    };
    alignas(16) static State state{};
    alignas(16) static std::array<uint8_t,0x10000> stack{},hostStack{};
    rootRsp=ptr(stack)+stack.size()-0x108;entityServiceRsp=ptr(hostStack)+hostStack.size()-0x100;
    std::mt19937_64 random(0xa83720a83d40);
    tse::traffic::TrafficServiceScope scope(services);services.registrySources=true;
    services.registrySmallLeaves=smallLeaves;services.registrySmallLeafCalls={};
    constexpr std::array<uint32_t,4> boundaries{0x1fabd50,0x1fac130,0x1f9ce90,0x1fabc80};
    std::array<std::array<uint8_t,14>,4> saved;
    for(unsigned index=0;index<boundaries.size();++index) {
        if(smallLeaves&&boundaries[index]!=0x1fac130)continue;
        std::memcpy(saved[index].data(),reinterpret_cast<void*>(base+boundaries[index]),14);
        patch(base+boundaries[index],reinterpret_cast<uint64_t>(&entityNativeCall));
    }
    uint64_t checks=0,bad=0,calls=0,initialSources=0,freed=0,retained=0,empty=0;
    uint64_t releases=0,updates=0,parents=0,flagCalls=0,referenceDecrements=0,referenceClears=0;
    for(unsigned caseIndex=0;caseIndex<5000;++caseIndex)for(auto routine:std::array<uint32_t,2>{0xa83720,0xa83d40}) {
        scenario=caseIndex;currentRoot=routine;
        auto* bytes=reinterpret_cast<uint8_t*>(&state);for(size_t index=0;index<sizeof state;++index)bytes[index]=uint8_t(random());
        for(auto& byte:stack)byte=uint8_t(random());
        const auto manager=ptr(state.manager),row=manager+0x2000+(caseIndex%128)*16;
        const unsigned length=caseIndex%9;wr<uint16_t>(row+0xc,length?0:0xffff);initialSources+=length;empty+=length==0;
        wr<uint64_t>(manager+0xd020,0);wr<uint32_t>(manager+0xd018,caseIndex%3?8:0xffff);
        wr<uint64_t>(base+0x4f1c920,ptr(state.banks));wr<uint32_t>(base+0x4f1c8f8,0x200);wr<uint32_t>(base+0x4f1c8fc,0x200);
        if(smallLeaves) {
            // The native pose ring has four slots; the optional source manager is an explicit NULL fixture input.
            wr<uint32_t>(base+0x3fa37c0,caseIndex%4);wr<uint64_t>(base+0x289dc90,0);
        }
        constexpr std::array<uint8_t,6> modes{0,0x3f,0x40,0xbf,0xc0,0xff};
        for(unsigned bank=0;bank<3;++bank) {
            wr<uint64_t>(ptr(state.banks[bank])+0x83b8,ptr(state.nodes[bank]));
            wr<uint64_t>(ptr(state.banks[bank])+0x83c0,ptr(state.records[bank]));
            for(unsigned index=0;index<8;++index) {
                const auto source=ptr(state.nodes[bank][index]),record=ptr(state.records[bank][index]);
                wr<uint8_t>(source+0x62,bank);wr<uint8_t>(source+0x80,index);
                wr<uint8_t>(source+0x82,(caseIndex+index)%3?0xff:uint8_t((index+1)%8));
                wr<uint8_t>(source+0x8d,modes[(caseIndex+index)%modes.size()]);
                wr<uint64_t>(source+0x18,(caseIndex+index)%3?ptr(state.references[(bank+index)%4]):0);
                wr<uint64_t>(source+0x20,(caseIndex+index)%4?ptr(state.references[(bank+index+1)%4]):0);
                wr<uint64_t>(source+0x28,(caseIndex+index)%3?ptr(state.externalReferences[(bank+index)%4]):0);
                wr<uint64_t>(record+0x198,(caseIndex+index)%3?ptr(state.references[(bank+index)%4]):0);
            }
        }
        for(unsigned index=0;index<8;++index) {
            wr<uint16_t>(manager+index*4,index+1<length?index+1:0xffff);
            wr<uint8_t>(manager+index*4+2,index%3);wr<uint8_t>(manager+index*4+3,index);
        }
        for(auto& reference:state.references)wr<uint32_t>(ptr(reference)+0x50,uint32_t(random()%32+8));
        services.registrySourceParent=ptr(state.nodes[2][7]);
        wr<uint8_t>(services.registrySourceParent+0x8d,caseIndex%2?0xc0:0x3f);
        for(auto& g:entityInput.g)g=random();
        for(auto& x:entityInput.x) {std::array<uint64_t,2> words{random(),random()};std::memcpy(&x,words.data(),16);}
        auto chainLength=[&]() {
            unsigned count=0;auto index=rd<uint16_t>(row+0xc);
            while(index!=0xffff&&count<9) {if(index>=8)return 9u;++count;index=rd<uint16_t>(manager+index*4);}
            return count;
        };
        for(unsigned phase=0;phase<2;++phase) {
            auto input=entityInput;input.g[1]=manager;input.g[2]=row;input.g[8]=uint32_t(random());input.g[9]=ptr(state.descriptor);input.g[4]=rootRsp;
            const auto before=state;const auto beforeStack=stack;const auto beforeGlobals=saveGlobals();const auto beforeLength=chainLength();
            std::array<uint8_t,sizeof gd::g_tls_block> beforeTls{};std::memcpy(beforeTls.data(),gd::g_tls_block,beforeTls.size());
            events.clear();entityInput=input;entityTarget=base+routine;const auto csr=0x1f80u|(caseIndex&4?0x8040:0);simd::setcsr(csr);
            entityNativeInvoke();entityOutput.g[4]-=8;
            const auto expected=state;const auto expectedStack=stack;const auto expectedGlobals=saveGlobals();const auto expectedEvents=events;
            std::array<uint8_t,sizeof gd::g_tls_block> expectedTls{};std::memcpy(expectedTls.data(),gd::g_tls_block,expectedTls.size());
            state=before;stack=beforeStack;restoreGlobals(beforeGlobals);std::memcpy(gd::g_tls_block,beforeTls.data(),beforeTls.size());
            wr<uint64_t>(rootRsp,rd<uint64_t>(ptr(expectedStack)+stack.size()-0x108));
            events.clear();auto actual=input;simd::setcsr(csr);tse::traffic::WorldEntityHelper(actual,base+routine);
            auto check=[&](bool pass,const char* what) {++checks;if(!pass&&bad++<8)std::printf("source-list%x case%u phase%u %s differs\n",routine,caseIndex,phase,what);};
            check(state==expected,"whole manager/banks/sources/records/references/descriptor/padding");
            check(stack==expectedStack,"whole guest stack");check(saveGlobals()==expectedGlobals,"whole globals");
            check(events==expectedEvents,"fullCPU descriptor/callback order");check(std::memcmp(gd::g_tls_block,expectedTls.data(),expectedTls.size())==0,"actual TLS");
            for(unsigned r=0;r<16;++r) {
                check(actual.g[r]==entityOutput.g[r],("g"+std::to_string(r)).c_str());
                check(std::memcmp(&actual.x[r],&entityOutput.x[r],16)==0,("x"+std::to_string(r)).c_str());
            }
            const auto afterLength=chainLength();check(afterLength<=beforeLength,"retained native source chain remains bounded");
            freed+=beforeLength-afterLength;retained+=afterLength;
            for(unsigned index=0;index<state.references.size();++index)
                referenceDecrements+=uint32_t(rd<uint32_t>(ptr(before.references[index])+0x50)-rd<uint32_t>(ptr(state.references[index])+0x50));
            for(unsigned bank=0;bank<3;++bank)for(unsigned index=0;index<8;++index)
                referenceClears+=rd<uint64_t>(ptr(before.records[bank][index])+0x198)!=0&&rd<uint64_t>(ptr(state.records[bank][index])+0x198)==0;
            for(const auto& event:events) {
                releases+=event.target==0x1fabd50;updates+=event.target==0x1fac130;
                parents+=event.target==0x1f9ce90;flagCalls+=event.target==0x1fabc80;
            }
            entityInput=actual;++calls;
        }
    }
    services.registrySources=false;
    services.registrySmallLeaves=false;
    for(unsigned index=0;index<boundaries.size();++index) {
        if(smallLeaves&&boundaries[index]!=0x1fac130)continue;
        std::memcpy(reinterpret_cast<void*>(base+boundaries[index]),saved[index].data(),14);
    }
    std::printf("native source lists: %llu retained roots/%llu initial nodes/%llu freed+%llu retained/%llu empty chains/%llu release+%llu update+%llu parent+%llu flag calls/%llu atomic refs+%llu cleared records/%llu wholeCPU-stack-TLS-state-order checks/%llu differences%s (borrowed native pools; lower services controlled; actual NULL locks)\n",
        (unsigned long long)calls,(unsigned long long)initialSources,(unsigned long long)freed,(unsigned long long)retained,(unsigned long long)empty,
        (unsigned long long)releases,(unsigned long long)updates,(unsigned long long)parents,(unsigned long long)flagCalls,
        (unsigned long long)referenceDecrements,(unsigned long long)referenceClears,(unsigned long long)checks,(unsigned long long)bad,bad?"":" PASS");
    if(smallLeaves)std::printf("actual source leaves: %llu reference releases/%llu parent traversals/%llu ring flag updates (all original leaves intact; complex pose/resource processor controlled)\n",
        (unsigned long long)services.registrySmallLeafCalls[0],(unsigned long long)services.registrySmallLeafCalls[1],(unsigned long long)services.registrySmallLeafCalls[2]);
    const bool leafCoverage=smallLeaves?services.registrySmallLeafCalls[0]&&services.registrySmallLeafCalls[1]&&services.registrySmallLeafCalls[2]:releases&&parents&&flagCalls;
    return bad||calls!=20000||!initialSources||!freed||!retained||!empty||!leafCoverage||!updates||!referenceDecrements||!referenceClears?1:0;
}

int contactRegistryPose(bool actualRecords=false) {
    struct State {
        alignas(16) std::array<std::array<uint8_t,0x83d0>,3> banks{};
        alignas(16) std::array<std::array<std::array<uint8_t,0x200>,8>,3> nodes{},records{};
        alignas(16) std::array<std::array<uint8_t,0xa0>,2> owners{};
        alignas(16) std::array<uint8_t,0x80> manager{};
        std::array<uint64_t,0x12> ownerVtable{},managerVtable{};
        std::array<uint8_t,16> descriptor{};
        bool operator==(const State&) const=default;
    };
    alignas(16) static State state{};
    alignas(16) static std::array<uint8_t,0x10000> stack{},hostStack{};
    rootRsp=ptr(stack)+stack.size()-0x108;entityServiceRsp=ptr(hostStack)+hostStack.size()-0x100;
    std::mt19937_64 random(0x1fac130a9c550);
    tse::traffic::TrafficServiceScope scope(services);services.registryPose=true;
    static RecordInputs recordInputs{};
    services.registryRecords=actualRecords;services.registryActualRecords=actualRecords;
    services.registryRecordInputs=&recordInputs;services.registryRecordCalls={};
    std::array<std::array<uint8_t,14>,2> savedClocks;
    constexpr std::array<uint32_t,2> clocks{0x12c880,0x12c870};
    if(actualRecords)for(unsigned index=0;index<clocks.size();++index) {
        std::memcpy(savedClocks[index].data(),reinterpret_cast<void*>(base+clocks[index]),14);
        patch(base+clocks[index],reinterpret_cast<uint64_t>(&entityNativeCall));
    }
    // Declared virtual services supply independent pose/identity inputs; no virtual body is mirrored.
    constexpr std::array<uint32_t,11> boundaries{0x6400,0x6420,0x6440,0x6460,0x6480,0x64a0,0x64c0,0x64e0,0x6500,0xa9c140,0xa9be90};
    std::array<std::array<uint8_t,14>,boundaries.size()> saved;
    for(unsigned index=0;index<boundaries.size();++index) {
        auto target=boundaries[index];if(actualRecords&&(target==0xa9c140||target==0xa9be90))continue;
        std::memcpy(saved[index].data(),reinterpret_cast<void*>(base+target),14);
        patch(base+target,reinterpret_cast<uint64_t>(&entityNativeCall));
        if(target>=0x6400&&target<=0x6500)tse::boot::setExternalCallback(base+target,[target](tse::boot::CallbackRegisters& registers) {
            LiftCpu c;std::memcpy(c.x,registers.xmm.data(),sizeof c.x);std::memcpy(c.g,registers.gpr.data(),sizeof c.g);
            services.call(c,base+target,false);
            std::memcpy(registers.xmm.data(),c.x,sizeof c.x);std::memcpy(registers.gpr.data(),c.g,sizeof c.g);
        });
    }
    uint64_t checks=0,bad=0,calls=0,invalidRecords=0,nullManagers=0;
    std::array<uint64_t,11> boundaryCalls{};
    for(unsigned caseIndex=0;caseIndex<5000;++caseIndex)for(auto routine:std::array<uint32_t,2>{0x1fac130,0x1fabc80}) {
        scenario=caseIndex;currentRoot=routine;
        auto* bytes=reinterpret_cast<uint8_t*>(&state);for(size_t index=0;index<sizeof state;++index)bytes[index]=uint8_t(random());
        for(auto& byte:stack)byte=uint8_t(random());
        for(auto& g:entityInput.g)g=random();
        for(auto& x:entityInput.x) {std::array<uint64_t,2> words{random(),random()};std::memcpy(&x,words.data(),16);}
        wr<uint64_t>(base+0x4f1c920,ptr(state.banks));wr<uint32_t>(base+0x4f1c8f8,0x200);wr<uint32_t>(base+0x4f1c8fc,0x200);
        wr<uint32_t>(base+0x3fa37c0,caseIndex%4);wr<uint64_t>(base+0x289dc90,caseIndex%3?ptr(state.manager):0);
        nullManagers+=caseIndex%3==0;
        for(unsigned bank=0;bank<3;++bank) {
            wr<uint64_t>(ptr(state.banks[bank])+0x83b8,ptr(state.nodes[bank]));
            wr<uint64_t>(ptr(state.banks[bank])+0x83c0,ptr(state.records[bank]));
        }
        state.ownerVtable[1]=base+0x6400;state.ownerVtable[2]=base+0x6420;
        state.ownerVtable[0x80/8]=base+0x6440;state.ownerVtable[0x88/8]=base+0x6460;state.ownerVtable[0x60/8]=base+0x64a0;
        state.managerVtable[1]=base+0x64c0;state.managerVtable[2]=base+0x64e0;
        state.managerVtable[0x58/8]=base+0x6500;state.managerVtable[0x68/8]=base+0x6480;
        for(auto& owner:state.owners)wr<uint64_t>(ptr(owner),ptr(state.ownerVtable));
        wr<uint64_t>(ptr(state.manager),ptr(state.managerVtable));
        const unsigned bank=caseIndex%3,index=caseIndex%8;
        const auto source=ptr(state.nodes[bank][index]),record=ptr(state.records[bank][index]);
        const bool invalid=routine==0x1fac130&&caseIndex%17==0;invalidRecords+=invalid;
        wr<uint8_t>(source+0x62,bank);wr<uint8_t>(source+0x80,invalid?0xff:index);
        constexpr std::array<uint8_t,4> ownerModes{0,0x7f,0x80,0xff};wr<uint8_t>(source+0x8a,ownerModes[caseIndex%4]);
        wr<uint64_t>(source+0x18,caseIndex%3?ptr(state.owners[0]):0);wr<uint64_t>(source+0x20,caseIndex%5?ptr(state.owners[1]):0);
        constexpr std::array<uint8_t,8> recordFlags{0,4,0x10,0x14,0x32,0x40,0x72,0xff};wr<uint8_t>(record+0x1aa,recordFlags[(caseIndex/4)%recordFlags.size()]);
        for(auto& word:services.registryPoseVector)word=uint32_t(random());services.registryPoseIdentity=random();
        if(actualRecords) {
            prepareRecordInputs(recordInputs,caseIndex,ptr(state.descriptor));
            wr<uint64_t>(record+0x198,caseIndex%3?ptr(state.owners[0]):0);
            wr<uint32_t>(record+0x188,caseIndex%5?uint32_t(random()):0);
            for(unsigned offset=0x10;offset<0x50;offset+=4)wr<float>(record+offset,float(int32_t(random()%200001)-100000)*0.125f);
        }
        for(unsigned phase=0;phase<2;++phase) {
            auto input=entityInput;input.g[1]=source;input.g[2]=uint32_t(random());input.g[8]=ptr(state.descriptor);input.g[4]=rootRsp;
            const auto before=state;const auto beforeStack=stack;const auto beforeGlobals=saveGlobals();
            const auto beforeRecords=recordInputs;
            std::array<uint8_t,sizeof gd::g_tls_block> beforeTls{};std::memcpy(beforeTls.data(),gd::g_tls_block,beforeTls.size());
            events.clear();entityInput=input;entityTarget=base+routine;const auto csr=0x1f80u|(caseIndex&4?0x8040:0);simd::setcsr(csr);
            entityNativeInvoke();entityOutput.g[4]-=8;
            const auto expected=state;const auto expectedStack=stack;const auto expectedGlobals=saveGlobals();const auto expectedEvents=events;
            const auto expectedRecords=recordInputs;
            std::array<uint8_t,sizeof gd::g_tls_block> expectedTls{};std::memcpy(expectedTls.data(),gd::g_tls_block,expectedTls.size());
            state=before;recordInputs=beforeRecords;stack=beforeStack;restoreGlobals(beforeGlobals);std::memcpy(gd::g_tls_block,beforeTls.data(),beforeTls.size());
            wr<uint64_t>(rootRsp,rd<uint64_t>(ptr(expectedStack)+stack.size()-0x108));
            events.clear();auto actual=input;simd::setcsr(csr);tse::traffic::WorldEntityHelper(actual,base+routine);
            auto check=[&](bool pass,const char* what) {++checks;if(!pass&&bad++<8)std::printf("source-pose%x case%u phase%u %s differs\n",routine,caseIndex,phase,what);};
            check(state==expected,"whole native pools/owners/records/manager/descriptor/padding");
            if(actualRecords)check(recordInputs==expectedRecords,"whole controller/clock-provider fixture state");
            check(stack==expectedStack,"whole guest stack");check(saveGlobals()==expectedGlobals,"whole globals");
            check(events==expectedEvents,"fullCPU output buffers/callback order");check(std::memcmp(gd::g_tls_block,expectedTls.data(),expectedTls.size())==0,"actual TLS");
            for(unsigned r=0;r<16;++r) {
                check(actual.g[r]==entityOutput.g[r],("g"+std::to_string(r)).c_str());
                check(std::memcmp(&actual.x[r],&entityOutput.x[r],16)==0,("x"+std::to_string(r)).c_str());
            }
            for(const auto& event:events) {
                const auto found=std::find(boundaries.begin(),boundaries.end(),event.target);
                if(found==boundaries.end()) {if(!actualRecords||(event.target!=0x12c880&&event.target!=0x12c870))std::abort();}
                else ++boundaryCalls[found-boundaries.begin()];
            }
            entityInput=actual;++calls;
        }
    }
    services.registryPose=false;services.registryRecords=false;services.registryActualRecords=false;
    if(actualRecords)for(unsigned index=0;index<clocks.size();++index)std::memcpy(reinterpret_cast<void*>(base+clocks[index]),savedClocks[index].data(),14);
    for(unsigned index=0;index<boundaries.size();++index) {
        const auto target=boundaries[index];if(actualRecords&&(target==0xa9c140||target==0xa9be90))continue;
        std::memcpy(reinterpret_cast<void*>(base+target),saved[index].data(),14);
        if(target>=0x6400&&target<=0x6500)tse::boot::setExternalCallback(base+target,{});
    }
    std::printf("native source pose: %llu retained roots/%llu invalid records/%llu NULL managers/%llu wholeCPU-stack-TLS-state-order checks/%llu differences%s; callbacks",
        (unsigned long long)calls,(unsigned long long)invalidRecords,(unsigned long long)nullManagers,(unsigned long long)checks,(unsigned long long)bad,bad?"":" PASS");
    if(actualRecords) {boundaryCalls[9]=services.registryRecordCalls[0];boundaryCalls[10]=services.registryRecordCalls[1];}
    for(auto count:boundaryCalls)std::printf(" %llu",(unsigned long long)count);
    std::printf(actualRecords?" (original pose/flag/ref/packet+canonical setter intact; virtual/clock/wait services controlled; shared boot SIMD)\n":" (original pose/flag roots+canonical setter intact; required reference/packet/virtual services controlled; shared boot SIMD)\n");
    return bad||calls!=20000||!invalidRecords||!nullManagers||std::any_of(boundaryCalls.begin(),boundaryCalls.end(),[](auto count){return count==0;})?1:0;
}

int contactRegistryRecords() {
    struct State {
        alignas(16) std::array<uint8_t,0x200> record{};
        alignas(16) std::array<uint8_t,0x80> reference{};
        std::array<uint8_t,16> descriptor{};
        RecordInputs inputs{};
        bool operator==(const State&) const=default;
    };
    alignas(16) static State state{};
    alignas(16) static std::array<uint8_t,0x10000> stack{},hostStack{};
    rootRsp=ptr(stack)+stack.size()-0x108;entityServiceRsp=ptr(hostStack)+hostStack.size()-0x100;
    std::mt19937_64 random(0xa9c140a9be90);tse::traffic::TrafficServiceScope scope(services);
    services.registryRecords=true;services.registryRecordInputs=&state.inputs;
    constexpr std::array<uint32_t,2> boundaries{0x12c880,0x12c870};std::array<std::array<uint8_t,14>,2> saved;
    for(unsigned index=0;index<boundaries.size();++index) {
        std::memcpy(saved[index].data(),reinterpret_cast<void*>(base+boundaries[index]),14);
        patch(base+boundaries[index],reinterpret_cast<uint64_t>(&entityNativeCall));
    }
    uint64_t checks=0,bad=0,calls=0,referenceInputs=0,nullReferences=0,queries=0,waits=0,flagChanges=0;
    constexpr std::array<uint32_t,6> ticks{0,1,0x7fffffff,0x80000000,0xfffffffe,0xffffffff};
    constexpr std::array<uint32_t,8> divisors{0x3f800000,0x447a0000,0xbf800000,0,0x00800000,0x7f800000,0x7fc12345,0x00000001};
    for(unsigned caseIndex=0;caseIndex<5000;++caseIndex)for(auto routine:std::array<uint32_t,2>{0xa9c140,0xa9be90}) {
        scenario=caseIndex;currentRoot=routine;
        for(auto& byte:state.record)byte=uint8_t(random());for(auto& byte:state.reference)byte=uint8_t(random());
        for(auto& byte:stack)byte=uint8_t(random());for(auto& g:entityInput.g)g=random();
        for(auto& x:entityInput.x) {std::array<uint64_t,2> words{random(),random()};std::memcpy(&x,words.data(),16);}
        prepareRecordInputs(state.inputs,caseIndex,ptr(state.descriptor));
        wr<float>(base+0x3fa02a4,std::bit_cast<float>(divisors[(caseIndex/4)%divisors.size()]));
        const auto record=ptr(state.record);wr<uint64_t>(record+0x198,caseIndex%3?ptr(state.reference):0);
        referenceInputs+=caseIndex%3!=0;nullReferences+=caseIndex%3==0;
        wr<uint32_t>(record+0x188,caseIndex%5?ticks[(caseIndex/3)%ticks.size()]:0);
        for(unsigned offset=0x10;offset<0x50;offset+=4)wr<float>(record+offset,float(int32_t(random()%200001)-100000)*0.125f);
        for(unsigned phase=0;phase<2;++phase) {
            auto input=entityInput;input.g[1]=record;input.g[2]=ticks[(caseIndex+phase)%ticks.size()];input.g[8]=ptr(state.descriptor);input.g[4]=rootRsp;
            const auto before=state;const auto beforeStack=stack;const auto beforeGlobals=saveGlobals();
            std::array<uint8_t,sizeof gd::g_tls_block> beforeTls{};std::memcpy(beforeTls.data(),gd::g_tls_block,beforeTls.size());
            events.clear();entityInput=input;entityTarget=base+routine;const auto csr=0x1f80u|(caseIndex&4?0x8040:0);simd::setcsr(csr);
            entityNativeInvoke();entityOutput.g[4]-=8;
            const auto expected=state;const auto expectedStack=stack;const auto expectedGlobals=saveGlobals();const auto expectedEvents=events;
            std::array<uint8_t,sizeof gd::g_tls_block> expectedTls{};std::memcpy(expectedTls.data(),gd::g_tls_block,expectedTls.size());
            state=before;stack=beforeStack;restoreGlobals(beforeGlobals);std::memcpy(gd::g_tls_block,beforeTls.data(),beforeTls.size());
            wr<uint64_t>(rootRsp,rd<uint64_t>(ptr(expectedStack)+stack.size()-0x108));
            events.clear();auto actual=input;simd::setcsr(csr);tse::traffic::WorldEntityHelper(actual,base+routine);
            auto check=[&](bool pass,const char* what) {++checks;if(!pass&&bad++<8)std::printf("record%x case%u phase%u %s differs\n",routine,caseIndex,phase,what);};
            check(state==expected,"whole record/reference/controller/clock/descriptor/padding");check(stack==expectedStack,"whole guest stack");
            check(saveGlobals()==expectedGlobals,"whole globals");check(events==expectedEvents,"fullCPU clock/wait callback order");
            check(std::memcmp(gd::g_tls_block,expectedTls.data(),expectedTls.size())==0,"actual TLS");
            for(unsigned r=0;r<16;++r) {check(actual.g[r]==entityOutput.g[r],("g"+std::to_string(r)).c_str());check(std::memcmp(&actual.x[r],&entityOutput.x[r],16)==0,("x"+std::to_string(r)).c_str());}
            for(const auto& event:events) {queries+=event.target==0x12c880;waits+=event.target==0x12c870;}
            flagChanges+=beforeGlobals!=expectedGlobals;entityInput=actual;++calls;
        }
    }
    services.registryRecords=false;
    for(unsigned index=0;index<boundaries.size();++index)std::memcpy(reinterpret_cast<void*>(base+boundaries[index]),saved[index].data(),14);
    std::printf("native record providers: %llu retained roots/%llu reference+%llu NULL inputs/%llu clock queries+%llu waits/%llu global changes/%llu wholeCPU-stack-TLS-state-order checks/%llu differences%s (original record parents intact; controlled clock/wait boundary inputs only)\n",
        (unsigned long long)calls,(unsigned long long)referenceInputs,(unsigned long long)nullReferences,(unsigned long long)queries,(unsigned long long)waits,(unsigned long long)flagChanges,(unsigned long long)checks,(unsigned long long)bad,bad?"":" PASS");
    return bad||calls!=20000||!referenceInputs||!nullReferences||!queries||!waits||!flagChanges?1:0;
}

int contactRegistryStartup() {
    struct State {
        alignas(16) std::array<std::array<uint8_t,0x80>,2> small{};
        alignas(16) std::array<std::array<uint8_t,0x620>,2> large{};
        uint32_t allocations=0;
        bool operator==(const State& other) const {return std::memcmp(this,&other,sizeof *this)==0;}
    };
    alignas(16) static State state{};
    alignas(16) static std::array<uint8_t,0x10000> stack{},hostStack{};
    // Whole native singleton tables, output pointers/counts and neighbouring guards; source a76ed0/20e7970.
    constexpr std::array<Global,4> extra{{{0x3f9e470,0x560},{0x4f2eaf8,0x5428},{0x4f3ff10,0x20},{0x4f40320,0x20}}};
    auto saveExtra=[&] {std::vector<uint8_t> bytes;for(auto range:extra) {
        auto* source=reinterpret_cast<uint8_t*>(base+range.rva);bytes.insert(bytes.end(),source,source+range.size);
    }return bytes;};
    auto restoreExtra=[&](const auto& bytes) {size_t offset=0;for(auto range:extra) {
        std::memcpy(reinterpret_cast<void*>(base+range.rva),bytes.data()+offset,range.size);offset+=range.size;
    }};
    std::array<uint8_t,14> allocationBytes{};std::memcpy(allocationBytes.data(),reinterpret_cast<void*>(base+0x18a0),allocationBytes.size());
    patch(base+0x18a0,reinterpret_cast<uint64_t>(&entityNativeCall));
    rootRsp=ptr(stack)+stack.size()-0x108;entityServiceRsp=ptr(hostStack)+hostStack.size()-0x100;
    std::mt19937_64 random(0xa76ed020e7970);tse::traffic::TrafficServiceScope scope(services);services.registryStartup=true;
    uint64_t calls=0,checks=0,bad=0,allocations=0;
    for(unsigned caseIndex=0;caseIndex<2000;++caseIndex)for(auto routine:std::array<uint32_t,2>{0xa76ed0,0x20e7970}) {
        currentRoot=routine;scenario=caseIndex;
        auto* bytes=reinterpret_cast<uint8_t*>(&state);for(size_t i=0;i<sizeof state;++i)bytes[i]=uint8_t(random());state.allocations=0;
        for(auto range:extra)for(unsigned i=0;i<range.size;++i)wr<uint8_t>(base+range.rva+i,uint8_t(random()));
        for(auto& byte:stack)byte=uint8_t(random());for(auto& g:entityInput.g)g=random();
        for(auto& x:entityInput.x) {std::array<uint64_t,2> words{random(),random()};std::memcpy(&x,words.data(),16);}
        services.registryStartupCounter=ptr(state.allocations);
        for(unsigned i=0;i<2;++i)services.registryStartupBacking[i]=(routine==0xa76ed0?ptr(state.small[i]):ptr(state.large[i]))+0x10;
        for(unsigned phase=0;phase<2;++phase) {
            auto input=entityInput;input.g[4]=rootRsp;
            const auto before=state;const auto beforeStack=stack;const auto beforeGlobals=saveGlobals();const auto beforeExtra=saveExtra();
            std::array<uint8_t,sizeof gd::g_tls_block> beforeTls{};std::memcpy(beforeTls.data(),gd::g_tls_block,beforeTls.size());
            events.clear();entityInput=input;entityTarget=base+routine;simd::setcsr(0x1f80u);entityNativeInvoke();entityOutput.g[4]-=8;
            const auto expected=state;const auto expectedStack=stack;const auto expectedGlobals=saveGlobals();const auto expectedExtra=saveExtra();const auto expectedEvents=events;
            std::array<uint8_t,sizeof gd::g_tls_block> expectedTls{};std::memcpy(expectedTls.data(),gd::g_tls_block,expectedTls.size());
            state=before;stack=beforeStack;restoreGlobals(beforeGlobals);restoreExtra(beforeExtra);std::memcpy(gd::g_tls_block,beforeTls.data(),beforeTls.size());
            wr<uint64_t>(rootRsp,rd<uint64_t>(ptr(expectedStack)+stack.size()-0x108));events.clear();auto actual=input;simd::setcsr(0x1f80u);
            tse::traffic::WorldEntityHelper(actual,base+routine);
            auto check=[&](bool pass,const char* what) {++checks;if(!pass&&bad++<8)std::printf("startup%x case%u phase%u %s differs\n",routine,caseIndex,phase,what);};
            check(state==expected,"whole retained allocator backing/guards/padding/counter");check(stack==expectedStack,"whole guest stack");
            check(saveGlobals()==expectedGlobals,"whole globals");check(saveExtra()==expectedExtra,"whole singleton tables/counts/pointers/guards");
            check(events==expectedEvents,"fullCPU required allocation callback order");check(std::memcmp(gd::g_tls_block,expectedTls.data(),expectedTls.size())==0,"actual TLS");
            for(unsigned r=0;r<16;++r) {check(actual.g[r]==entityOutput.g[r],("g"+std::to_string(r)).c_str());check(std::memcmp(&actual.x[r],&entityOutput.x[r],16)==0,("x"+std::to_string(r)).c_str());}
            check(state.allocations==phase+1&&events.size()==1,"native one allocation per root");
            const auto output=services.registryStartupBacking[phase];
            check(rd<uint64_t>(base+(routine==0xa76ed0?0x3f9e9c0:0x4f33f10))==output,"actual produced backing pointer");
            ++calls;allocations+=events.size();entityInput=actual;
        }
    }
    services.registryStartup=false;std::memcpy(reinterpret_cast<void*>(base+0x18a0),allocationBytes.data(),allocationBytes.size());
    std::printf("native singleton startup: %llu retained roots/%llu allocator callbacks/%llu wholeCPU-stack-TLS-state-order checks/%llu differences%s (original parents+CRT intact; backing is required fixture input)\n",
        (unsigned long long)calls,(unsigned long long)allocations,(unsigned long long)checks,(unsigned long long)bad,bad?"":" PASS");
    return bad||calls!=8000||allocations!=calls?1:0;
}

int contactRegistryBanks() {
    struct State {
        alignas(128) std::array<uint8_t,0x80000> backing{};
        alignas(128) std::array<uint8_t,3*0x83d0> banks{};
        alignas(16) std::array<uint8_t,0x80> locks{},header{},allocator{};
        std::array<uint64_t,9> allocatorVtable{};
        std::array<uint32_t,2> allocations{};
        bool operator==(const State&) const=default;
    };
    alignas(128) static State state{};
    alignas(16) static std::array<uint8_t,0x10000> stack{},hostStack{};
    rootRsp=ptr(stack)+stack.size()-0x108;entityServiceRsp=ptr(hostStack)+hostStack.size()-0x100;
    std::mt19937_64 random(0x1fab540a9a910);tse::traffic::TrafficServiceScope scope(services);services.registryBanks=true;
    services.registryBankBacking=ptr(state.backing);services.registryBankRows=ptr(state.banks);services.registryBankLocks=ptr(state.locks);
    services.registryBankCounters=ptr(state.allocations);services.registryBankBackingCapacity=state.backing.size();
    services.registryBankRowsCapacity=state.banks.size();services.registryBankLockCapacity=state.locks.size();
    constexpr std::array<uint32_t,3> boundaries{0x6700,0x18a0,0x12c140};std::array<std::array<uint8_t,14>,boundaries.size()> saved;
    for(unsigned index=0;index<boundaries.size();++index) {
        std::memcpy(saved[index].data(),reinterpret_cast<void*>(base+boundaries[index]),14);
        patch(base+boundaries[index],reinterpret_cast<uint64_t>(&entityNativeCall));
    }
    uint64_t checks=0,bad=0,calls=0,bankCount=0,zeroBanks=0,allocations=0,criticalInitializations=0;
    constexpr std::array<uint32_t,8> sourceCounts{1,2,31,32,33,63,64,128},recordCounts{1,2,3,7,16,32,64,128};
    constexpr std::array<uint32_t,5> sourceSizes{0x90,0x91,0x18f,0x190,0x191},recordSizes{0x1ab,0x1ac,0x1af,0x1b0,0x1b1};
    for(unsigned caseIndex=0;caseIndex<500;++caseIndex)for(auto routine:std::array<uint32_t,2>{0x1fab540,0xa9a910}) {
        scenario=caseIndex;currentRoot=routine;
        auto* bytes=reinterpret_cast<uint8_t*>(&state);for(size_t index=0;index<sizeof state;++index)bytes[index]=uint8_t(random());
        for(auto& byte:stack)byte=uint8_t(random());for(auto& g:entityInput.g)g=random();
        for(auto& x:entityInput.x) {std::array<uint64_t,2> words{random(),random()};std::memcpy(&x,words.data(),16);}
        const uint32_t banks=caseIndex%4,sources=sourceCounts[(caseIndex/4)%sourceCounts.size()],records=recordCounts[(caseIndex/3)%recordCounts.size()];
        const uint32_t sourceSize=sourceSizes[(caseIndex/7)%sourceSizes.size()],recordSize=recordSizes[(caseIndex/11)%recordSizes.size()],reserved=caseIndex%(banks+1);
        for(unsigned offset=0;offset<0x50;++offset)wr<uint8_t>(base+0x4f1c8e8+offset,uint8_t(random()));
        wr<uint8_t>(base+0x2947200,caseIndex%4?0xff:1);

        state.allocatorVtable[8]=base+0x6700;wr<uint64_t>(ptr(state.allocator),ptr(state.allocatorVtable));wr<uint64_t>(base+0x3fa05a8,ptr(state.allocator));
        for(unsigned phase=0;phase<2;++phase) {
            state.allocations={};auto input=entityInput;input.g[4]=rootRsp;
            if(routine==0x1fab540) {
                input.g[1]=sourceSize;input.g[2]=sources;input.g[8]=recordSize;input.g[9]=records;
                wr<uint32_t>(rootRsp+0x28,banks);wr<uint32_t>(rootRsp+0x30,reserved);
            }else {
                input.g[1]=ptr(state.header);input.g[2]=sourceSize;input.g[8]=sources;input.g[9]=recordSize;
                wr<uint32_t>(rootRsp+0x28,records);wr<uint32_t>(rootRsp+0x30,banks);wr<uint32_t>(rootRsp+0x38,reserved);
            }
            const auto before=state;const auto beforeStack=stack;const auto beforeGlobals=saveGlobals();
            std::array<uint8_t,sizeof gd::g_tls_block> beforeTls{};std::memcpy(beforeTls.data(),gd::g_tls_block,beforeTls.size());
            events.clear();entityInput=input;entityTarget=base+routine;const auto csr=0x1f80u|(caseIndex&4?0x8040:0);simd::setcsr(csr);
            entityNativeInvoke();entityOutput.g[4]-=8;
            const auto expected=state;const auto expectedStack=stack;const auto expectedGlobals=saveGlobals();const auto expectedEvents=events;
            std::array<uint8_t,sizeof gd::g_tls_block> expectedTls{};std::memcpy(expectedTls.data(),gd::g_tls_block,expectedTls.size());
            state=before;stack=beforeStack;restoreGlobals(beforeGlobals);std::memcpy(gd::g_tls_block,beforeTls.data(),beforeTls.size());
            wr<uint64_t>(rootRsp,rd<uint64_t>(ptr(expectedStack)+stack.size()-0x108));
            events.clear();auto actual=input;simd::setcsr(csr);tse::traffic::WorldEntityHelper(actual,base+routine);
            auto check=[&](bool pass,const char* what) {++checks;if(!pass&&bad++<8)std::printf("bank%x case%u phase%u %s differs\n",routine,caseIndex,phase,what);};
            check(state==expected,"whole backing/banks/header/locks/allocator/retained allocation state/padding");check(stack==expectedStack,"whole guest stack");
            check(saveGlobals()==expectedGlobals,"whole native globals");check(events==expectedEvents,"fullCPU allocation/lock-init callback order");
            check(std::memcmp(gd::g_tls_block,expectedTls.data(),expectedTls.size())==0,"actual TLS");
            for(unsigned r=0;r<16;++r) {check(actual.g[r]==entityOutput.g[r],("g"+std::to_string(r)).c_str());check(std::memcmp(&actual.x[r],&entityOutput.x[r],16)==0,("x"+std::to_string(r)).c_str());}
            check(state.allocations==std::array<uint32_t,2>{2,1},"native two aligned blocks plus lock array");
            const auto initialized=std::count_if(events.begin(),events.end(),[](const auto& event){return event.target==0x12c140;});
            check(initialized==banks,"native one required lock initialization per bank");criticalInitializations+=initialized;
            allocations+=state.allocations[0]+state.allocations[1];bankCount+=banks;zeroBanks+=banks==0;entityInput=actual;++calls;
        }
    }
    services.registryBanks=false;
    for(unsigned index=0;index<boundaries.size();++index)std::memcpy(reinterpret_cast<void*>(base+boundaries[index]),saved[index].data(),14);
    std::printf("native bank producer: %llu retained roots/%llu initialized banks/%llu zero-bank inputs/%llu allocations/%llu lock callbacks/%llu wholeCPU-stack-TLS-state-order checks/%llu differences%s (original producer+CRT intact; allocator backing explicit; canonical lock constructor shared)\n",
        (unsigned long long)calls,(unsigned long long)bankCount,(unsigned long long)zeroBanks,(unsigned long long)allocations,(unsigned long long)criticalInitializations,(unsigned long long)checks,(unsigned long long)bad,bad?"":" PASS");
    return bad||calls!=2000||!bankCount||!zeroBanks||allocations!=6000||criticalInitializations!=bankCount?1:0;
}

int contactRegistryUpdate() {
    struct State {
        std::array<uint8_t,0xd080> manager{};
        std::array<std::array<uint8_t,0x80>,8> owners{};
        std::array<std::array<uint8_t,0x80>,6> references{};
        std::array<uint8_t,0x1010> backend{};
        bool operator==(const State&) const=default;
    };
    alignas(16) static State state{};
    alignas(16) static std::array<uint8_t,0x10000> stack{},hostStack{};
    activationOwner=ptr(state.manager);rootRsp=ptr(stack)+stack.size()-0x108;
    entityServiceRsp=ptr(hostStack)+hostStack.size()-0x100;
    std::mt19937_64 random(0xa839b0a83ae0);
    tse::traffic::TrafficServiceScope scope(services);
    const auto installedVtable=base+0x272d5f0;
    services.registryUpdateTargets={uint32_t(rd<uint64_t>(installedVtable+0x50)-base),
        uint32_t(rd<uint64_t>(installedVtable+0x68)-base),uint32_t(rd<uint64_t>(installedVtable)-base),
        uint32_t(rd<uint64_t>(installedVtable+8)-base)};
    std::vector<std::pair<uint32_t,std::array<uint8_t,14>>> patched;
    for(auto target:std::array<uint32_t,6>{0xa83720,0xa83d40,services.registryUpdateTargets[0],
        services.registryUpdateTargets[1],services.registryUpdateTargets[2],services.registryUpdateTargets[3]}) {
        if(std::any_of(patched.begin(),patched.end(),[&](const auto& value){return value.first==target;}))continue;
        if(target>=gd::g_exe.size||target+14>gd::g_exe.size)std::abort();
        for(auto root:std::array<uint32_t,4>{0xa839b0,0xa83ae0,0x20e7a10,0x20e7b00})
            if(target<=root&&target+14>root)std::abort();
        std::array<uint8_t,14> original;std::memcpy(original.data(),reinterpret_cast<void*>(base+target),original.size());
        patched.emplace_back(target,original);patch(base+target,reinterpret_cast<uint64_t>(&entityNativeCall));
    }
    uint64_t checks=0,bad=0,calls=0,enabled=0,disabled=0,filtered=0,ownerUpdates=0;
    uint64_t sourceDrains=0,sourceUpdates=0,referenceReleases=0,queued=0,fullQueues=0,backendUpdates=0;
    for(unsigned caseIndex=0;caseIndex<10000;++caseIndex) {
        for(auto& byte:state.manager)byte=uint8_t(random());
        for(auto& owner:state.owners)for(auto& byte:owner)byte=uint8_t(random());
        for(auto& reference:state.references)for(auto& byte:reference)byte=uint8_t(random());
        for(auto& byte:state.backend)byte=uint8_t(random());for(auto& byte:stack)byte=uint8_t(random());
        for(auto& g:entityInput.g)g=random();
        for(auto& x:entityInput.x) {std::array<uint64_t,2> words{random(),random()};std::memcpy(&x,words.data(),16);}
        entityInput.g[1]=activationOwner;entityInput.g[4]=rootRsp;
        auto prepare=[&](uint32_t routine,uint64_t owner) {
            tse::boot::CallbackRegisters registers;
            std::memcpy(registers.xmm.data(),entityInput.x,sizeof entityInput.x);
            std::memcpy(registers.gpr.data(),entityInput.g,sizeof entityInput.g);registers.gpr[1]=owner;
            tse::boot::runCallback(rootRsp,base+routine,registers);
        };
        prepare(0xa834c0,activationOwner);
        // Canonical producers prepare the registry. Their independent earlier proofs remain separate.
        scenario=1;services.registryActivation=true;currentRoot=0xa87520;
        auto activationInput=entityInput;tse::traffic::WorldEntityHelper(activationInput,base+0xa87520);
        services.registryActivation=false;
        wr<uint64_t>(activationOwner+0xd020,0);wr<uint64_t>(activationOwner+0xd048,0);
        for(unsigned index=0;index<state.owners.size();++index) {
            prepare(0x20e7a10,ptr(state.owners[index]));prepare(0x20e7b00,ptr(state.owners[index]));
            wr<uint32_t>(ptr(state.owners[index])+0x10,index);
        }
        scenario=caseIndex;const auto hasBackend=caseIndex%7!=0;
        wr<uint64_t>(activationOwner+0xd000,hasBackend?ptr(state.backend):0);
        wr<uint64_t>(ptr(state.backend),installedVtable);
        constexpr std::array<uint32_t,4> queueCounts{0,1,511,512};
        wr<uint32_t>(ptr(state.backend)+0x1008,queueCounts[caseIndex%queueCounts.size()]);
        wr<uint16_t>(activationOwner+0xd074,0);wr<uint16_t>(activationOwner+0xd076,state.references.size());
        for(unsigned index=0;index<state.references.size();++index) {
            const auto reference=ptr(state.references[index]);wr<uint64_t>(reference,installedVtable);
            constexpr std::array<uint32_t,4> counts{0,1,0x80000000u,0xffffffffu};
            wr<uint32_t>(reference+0x50,(index+caseIndex)%3?0:counts[caseIndex%counts.size()]);
            wr<uint64_t>(reference+0x58,!hasBackend||((index+caseIndex)%4==0)?ptr(state.owners[index%8]):0);
            wr<uint16_t>(reference+0x60,index+1<state.references.size()?index+1:0xffff);
            wr<uint16_t>(reference+0x62,index?index-1:0xffff);
            wr<uint64_t>(activationOwner+0xb000+index*8,reference);
            wr<uint16_t>(activationOwner+0xc000+index*2,0xffff);
        }
        wr<uint8_t>(activationOwner+0xd078,caseIndex%5?1:0);
        wr<uint8_t>(activationOwner+0xd079,(caseIndex/5)&1);wr<uint8_t>(activationOwner+0xd07a,0);
        wr<uint32_t>(base+0x3fa3284,uint32_t(random()));
        wr<uint8_t>(base+0x3fa02a8,caseIndex%2);wr<uint8_t>(base+0x3fa3288,caseIndex%3);
        wr<uint32_t>(base+0x3fa37bc,uint32_t(random()));wr<uint32_t>(base+0x3fa37c0,uint32_t(random()));
        services.registryUpdate=true;
        for(unsigned cycle=0;cycle<2;++cycle) {
            // Retained manager, references and queue survive a real enable/disable transition.
            wr<uint8_t>(base+0x3fa3280,uint8_t(((caseIndex/10)+cycle)&1));
            for(auto routine:std::array<uint32_t,2>{0xa839b0,0xa83ae0}) {
                currentRoot=routine;auto input=entityInput;input.g[1]=activationOwner;input.g[4]=rootRsp;
                input.g[2]=uint32_t(caseIndex%3?random():caseIndex&1?0xffffffffu:0);
                const auto before=state;const auto beforeStack=stack;const auto beforeGlobals=saveGlobals();
                std::array<uint8_t,sizeof gd::g_tls_block> beforeTls{};std::memcpy(beforeTls.data(),gd::g_tls_block,beforeTls.size());
                events.clear();entityInput=input;entityTarget=base+routine;
                // These native updates use only integer SIMD. Portable setcsr requires GTA's nearest mode.
                const auto csr=0x1f80u|(caseIndex&4?0x8040:0);simd::setcsr(csr);
                entityNativeInvoke();entityOutput.g[4]-=8;
                const auto expected=state;const auto expectedStack=stack;const auto expectedGlobals=saveGlobals();const auto expectedEvents=events;
                std::array<uint8_t,sizeof gd::g_tls_block> expectedTls{};std::memcpy(expectedTls.data(),gd::g_tls_block,expectedTls.size());
                state=before;stack=beforeStack;restoreGlobals(beforeGlobals);std::memcpy(gd::g_tls_block,beforeTls.data(),beforeTls.size());
                wr<uint64_t>(rootRsp,rd<uint64_t>(ptr(expectedStack)+stack.size()-0x108));
                events.clear();auto actual=input;simd::setcsr(csr);tse::traffic::WorldEntityHelper(actual,base+routine);
                auto check=[&](bool pass,const char* what) {++checks;if(!pass&&bad++<8)std::printf("registry update%x case%u cycle%u %s differs\n",routine,caseIndex,cycle,what);};
                check(state==expected,"whole manager/owners/references/retire queue/padding");
                check(stack==expectedStack,"whole guest stack");check(saveGlobals()==expectedGlobals,"whole globals");
                check(events==expectedEvents,"fullCPU clock descriptor/callback order");
                check(std::memcmp(gd::g_tls_block,expectedTls.data(),expectedTls.size())==0,"actual TLS");
                for(unsigned r=0;r<16;++r) {
                    check(actual.g[r]==entityOutput.g[r],("g"+std::to_string(r)).c_str());
                    check(std::memcmp(&actual.x[r],&entityOutput.x[r],16)==0,("x"+std::to_string(r)).c_str());
                }
                enabled+=!before.manager[0xd079]&&state.manager[0xd079];
                disabled+=before.manager[0xd079]&&!state.manager[0xd079];
                const auto beforeQueue=rd<uint32_t>(ptr(before.backend)+0x1008),afterQueue=rd<uint32_t>(ptr(state.backend)+0x1008);
                queued+=afterQueue-beforeQueue;
                for(const auto& event:events) {
                    const auto after=rd<uint64_t>(ptr(event.payload)+0xb8);
                    filtered+=after==0xa83abb;ownerUpdates+=after==0xa83a8d;
                    referenceReleases+=after==0xa83b37;backendUpdates+=after==0xa83c72;
                    sourceDrains+=event.target==0xa83720;sourceUpdates+=event.target==0xa83d40;
                    fullQueues+=after==0xa83b37&&afterQueue==512;
                }
                entityInput=actual;++calls;
            }
        }
        services.registryUpdate=false;
    }
    for(const auto& [target,original]:patched)std::memcpy(reinterpret_cast<void*>(base+target),original.data(),original.size());
    std::printf("native registry updates: %llu retained roots/%llu enable+%llu disable/%llu filter+%llu owner updates/%llu source drains+%llu source updates/%llu reference releases+%llu queued+%llu full-queue releases/%llu backend updates/%llu wholeCPU-stack-TLS-state-order checks/%llu differences%s (canonical setup SIMD, actual NULL locks; source/virtual terminals controlled)\n",
        (unsigned long long)calls,(unsigned long long)enabled,(unsigned long long)disabled,(unsigned long long)filtered,
        (unsigned long long)ownerUpdates,(unsigned long long)sourceDrains,(unsigned long long)sourceUpdates,
        (unsigned long long)referenceReleases,(unsigned long long)queued,(unsigned long long)fullQueues,
        (unsigned long long)backendUpdates,(unsigned long long)checks,(unsigned long long)bad,bad?"":" PASS");
    return bad||calls!=40000||!enabled||!disabled||!filtered||!ownerUpdates||!sourceDrains||!sourceUpdates||
        !referenceReleases||!queued||!fullQueues||!backendUpdates?1:0;
}

int contactActivation() {
    alignas(16) static std::array<uint8_t,0xd080> manager{};
    alignas(16) static std::array<std::array<uint8_t,0x20>,2049> objects{};
    alignas(16) static std::array<uint8_t,0x10000> stack{},hostStack{};
    activationOwner=ptr(manager);rootRsp=ptr(stack)+stack.size()-0x108;
    entityServiceRsp=ptr(hostStack)+hostStack.size()-0x100;
    std::mt19937_64 random(0xa875203fa3278);
    std::mt19937_64 objectRandom(0x20e7a10a87520);
    tse::traffic::TrafficServiceScope scope(services);services.registryActivation=true;
    constexpr std::array<uint32_t,3> boundaries{0xa87810,0xa839b0,0xa83ae0};
    std::array<std::array<uint8_t,14>,3> saved;
    for(unsigned index=0;index<boundaries.size();++index) {
        std::memcpy(saved[index].data(),reinterpret_cast<void*>(base+boundaries[index]),14);
        patch(base+boundaries[index],reinterpret_cast<uint64_t>(&entityNativeCall));
    }
    uint64_t checks=0,bad=0,calls=0,cold=0,warm=0,rejected=0,changedRead=0,callbackWarm=0;
    uint64_t constructedManagers=0,constructedObjects=0,registeredObjects=0,removedObjects=0,fullRegistries=0,rejectedObjects=0;
    for(unsigned caseIndex=0;caseIndex<10000;++caseIndex) {
        scenario=caseIndex;currentRoot=0xa87520;
        for(auto& byte:manager)byte=uint8_t(random());for(auto& byte:stack)byte=uint8_t(random());
        for(auto& g:entityInput.g)g=random();
        for(auto& x:entityInput.x) {
            std::array<uint64_t,2> words{random(),random()};std::memcpy(&x,words.data(),16);
        }
        wr<uint8_t>(activationOwner+0xd078,uint8_t(caseIndex%3?0:caseIndex&1?1:0xff));
        const auto metadata=caseIndex%5!=0,callbackInitialized=caseIndex%13==0;
        const auto initialized=callbackInitialized||rd<uint8_t>(activationOwner+0xd078)!=0;
        const auto firstTick=uint32_t(random());wr<uint32_t>(base+0x3fa0514,firstTick);
        wr<uint64_t>(base+0x3fa3278,caseIndex%2?activationOwner:0);
        entityInput.g[1]=activationOwner;entityInput.g[4]=rootRsp;
        const auto input=entityInput;const auto before=manager;const auto beforeStack=stack;
        const auto beforeGlobals=saveGlobals();
        std::array<uint8_t,sizeof gd::g_tls_block> beforeTls{};std::memcpy(beforeTls.data(),gd::g_tls_block,beforeTls.size());
        events.clear();entityTarget=base+0xa87520;entityNativeInvoke();entityOutput.g[4]-=8;
        const auto expected=manager;const auto expectedStack=stack;const auto expectedGlobals=saveGlobals();const auto expectedEvents=events;
        std::array<uint8_t,sizeof gd::g_tls_block> expectedTls{};std::memcpy(expectedTls.data(),gd::g_tls_block,expectedTls.size());
        manager=before;stack=beforeStack;restoreGlobals(beforeGlobals);std::memcpy(gd::g_tls_block,beforeTls.data(),beforeTls.size());
        wr<uint64_t>(rootRsp,rd<uint64_t>(ptr(expectedStack)+stack.size()-0x108));
        events.clear();auto actual=input;tse::traffic::WorldEntityHelper(actual,base+0xa87520);
        auto check=[&](bool pass,const char* what) {
            ++checks;if(!pass&&bad++<8)std::printf("activation case%u %s differs\n",caseIndex,what);
        };
        check(manager==expected,"whole retained registry/padding");check(stack==expectedStack,"whole guest stack");
        check(saveGlobals()==expectedGlobals,"whole globals");check(events==expectedEvents,"fullCPU descriptor/callback order");
        check(std::memcmp(gd::g_tls_block,expectedTls.data(),expectedTls.size())==0,"actual TLS");
        for(unsigned r=0;r<16;++r) {
            check(actual.g[r]==entityOutput.g[r],("g"+std::to_string(r)).c_str());
            check(std::memcmp(&actual.x[r],&entityOutput.x[r],16)==0,("x"+std::to_string(r)).c_str());
        }
        check(events.size()==unsigned(metadata?3:1),"required metadata/update count");
        check(actual.g[0]==uint32_t(metadata?0xface007f:0xface0000),"raw native status retained");
        if(metadata&&!initialized) {
            check(rd<uint64_t>(activationOwner+0xd070)==0xffff0000ffffull,"native empty heads/counts");
            check(rd<uint32_t>(activationOwner+0xd018)==0,"native source free head");
            check(rd<uint8_t>(activationOwner+0xd078)==1&&rd<uint64_t>(base+0x3fa3278)==activationOwner,"actual registry published");
            for(unsigned index=0;index<2048;++index) {
                check(rd<uint16_t>(activationOwner+0xa000+index*2)==index,"actual entity free IDs");
                check(rd<uint16_t>(activationOwner+index*4)==(index<2047?index+1:0xffff),"actual source free IDs");
            }
            for(unsigned index=0;index<512;++index)check(rd<uint16_t>(activationOwner+0xc000+index*2)==index,"actual reference free IDs");
            const std::array<uint8_t,0x1000> zero{};
            check(std::memcmp(reinterpret_cast<void*>(activationOwner+0xb000),zero.data(),zero.size())==0,"native cleared reference slots");++cold;
        } else {
            check(std::memcmp(manager.data(),before.data(),0xd078)==0,"warm/rejected retained storage");
            if(metadata)++warm;else ++rejected;
        }
        if(metadata) {
            check(events[1].target==0xa839b0&&events[2].target==0xa83ae0,"native update order");
            check(uint32_t(events[1].g[2])==firstTick&&uint32_t(events[2].g[2])==uint32_t(firstTick+scenario+1),"actual tick reread after callback");++changedRead;
        }
        if(metadata&&!initialized) {
            // a834c0 initializes first-slot links; a87520 deliberately leaves those bytes untouched.
            // Reuse the canonical boot constructor as fixture preparation, then compare a new activation.
            // The original10000 randomized activation inputs above remain unchanged.
            auto constructorInput=entityOutput;constructorInput.g[1]=activationOwner;constructorInput.g[4]=rootRsp;
            tse::boot::CallbackRegisters constructorRegisters;
            std::memcpy(constructorRegisters.xmm.data(),constructorInput.x,sizeof constructorInput.x);
            std::memcpy(constructorRegisters.gpr.data(),constructorInput.g,sizeof constructorInput.g);
            tse::boot::runCallback(rootRsp,base+0xa834c0,constructorRegisters);++constructedManagers;
            std::memcpy(entityOutput.x,constructorRegisters.xmm.data(),sizeof entityOutput.x);
            std::memcpy(entityOutput.g,constructorRegisters.gpr.data(),sizeof entityOutput.g);
            for(auto& object:objects)for(auto& byte:object)byte=uint8_t(objectRandom());
            auto exerciseObject=[&](uint32_t routine,uint64_t owner) {
                currentRoot=routine;auto input=entityOutput;input.g[1]=owner;input.g[4]=rootRsp;
                const auto beforeManager=manager;const auto beforeObjects=objects;const auto beforeStack=stack;
                const auto beforeGlobals=saveGlobals();
                std::array<uint8_t,sizeof gd::g_tls_block> beforeTls{};std::memcpy(beforeTls.data(),gd::g_tls_block,beforeTls.size());
                events.clear();entityInput=input;entityTarget=base+routine;entityNativeInvoke();entityOutput.g[4]-=8;
                const auto expectedManager=manager;const auto expectedObjects=objects;const auto expectedStack=stack;
                const auto expectedGlobals=saveGlobals();const auto expectedEvents=events;
                std::array<uint8_t,sizeof gd::g_tls_block> expectedTls{};std::memcpy(expectedTls.data(),gd::g_tls_block,expectedTls.size());
                manager=beforeManager;objects=beforeObjects;stack=beforeStack;restoreGlobals(beforeGlobals);
                std::memcpy(gd::g_tls_block,beforeTls.data(),beforeTls.size());
                wr<uint64_t>(rootRsp,rd<uint64_t>(ptr(expectedStack)+stack.size()-0x108));
                events.clear();auto actual=input;
                if(routine==0xa87520||routine==0x20e7a30)tse::traffic::WorldEntityHelper(actual,base+routine);
                else {
                    tse::boot::CallbackRegisters registers;
                    std::memcpy(registers.xmm.data(),actual.x,sizeof actual.x);std::memcpy(registers.gpr.data(),actual.g,sizeof actual.g);
                    tse::boot::runCallback(rootRsp,base+routine,registers);
                    std::memcpy(actual.x,registers.xmm.data(),sizeof actual.x);std::memcpy(actual.g,registers.gpr.data(),sizeof actual.g);
                }
                check(manager==expectedManager,"constructed registry after real object call");
                check(objects==expectedObjects,"every constructed object/padding");
                check(stack==expectedStack,"constructed object whole guest stack");
                check(saveGlobals()==expectedGlobals,"constructed object globals");
                check(events==expectedEvents,"constructed object service order");
                check(std::memcmp(gd::g_tls_block,expectedTls.data(),expectedTls.size())==0,"constructed object TLS");
                for(unsigned r=0;r<16;++r) {
                    check(actual.g[r]==entityOutput.g[r],("constructed g"+std::to_string(r)).c_str());
                    check(std::memcmp(&actual.x[r],&entityOutput.x[r],16)==0,("constructed x"+std::to_string(r)).c_str());
                }
            };
            exerciseObject(0xa87520,activationOwner);
            check(rd<uint64_t>(activationOwner+0xd070)==0xffff0000ffffull,"constructed native empty heads/counts");
            for(unsigned index=0;index<2048;++index)
                check(rd<uint32_t>(activationOwner+0x2008+index*16)==0xffffffffu,"actual constructor initializes slot links");
            // The nullable lock field and external deferred queue headers are explicit test inputs.
            wr<uint64_t>(activationOwner+0xd020,0);
            wr<uint32_t>(base+0x4f40330,0);wr<uint32_t>(base+0x4f3ff20,0);
            services.registryLifetime=true;
            const unsigned count=caseIndex%1000==1?2049:8;fullRegistries+=count==2049;
            for(unsigned index=0;index<count;++index) {
                const auto object=ptr(objects[index]);exerciseObject(0x20e7a10,object);++constructedObjects;
                check(rd<uint32_t>(object+8)==0xffffffff,"actual constructor clears both handles");
                exerciseObject(0x20e7b00,object);
                check(rd<uint16_t>(object+8)==(index<2048?index:0xffff),"native produced registry index");
                if(index<2048)++registeredObjects;else ++rejectedObjects;
            }
            check(rd<uint16_t>(activationOwner+0xd072)==std::min(count,2048u),"native registration count");
            for(unsigned index=count;index-->0;) {
                exerciseObject(0x20e7a30,ptr(objects[index]));removedObjects+=index<2048;
                check(rd<uint16_t>(ptr(objects[index])+8)==0xffff,"actual destruction unregisters owner");
                check(rd<uint64_t>(rootRsp-8)==base+0x46212,"constructed object actual guard stack");
            }
            check(rd<uint16_t>(activationOwner+0xd072)==0&&rd<uint16_t>(activationOwner+0xd070)==0xffff,"actual registry lifetime emptied");
            for(unsigned index=0;index<std::min(count,2048u);++index)
                check(rd<uint64_t>(activationOwner+0x2000+index*16)==0,"every actual registered slot released");
            services.registryLifetime=false;currentRoot=0xa87520;
        }
        callbackWarm+=metadata&&callbackInitialized;++calls;
    }
    services.registryActivation=false;
    for(unsigned index=0;index<boundaries.size();++index)std::memcpy(reinterpret_cast<void*>(base+boundaries[index]),saved[index].data(),14);
    std::printf("actual registry activation: %llu roots/%llu cold/%llu warm/%llu rejected/%llu callback-warm/%llu tick rereads/%llu wholeCPU-stack-TLS-state-order checks/%llu differences%s (metadata/update services required)\n",
        (unsigned long long)calls,(unsigned long long)cold,(unsigned long long)warm,(unsigned long long)rejected,
        (unsigned long long)callbackWarm,(unsigned long long)changedRead,(unsigned long long)checks,(unsigned long long)bad,bad?"":" PASS");
    std::printf("constructed registry objects: %llu boot-produced managers/%llu native base constructors/%llu actual registrations/%llu removals/%llu full2048 lifetimes/%llu capacity rejections (boot manager preparation+constructor/register SIMD; actual NULL-lock guard)\n",
        (unsigned long long)constructedManagers,(unsigned long long)constructedObjects,(unsigned long long)registeredObjects,(unsigned long long)removedObjects,
        (unsigned long long)fullRegistries,(unsigned long long)rejectedObjects);
    return bad||calls!=10000||!cold||!warm||!rejected||!callbackWarm||!changedRead||constructedManagers!=cold||!constructedObjects||
        registeredObjects!=removedObjects||!registeredObjects||!fullRegistries||!rejectedObjects?1:0;
}

int contactConstruction() {
    alignas(16) static std::array<uint8_t,0x10000> stack{},hostStack{};
    rootRsp=ptr(stack)+stack.size()-0x108;
    entityServiceRsp=ptr(hostStack)+hostStack.size()-0x100;
    std::mt19937_64 random(0x1db885020e7a10);
    tse::traffic::TrafficServiceScope scope(services);
    uint64_t checks=0,bad=0,calls=0,cold=0,warm=0,configured=0,allocated=0,exhausted=0;
    uint64_t destroyed=0,referenceReleases=0,sourceReleases=0,registryRemovals=0,handleRemovals=0;
    uint64_t queueAppends=0,capacityScans=0,clearedQueuedSources=0;
    std::vector<unsigned> referenceSlots;
    for(unsigned index=0;index<32;++index) {
        for(unsigned start:{0x10660u,0x10250u})referenceSlots.push_back(start-index*0x20);
        for(unsigned start:{0xfdc8u,0xfdc0u})referenceSlots.push_back(start-index*0xb0);
        referenceSlots.push_back(0xe808-index*0x50);
        referenceSlots.push_back(0xdd40-index*0x30);referenceSlots.push_back(0xd700-index*0x30);
    }
    for(unsigned index=0;index<300;++index) {
        referenceSlots.push_back(0xce38-index*0xb0);referenceSlots.push_back(0xce30-index*0xb0);
    }
    auto storageCopy=[](uint64_t owner) {
        std::array<uint8_t,0x10a10> storage{};
        std::memcpy(storage.data(),reinterpret_cast<void*>(owner),storage.size());return storage;
    };
    for(unsigned caseIndex=0;caseIndex<400;++caseIndex) {
        scenario=caseIndex;setup();
        // CRT1e3ae59 constructs the embedded global; caller-owned storage is also legal for the fullCPU API.
        const auto owner=caseIndex%2?base+0x499e3e0:ptr(heap.manager);
        for(unsigned offset=0;offset<0x10a10;offset+=4)wr<uint32_t>(owner+offset,uint32_t(random()));
        for(unsigned phase=0;phase<3;++phase) {
            // Initialized native TLS is an input. Warm construction preserves these live header words.
            gd::g_tls_block[0x638]=uint8_t(1+(caseIndex%255));
            wr<uint64_t>(reinterpret_cast<uint64_t>(gd::g_tls_block)+0x7c0,phase==1?ptr(heap.entities[31]):0);
            if(phase==1) {
                for(unsigned offset=0x50;offset<0x78;offset+=4)
                    wr<uint32_t>(owner+offset,uint32_t(random()));
                wr<uint32_t>(owner+0xd11c,uint32_t(random()));
                wr<uint32_t>(owner+0xd764,uint32_t(random()));
            }
            for(auto& byte:stack)byte=uint8_t(random());
            for(auto& g:entityInput.g)g=random();
            for(auto& x:entityInput.x) {
                std::array<uint32_t,4> words;for(auto& word:words)word=uint32_t(random());
                std::memcpy(&x,words.data(),16);
            }
            entityInput.g[1]=owner;entityInput.g[4]=rootRsp;
            const auto input=entityInput;const auto before=heap;
            const auto beforeStorage=storageCopy(owner);
            const auto beforeStack=stack;const auto beforeGlobals=saveGlobals();
            std::array<uint8_t,sizeof gd::g_tls_block> beforeTls{};
            std::memcpy(beforeTls.data(),gd::g_tls_block,beforeTls.size());
            simd::setcsr(caseIndex&1?0x9f80:0x1f80);
            entityTarget=base+0x1db8850;entityNativeInvoke();entityOutput.g[4]-=8;
            const auto expected=heap;const auto expectedStack=stack;const auto expectedGlobals=saveGlobals();
            const auto expectedStorage=storageCopy(owner);
            std::array<uint8_t,sizeof gd::g_tls_block> expectedTls{};
            std::memcpy(expectedTls.data(),gd::g_tls_block,expectedTls.size());
            heap=before;stack=beforeStack;restoreGlobals(beforeGlobals);
            std::memcpy(reinterpret_cast<void*>(owner),beforeStorage.data(),beforeStorage.size());
            std::memcpy(gd::g_tls_block,beforeTls.data(),beforeTls.size());
            wr<uint64_t>(rootRsp,rd<uint64_t>(reinterpret_cast<uint64_t>(expectedStack.data())+stack.size()-0x108));
            auto actual=input;simd::setcsr(caseIndex&1?0x9f80:0x1f80);
            tse::physics::initializeContactManager(actual,reinterpret_cast<uint64_t>(gd::g_teb));
            auto check=[&](bool pass,const char* what) {
                ++checks;if(!pass&&bad++<8)std::printf("contact construction case%u phase%u %s differs\n",caseIndex,phase,what);
            };
            check(heap==expected,"whole state/padding");check(stack==expectedStack,"whole guest stack");
            check(storageCopy(owner)==expectedStorage,"whole caller storage");
            check(saveGlobals()==expectedGlobals,"globals");
            check(std::memcmp(gd::g_tls_block,expectedTls.data(),expectedTls.size())==0,"actual TLS");
            for(unsigned r=0;r<16;++r) {
                check(actual.g[r]==entityOutput.g[r],("g"+std::to_string(r)).c_str());
                check(std::memcmp(&actual.x[r],&entityOutput.x[r],16)==0,("x"+std::to_string(r)).c_str());
            }
            check(actual.g[0]==owner,"native returned owner");
            check(rd<uint16_t>(owner+0xcec0)==0,"constructed contact pool");
            if(phase==1) {
                const auto retained=std::memcmp(reinterpret_cast<void*>(owner+0x50),beforeStorage.data()+0x50,0x28)==0&&
                    rd<uint32_t>(owner+0xd11c)==rd<uint32_t>(ptr(beforeStorage)+0xd11c)&&
                    rd<uint32_t>(owner+0xd764)==rd<uint32_t>(ptr(beforeStorage)+0xd764);
                check(retained,"warm preserved headers");warm+=retained;
            }else {
                const std::array<uint8_t,0x28> zero{};
                const auto cleared=std::memcmp(reinterpret_cast<void*>(owner+0x50),zero.data(),zero.size())==0&&
                    rd<uint32_t>(owner+0xd11c)==0&&rd<uint32_t>(owner+0xd764)==0;
                check(cleared,"cold cleared headers");cold+=cleared;
            }
            ++calls;
        }
        // Configure actual constructed state. Only authored resource/backend services are controlled.
        const auto materials=ptr(heap.materialManager);wr<uint64_t>(materials,ptr(heap.vtable));
        wr<uint32_t>(materials+0x18,caseIndex%9);wr<uint64_t>(materials+0x10,caseIndex%3?7:0xffff);
        for(unsigned j=0;j<8;++j) {
            wr<uint64_t>(ptr(heap.materialRows[j])+0x10,ptr(heap.models[j]));
            wr<uint32_t>(ptr(heap.materialRows[j])+0x30,(caseIndex+j)%4?20+j:0x40|(caseIndex&3));
        }
        wr<uint16_t>(base+0x499df1a,uint16_t(caseIndex%3?8:0));wr<uint16_t>(base+0x499df18,uint16_t(random()));
        std::vector<std::pair<uint32_t,std::array<uint8_t,14>>> patched;
        for(auto site:sites)if(site.after>=0x1db95cf&&site.after<=0x1db9bed&&site.target!=0xa4b5b0) {
            const auto target=bodyTarget(site.target);
            if(std::find_if(patched.begin(),patched.end(),[&](const auto& entry){return entry.first==target;})!=patched.end())continue;
            std::array<uint8_t,14> original{};std::memcpy(original.data(),reinterpret_cast<void*>(base+target),original.size());
            patched.emplace_back(target,original);patch(base+target,reinterpret_cast<uint64_t>(&entityNativeCall));
        }
        services.constructedManager=true;
        auto exercise=[&](uint32_t target,LiftCpu input) {
            currentRoot=target;input.g[1]=owner;input.g[4]=rootRsp;
            const auto before=heap;const auto beforeStorage=storageCopy(owner);const auto beforeStack=stack;
            const auto beforeGlobals=saveGlobals();
            std::array<uint8_t,sizeof gd::g_tls_block> beforeTls{};std::memcpy(beforeTls.data(),gd::g_tls_block,beforeTls.size());
            events.clear();entityInput=input;entityTarget=base+target;entityNativeInvoke();entityOutput.g[4]-=8;
            const auto expected=heap;const auto expectedStorage=storageCopy(owner);const auto expectedStack=stack;
            const auto expectedGlobals=saveGlobals();const auto expectedEvents=events;
            std::array<uint8_t,sizeof gd::g_tls_block> expectedTls{};std::memcpy(expectedTls.data(),gd::g_tls_block,expectedTls.size());
            heap=before;stack=beforeStack;restoreGlobals(beforeGlobals);
            std::memcpy(reinterpret_cast<void*>(owner),beforeStorage.data(),beforeStorage.size());
            std::memcpy(gd::g_tls_block,beforeTls.data(),beforeTls.size());
            wr<uint64_t>(rootRsp,rd<uint64_t>(reinterpret_cast<uint64_t>(expectedStack.data())+stack.size()-0x108));
            events.clear();auto actual=input;
            if(target==0x1db9580)tse::physics::configureContactManager(actual,reinterpret_cast<uint64_t>(gd::g_teb));
            else if(target==0x1db9290)tse::physics::destroyContactManager(actual,reinterpret_cast<uint64_t>(gd::g_teb));
            else if(target==0x1db94b0)tse::physics::destroyGlobalContactManager(actual,reinterpret_cast<uint64_t>(gd::g_teb));
            else tse::physics::runSlicePhysics(actual,base+target,reinterpret_cast<uint64_t>(gd::g_teb));
            auto check=[&](bool pass,const char* what) {
                ++checks;if(!pass&&bad++<8)std::printf("constructed contact case%u root%x %s differs\n",caseIndex,target,what);
            };
            check(heap==expected,"whole state");check(storageCopy(owner)==expectedStorage,"whole caller storage");
            check(stack==expectedStack,"whole guest stack");check(saveGlobals()==expectedGlobals,"globals");
            check(events==expectedEvents,"required service CPU/payload/order");
            check(std::memcmp(gd::g_tls_block,expectedTls.data(),expectedTls.size())==0,"actual TLS");
            for(unsigned r=0;r<16;++r) {
                check(actual.g[r]==entityOutput.g[r],("g"+std::to_string(r)).c_str());
                check(std::memcmp(&actual.x[r],&entityOutput.x[r],16)==0,("x"+std::to_string(r)).c_str());
            }
            return actual;
        };
        auto input=entityOutput;exercise(0x1db9580,input);++configured;
        const unsigned allocations=caseIndex%31==0?301:2;
        for(unsigned index=0;index<allocations;++index) {
            input=entityOutput;input.g[2]=ptr(heap.contactHeader);const auto actual=exercise(0x1dbefc0,input);
            const auto correct=index<300?actual.g[0]==owner+0x80+index*0xb0&&rd<uint16_t>(owner+0xcec0)==index+1:
                actual.g[0]==0&&rd<uint16_t>(owner+0xcec0)==300;
            ++checks;if(!correct&&bad++<8)std::printf("constructed contact case%u pool index%u differs\n",caseIndex,index);
            if(actual.g[0])++allocated;else ++exhausted;
        }
        for(const auto& [target,original]:patched)std::memcpy(reinterpret_cast<void*>(base+target),original.data(),original.size());
        patched.clear();
        // Explicit legal references; runtime must supply the actual registry producer.
        unsigned populated=0;
        for(unsigned index=0;index<referenceSlots.size();++index) {
            const auto reference=(caseIndex+index)%5?ptr(heap.entities[index%heap.entities.size()]):0;
            wr<uint64_t>(owner+referenceSlots[index],reference);populated+=reference!=0;
        }
        wr<uint64_t>(owner+0x20,caseIndex%3?ptr(heap.components[30]):0);
        const auto registered=caseIndex%3!=0,handled=caseIndex%4!=0;
        wr<uint16_t>(owner+8,registered?uint16_t(caseIndex%128):0xffff);
        wr<uint16_t>(owner+0xa,handled?uint16_t(caseIndex%32768):0xffff);
        constexpr uint32_t capacities[]={0,1,127,128};const auto oldCount=capacities[caseIndex%4];
        wr<uint32_t>(base+0x4f40330,oldCount);
        wr<uint64_t>(base+0x3fa3278,ptr(heap.components[29]));
        for(unsigned index=0;index<128;++index)wr<uint64_t>(base+0x4f3ff30+index*8,random());
        constexpr uint32_t sourceCounts[]={0,1,255,256};const auto sourceCount=sourceCounts[(caseIndex/4)%4];
        wr<uint32_t>(base+0x4f3ff20,sourceCount);
        unsigned matches=0;
        for(unsigned index=0;index<256;++index) {
            const auto matchesOwner=(caseIndex+index)%3==0;
            wr<uint64_t>(base+0x4f33f20+index*0xc0+0xb0,matchesOwner?owner:ptr(heap.entities[index%32]));
            matches+=index<sourceCount&&matchesOwner;
        }
        for(uint32_t target:{0x33580u,0x1fabcc0u,0xa84250u,0xa9c120u}) {
            std::array<uint8_t,14> original{};std::memcpy(original.data(),reinterpret_cast<void*>(base+target),original.size());
            patched.emplace_back(target,original);patch(base+target,reinterpret_cast<uint64_t>(&entityNativeCall));
        }
        input=entityOutput;const auto actual=exercise(caseIndex%2?0x1db94b0:0x1db9290,input);++destroyed;
        auto check=[&](bool pass,const char* what) {
            ++checks;if(!pass&&bad++<8)std::printf("constructed teardown case%u %s differs\n",caseIndex,what);
        };
        unsigned actualReferences=0,actualSources=0,actualRegistry=0,actualHandles=0;
        for(const auto& event:events) {
            actualReferences+=event.target==0x33580;actualSources+=event.target==0x1fabcc0;
            actualRegistry+=event.target==0xa84250;actualHandles+=event.target==0xa9c120;
        }
        check(actualReferences==populated,"every populated reference released");
        check(actualSources==unsigned(caseIndex%3!=0),"optional source released");
        check(actualRegistry==unsigned(registered),"actual registry removal");
        check(actualHandles==unsigned(handled),"actual handle removal");
        referenceReleases+=actualReferences;sourceReleases+=actualSources;
        registryRemovals+=actualRegistry;handleRemovals+=actualHandles;
        for(auto offset:referenceSlots)check(rd<uint64_t>(owner+offset)==0,"all reference slots cleared");
        check(rd<uint64_t>(owner)==base+0x272d5f0,"native base vtable");
        check(rd<uint16_t>(owner+8)==0xffff&&rd<uint16_t>(owner+0xa)==0xffff,"native handles cleared");
        check(actual.g[1]==owner,"native base retained owner");
        check(rd<uint64_t>(rootRsp-8)==base+0x46212,"protected tail actual stack write");
        if(registered&&oldCount<128) {
            check(rd<uint32_t>(base+0x4f40330)==oldCount+1&&rd<uint64_t>(base+0x4f3ff30+oldCount*8)==owner,"deferred destructor appended");
            ++queueAppends;
        } else if(registered) {
            ++capacityScans;clearedQueuedSources+=matches;
            for(unsigned index=0;index<sourceCount;++index)
                check(rd<uint64_t>(base+0x4f33f20+index*0xc0+0xb0)!=owner,"capacity scan removed matching sources");
            check(rd<uint32_t>(base+0x4f40330)==128,"full deferred queue unchanged");
        }
        services.constructedManager=false;
        for(const auto& [target,original]:patched)std::memcpy(reinterpret_cast<void*>(base+target),original.data(),original.size());
    }
    std::printf("contact construction: %llu canonical boot calls/%llu cold clears+%llu warm preserves/%llu configurations/%llu actual allocations+%llu exhausted/%llu wholeCPU-stack-TLS-state checks/%llu differences%s (initialized TLS/resource inputs; boot constructor SIMD)\n",
        (unsigned long long)calls,(unsigned long long)cold,(unsigned long long)warm,
        (unsigned long long)configured,(unsigned long long)allocated,(unsigned long long)exhausted,
        (unsigned long long)checks,(unsigned long long)bad,bad?"":" PASS");
    std::printf("contact teardown: %llu retained managers/%llu reference releases/%llu optional sources/%llu registry+%llu handle removals/%llu queued+%llu capacity scans/%llu cleared source aliases\n",
        (unsigned long long)destroyed,(unsigned long long)referenceReleases,(unsigned long long)sourceReleases,
        (unsigned long long)registryRemovals,(unsigned long long)handleRemovals,
        (unsigned long long)queueAppends,(unsigned long long)capacityScans,(unsigned long long)clearedQueuedSources);
    return bad||calls!=1200||cold!=800||warm!=400||configured!=400||!allocated||exhausted!=13||
        destroyed!=400||!referenceReleases||!sourceReleases||!registryRemovals||!handleRemovals||!queueAppends||!capacityScans||!clearedQueuedSources?1:0;
}
}
namespace {
int explosionWaveProducer() {
    struct alignas(16) State {
        std::array<uint8_t,0x50> wave{};
        alignas(16) std::array<uint8_t,0x80> sourceInstance{},hitInstance{};
        std::array<uint8_t,0x1b0> source{};
        std::array<uint8_t,0x1800> owner{};
        std::array<uint8_t,0x600> model{};
        std::array<uint8_t,0x100> intelligence{},level{};
        std::array<std::array<uint8_t,0x30>,3> levelObjects{};
        std::array<std::array<uint8_t,0x88>,3> metadata{};
        alignas(16) std::array<std::array<uint8_t,0x1800>,3> passengers{};
        std::array<std::array<uint8_t,0x100>,3> passengerControls{},passengerLinks{};
        alignas(16) std::array<std::array<uint8_t,0x80>,3> passengerInstances{};
        std::array<uint8_t,0x20> restriction{};
        std::array<std::array<uint8_t,0x28>,3> sourceKinds{};
        std::array<uint64_t,3> sourceKindPointers{};
        bool operator==(const State& other) const {return std::memcmp(this,&other,sizeof *this)==0;}
    } state;
    // Adjacent queue/metadata guards, live dictionary header and override byte remain visible.
    constexpr std::array<Global,3> waveGlobals{{{0x47ca650,0x10b0},{0x47ce460,0x30},{0x29cb211,1}}};
    auto save=[&] {
        std::vector<uint8_t> bytes;
        for(auto span:waveGlobals) {
            const auto* source=reinterpret_cast<const uint8_t*>(base+span.rva);
            bytes.insert(bytes.end(),source,source+span.size);
        }
        return bytes;
    };
    auto restore=[&](const std::vector<uint8_t>& bytes) {
        size_t offset=0;for(auto span:waveGlobals){std::memcpy(reinterpret_cast<void*>(base+span.rva),bytes.data()+offset,span.size);offset+=span.size;}
    };
    std::array<uint32_t,8> targets{0x111d700,0x1827e40,0x33e90,0x1828000,0xb846d0,0x33580,0xe90c30,0xe7f760};
    std::array<std::array<uint8_t,14>,8> original{};
    for(unsigned index=0;index<targets.size();++index) {
        std::memcpy(original[index].data(),reinterpret_cast<void*>(base+targets[index]),14);
        patch(base+targets[index],reinterpret_cast<uint64_t>(&entityNativeCall));
    }
    alignas(16) std::array<uint8_t,0x2000> stack{};
    alignas(16) std::array<uint8_t,0x10000> hostStack{};
    rootRsp=ptr(stack)+stack.size()-0x108;
    entityServiceRsp=ptr(hostStack)+hostStack.size()-0x100;services.explosionWave=true;
    services.waveQueries=services.wavePredicates=services.wavePassengers=services.waveInstances=0;
    tse::NativeTebScope thread(gd::g_teb);tse::traffic::TrafficServiceScope callbacks(services);
    std::mt19937_64 random(0x18276501827580ull);
    uint64_t calls=0,checks=0,bad=0,queued=0,rejected=0,retained=0,damageEvents=0,references=0,releases=0;
    constexpr std::array<Global,2> completionGlobals{{{0x47cb700,0x670},{0x28d4b58,8}}};
    auto saveCompletion=[&] {
        std::vector<uint8_t> bytes;for(auto span:completionGlobals) {
            const auto* data=reinterpret_cast<const uint8_t*>(base+span.rva);bytes.insert(bytes.end(),data,data+span.size);
        }return bytes;
    };
    auto restoreCompletion=[&](const std::vector<uint8_t>& bytes) {
        size_t offset=0;for(auto span:completionGlobals){std::memcpy(reinterpret_cast<void*>(base+span.rva),bytes.data()+offset,span.size);offset+=span.size;}
    };
    constexpr std::array<uint32_t,3> completionTargets{0x1828490,0x1053e30,0xe8710};
    std::array<std::array<uint8_t,14>,3> completionOriginal{};
    const std::array<uint64_t,3> completionProviders{reinterpret_cast<uint64_t>(&waveProcessGroup),reinterpret_cast<uint64_t>(&waveSubmit),reinterpret_cast<uint64_t>(&waveRelease)};
    for(unsigned index=0;index<completionTargets.size();++index) {
        std::memcpy(completionOriginal[index].data(),reinterpret_cast<void*>(base+completionTargets[index]),14);
        patch(base+completionTargets[index],completionProviders[index]);
    }
    WaveCompletionHost completion;completion.entryRsp=rootRsp;
    using Complete=void(__attribute__((ms_abi)) *)();const auto originalComplete=reinterpret_cast<Complete>(base+0x1828060);
    uint64_t completionFrames=0,completionChecks=0,completionGroups=0,completionRecords=0,completionSubmits=0,completionReleases=0,completionBad=0;

    std::array<uint64_t,8> serviceCalls{};
    constexpr std::array<uint8_t,6> types{0,3,4,5,6,255};
    constexpr std::array<uint32_t,6> ids{0,1,2,3,0xffffffffu,0x7fffffffu};
    constexpr std::array<uint32_t,5> capacities{0,3,254,255,256};
    for(unsigned caseIndex=0;caseIndex<12000;++caseIndex) {
        scenario=caseIndex;
        for(auto span:completionGlobals)std::memset(reinterpret_cast<void*>(base+span.rva),0,span.size);
        wr<uint32_t>(base+0x28d4b5c,caseIndex&1);
        for(size_t offset=0;offset<sizeof state;offset+=8) {
            const auto word=random();std::memcpy(reinterpret_cast<uint8_t*>(&state)+offset,&word,std::min(size_t(8),sizeof state-offset));
        }
        for(auto& byte:stack)byte=uint8_t(random());
        for(auto span:waveGlobals)for(unsigned offset=0;offset<span.size;++offset)wr<uint8_t>(base+span.rva+offset,uint8_t(random()));
        const auto wave=ptr(state.wave),instance=ptr(state.hitInstance),source=ptr(state.source),owner=ptr(state.owner);
        wr<uint64_t>(wave+8,ptr(state.sourceInstance));wr<uint64_t>(wave+0x30,source);
        wr<float>(wave+0x20,float(caseIndex%7)/4.0f);
        constexpr std::array<uint32_t,5> strengths{0x40000000,0x40000000,0x3f800000,0,0x7fc00000};
        wr<uint32_t>(wave+0x24,strengths[(caseIndex/97)%strengths.size()]);
        wr<uint64_t>(base+0x4ef0468,ptr(state.level));wr<uint16_t>(ptr(state.level)+0xa,3);
        wr<uint64_t>(ptr(state.level)+0x50,ptr(state.levelObjects));
        wr<uint16_t>(ptr(state.sourceInstance)+0x18,0);wr<uint16_t>(instance+0x18,caseIndex%43?1:3);
        for(auto& row:state.levelObjects) {
            wr<uint32_t>(ptr(row)+0x10,caseIndex%47?3:0);wr<uint32_t>(ptr(row)+0x14,caseIndex%53?3:0);
        }
        wr<uint8_t>(instance+0x1b,caseIndex%59?2:0);
        wr<uint32_t>(instance+0x4c,uint32_t(owner>>32));wr<uint32_t>(instance+0x5c,uint32_t(owner));
        if(caseIndex%61==0){wr<uint32_t>(instance+0x4c,0);wr<uint32_t>(instance+0x5c,0);}
        wr<uint64_t>(source+0x18,caseIndex%67?ptr(state.model):owner);
        wr<uint64_t>(source+8,caseIndex%13?ptr(state.model):owner);
        wr<uint64_t>(source+0x10,caseIndex%11?ptr(state.model):owner);
        const auto id=ids[(caseIndex/3)%ids.size()];wr<uint32_t>(source,id);
        wr<float>(source+0x70,float(1+caseIndex%3));
        wr<uint64_t>(base+0x47cb668,ptr(state.metadata));wr<uint16_t>(base+0x47cb670,3);
        for(unsigned index=0;index<state.metadata.size();++index) {
            const auto row=ptr(state.metadata[index]);wr<float>(row+0x20,float(1+index));
            wr<float>(row+0x38,caseIndex%5?0.0f:1.0f);
            wr<uint8_t>(row+0x59,(caseIndex/7)&1);wr<uint8_t>(row+0x5a,(caseIndex/11)&1);
            wr<uint8_t>(row+0x7b,uint8_t((caseIndex/6)%9));
        }
        wr<float>(base+0x47cb678+0x20,2.0f);wr<float>(base+0x47cb678+0x38,0.0f);
        wr<uint8_t>(base+0x47cb678+0x59,(caseIndex/17)&1);wr<uint8_t>(base+0x47cb678+0x5a,(caseIndex/19)&1);
        wr<uint8_t>(base+0x47cb678+0x7b,uint8_t((caseIndex/6)%9));
        const auto type=types[caseIndex%types.size()];wr<uint8_t>(owner+0x28,type);wr<uint8_t>(owner+0x29,caseIndex%7?2:0);
        wr<uint64_t>(owner+0x20,type==3||caseIndex%5?ptr(state.model):0);wr<uint8_t>(owner+0x2f8,caseIndex%3?0x80:0);
        wr<uint32_t>(ptr(state.model)+0x18,uint32_t(caseIndex));wr<uint32_t>(ptr(state.model)+0x580,caseIndex%2?0x4000:0);
        wr<uint64_t>(owner+0x50,caseIndex%5?ptr(state.intelligence):0);
        wr<uint64_t>(ptr(state.intelligence)+0x48,caseIndex%3?ptr(state.model):0);
        wr<uint64_t>(ptr(state.model),caseIndex%7?owner:0);wr<uint32_t>(ptr(state.model)+0x5c,caseIndex%5?0x402:0);
        wr<uint8_t>(owner+0x14aa,caseIndex%2?0x10:0);wr<uint8_t>(owner+0x1128,caseIndex%3?4:0);
        constexpr std::array<uint32_t,5> ownerFlags{0,0x900,0x10000,0x8000,0x10000};
        wr<uint32_t>(owner+0x188,ownerFlags[(caseIndex/6)%ownerFlags.size()]);
        wr<uint8_t>(owner+0xaec,(caseIndex/11)&1);wr<uint8_t>(owner+0xae6,(caseIndex/7)&1);
        wr<uint8_t>(owner+0xca0,2);wr<uint8_t>(owner+0xca1,caseIndex%5?0:0xff);
        wr<uint64_t>(owner+0xca8,caseIndex%11?ptr(state.model):rd<uint64_t>(source+8));
        wr<uint8_t>(owner+0x147e,caseIndex%2?2:0);wr<uint32_t>(owner+0x1098,uint32_t(caseIndex%7));
        wr<float>(owner+0x280,float(caseIndex%3)-1.0f);
        wr<uint8_t>(base+0x29cb211,(caseIndex/6)%3?1:0);
        for(unsigned index=0;index<3;++index) {
            state.sourceKindPointers[index]=ptr(state.sourceKinds[index]);
            wr<uint32_t>(ptr(state.sourceKinds[index])+0x10,100*(index+1));
            wr<uint32_t>(ptr(state.sourceKinds[index])+0x20,index==0?6:index==1?13:1);
        }
        wr<uint64_t>(base+0x47ce470,ptr(state.sourceKindPointers));wr<uint16_t>(base+0x47ce478,uint16_t(caseIndex%4));
        wr<uint32_t>(source+0x19c,caseIndex%5?100*(1+caseIndex%4):0);
        // Actual CPed vf78 pointer from installed2703400+78; its original getter remains unpatched.
        for(unsigned index=0;index<state.passengers.size();++index) {
            const auto ped=ptr(state.passengers[index]),instance=ptr(state.passengerInstances[index]);
            wr<uint64_t>(ped,base+0x2703400);wr<uint8_t>(ped+0x28,4);
            wr<uint64_t>(ped+0x1430,(caseIndex+index)%5?instance:0);
            wr<uint8_t>(ped+0x144b,(caseIndex+index)%7?0:0x40);
            wr<uint8_t>(ped+0x189,(caseIndex+index)%9?0:9);
            wr<uint32_t>(ped+0x1098,uint32_t((caseIndex/6+index)%7));wr<float>(ped+0x280,float((caseIndex+index)%3)-1.0f);
            wr<uint64_t>(ped+0x50,ptr(state.passengerControls[index]));
            wr<uint64_t>(ptr(state.passengerControls[index])+0x48,ptr(state.passengerLinks[index]));
            wr<uint64_t>(ptr(state.passengerLinks[index])+0x10,index+1<state.passengers.size()?ptr(state.passengers[index+1]):0);
        }
        wr<uint64_t>(ptr(state.model)+8,caseIndex%5?ptr(state.passengers[0]):0);
        wr<uint64_t>(ptr(state.model)+0xb0,caseIndex%5?ptr(state.restriction):0);
        wr<uint64_t>(ptr(state.restriction),ptr(state.restriction));wr<uint8_t>(ptr(state.restriction)+0x13,caseIndex%2?0xff:0);
        for(unsigned index=0;index<16;++index)wr<uint64_t>(owner+0xca8+index*8,index<3&&(caseIndex+index)%4?ptr(state.passengers[index]):0);
        constexpr std::array<uint8_t,4> passengerCounts{0,2,17,0xff};wr<uint8_t>(owner+0xca0,passengerCounts[(caseIndex/6)%4]);
        wr<uint32_t>(owner+0xc28,(caseIndex/6)%3?11:0);
        auto count=capacities[(caseIndex/23)%capacities.size()];
        // The source checks capacity once before its optional extra enqueue: keep both writes within256 rows.
        if(count==255&&type==5)count=254;
        wr<uint32_t>(base+0x47cb660,count);
        for(auto root:std::array<uint32_t,4>{0x1827580,0x1827650,0x1827ad0,0x1827c80}) {
            currentRoot=root;
            // These two entries take an actual vehicle; its model is a native required input.
            if(root==0x1827ad0||root==0x1827c80){wr<uint8_t>(owner+0x28,3);wr<uint64_t>(owner+0x20,ptr(state.model));}
            for(unsigned phase=0;phase<2;++phase) {
                if(root==0x1827580&&rd<uint32_t>(base+0x47cb660)>=256)wr<uint32_t>(base+0x47cb660,0);
                // The parent checks capacity once; leave room for its optional passenger writes.
                if(root==0x1827650&&rd<uint32_t>(base+0x47cb660)>=250&&rd<uint32_t>(base+0x47cb660)<256)
                    wr<uint32_t>(base+0x47cb660,250);
                for(auto& word:entityInput.g)word=random();
                for(auto& vector:entityInput.x){const std::array<uint64_t,2> words{random(),random()};std::memcpy(&vector,words.data(),16);}
                entityInput.g[1]=wave;entityInput.g[2]=owner;
                entityInput.g[8]=(root==0x1827ad0||root==0x1827c80)?uint64_t((caseIndex/5)&1):instance;
                entityInput.g[4]=rootRsp;
                wr<uint64_t>(rootRsp+0x28,instance);
                const auto input=entityInput;const auto before=state;const auto beforeStack=stack;
                const auto beforeGlobals=saveGlobals(),beforeWave=save();
                std::array<uint8_t,sizeof gd::g_tls_block> beforeTls{};std::memcpy(beforeTls.data(),gd::g_tls_block,beforeTls.size());
                events.clear();entityTarget=base+root;simd::setcsr(caseIndex&1?0x9f80:0x1f80);entityNativeInvoke();entityOutput.g[4]-=8;
                const auto expected=state;const auto expectedStack=stack;const auto expectedGlobals=saveGlobals(),expectedWave=save();const auto expectedEvents=events;
                std::array<uint8_t,sizeof gd::g_tls_block> expectedTls{};std::memcpy(expectedTls.data(),gd::g_tls_block,expectedTls.size());
                state=before;stack=beforeStack;restoreGlobals(beforeGlobals);restore(beforeWave);std::memcpy(gd::g_tls_block,beforeTls.data(),beforeTls.size());
                wr<uint64_t>(rootRsp,rd<uint64_t>(reinterpret_cast<uint64_t>(expectedStack.data())+stack.size()-0x108));
                events.clear();auto actual=input;simd::setcsr(caseIndex&1?0x9f80:0x1f80);
                tse::physics::runSlicePhysics(actual,base+root,reinterpret_cast<uint64_t>(gd::g_teb));
                auto check=[&](bool pass,const char* label){++checks;if(!pass&&bad++<12)std::printf("wave case%u root%x phase%u %s differs\n",caseIndex,root,phase,label);};
                check(state==expected,"whole state/padding");check(stack==expectedStack,"whole stack");check(saveGlobals()==expectedGlobals,"globals");
                check(save()==expectedWave,"whole queue/metadata/guards");check(events==expectedEvents,"service CPU/payload/order");
                check(std::memcmp(gd::g_tls_block,expectedTls.data(),expectedTls.size())==0,"TLS");
                for(unsigned index=0;index<16;++index){check(actual.g[index]==entityOutput.g[index],"GPR");check(std::memcmp(&actual.x[index],&entityOutput.x[index],16)==0,"XMM");}
                const auto oldCount=rd<uint32_t>(base+0x47cb660); // Queue is now the portable result of this retained call.
                const auto beforeCount=rd<uint32_t>(reinterpret_cast<uint64_t>(beforeWave.data())+0x1010);
                queued+=oldCount>beforeCount?oldCount-beforeCount:0;rejected+=oldCount==beforeCount;
                retained+=phase==1&&oldCount>beforeCount;
                for(const auto& event:events)for(unsigned index=0;index<targets.size();++index)serviceCalls[index]+=event.target==targets[index];
                damageEvents+=std::count_if(events.begin(),events.end(),[](const auto& e){return e.target==0xb846d0;});
                references+=std::count_if(events.begin(),events.end(),[](const auto& e){return e.target==0x33e90;});
                releases+=std::count_if(events.begin(),events.end(),[](const auto& e){return e.target==0x33580;});++calls;
            }
        }

        // Consume native appends plus the retained fixture entries, then keep the empty result through a second call.
        for(unsigned frame=0;frame<2;++frame) {
            const auto beforeState=state;const auto beforeQueue=save();const auto beforeGlobals=saveGlobals(),beforeCompletion=saveCompletion();
            waveCompletionEvents.clear();originalComplete();
            const auto expectedState=state;const auto expectedQueue=save();const auto expectedGlobals=saveGlobals(),expectedCompletion=saveCompletion();
            const auto expectedEvents=waveCompletionEvents;
            state=beforeState;restore(beforeQueue);restoreGlobals(beforeGlobals);restoreCompletion(beforeCompletion);
            waveCompletionEvents.clear();tse::physics::collisionCompletion(rootRsp,completion);
            auto check=[&](bool pass,const char* label){++completionChecks;if(!pass){++bad;if(completionBad++<12)std::printf("wave completion case%u frame%u %s differs\n",caseIndex,frame,label);}};
            check(state==expectedState,"retained producer state");check(save()==expectedQueue,"queue/metadata/guards");
            check(saveGlobals()==expectedGlobals,"globals");check(saveCompletion()==expectedCompletion,"completion globals/guards");
            check(waveCompletionEvents==expectedEvents,"actual group/instance/batch/order");
            check(rd<uint32_t>(base+0x47cb660)==0,"native queue emptied");
            for(const auto& event:waveCompletionEvents) {
                completionGroups+=event.kind==0;completionRecords+=event.kind==0?event.count:0;
                completionSubmits+=event.kind==1;completionReleases+=event.kind==2;
            }++completionFrames;
        }
    }
    for(unsigned index=0;index<completionTargets.size();++index)std::memcpy(reinterpret_cast<void*>(base+completionTargets[index]),completionOriginal[index].data(),14);
    services.explosionWave=false;
    for(unsigned index=0;index<targets.size();++index)std::memcpy(reinterpret_cast<void*>(base+targets[index]),original[index].data(),14);
    std::printf("explosion wave: %llu retained roots/%llu queued/%llu rejected/%llu retained appends/%llu damage events/%llu references+%llu releases/%llu wholeCPU-stack-TLS-state-order checks/%llu differences%s (original producer+enqueue+canonical queries intact; damage/reference/event services controlled)\n",
        (unsigned long long)calls,(unsigned long long)queued,(unsigned long long)rejected,(unsigned long long)retained,
        (unsigned long long)damageEvents,(unsigned long long)references,(unsigned long long)releases,(unsigned long long)checks,(unsigned long long)(bad-completionBad),bad!=completionBad?"":" PASS");
    for(unsigned index=0;index<targets.size();++index)std::printf("wave service%x=%llu\n",targets[index],(unsigned long long)serviceCalls[index]);
    std::printf("canonical source-kind queries%llu/type predicates%llu/passenger queries%llu/actual CPed instance reads%llu\n",
        (unsigned long long)services.waveQueries,(unsigned long long)services.wavePredicates,
        (unsigned long long)services.wavePassengers,(unsigned long long)services.waveInstances);
    std::printf("produced wave completion: %llu retained calls/%llu state-payload-order checks/%llu groups/%llu retained queued records/%llu submits/%llu releases/%llu differences%s (original producers/sort/group parent intact; reaction boundary controlled)\n",
        (unsigned long long)completionFrames,(unsigned long long)completionChecks,(unsigned long long)completionGroups,
        (unsigned long long)completionRecords,(unsigned long long)completionSubmits,(unsigned long long)completionReleases,(unsigned long long)completionBad,completionBad?"":" PASS");
    return completionFrames!=24000||completionChecks!=144000||!completionGroups||!completionRecords||!completionSubmits||!completionReleases||bad||calls!=96000||!queued||!rejected||!retained||!damageEvents||references!=releases||!services.waveQueries||!services.wavePredicates||!services.wavePassengers||!services.waveInstances||
        std::any_of(serviceCalls.begin(),serviceCalls.end(),[](auto count){return count==0;})?1:0;
}
}
int main(int argc,char** argv) {
    const bool explosionWave=argc==3&&std::string(argv[2])=="--explosion-wave";
    const bool construction=argc==3&&std::string(argv[2])=="--contact-construction";
    const bool registry=argc==3&&std::string(argv[2])=="--contact-registry";
    const bool activation=argc==3&&std::string(argv[2])=="--contact-activation";
    const bool registryUpdate=argc==3&&std::string(argv[2])=="--contact-registry-update";
    const bool registrySources=argc==3&&std::string(argv[2])=="--contact-registry-sources";
    const bool registryBanks=argc==3&&std::string(argv[2])=="--contact-registry-banks";
    const bool registryStartup=argc==3&&std::string(argv[2])=="--contact-registry-startup";
    const bool registryRecords=argc==3&&std::string(argv[2])=="--contact-registry-records";
    const bool registryRecordsParent=argc==3&&std::string(argv[2])=="--contact-registry-records-parent";
    const bool registryPose=argc==3&&std::string(argv[2])=="--contact-registry-pose";
    const bool registryLeaves=argc==3&&std::string(argv[2])=="--contact-registry-leaves";
    if(argc!=2&&!explosionWave&&!construction&&!registry&&!activation&&!registryUpdate&&!registrySources&&!registryLeaves&&!registryPose&&!registryRecordsParent&&!registryRecords&&!registryBanks&&!registryStartup&&!(argc==4&&std::string(argv[2])=="--contact-manager"))return 2;
    gd::load_images(argv[1]);const auto& image=gd::g_exe;base=image.base;
    if(argc==4)return contactManagerSnapshots(argv[3]);
    uint64_t priorGs=0;if(syscall(SYS_arch_prctl,ARCH_GET_GS,&priorGs))return 2;
    struct RestoreGs {uint64_t prior;~RestoreGs(){if(syscall(SYS_arch_prctl,ARCH_SET_GS,prior))std::abort();}} restoreGs{priorGs};
    gd::thread_setup();
    if(explosionWave)return explosionWaveProducer();
    if(construction)return contactConstruction();
    if(registry)return contactRegistry();
    if(activation)return contactActivation();
    if(registryUpdate)return contactRegistryUpdate();
    if(registrySources)return contactRegistrySources();
    if(registryLeaves)return contactRegistrySources(true);
    if(registryPose)return contactRegistryPose();
    if(registryRecordsParent)return contactRegistryPose(true);
    if(registryRecords)return contactRegistryRecords();
    if(registryBanks)return contactRegistryBanks();
    if(registryStartup)return contactRegistryStartup();
    constexpr uint32_t roots[]={0x1047ef0,0x1049b30,0x2116df0,0x2116fc0,0x10485c0,0x1079b40,0x1034b90,
        0x104acd0,0x1079b90,0x1003f60,0x13bf4f0,0x1074260,0x1ef7b50,0x104af80,0x1071d60,0x1071e10,0x104bc10,0x104c0b0,0x104bf30,0x1dbeee0,0x1dc1f50,0x1dbecb0,0x1dbefc0,0x1db9580,0x1dbed40,0x1dbedb0,0x1dc1eb0,0x1dc1de0,0x1dc3c60,0x98c610,0x1dbddb0,0x1dbce10,0x1dc33a0,0x1dbe8f0,0x97f9f0,0x1dbe4f0,0x966a80,0x1dc1d10,0x1dbc870,0x1dbfa30,0x1dbbff0,0xa31cf0,0x97e250,0x1dc3bc0,0x1dc3c10,0x1dbdec0,0x1dc2d40,0x1dc2ff0,0x20e8370,0x20e84f0,0x20e84a0};
    std::array<std::array<uint8_t,14>,std::size(roots)-4> leafBytes{};
    std::array<uint8_t,14> metadataBytes{};std::memcpy(metadataBytes.data(),reinterpret_cast<void*>(base+0xa80f50),14);
    constexpr uint32_t materialLimitRoots[]={0x1dc3bc0,0x1dc3c10};
    std::array<std::array<uint8_t,14>,2> materialLimitBytes{};
    for(unsigned index=0;index<2;++index)std::memcpy(materialLimitBytes[index].data(),reinterpret_cast<void*>(base+materialLimitRoots[index]),14);
    std::array<uint8_t,14> recordBytes{};std::memcpy(recordBytes.data(),reinterpret_cast<void*>(base+0x1dc33a0),14);
    std::array<uint8_t,14> materialResponseBytes{};std::memcpy(materialResponseBytes.data(),reinterpret_cast<void*>(base+0x1dbdec0),14);
    std::array<uint8_t,14> sourceQueryBytes{};std::memcpy(sourceQueryBytes.data(),reinterpret_cast<void*>(base+0x1109390),14);
    std::array<uint8_t,14> reactionBytes{};std::memcpy(reactionBytes.data(),reinterpret_cast<void*>(base+0x1dbfa30),14);
    std::array<uint8_t,14> motionBytes{};std::memcpy(motionBytes.data(),reinterpret_cast<void*>(base+0x1dc2ff0),14);
    std::array<uint8_t,14> receiverBytes{};std::memcpy(receiverBytes.data(),reinterpret_cast<void*>(base+0x1dc2d40),14);
    std::array<uint8_t,14> curveBytes{};std::memcpy(curveBytes.data(),reinterpret_cast<void*>(base+0xa85280),14);
    for(unsigned i=0;i<leafBytes.size();++i)std::memcpy(leafBytes[i].data(),reinterpret_cast<void*>(base+roots[i+4]),14);
    for(auto s:sites)if(s.target!=0xa91950&&s.target!=0xa9b510&&s.target!=0x20e84f0&&s.target!=0xa859e0&&s.target!=0xa9ccc0&&s.target!=0xa31cf0&&s.target!=0x97e250&&s.target!=0x1074260&&s.target!=0x1ef7b50&&s.target!=0x1071d60&&s.target!=0x1071e10&&s.target!=0x104bc10&&s.target!=0x104c0b0&&s.target!=0x104bf30&&s.target!=0x1dbeee0&&s.target!=0x1dc1f50&&s.target!=0x1dbecb0&&s.target!=0x1dbefc0&&s.target!=0x1dbed40&&s.target!=0x1dbedb0&&s.target!=0x1dc1eb0&&s.target!=0x1dc1de0&&s.target!=0x1dc3c60&&s.target!=0x98c610&&s.target!=0x1dbddb0&&s.target!=0x1dbce10&&s.target!=0x966a80&&s.target!=0x1dc1d10&&s.target!=0x1dbe4f0&&s.target!=0x1dbe8f0&&s.target!=0x97f9f0&&s.target!=0x51226a4&&s.target!=0x51226d4&&s.target!=0x51226fc) {
        auto entry=s.target==0x33e90?&entityNativeReference:s.target==0x1dc2d40?&entityNativeResponseTailA:s.target==0x1dc2ff0?&entityNativeResponseTailB:&entityNativeCall;
        patch(base+bodyTarget(s.target),reinterpret_cast<uint64_t>(entry));
    }
    patch(base+0x6260,reinterpret_cast<uint64_t>(&entityNativeSourceTail));
    patch(base+0x15efa0,reinterpret_cast<uint64_t>(&entityNativePredicateTail));
    patch(base+0xa12ae0,reinterpret_cast<uint64_t>(&entityNativeMaterialTail));
    wr<uint64_t>(base+0x51226d4,reinterpret_cast<uint64_t>(&entityNativeMathPow));
    wr<uint64_t>(base+0x51226fc,reinterpret_cast<uint64_t>(&entityNativeCall));
    wr<uint64_t>(base+0x51226a4,reinterpret_cast<uint64_t>(&entityNativeCall));
    wr<uint64_t>(base+0x51226e4,reinterpret_cast<uint64_t>(&entityNativeMathSin));
    alignas(16) static std::array<uint8_t,0x10000> stack{},hostStack{};
    entityServiceRsp=ptr(hostStack)+hostStack.size()-0x100;rootRsp=ptr(stack)+stack.size()-0x108;
    tse::traffic::TrafficServiceScope scope(services);std::mt19937_64 rng(0x1047ef01049b30);
    uint64_t checks=0,bad=0,totalCalls=0,classTrue=0,contactActive=0,contactQueued=0,packetCallbacks=0,entryCalls=0,historyWrites=0,responseUpdates=0,responseTails=0,poolHits=0,poolAllocations=0,configAllocations=0,configFallbacks=0,configTables=0,modelReferences=0,modelSlots=0,recordFlags=0,recordReleases=0,eligibleFlags=0,ownerHashes=0,nullMetadata=0,fragmentQueries=0,ownerClasses=0,childLookups=0,childNulls=0,childFallbacks=0,childProperties=0,recordMaterialQueries=0,recordUpdateFlags=0,severityCurves=0,componentFlags=0,reactionSources=0,predicateTails=0,sourceAllocations=0,sourceBindings=0,sourceTails=0,reactionEvents=0,reactionAllocations=0,maintenanceFreed=0,maintenanceCleared=0,maintenanceSources=0,maintenanceReleases=0,maintenanceUpdates=0,maintenanceOwners=0,sourceTimestamps=0,sourceCooldownYes=0,sourceCooldownNo=0,sourceCooldownUpper=0,materialLimitYes=0,materialLimitNo=0,materialLimitUpper=0,materialResponseNonzero=0,materialResponseZero=0,receiverCountChanges=0,receiverRetained=0,motionQueued=0,motionUnchanged=0,sourceQueueAdded=0,sourceQueueUnchanged=0,sourceQueueYes=0,sourceQueueNo=0;
    std::array<uint8_t,0x60> teb{};tse::NativeTebScope actualThread(teb.data());
    for(unsigned kind=0;kind<std::size(roots);++kind)for(unsigned i=0;i<20000;++i) {
        currentRoot=roots[kind];
        if(kind>=4&&i==0) {
            std::memcpy(reinterpret_cast<void*>(base+currentRoot),leafBytes[kind-4].data(),14);
            if(currentRoot==0x20e84a0)std::memcpy(reinterpret_cast<void*>(base+0xa80f50),metadataBytes.data(),14);
            if(currentRoot==0x1dc1f50) {
                std::memcpy(reinterpret_cast<void*>(base+0x1dc2d40),receiverBytes.data(),14);
                std::memcpy(reinterpret_cast<void*>(base+0x1dc2ff0),motionBytes.data(),14);
                std::memcpy(reinterpret_cast<void*>(base+0x1dc33a0),recordBytes.data(),14);
                std::memcpy(reinterpret_cast<void*>(base+0x1dbdec0),materialResponseBytes.data(),14);
                std::memcpy(reinterpret_cast<void*>(base+0x1109390),sourceQueryBytes.data(),14);
                std::memcpy(reinterpret_cast<void*>(base+0x1dbfa30),reactionBytes.data(),14);
                for(unsigned index=0;index<2;++index)std::memcpy(reinterpret_cast<void*>(base+materialLimitRoots[index]),materialLimitBytes[index].data(),14);
            }
            // The710 caller oracle controls source allocation; its159 direct-root proof is separate.
            if(currentRoot==0x1dbfa30)patch(base+0x1dbc870,reinterpret_cast<uint64_t>(&entityNativeCall));
            if(currentRoot==0x1dbbff0)std::memcpy(reinterpret_cast<void*>(base+0xa85280),curveBytes.data(),14);
            if(currentRoot==0x1dbdec0)patch(base+0xa85280,reinterpret_cast<uint64_t>(&entityNativeCall));
        }
        scenario=i;setup();for(auto& b:stack)b=uint8_t(rng());
        for(auto& g:entityInput.g)g=rng();for(auto& x:entityInput.x){std::array<uint32_t,4> v;for(auto& w:v)w=uint32_t(rng());std::memcpy(&x,v.data(),16);}
        entityInput.g[4]=rootRsp;entityInput.g[1]=i%3;entityInput.g[2]=i%3;
        entityInput.x[kind?1:0]=simd::set_ss(i%2?std::bit_cast<float>(uint32_t(rng())):1.0f/30);
        if(kind>=4)setupLeaf(entityInput);
        if(currentRoot==0x1003f60) {
            constexpr uint32_t edges[]={0,0x80000000,0x7f800000,0xff800000,0x7fc00000,0x7fa12345,1,0x80000001,0x00800000,0x80800000,0x3f800000,0xbf800000};
            if(i%17<std::size(edges))entityInput.x[1]=simd::set_ss(std::bit_cast<float>(edges[i%17]));
            wr<uint32_t>(ptr(heap.fragmentConfig)+0x28,edges[(i/17)%std::size(edges)]);
        }
        const auto input=entityInput;const auto before=heap;const auto initialGlobals=saveGlobals();const auto stackBefore=stack;
        events.clear();simd::setcsr(i&1?0x9f80:0x1f80);entityTarget=base+roots[kind];entityNativeInvoke();entityOutput.g[4]-=8;
        ++entryCalls;
        if(currentRoot==0x1dbeee0||currentRoot==0x1dc1f50||currentRoot==0x1dbefc0||currentRoot==0x1db9580||currentRoot==0x1dbed40||currentRoot==0x1dc3c60||currentRoot==0x1dc33a0||currentRoot==0x1dc1d10||currentRoot==0x1dbc870||currentRoot==0x1dbfa30||currentRoot==0x1dbbff0||currentRoot==0x1dc2d40||currentRoot==0x1dc2ff0||currentRoot==0x20e8370||currentRoot==0x20e84f0||currentRoot==0x20e84a0) {
            // Retain the first call's real CPU/heap. The same owner next frame must reuse its slot.
            entityInput=entityOutput;entityInput.g[1]=input.g[1];entityInput.g[2]=input.g[2];
            if(currentRoot==0x1dc1f50) {entityInput.g[8]=input.g[8];entityInput.g[9]=input.g[9];}
            if(currentRoot==0x1dbfa30||currentRoot==0x1dc2ff0)entityInput.g[8]=input.g[8];
            if(currentRoot==0x1dbc870||currentRoot==0x20e8370||currentRoot==0x20e84f0||currentRoot==0x20e84a0) {entityInput.g[8]=input.g[8];entityInput.g[9]=input.g[9];}
            if(currentRoot==0x1dc2d40) {
                entityInput.g[9]=input.g[9];entityInput.x[2]=input.x[2];
                wr<uint32_t>(base+0x2e97268,rd<uint32_t>(base+0x2e97268)+1);
            }
            if(currentRoot==0x1dc33a0) {entityInput.g[8]=input.g[8];entityInput.x[3]=input.x[3];}
            if(currentRoot==0x1db9580)wr<uint32_t>(ptr(heap.materialManager)+0x18,scenario%9?scenario%9-1:0);
            wr<uint32_t>(base+0x3fa02a0,rd<uint32_t>(base+0x3fa02a0)+1);
            entityNativeInvoke();entityOutput.g[4]-=8;++entryCalls;
        }
        const auto expected=heap;const auto expectedGlobals=saveGlobals();const auto expectedEvents=events;const auto expectedStack=stack;
        heap=before;restoreGlobals(initialGlobals);stack=stackBefore;wr<uint64_t>(rootRsp,rd<uint64_t>(reinterpret_cast<uint64_t>(expectedStack.data())+stack.size()-0x108));
        cursor=bodyCalls=0;services.responseUpdates=services.responseTails=services.configAllocations=services.configFallbacks=services.modelReferences=services.recordReleases=0;events.clear();auto actual=input;simd::setcsr(i&1?0x9f80:0x1f80);
        if(kind==2||kind==3)tse::euphoria::runPhysics(actual,entityTarget);
        else if(kind<7)tse::physics::runEntityPhysics(actual,entityTarget,reinterpret_cast<uint64_t>(teb.data()));
        else if(currentRoot==0x1db9580)tse::physics::configureContactManager(actual,reinterpret_cast<uint64_t>(teb.data()));
        else tse::physics::runSlicePhysics(actual,entityTarget,reinterpret_cast<uint64_t>(teb.data()));
        if(currentRoot==0x1dbeee0||currentRoot==0x1dc1f50||currentRoot==0x1dbefc0||currentRoot==0x1db9580||currentRoot==0x1dbed40||currentRoot==0x1dc3c60||currentRoot==0x1dc33a0||currentRoot==0x1dc1d10||currentRoot==0x1dbc870||currentRoot==0x1dbfa30||currentRoot==0x1dbbff0||currentRoot==0x1dc2d40||currentRoot==0x1dc2ff0||currentRoot==0x20e8370||currentRoot==0x20e84f0||currentRoot==0x20e84a0) {
            actual.g[1]=input.g[1];actual.g[2]=input.g[2];
            if(currentRoot==0x1dc1f50) {actual.g[8]=input.g[8];actual.g[9]=input.g[9];}
            if(currentRoot==0x1dbfa30||currentRoot==0x1dc2ff0)actual.g[8]=input.g[8];
            if(currentRoot==0x1dbc870||currentRoot==0x20e8370||currentRoot==0x20e84f0||currentRoot==0x20e84a0) {actual.g[8]=input.g[8];actual.g[9]=input.g[9];}
            if(currentRoot==0x1dc2d40) {
                actual.g[9]=input.g[9];actual.x[2]=input.x[2];
                wr<uint32_t>(base+0x2e97268,rd<uint32_t>(base+0x2e97268)+1);
            }
            if(currentRoot==0x1dc33a0) {actual.g[8]=input.g[8];actual.x[3]=input.x[3];}
            if(currentRoot==0x1db9580)wr<uint32_t>(ptr(heap.materialManager)+0x18,scenario%9?scenario%9-1:0);
            wr<uint32_t>(base+0x3fa02a0,rd<uint32_t>(base+0x3fa02a0)+1);
            if(currentRoot==0x1db9580)tse::physics::configureContactManager(actual,reinterpret_cast<uint64_t>(teb.data()));
            else tse::physics::runSlicePhysics(actual,entityTarget,reinterpret_cast<uint64_t>(teb.data()));
            if(currentRoot==0x1dbeee0)historyWrites+=events.size();
        }
        auto check=[&](bool pass,const char* what){++checks;if(!pass&&bad++<8)std::printf("entity %u case%u %s differs\n",kind,i,what);};
        check(heap==expected,"heap");check(saveGlobals()==expectedGlobals,"globals");check(events==expectedEvents,"callback registers/order");check(stack==expectedStack,"whole guest stack");
        for(unsigned r=0;r<16;++r){check(actual.g[r]==entityOutput.g[r],("g"+std::to_string(r)).c_str());check(std::memcmp(&actual.x[r],&entityOutput.x[r],16)==0,("x"+std::to_string(r)).c_str());}
        if(currentRoot==0x1dc3bc0||currentRoot==0x1dc3c10) {materialLimitYes+=(actual.g[0]&0xff)!=0;materialLimitNo+=(actual.g[0]&0xff)==0;materialLimitUpper+=(actual.g[0]&~0xffull)!=0;}
        if(currentRoot==0x1dbdec0) {materialResponseNonzero+=heap.materialResponseOutputs[0]!=0;materialResponseZero+=heap.materialResponseOutputs[0]==0;}
        if(currentRoot==0x1dc2d40) {
            receiverCountChanges+=rd<uint32_t>(ptr(before.manager)+0x1e10)!=rd<uint32_t>(ptr(heap.manager)+0x1e10);
            receiverRetained+=rd<uint32_t>(ptr(before.manager)+0x1e10)==rd<uint32_t>(ptr(heap.manager)+0x1e10);
        }
        if(currentRoot==0x1dc2ff0) {
            size_t offset=0;for(auto global:globals) {if(global.rva==0x499c6c0)break;offset+=global.size;}
            const auto prior=rd<uint32_t>(reinterpret_cast<uint64_t>(initialGlobals.data()+offset));
            motionQueued+=rd<uint32_t>(base+0x499c6c0)!=prior;
            motionUnchanged+=rd<uint32_t>(base+0x499c6c0)==prior;
        }
        if(currentRoot==0x20e84f0||currentRoot==0x20e84a0) {
            size_t offset=0;for(auto global:globals) {if(global.rva==0x4f3ff20)break;offset+=global.size;}
            const auto prior=rd<uint32_t>(reinterpret_cast<uint64_t>(initialGlobals.data()+offset));
            sourceQueueAdded+=rd<uint32_t>(base+0x4f3ff20)!=prior;
            sourceQueueUnchanged+=rd<uint32_t>(base+0x4f3ff20)==prior;
            sourceQueueYes+=(actual.g[0]&0xffffffff)!=0;sourceQueueNo+=(actual.g[0]&0xffffffff)==0;
        }
        sourceTimestamps+=currentRoot==0xa31cf0;
        if(currentRoot==0x97e250) {sourceCooldownYes+=(actual.g[0]&0xff)!=0;sourceCooldownNo+=(actual.g[0]&0xff)==0;sourceCooldownUpper+=(actual.g[0]&~0xffull)!=0;}
        if(currentRoot==0x1dbbff0) {
            for(const auto& event:events) {
                maintenanceFreed+=event.target==0xa4b5b0;maintenanceCleared+=event.target==0xa9cc10;
                maintenanceSources+=event.target==0x20e8370;maintenanceReleases+=event.target==0x1fabcc0;
                maintenanceUpdates+=event.target==0xa9c320;
            }
            maintenanceOwners+=std::popcount(rd<uint32_t>(ptr(before.manager)+0xd11c)&~rd<uint32_t>(ptr(heap.manager)+0xd11c));
        }
        poolHits+=currentRoot==0x1dbecb0&&actual.g[0]!=0;poolAllocations+=currentRoot==0x1dbefc0&&actual.g[0]!=0;
        responseUpdates+=services.responseUpdates;responseTails+=services.responseTails;
        configAllocations+=services.configAllocations;configFallbacks+=services.configFallbacks;
        reactionEvents+=services.reactionEvents;reactionAllocations+=services.reactionAllocations;
        sourceAllocations+=services.sourceAllocations;sourceBindings+=services.sourceBindings;sourceTails+=services.sourceTails;
        reactionSources+=services.reactionSources;predicateTails+=services.predicateTails;
        severityCurves+=services.severityCurves;
        componentFlags+=currentRoot==0x97f9f0&&(actual.g[0]&0xff)!=0;
        recordMaterialQueries+=services.recordMaterialQueries;
        recordUpdateFlags+=currentRoot==0x1dc33a0&&(rd<uint8_t>(input.g[2]+0xa6)&0xc)!=0;
        childLookups+=services.childLookups;
        childNulls+=currentRoot==0x1dbce10&&actual.g[0]==0;
        childFallbacks+=currentRoot==0x1dbce10&&actual.g[0]!=0&&actual.g[0]==input.g[1];
        childProperties+=currentRoot==0x1dbce10&&actual.g[0]!=0&&actual.g[0]!=input.g[1];
        ownerClasses+=currentRoot==0x1dbddb0&&actual.g[0]!=0;
        for(const auto& event:events)fragmentQueries+=event.target==0xff1b00;
        ownerHashes+=currentRoot==0x98c610&&actual.g[0]!=0;nullMetadata+=currentRoot==0x98c610&&actual.g[0]==0;
        recordReleases+=services.recordReleases;eligibleFlags+=currentRoot==0x1dc1de0&&(rd<uint8_t>(input.g[2]+0xa5)&8)!=0;
        modelReferences+=services.modelReferences;modelSlots+=currentRoot==0x1dbedb0&&actual.g[0]!=0;
        recordFlags+=currentRoot==0x1dc1eb0&&(rd<uint8_t>(input.g[2]+0xa5)&0x10)!=0;
        configTables+=currentRoot==0x1db9580&&rd<uint16_t>(base+0x499df18)==(scenario%9?scenario%9-1:0);
        totalCalls+=events.size();classTrue+=kind==4&&(actual.g[0]&0xff)!=0;
        contactActive+=currentRoot==0x104af80&&bodyCalls!=0;
        contactQueued+=currentRoot==0x104af80&&services.responseUpdates!=0;
        if(currentRoot==0x104bc10)for(unsigned j=0;j<2;++j)packetCallbacks+=rd<uint32_t>(ptr(heap.entities[j])+0x1500);
        if(bad) {
            for(size_t j=0;j<sizeof heap;++j)if(reinterpret_cast<const uint8_t*>(&heap)[j]!=reinterpret_cast<const uint8_t*>(&expected)[j]) {
                std::printf("heap byte%zu actual%x expected%x\n",j,reinterpret_cast<const uint8_t*>(&heap)[j],reinterpret_cast<const uint8_t*>(&expected)[j]);break;
            }
            for(size_t j=0;j<stack.size();++j)if(stack[j]!=expectedStack[j]) {std::printf("stack first difference root%+lld actual%x expected%x\n",(long long)j-(long long)(stack.size()-0x108),stack[j],expectedStack[j]);break;}
            for(size_t j=0;j<events.size()&&j<expectedEvents.size();++j)if(events[j]!=expectedEvents[j]) {
                std::printf("event%zu target%llx/%llx after%llx\n",j,(unsigned long long)events[j].target,(unsigned long long)expectedEvents[j].target,(unsigned long long)(rd<uint64_t>(events[j].g[4])-base));
                for(unsigned r=0;r<16;++r)if(events[j].g[r]!=expectedEvents[j].g[r])std::printf("g%u %llx/%llx\n",r,(unsigned long long)events[j].g[r],(unsigned long long)expectedEvents[j].g[r]);break;
            }
            return 1;
        }
    }
    bool covered=true;
    auto coverage=[&](bool pass,const char* name) {
        if(!pass) {std::fprintf(stderr,"entity coverage missing: %s\n",name);covered=false;}
    };
    coverage(classTrue!=0,"classTrue");
    coverage(contactActive!=0,"contactActive");
    coverage(contactQueued!=0,"contactQueued");
    coverage(packetCallbacks!=0,"packetCallbacks");
    coverage(historyWrites!=0,"historyWrites");
    coverage(responseUpdates!=0,"responseUpdates");
    coverage(responseTails||services.responseReceiverCalls,"actual/required special tails");
    coverage(poolHits!=0,"poolHits");
    coverage(poolAllocations!=0,"poolAllocations");
    coverage(configAllocations!=0,"configAllocations");
    coverage(configFallbacks!=0,"configFallbacks");
    coverage(configTables==20000,"contact config tables");
    coverage(modelReferences!=0,"modelReferences");
    coverage(modelSlots!=0,"modelSlots");
    coverage(recordFlags!=0,"recordFlags");
    coverage(recordReleases!=0,"recordReleases");
    coverage(eligibleFlags!=0,"eligibleFlags");
    coverage(ownerHashes!=0,"ownerHashes");
    coverage(nullMetadata!=0,"nullMetadata");
    coverage(fragmentQueries!=0,"fragmentQueries");
    coverage(ownerClasses!=0,"ownerClasses");
    coverage(childLookups!=0,"childLookups");
    coverage(childNulls!=0,"childNulls");
    coverage(childFallbacks!=0,"childFallbacks");
    coverage(childProperties!=0,"childProperties");
    coverage(recordMaterialQueries!=0,"recordMaterialQueries");
    coverage(recordUpdateFlags!=0,"recordUpdateFlags");
    coverage(severityCurves!=0,"severityCurves");
    coverage(componentFlags!=0,"componentFlags");
    coverage(reactionSources!=0,"reactionSources");
    coverage(predicateTails!=0,"predicateTails");
    coverage(sourceAllocations!=0,"sourceAllocations");
    coverage(sourceBindings!=0,"sourceBindings");
    coverage(sourceTails!=0,"sourceTails");
    coverage(reactionEvents!=0,"reactionEvents");
    coverage(reactionAllocations!=0,"reactionAllocations");
    if(!covered)return 1;
    std::printf("contact reactions: %llu actual native-payload events/%llu list allocations over20000 two-call records (FX/audio/heap services controlled)\n",(unsigned long long)reactionEvents,(unsigned long long)reactionAllocations);
    std::printf("contact source lifetime: %llu pool allocations/%llu binding queries/%llu virtual tails over20000 retained cases (services controlled)\n",(unsigned long long)sourceAllocations,(unsigned long long)sourceBindings,(unsigned long long)sourceTails);
    std::printf("contact reaction selection: %llu source queries/%llu original predicate tails (entity/component services controlled)\n",(unsigned long long)reactionSources,(unsigned long long)predicateTails);
    std::printf("contact severity: %llu controlled curve samples/%llu native owner component flags\n",(unsigned long long)severityCurves,(unsigned long long)componentFlags);
    std::printf("contact record update: %llu material queries/%llu owner flags over20000 two-call records (services controlled)\n",(unsigned long long)recordMaterialQueries,(unsigned long long)recordUpdateFlags);
    std::printf("contact child properties: %llu registry lookups/%llu nulls/%llu original-model fallbacks/%llu distinct properties (registry service controlled)\n",(unsigned long long)childLookups,(unsigned long long)childNulls,(unsigned long long)childFallbacks,(unsigned long long)childProperties);
    std::printf("contact owner class: %llu fragment-child queries/%llu positive classifications (resource services controlled)\n",(unsigned long long)fragmentQueries,(unsigned long long)ownerClasses);
    std::printf("owner metadata: %llu native hashes/%llu null child paths\n",(unsigned long long)ownerHashes,(unsigned long long)nullMetadata);
    std::printf("contact record lifecycle: %llu required owner removals/%llu eligibility flags\n",(unsigned long long)recordReleases,(unsigned long long)eligibleFlags);
    std::printf("model contact history: %llu references/%llu selected slots/%llu record flags (model/resource services controlled)\n",(unsigned long long)modelReferences,(unsigned long long)modelSlots,(unsigned long long)recordFlags);
    std::printf("contact configuration: %llu retained tables/%llu allocations/%llu missing-resource fallbacks (services controlled)\n",(unsigned long long)configTables,(unsigned long long)configAllocations,(unsigned long long)configFallbacks);
    std::printf("native contact pool: %llu selected pairs/%llu retained second allocations\n",(unsigned long long)poolHits,(unsigned long long)poolAllocations);
    std::printf("native reaction records: %llu controlled updates/%llu required special tails\n",(unsigned long long)responseUpdates,(unsigned long long)responseTails);
    std::printf("contact history: %llu retained reference writes across20000 two-frame owners\n",(unsigned long long)historyWrites);
    std::printf("contact packet: %llu eligible owner callbacks (threshold/FX callees controlled)\n",(unsigned long long)packetCallbacks);
    std::printf("contact response: %llu active/%llu queued cases (downstream bodies controlled)\n",(unsigned long long)contactActive,(unsigned long long)contactQueued);
    if(!materialLimitYes||!materialLimitNo||!materialLimitUpper)return 1;
    std::printf("contact material limits: %llu positive/%llu negative/%llu native upper-RAX results across two26-ins predicates (NaN/Inf/subnormal/zero/raw inputs)\n",(unsigned long long)materialLimitYes,(unsigned long long)materialLimitNo,(unsigned long long)materialLimitUpper);
    if(!sourceTimestamps||!sourceCooldownYes||!sourceCooldownNo||!sourceCooldownUpper)return 1;
    std::printf("contact source clocks: %llu raw timestamp writes/%llu positive cooldowns/%llu negative cooldowns/%llu native upper-EAX returns (actual helpers also composed within710)\n",(unsigned long long)sourceTimestamps,(unsigned long long)sourceCooldownYes,(unsigned long long)sourceCooldownNo,(unsigned long long)sourceCooldownUpper);
    if(!maintenanceFreed||!maintenanceCleared||!maintenanceSources||!maintenanceReleases||!maintenanceUpdates||!maintenanceOwners) {
        std::fprintf(stderr,"maintenance coverage missing %llu/%llu/%llu/%llu/%llu/%llu\n",(unsigned long long)maintenanceFreed,(unsigned long long)maintenanceCleared,(unsigned long long)maintenanceSources,(unsigned long long)maintenanceReleases,(unsigned long long)maintenanceUpdates,(unsigned long long)maintenanceOwners);return 1;
    }
    if(!services.contactSourceLookups||!services.contactSourceLookupHits||!services.contactSourceLookupMisses||!services.contactSourceCreates||!services.contactSourceFactory||!services.contactSourceReferences||!sourceQueueAdded||!sourceQueueUnchanged||!sourceQueueYes||!sourceQueueNo) {
        std::fprintf(stderr,"contact source creator coverage missing\n");return 1;
    }
    std::printf("contact source metadata: %llu canonical lookups/%llu hits/%llu missing (actual chunk/index/bucket storage; optional lock absent)\n",
        (unsigned long long)services.contactSourceLookups,(unsigned long long)services.contactSourceLookupHits,(unsigned long long)services.contactSourceLookupMisses);
    std::printf("contact source creators: %llu metadata lookups/%llu creations/%llu property calls/%llu retained refs/%llu queued+%llu unchanged/%llu positive+%llu rejected (metadata+retain actual; creation/property controlled)\n",
        (unsigned long long)services.contactSourceLookups,(unsigned long long)services.contactSourceCreates,(unsigned long long)services.contactSourceFactory,(unsigned long long)services.contactSourceReferences,
        (unsigned long long)sourceQueueAdded,(unsigned long long)sourceQueueUnchanged,(unsigned long long)sourceQueueYes,(unsigned long long)sourceQueueNo);
    if(!services.motionQueries||!services.motionQueryHits||!services.motionQueryMisses||!services.motionReferences||!services.motionEvents||!services.motionMathImports||!motionQueued||!motionUnchanged) {
        std::fprintf(stderr,"contact motion coverage missing\n");return 1;
    }
    std::printf("contact motion packed query: %llu canonical calls/%llu hits/%llu missing IDs (actual unpatched native packed table)\n",
        (unsigned long long)services.motionQueries,(unsigned long long)services.motionQueryHits,(unsigned long long)services.motionQueryMisses);
    std::printf("contact motion: %llu source queries/%llu registered writes/%llu deferred events/%llu actualCRT square roots/%llu queued+%llu unchanged across20000 two-frame sources (packed query actual; reference/event services controlled)\n",
        (unsigned long long)services.motionQueries,(unsigned long long)services.motionReferences,(unsigned long long)services.motionEvents,(unsigned long long)services.motionMathImports,
        (unsigned long long)motionQueued,(unsigned long long)motionUnchanged);
    if(!services.responseReceiverCalls||!services.receiverQueries||!services.receiverReferences||!receiverCountChanges||!receiverRetained) {
        std::fprintf(stderr,"contact receiver history coverage missing\n");return 1;
    }
    if(!services.responseMotionCalls||!services.responseMotionHits||!services.responseMotionMisses||!services.responseMotionQueued) {
        std::fprintf(stderr,"contact response motion coverage missing calls%llu/hits%llu/misses%llu/queued%llu\n",
            (unsigned long long)services.responseMotionCalls,(unsigned long long)services.responseMotionHits,
            (unsigned long long)services.responseMotionMisses,(unsigned long long)services.responseMotionQueued);return 1;
    }
    std::printf("contact response motion: %llu actual182-ins special tails/%llu hits+%llu missing/%llu queue advances within835 (canonical packed query+actualCRT; reference/event services controlled)\n",
        (unsigned long long)services.responseMotionCalls,(unsigned long long)services.responseMotionHits,
        (unsigned long long)services.responseMotionMisses,(unsigned long long)services.responseMotionQueued);
    for(unsigned index=0;index<2;++index) {
        if(!services.responseLimitCalls[index]) {std::fprintf(stderr,"contact response materiallimit%u coverage missing\n",index);return 1;}
        std::printf("contact response materiallimit%u: %llu actual26-ins calls/%llu positive+%llu negative within835 (unpatched originals)\n",
            index,(unsigned long long)services.responseLimitCalls[index],(unsigned long long)services.responseLimitYes[index],(unsigned long long)services.responseLimitNo[index]);
    }
    if(!services.responseRecordCalls||!services.responseRecordFlags) {std::fprintf(stderr,"contact response actual record-update coverage missing\n");return 1;}
    std::printf("contact response record update: %llu actual426-ins calls/%llu changed classification flags within835 (material/resource services required)\n",
        (unsigned long long)services.responseRecordCalls,(unsigned long long)services.responseRecordFlags);
    if(!services.responseSourceQueries||!services.responseSourceHits||!services.responseSourceMissing) {
        std::fprintf(stderr,"contact response actual source coverage missing queries%llu/hits%llu/missing%llu\n",
            (unsigned long long)services.responseSourceQueries,(unsigned long long)services.responseSourceHits,
            (unsigned long long)services.responseSourceMissing);return 1;
    }
    std::printf("contact response source: %llu actual1109390 queries/%llu embedded-source hits+%llu missing within835 (model virtual service required)\n",
        (unsigned long long)services.responseSourceQueries,(unsigned long long)services.responseSourceHits,
        (unsigned long long)services.responseSourceMissing);
    if(!services.responseMaterialCalls||!services.responseMaterialCurves||!services.responseMaterialTails||
       !services.responseMaterialPositive||!services.responseMaterialZero) {
        std::fprintf(stderr,"contact response actual material-response coverage missing calls%llu/positive%llu/zero%llu/curves%llu/tails%llu\n",
            (unsigned long long)services.responseMaterialCalls,(unsigned long long)services.responseMaterialPositive,
            (unsigned long long)services.responseMaterialZero,(unsigned long long)services.responseMaterialCurves,
            (unsigned long long)services.responseMaterialTails);return 1;
    }
    std::printf("contact response material: %llu actual373-ins calls/%llu positive+%llu zero outputs/%llu curves+%llu ped tails within835 (required services controlled)\n",
        (unsigned long long)services.responseMaterialCalls,(unsigned long long)services.responseMaterialPositive,
        (unsigned long long)services.responseMaterialZero,(unsigned long long)services.responseMaterialCurves,
        (unsigned long long)services.responseMaterialTails);
    std::printf("contact response receiver: %llu actual166-ins early tails within835/native global history compared\n",
        (unsigned long long)services.responseReceiverCalls);
    if(!services.responseReactionCalls||!services.responseReactionYes||!services.responseReactionNo||
       !services.responseReactionEvents||!services.responseReactionAllocations||!services.responseReactionRetained) {
        std::fprintf(stderr,"contact response actual reaction coverage missing calls%llu/yes%llu/no%llu/events%llu/allocations%llu/retained%llu\n",
            (unsigned long long)services.responseReactionCalls,(unsigned long long)services.responseReactionYes,
            (unsigned long long)services.responseReactionNo,(unsigned long long)services.responseReactionEvents,
            (unsigned long long)services.responseReactionAllocations,(unsigned long long)services.responseReactionRetained);return 1;
    }
    std::printf("contact response reaction: %llu actual710-ins calls/%llu positive+%llu negative results/%llu payload events+%llu list allocations/%llu retained owner pairs within835 (required FX/audio/heap services controlled)\n",
        (unsigned long long)services.responseReactionCalls,(unsigned long long)services.responseReactionYes,
        (unsigned long long)services.responseReactionNo,(unsigned long long)services.responseReactionEvents,
        (unsigned long long)services.responseReactionAllocations,(unsigned long long)services.responseReactionRetained);
    std::printf("contact receiver history: %llu spatial queries/%llu retained reference writes/%llu count advances+%llu unchanged across20000 two-frame receivers (services controlled)\n",
        (unsigned long long)services.receiverQueries,(unsigned long long)services.receiverReferences,(unsigned long long)receiverCountChanges,(unsigned long long)receiverRetained);
    if(!services.materialResponseCurves||!services.materialResponseMetadata||!services.materialResponseTails||!materialResponseNonzero||!materialResponseZero) {
        std::fprintf(stderr,"material response coverage missing\n");return 1;
    }
    std::printf("contact material response: %llu curve calls/%llu metadata lookups/%llu ped tails/%llu positive+%llu zero classes (required services controlled)\n",
        (unsigned long long)services.materialResponseCurves,(unsigned long long)services.materialResponseMetadata,(unsigned long long)services.materialResponseTails,
        (unsigned long long)materialResponseNonzero,(unsigned long long)materialResponseZero);
    if(!services.maintenanceCurves||!services.maintenanceRamps||!services.maintenanceMathImports) {
        std::fprintf(stderr,"canonical maintenance math coverage missing\n");return 1;
    }
    std::printf("canonical maintenance math: %llu actual curves/%llu actual ramps/%llu required originalCRT imports (no controlled curve/ramp answers)\n",
        (unsigned long long)services.maintenanceCurves,(unsigned long long)services.maintenanceRamps,(unsigned long long)services.maintenanceMathImports);
    std::printf("contact maintenance: %llu reclaimed slots/%llu cleared model histories/%llu required source creations/%llu releases/%llu updates/%llu removed owner histories over20000 two-frame managers (services controlled)\n",(unsigned long long)maintenanceFreed,(unsigned long long)maintenanceCleared,(unsigned long long)maintenanceSources,(unsigned long long)maintenanceReleases,(unsigned long long)maintenanceUpdates,(unsigned long long)maintenanceOwners);
    std::printf("entity/slice passes+NM frame aliases:%llu calls/%llu service calls/%llu register-stack-state checks/%llu positive classifications/0 differences PASS (reaction callees controlled)\n",(unsigned long long)entryCalls,(unsigned long long)totalCalls,(unsigned long long)checks,(unsigned long long)classTrue);return 0;
}
