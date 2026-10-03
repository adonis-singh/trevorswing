// Installed GE-Proton UCRT exports: observe full register files, caller stack and overlapping memory.
#include <array>
#include <random>
#include "gta_dump.h"
#include "tse/simd.h"
#include "../src/core/lifted/crt.h"
#include "../src/core/lifted/runtime.h"
#include "../src/core/lifted/native_memory.h"
#ifdef TSE_TRAFFIC_BOOT_ORACLE
#include "tse/traffic_boot.h"
#include "boot.h"
uint64_t G(uint64_t rva) { return gd::g_exe.base+rva; }
uint64_t liftCode(uint64_t p) { return p-gd::g_exe.base; }
[[noreturn]] void liftBadTarget(uint64_t site,uint64_t target) {
    std::fprintf(stderr,"traffic boot oracle: unknown target %#llx at %#llx\n",
        (unsigned long long)target,(unsigned long long)site);std::abort();
}
[[noreturn]] void liftUnreached(uint64_t rva) { liftBadTarget(rva,rva); }
#endif
extern "C" {
LiftCpu memoryInput{},memoryOutput{};
uint64_t memoryHostRsp=0,memoryTarget=0;
void memoryNativeInvoke();
}
static_assert(sizeof(LiftCpu)==384);
// Native-only test trampoline; runtime implementations use the portable register file.
asm(R"ASM(
.text
.global memoryNativeInvoke
.type memoryNativeInvoke,@function
memoryNativeInvoke:
push %rbx
push %rbp
push %r12
push %r13
push %r14
push %r15
mov %rsp,memoryHostRsp(%rip)
movdqu memoryInput+0(%rip),%xmm0
movdqu memoryInput+16(%rip),%xmm1
movdqu memoryInput+32(%rip),%xmm2
movdqu memoryInput+48(%rip),%xmm3
movdqu memoryInput+64(%rip),%xmm4
movdqu memoryInput+80(%rip),%xmm5
movdqu memoryInput+96(%rip),%xmm6
movdqu memoryInput+112(%rip),%xmm7
movdqu memoryInput+128(%rip),%xmm8
movdqu memoryInput+144(%rip),%xmm9
movdqu memoryInput+160(%rip),%xmm10
movdqu memoryInput+176(%rip),%xmm11
movdqu memoryInput+192(%rip),%xmm12
movdqu memoryInput+208(%rip),%xmm13
movdqu memoryInput+224(%rip),%xmm14
movdqu memoryInput+240(%rip),%xmm15
mov memoryInput+256(%rip),%rax
mov memoryInput+264(%rip),%rcx
mov memoryInput+272(%rip),%rdx
mov memoryInput+280(%rip),%rbx
mov memoryInput+288(%rip),%rsp
mov memoryInput+296(%rip),%rbp
mov memoryInput+304(%rip),%rsi
mov memoryInput+312(%rip),%rdi
mov memoryInput+320(%rip),%r8
mov memoryInput+328(%rip),%r9
mov memoryInput+336(%rip),%r10
mov memoryInput+344(%rip),%r11
mov memoryInput+352(%rip),%r12
mov memoryInput+360(%rip),%r13
mov memoryInput+368(%rip),%r14
mov memoryInput+376(%rip),%r15
add $8,%rsp
call *memoryTarget(%rip)
mov %rax,memoryOutput+256(%rip)
mov %rcx,memoryOutput+264(%rip)
mov %rdx,memoryOutput+272(%rip)
mov %rbx,memoryOutput+280(%rip)
mov %rsp,memoryOutput+288(%rip)
mov %rbp,memoryOutput+296(%rip)
mov %rsi,memoryOutput+304(%rip)
mov %rdi,memoryOutput+312(%rip)
mov %r8,memoryOutput+320(%rip)
mov %r9,memoryOutput+328(%rip)
mov %r10,memoryOutput+336(%rip)
mov %r11,memoryOutput+344(%rip)
mov %r12,memoryOutput+352(%rip)
mov %r13,memoryOutput+360(%rip)
mov %r14,memoryOutput+368(%rip)
mov %r15,memoryOutput+376(%rip)
movdqu %xmm0,memoryOutput+0(%rip)
movdqu %xmm1,memoryOutput+16(%rip)
movdqu %xmm2,memoryOutput+32(%rip)
movdqu %xmm3,memoryOutput+48(%rip)
movdqu %xmm4,memoryOutput+64(%rip)
movdqu %xmm5,memoryOutput+80(%rip)
movdqu %xmm6,memoryOutput+96(%rip)
movdqu %xmm7,memoryOutput+112(%rip)
movdqu %xmm8,memoryOutput+128(%rip)
movdqu %xmm9,memoryOutput+144(%rip)
movdqu %xmm10,memoryOutput+160(%rip)
movdqu %xmm11,memoryOutput+176(%rip)
movdqu %xmm12,memoryOutput+192(%rip)
movdqu %xmm13,memoryOutput+208(%rip)
movdqu %xmm14,memoryOutput+224(%rip)
movdqu %xmm15,memoryOutput+240(%rip)
mov memoryHostRsp(%rip),%rsp
pop %r15
pop %r14
pop %r13
pop %r12
pop %rbp
pop %rbx
ret
.size memoryNativeInvoke,.-memoryNativeInvoke
)ASM");
#ifdef TSE_TRAFFIC_BOOT_ORACLE
extern "C" { uint64_t workerCounter=0;void workerQpc(); }
asm(".text\nworkerQpc:\n mov workerCounter(%rip),%rax\n mov %rax,(%rcx)\n mov $1,%eax\n ret\n");
static uint64_t populationWorkerChecks() {
    struct Fixture final : tse::traffic::TrafficServices {
        uint64_t calls=0;
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            if(!import || liftCode(target)!=0x512162c)liftBadTarget(0,target);
            wr<uint64_t>(cpu.g[1],workerCounter);cpu.g[0]=1;++calls;
        }
    } fixture;
    tse::traffic::BootPopulationBindings workers(fixture);
    wr<uint64_t>(G(0x512162c),(uint64_t)&workerQpc);
    wr<float>(G(0x2e1dab8),1.0f);
    struct alignas(16) Heap {
        std::array<uint8_t,0x30> job{};
        std::array<std::array<uint8_t,0x20>,15> nodes{};
        std::array<uint8_t,0x80> context{};
        uint32_t completion=0;
    } heap,before,expected;
    alignas(16) std::array<uint8_t,4096> stack,stackBefore,stackExpected;
    std::mt19937_64 rng(0x94ec30f02a30ull);
    uint64_t checks=0,bad=0;
    auto fill=[&](auto& a) {for(size_t i=0;i<sizeof(a);i+=8) {auto v=rng();std::memcpy((uint8_t*)&a+i,&v,8);}};
    for(unsigned trial=0;trial<20000;++trial) {
        std::memset(&heap,0,sizeof heap);fill(stack);fill(memoryInput);
        const unsigned count=1+trial%15;
        for(unsigned i=0;i<count;++i) {
            const auto node=(uint64_t)heap.nodes[i].data();
            if(2*i+1<count)wr<uint64_t>(node,(uint64_t)heap.nodes[2*i+1].data());
            if(2*i+2<count)wr<uint64_t>(node+8,(uint64_t)heap.nodes[2*i+2].data());
            wr<uint8_t>(node+0x10,trial&1?2:6); // Native no-query leaf types; walk/job completion remains real.
        }
        const auto job=(uint64_t)heap.job.data();
        wr<uint64_t>(job+0x10,(uint64_t)heap.context.data());wr<uint64_t>(job+0x20,(uint64_t)heap.nodes[0].data());
        wr<uint64_t>(job+0x28,(uint64_t)&heap.completion);heap.completion=uint32_t(rng());
        if(heap.completion==0x80000001)++heap.completion; // Unrecorded wake branch remains an explicit gap.
        workerCounter=rng();memoryTarget=G(0x94ec30);
        memoryInput.g[1]=job;memoryInput.g[4]=(uint64_t)stack.data()+2056;
        const auto input=memoryInput;std::memcpy(&before,&heap,sizeof heap);stackBefore=stack;
        memoryNativeInvoke();memoryOutput.g[4]-=8;std::memcpy(&expected,&heap,sizeof heap);stackExpected=stack;
        std::memcpy(&heap,&before,sizeof heap);stack=stackBefore;std::memcpy(stack.data()+2056,stackExpected.data()+2056,8);
        tse::boot::CallbackRegisters registers;
        std::memcpy(registers.xmm.data(),input.x,sizeof input.x);std::memcpy(registers.gpr.data(),input.g,sizeof input.g);
        tse::boot::runCallback(input.g[4],G(0x94ec30),registers);
        auto check=[&](bool ok,const char* label) {++checks;if(!ok&&bad++<10)std::printf("worker94ec30 case%u %s differs\n",trial,label);};
        check(!std::memcmp(&heap,&expected,sizeof heap),"heap");check(stack==stackExpected,"stack");
        for(unsigned r=0;r<16;++r) {
            check(registers.gpr[r]==memoryOutput.g[r],("g"+std::to_string(r)).c_str());
            check(!std::memcmp(registers.xmm[r].data(),&memoryOutput.x[r],16),("x"+std::to_string(r)).c_str());
        }
    }
    std::printf("boot ped worker:20000 native cases/%llu actual QPC callbacks/%llu register+stack+heap checks/%llu mismatches\n",
        (unsigned long long)fixture.calls,(unsigned long long)checks,(unsigned long long)bad);
    return bad || fixture.calls!=20000;
}
#endif
int main(int argc,char** argv) {
    if(argc!=2&&argc!=3)return 2;
    gd::load_images(argv[1]);
#ifdef TSE_TRAFFIC_BOOT_ORACLE
    tse::traffic::BootTrafficServices services;
    tse::traffic::TrafficServiceScope serviceScope(services);
#endif
    const uint64_t count=argc==3?std::strtoull(argv[2],nullptr,10):100000;
    if(!count)return 2;
    alignas(64) std::array<uint8_t,16384> bytes,before,expected;
    alignas(16) std::array<uint8_t,4096> stack,stackBefore,stackExpected;
    std::mt19937_64 rng(0x171605e520);
    uint64_t checks=0,bad=0;
    auto fill=[&](auto& a) { for(size_t i=0;i<sizeof(a);i+=8) { auto v=rng();std::memcpy(reinterpret_cast<uint8_t*>(&a)+i,&v,8); } };
    const char* names[]={"memcpy","memmove","memset"};
    for(unsigned kind=0;kind<3;++kind)for(uint64_t i=0;i<count;++i) {
        fill(bytes);fill(stack);fill(memoryInput);
        const size_t n=i%17==0?(i/17)%17:i%13==0?i%257:i<1024?i:size_t(rng()%4097);
        const size_t src=4096+(i%64);
        const int delta=int(i%17)-8;
        const size_t dst=i%4==0?size_t(int(src)+delta):i%4==1?128+(i%64):8192+(i%64);
        memoryTarget=gd::g_ucrt.exports.at(names[kind]);
        memoryInput.g[1]=reinterpret_cast<uint64_t>(i%17==0?stack.data()+2056-n:bytes.data()+dst);
        memoryInput.g[2]=kind==2?rng():reinterpret_cast<uint64_t>(i%13==0?stack.data()+1992:bytes.data()+src);
        memoryInput.g[8]=n;
        memoryInput.g[4]=reinterpret_cast<uint64_t>(stack.data()+2048+8);
        auto input=memoryInput;
        before=bytes;stackBefore=stack;
        memoryNativeInvoke();memoryOutput.g[4]-=8;
        expected=bytes;stackExpected=stack;
        bytes=before;stack=stackBefore;
        // Both entries have the native caller's return address; only callee effects are compared.
        std::memcpy(stack.data()+2056,stackExpected.data()+2056,8);
        LiftCpu actual=input;
#ifdef TSE_TRAFFIC_BOOT_ORACLE
        // Exercise direct thunk and IAT entry paths, with both CALL's pushed slot and a tail's existing slot.
        constexpr uint32_t routines[]={0x2479f10,0x2479f20,0x2479f30};
        constexpr uint32_t imports[]={0x51223bc,0x51223c4,0x51223cc};
        const bool import=i&1;
        const auto callerRsp=input.g[4]+(i&2?8:0);
        actual.g[4]=callerRsp;
        tse::traffic::CallTrafficService(actual,G(import?imports[kind]:routines[kind]),input.g[4],import);
        memoryOutput.g[4]=callerRsp;
#else
        if(kind==2)liftCrtMemset(actual,input.g[4]);else liftCrtMemmove(actual,input.g[4]);
#endif
        auto check=[&](bool ok,const char* what) { ++checks;if(!ok&&bad++<20)std::printf("%s case%llu n%zu delta%d %s differs\n",names[kind],(unsigned long long)i,n,delta,what); };
        check(bytes==expected,"memory");check(stack==stackExpected,"full stack");
        for(unsigned r=0;r<16;++r) {
            check(actual.g[r]==memoryOutput.g[r],("g"+std::to_string(r)).c_str());
            check(std::memcmp(&actual.x[r],&memoryOutput.x[r],16)==0,("x"+std::to_string(r)).c_str());
        }
    }
    std::printf(
#ifdef TSE_TRAFFIC_BOOT_ORACLE
        "traffic boot CRT memory: "
#else
        "CRT memory: "
#endif
        "%llu calls/%llu checks/%llu mismatches\n",(unsigned long long)(count*3),(unsigned long long)checks,(unsigned long long)bad);
#ifdef TSE_TRAFFIC_BOOT_ORACLE
    bad+=populationWorkerChecks();
#endif
    return bad?1:0;
}
