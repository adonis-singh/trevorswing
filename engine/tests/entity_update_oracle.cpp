// Native fed690/fed6e0 with controlled callback/TLS-init/removal boundaries, using one real guest stack.
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <sys/mman.h>
#include <unistd.h>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include "../../tests/math/pe.h"
#include "../src/core/lifted/teb.h"
#include "tse/world_frame.h"
#include "../src/core/lifted/runtime.h"
#ifdef TSE_BOOT_WORLD_FRAME
#include "tse/world_boot.h"
#include "boot.h"
#endif

extern "C" {
uint64_t entityNativeTarget=0,entityStackRsp=0,entityHostRsp=0;
LiftCpu entityInputCpu{},entityOutputCpu{};
static_assert(offsetof(LiftCpu,g)==256&&sizeof(LiftCpu)==384);
void entityCpuInvoke();
void __attribute__((ms_abi)) entityNativeRoot(uint32_t,uint64_t);
void __attribute__((ms_abi)) entityNativeCall();
uint64_t __attribute__((ms_abi)) entityNativeBody(uint64_t,uint64_t,uint64_t,uint64_t);
}
asm(".text\n"
    "entityNativeRoot:\n mov %rsp,entityHostRsp(%rip)\n mov entityStackRsp(%rip),%rsp\n"
    " lea entityNativeDone(%rip),%rax\n mov %rax,(%rsp)\n jmp *entityNativeTarget(%rip)\n"
    "entityNativeDone:\n mov entityHostRsp(%rip),%rsp\n ret\n"
    "entityNativeCall:\n mov %rsp,%r9\n jmp entityNativeBody\n");
asm(R"ASM(
.text
.global entityCpuInvoke
entityCpuInvoke:
push %rbx
push %rbp
push %r12
push %r13
push %r14
push %r15
mov %rsp,entityHostRsp(%rip)
movdqu entityInputCpu+0(%rip),%xmm0
movdqu entityInputCpu+16(%rip),%xmm1
movdqu entityInputCpu+32(%rip),%xmm2
movdqu entityInputCpu+48(%rip),%xmm3
movdqu entityInputCpu+64(%rip),%xmm4
movdqu entityInputCpu+80(%rip),%xmm5
movdqu entityInputCpu+96(%rip),%xmm6
movdqu entityInputCpu+112(%rip),%xmm7
movdqu entityInputCpu+128(%rip),%xmm8
movdqu entityInputCpu+144(%rip),%xmm9
movdqu entityInputCpu+160(%rip),%xmm10
movdqu entityInputCpu+176(%rip),%xmm11
movdqu entityInputCpu+192(%rip),%xmm12
movdqu entityInputCpu+208(%rip),%xmm13
movdqu entityInputCpu+224(%rip),%xmm14
movdqu entityInputCpu+240(%rip),%xmm15
mov entityInputCpu+256(%rip),%rax
mov entityInputCpu+264(%rip),%rcx
mov entityInputCpu+272(%rip),%rdx
mov entityInputCpu+280(%rip),%rbx
mov entityInputCpu+288(%rip),%rsp
mov entityInputCpu+296(%rip),%rbp
mov entityInputCpu+304(%rip),%rsi
mov entityInputCpu+312(%rip),%rdi
mov entityInputCpu+320(%rip),%r8
mov entityInputCpu+328(%rip),%r9
mov entityInputCpu+336(%rip),%r10
mov entityInputCpu+344(%rip),%r11
mov entityInputCpu+352(%rip),%r12
mov entityInputCpu+360(%rip),%r13
mov entityInputCpu+368(%rip),%r14
mov entityInputCpu+376(%rip),%r15
add $8,%rsp
call *entityNativeTarget(%rip)
movdqu %xmm0,entityOutputCpu+0(%rip)
movdqu %xmm1,entityOutputCpu+16(%rip)
movdqu %xmm2,entityOutputCpu+32(%rip)
movdqu %xmm3,entityOutputCpu+48(%rip)
movdqu %xmm4,entityOutputCpu+64(%rip)
movdqu %xmm5,entityOutputCpu+80(%rip)
movdqu %xmm6,entityOutputCpu+96(%rip)
movdqu %xmm7,entityOutputCpu+112(%rip)
movdqu %xmm8,entityOutputCpu+128(%rip)
movdqu %xmm9,entityOutputCpu+144(%rip)
movdqu %xmm10,entityOutputCpu+160(%rip)
movdqu %xmm11,entityOutputCpu+176(%rip)
movdqu %xmm12,entityOutputCpu+192(%rip)
movdqu %xmm13,entityOutputCpu+208(%rip)
movdqu %xmm14,entityOutputCpu+224(%rip)
movdqu %xmm15,entityOutputCpu+240(%rip)
mov %rax,entityOutputCpu+256(%rip)
mov %rcx,entityOutputCpu+264(%rip)
mov %rdx,entityOutputCpu+272(%rip)
mov %rbx,entityOutputCpu+280(%rip)
mov %rsp,entityOutputCpu+288(%rip)
mov %rbp,entityOutputCpu+296(%rip)
mov %rsi,entityOutputCpu+304(%rip)
mov %rdi,entityOutputCpu+312(%rip)
mov %r8,entityOutputCpu+320(%rip)
mov %r9,entityOutputCpu+328(%rip)
mov %r10,entityOutputCpu+336(%rip)
mov %r11,entityOutputCpu+344(%rip)
mov %r12,entityOutputCpu+352(%rip)
mov %r13,entityOutputCpu+360(%rip)
mov %r14,entityOutputCpu+368(%rip)
mov %r15,entityOutputCpu+376(%rip)
mov entityHostRsp(%rip),%rsp
pop %r15
pop %r14
pop %r13
pop %r12
pop %rbp
pop %rbx
ret
)ASM");
namespace {
uint64_t base;
uint8_t* oracleTls=gTlsBlock;
struct Event {uint64_t target,a,b,c,depth,after;bool operator==(const Event&) const=default;};
struct Services:tse::traffic::ControlServices {
    std::vector<Event> events;unsigned scenario=0,updates=0,inits=0,removals=0;
    uint64_t call(uint64_t rsp,uint64_t target,uint64_t a=0,uint64_t b=0,uint64_t c=0,uint64_t=0,uint32_t=0) override {
        const auto after=rd<uint64_t>(rsp)-base;
        if(target==base+0x241a7bc)a=b=c=0;
        else if(after==0xfed7b1)c=0; // entity callback has RCX/RDX only
        events.push_back({target,a,b,c,entityStackRsp-rsp,after});
        if(target==base+0x241a7bc) {oracleTls[0x638]=1;++inits;return 0;}
        if(after==0xfed7b1) {
            ++updates;
            if(scenario&4)wr<int32_t>(base+0x4454468,1+int32_t(updates%8));
            const auto index=unsigned((a-0x10000)/16);
            if((scenario&8)&&index<31)wr<uint32_t>(base+0x444b238+24*(index+1),0xffffffff);
            if(scenario&16)oracleTls[0x638]=0;
            if(const auto desc=rd<uint64_t>(base+0x4454570);desc && (oracleTls[0x590]&1)) {
                const auto n=rd<uint16_t>(desc+8);
                if(n<4) {wr<uint64_t>(rd<uint64_t>(desc)+8*n,a);wr<uint16_t>(desc+8,n+1);}
            }
            if((scenario&32)&&updates==2)oracleTls[0x590]&=~1;
        } else if(target==base+0xfed410) {
            ++removals;
            if((scenario&64)&&removals==1)wr<uint64_t>(entityStackRsp-0x3108+8,0xbeef1234);
        }
        return 0;
    }
};
Services* active;
#ifdef TSE_BOOT_WORLD_FRAME
Services* bootActive;
#endif
void patch(uint64_t at,uint64_t target,bool tag=false) {
    auto* p=(uint8_t*)at;
    if(tag) {p[0]=0x49;p[1]=0xb8;wr<uint64_t>(at+2,at);p+=10;at+=10;}
    p[0]=0x48;p[1]=0xb8;wr<uint64_t>(at+2,target);p[10]=0xff;p[11]=0xe0;
}
}
extern "C" uint64_t __attribute__((ms_abi)) entityNativeBody(uint64_t a,uint64_t b,uint64_t tag,uint64_t rsp) {
    const auto after=rd<uint64_t>(rsp)-base;
    if(after==0xfed72d||after==0xfed7e2)return active->call(rsp,base+0x241a7bc);
    if(after==0xfed835)return active->call(rsp,base+0xfed410,a,b,tag);
    if(after==0xfed7b1)return active->call(rsp,tag,a,b);
    std::fprintf(stderr,"unknown entity call return%llx\n",(unsigned long long)after);std::exit(2);
}
uint64_t G(uint64_t rva) {return base+rva;}
uint64_t liftCode(uint64_t p) {return p-base;}
[[noreturn]] void liftBadTarget(uint64_t site,uint64_t target) {
    std::fprintf(stderr,"unexpected lifted call %llx -> %llx\n",(unsigned long long)site,(unsigned long long)target);std::exit(2);
}
[[noreturn]] void liftUnreached(uint64_t rva) {liftBadTarget(rva,0);}
namespace {
int registrationOracle() {
    // Neither original leaf is patched; compare every CPU lane and the table plus neighboring globals.
    std::array<uint8_t,0x74> clearCode{};std::array<uint8_t,0x40> registerCode{};
    std::memcpy(clearCode.data(),(void*)G(0xfed200),clearCode.size());
    std::memcpy(registerCode.data(),(void*)G(0xfed280),registerCode.size());
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    std::array<uint8_t,0x140> before{},expected{};
    const auto tableSpan=G(0x4454460);
    std::mt19937_64 random(0xfed200fed280ull);
#ifdef TSE_BOOT_WORLD_FRAME
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
#else
    struct Remaining final:tse::traffic::ControlServices {
        uint64_t call(uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint32_t) final {std::abort();}
    } remaining;
    tse::traffic::NativeWorldServices router(remaining);
#endif
    uint64_t bad=0,checks=0,zero=0,clear=0;
    for(unsigned trial=0;trial<100000;++trial) {
        for(auto& b:before)b=uint8_t(random());
        std::memcpy((void*)tableSpan,before.data(),before.size());
        for(unsigned i=0;i<sizeof(LiftCpu)/8;++i)wr<uint64_t>((uint64_t)&entityInputCpu+8*i,random());
        for(auto& b:stack)b=uint8_t(random());
        const bool initialize=trial%5==0;clear+=initialize;
        uint32_t mask=trial%3?1u<<(trial%32):uint32_t(random());
        if(trial%97==0)mask=0;
        if(trial%101==0)mask=0xffffffff;
        zero+=!initialize&&mask==0;
        entityInputCpu.g[1]=(random()&0xffffffff00000000ull)|mask;
        entityInputCpu.g[2]=trial%11?random():0;
        entityInputCpu.g[4]=rsp;
        entityNativeTarget=G(initialize?0xfed200:0xfed280);
        entityCpuInvoke();
        entityOutputCpu.g[4]-=8; // native RET popped the entry slot; dispatcher API retains entry RSP.
        std::memcpy(expected.data(),(void*)tableSpan,expected.size());
        const auto expectedStack=stack;
        std::memcpy((void*)tableSpan,before.data(),before.size());
        LiftCpu cpu=entityInputCpu;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters registers;
        std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,registers);
        std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
#else
        if(initialize)tse::traffic::InitializeEntityCallbacks(cpu);
        else tse::traffic::RegisterEntityCallback(cpu);
#endif
        const bool state=!std::memcmp(expected.data(),(void*)tableSpan,expected.size());
        const bool cpuSame=!std::memcmp(&entityOutputCpu,&cpu,sizeof cpu);
        const bool stackSame=stack==expectedStack;
        bool routed=true;
#ifndef TSE_BOOT_WORLD_FRAME
        std::memcpy((void*)tableSpan,before.data(),before.size());
        const auto result=router.call(rsp,entityNativeTarget,entityInputCpu.g[1],entityInputCpu.g[2]);
        routed=!std::memcmp(expected.data(),(void*)tableSpan,expected.size()) &&
            (initialize||result==entityOutputCpu.g[0]);
        ++checks;
#endif
        checks+=3;
        if((!state||!cpuSame||!stackSame||!routed)&&bad++<8)
            std::printf("registration case%u init%d mask%x state%d CPU%d stack%d route%d\n",trial,initialize,mask,state,cpuSame,stackSame,routed);
    }
    if(std::memcmp(clearCode.data(),(void*)G(0xfed200),clearCode.size()) ||
       std::memcmp(registerCode.data(),(void*)G(0xfed280),registerCode.size()))return 2;
    std::printf("%sentity registration100000 cases/%llu clears/%llu zero-mask writes/%llu CPU+table+stack checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct+router: ",
#endif
        (unsigned long long)clear,(unsigned long long)zero,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");
    return bad?1:0;
}
int populationCountOracle() {
    std::array<uint8_t,0xe4> code{};std::memcpy(code.data(),(void*)G(0xd8d160),code.size());
    struct alignas(16) Heap {
        std::array<uint8_t,0x30> pool{};std::array<uint8_t,16> bitmap{};
        std::array<std::array<uint8_t,0x1500>,16> peds{};
    } heap;
    std::memset(&heap,0xa5,sizeof heap);
    alignas(16) std::array<uint8_t,4096> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    struct Span {uint32_t rva;std::array<uint8_t,32> before{},expected{};};
    std::array<Span,4> spans{{{0x2e97260},{0x4352900},{0x4352980},{0x434a918}}};
    std::mt19937_64 random(0xd8d160435290cull);
#ifdef TSE_BOOT_WORLD_FRAME
    struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}} clock;
    tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
#else
    struct Remaining final:tse::traffic::ControlServices {
        uint64_t call(uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint32_t) final {std::abort();}
    } remaining;
    tse::traffic::NativeWorldServices router(remaining);
#endif
    uint64_t checks=0,bad=0,active=0,counted=0,backwards=0,empty=0;
    for(unsigned trial=0;trial<20000;++trial) {
        for(auto& span:spans) {
            for(auto& b:span.before)b=uint8_t(random());
            std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());
        }
        const uint32_t periods[]={0,1,1999,2000,2001,0x7fffffff,0x80000000,0xffffffff,uint32_t(random())};
        const auto elapsed=periods[trial%std::size(periods)],now=uint32_t(random());
        active+=elapsed>=2000;
        wr<uint32_t>(G(0x2e97268),now);wr<uint32_t>(G(0x4352990),now-elapsed);
        const auto pool=reinterpret_cast<uint64_t>(heap.pool.data());
        const bool reverse=trial&1;backwards+=reverse;
        const int32_t stride=trial%19?int32_t(reverse?-0x1500:0x1500):0;
        const uint64_t objects=reinterpret_cast<uint64_t>(heap.peds[reverse?15:0].data());
        const auto n=trial%17;empty+=n==0;
        wr<uint64_t>(pool+8,objects);wr<uint64_t>(pool+0x10,reinterpret_cast<uint64_t>(heap.bitmap.data()));
        wr<int32_t>(pool+0x18,n);wr<int32_t>(pool+0x1c,stride);
        for(unsigned i=0;i<16;++i) {
            heap.bitmap[i]=uint8_t(random());heap.peds[i][0x1091]=uint8_t(random());heap.peds[i][0x14b9]=uint8_t(random());
        }
        const auto key=std::rotl(random(),30);
        wr<uint64_t>(G(0x434a930),std::rotr(key,30));
        wr<uint64_t>(G(0x434a928),std::rotr(std::rotr(~pool,int((key&31)+2)),32)^key);
        wr<uint8_t>(G(0x434a920),uint8_t(random())|1);
        // Native never reads the pool on cached calls; a missing validity bit is safe only on that path.
        if(elapsed<2000&&trial%3==0)wr<uint8_t>(G(0x434a920),0);
        for(auto& span:spans)std::memcpy(span.before.data(),(void*)G(span.rva),span.before.size());
        for(unsigned i=0;i<sizeof(LiftCpu)/8;++i)wr<uint64_t>((uint64_t)&entityInputCpu+8*i,random());
        entityInputCpu.g[4]=rsp;entityNativeTarget=G(0xd8d160);
        stack.fill(0xa5);
        entityCpuInvoke();entityOutputCpu.g[4]-=8;
        counted+=elapsed>=2000?entityOutputCpu.g[0]:0;
        const auto expectedStack=stack;const auto expectedHeap=heap;
        for(auto& span:spans) {
            std::memcpy(span.expected.data(),(void*)G(span.rva),span.expected.size());
            std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());
        }
        LiftCpu cpu=entityInputCpu;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::CallbackRegisters registers;
        std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
        tse::boot::runCallback(rsp,entityNativeTarget,registers);
        std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
#else
        tse::traffic::PopulationPedCount(cpu);
#endif
        bool same=!std::memcmp(&entityOutputCpu,&cpu,sizeof cpu);++checks;
        same&=std::memcmp(&heap,&expectedHeap,sizeof heap)==0;++checks;
        same&=stack==expectedStack;++checks;
        for(const auto& span:spans) {same&=!std::memcmp(span.expected.data(),(void*)G(span.rva),span.expected.size());++checks;}
#ifndef TSE_BOOT_WORLD_FRAME
        for(const auto& span:spans)std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());
        same&=router.call(rsp,entityNativeTarget)==entityOutputCpu.g[0];
        for(const auto& span:spans)same&=!std::memcmp(span.expected.data(),(void*)G(span.rva),span.expected.size());
        ++checks;
#endif
        if(!same&&bad++<8)std::printf("population count case%u elapsed%u slots%u stride%d differ\n",trial,elapsed,n,stride);
    }
    if(!counted||std::memcmp(code.data(),(void*)G(0xd8d160),code.size()))return 2;
    std::printf("%spopulation-count20000 cases/%llu scans/%llu counted/%llu reverse/%llu empty/%llu fullCPU+heap+global+stack checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct+router: ",
#endif
        (unsigned long long)active,(unsigned long long)counted,(unsigned long long)backwards,(unsigned long long)empty,
        (unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;
}

}
int main(int argc,char** argv) {
    const bool borrowed=argc==3&&!std::strcmp(argv[2],"borrowed");
    const bool registration=argc==3&&!std::strcmp(argv[2],"register");
    const bool count=argc==3&&!std::strcmp(argv[2],"count");
    if(argc!=2&&!borrowed&&!registration&&!count)return 2;
    const auto image=pe::map(argv[1]);base=image.base;
    if(registration)return registrationOracle();
    if(count)return populationCountOracle();
    entityNativeTarget=G(0xfed690);
    patch(G(0x241a7bc),(uint64_t)&entityNativeCall);patch(G(0xfed410),(uint64_t)&entityNativeCall);
    // Every table index has a distinct tagged target, so an incorrect popcount index cannot alias a match.
#ifdef TSE_BOOT_WORLD_FRAME
    // Boot external targets require image VAs. Use a checked zero page untouched by these private-image roots.
    auto* callbacks=(uint8_t*)G(0x3200000);
    for(unsigned i=0;i<4096;++i)if(callbacks[i]) {
        std::fprintf(stderr,"controlled guest callback page is not empty at RVA%x\n",0x3200000+i);return 2;
    }
#else
    auto* callbacks=(uint8_t*)mmap(nullptr,4096,PROT_READ|PROT_WRITE|PROT_EXEC,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if(callbacks==MAP_FAILED)return 2;
#endif
    for(unsigned i=0;i<33;++i)patch((uint64_t)callbacks+32*i,(uint64_t)&entityNativeCall,true);
    wr<uint8_t>(G(0x241aa30),0xc3); // pure stack probe, reservation supplied by native sub rsp,rax
    alignas(16) static std::array<uint8_t,1<<20> stack{};
    entityStackRsp=(uint64_t)stack.data()+stack.size()-0x108;
    useTls((uint64_t)gTlsBlock);wr<uint32_t>(G(0x2e97518),7);
    alignas(16) static std::array<uint8_t,0x16000> actualTls{};
    alignas(16) static std::array<uint8_t,0x60> actualTeb{};
    std::array<uint64_t,1024> actualSlots{};
    uint8_t* oracleTeb=gTeb;
    if(borrowed) {
        oracleTls=actualTls.data();oracleTeb=actualTeb.data();actualSlots.fill((uint64_t)oracleTls);
        wr<uint64_t>((uint64_t)oracleTeb+0x58,(uint64_t)actualSlots.data());
        // An ignored borrowed TEB must disagree with the original's TLS-init/deferred behavior.
        gTlsBlock[0x638]=0;gTlsBlock[0x590]=0xff;
    }
#ifdef TSE_BOOT_WORLD_FRAME
    struct Timer final:tse::timer::TimerHost {uint64_t counter() final {return 1000000;}} timer;
    tse::traffic::BootWorldFrame bootWorld(timer,(uint64_t)oracleTeb);
    for(unsigned i=0;i<33;++i) {
        const auto target=(uint64_t)callbacks+32*i;
        tse::boot::setExternalCallback(target,[target](tse::boot::CallbackRegisters& r) {
            r.gpr[0]=bootActive->call(r.gpr[4],target,r.gpr[1],r.gpr[2],r.gpr[8]);
        });
    }
#endif
    unsigned long oldGs=0;
    if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,oracleTeb))return 2;
    std::array<uint8_t,24*32> beforeRegistry{},nativeRegistry{};
    std::array<uint8_t,0x640> beforeTls{},nativeTls{};
    std::array<uint8_t,12> nativeDescriptor{};
    std::array<uint8_t,32> nativeDeferred{};
    std::mt19937_64 rng(0xfed690fed6e0ull);
    uint64_t checks=0,bad=0,updates=0,inits=0,removals=0,empty=0,zeroMask=0;
    for(unsigned trial=0;trial<100000;++trial) {
        uint32_t mask=trial%5?uint32_t(1u<<(trial%32)):uint32_t(rng());
        if(trial%31==0)mask=0;
        zeroMask+=mask==0;
        for(unsigned i=0;i<33;++i)wr<uint64_t>(G(0x4454470)+8*i,(uint64_t)callbacks+32*i);
        for(unsigned i=0;i<32;++i) {
            wr<uint64_t>(G(0x444b230)+24*i,0x10000+16*i);
            wr<uint32_t>(G(0x444b238)+24*i,uint32_t(rng()));
        }
        const int32_t count=int32_t(trial%34)-1;empty+=count<=0;
        wr<int32_t>(G(0x4454468),count);wr<uint64_t>(G(0x4454570),0);
        std::memcpy(beforeRegistry.data(),(void*)G(0x444b230),beforeRegistry.size());
        for(auto& b:beforeTls)b=uint8_t(rng());beforeTls[0x590]=uint8_t(trial&1);beforeTls[0x638]=uint8_t((trial>>1)&1);
#ifdef TSE_BOOT_WORLD_FRAME
        // Positive boot path has initialized TLS and no deferred-removal mode; the full direct oracle retains
        // every initializer/removal gate. Existing boot bodies take precedence over controlled replacements.
        beforeTls[0x590]=0;beforeTls[0x638]=1;
#endif
        std::memcpy(oracleTls,beforeTls.data(),beforeTls.size());
        std::memset((void*)(entityStackRsp-0x3200),0xa5,0x3200);
        const uint64_t context=rng();Services native;native.scenario=trial;
#ifdef TSE_BOOT_WORLD_FRAME
        native.scenario&=~(16u|32u);
#endif
        active=&native;entityNativeRoot(mask,context);
        const auto nativeCount=rd<int32_t>(G(0x4454468));const auto nativePending=rd<uint64_t>(G(0x4454570));
        std::memcpy(nativeRegistry.data(),(void*)G(0x444b230),nativeRegistry.size());
        std::memcpy(nativeTls.data(),oracleTls,nativeTls.size());
        std::memcpy(nativeDescriptor.data(),(void*)(entityStackRsp-0x40),nativeDescriptor.size());
        std::memcpy(nativeDeferred.data(),(void*)(entityStackRsp-0x3108),nativeDeferred.size());
        std::memcpy((void*)G(0x444b230),beforeRegistry.data(),beforeRegistry.size());
        wr<int32_t>(G(0x4454468),count);wr<uint64_t>(G(0x4454570),0);
        std::memcpy(oracleTls,beforeTls.data(),beforeTls.size());std::memset((void*)(entityStackRsp-0x3200),0xa5,0x3200);
        Services port;port.scenario=native.scenario;
        tse::NativeTebScope actual(oracleTeb);
#ifdef TSE_BOOT_WORLD_FRAME
        bootActive=&port;
        tse::boot::CallbackRegisters r;r.gpr[1]=mask;r.gpr[2]=context;
        tse::boot::runCallback(entityStackRsp,G(0xfed690),r);
#else
        tse::traffic::NativeWorldServices world(port);world.call(entityStackRsp,G(0xfed690),mask,context);
#endif
        const bool order=native.events==port.events;
        const bool state=nativeCount==rd<int32_t>(G(0x4454468)) && nativePending==rd<uint64_t>(G(0x4454570)) &&
            !std::memcmp(nativeRegistry.data(),(void*)G(0x444b230),nativeRegistry.size()) &&
            !std::memcmp(nativeTls.data(),oracleTls,nativeTls.size());
        const bool locals=!std::memcmp(nativeDescriptor.data(),(void*)(entityStackRsp-0x40),nativeDescriptor.size()) &&
            (!(trial&1)||!std::memcmp(nativeDeferred.data(),(void*)(entityStackRsp-0x3108),nativeDeferred.size()));
        checks+=3;updates+=native.updates;inits+=native.inits;removals+=native.removals;
        if((!order||!state||!locals)&&bad++<5)
            std::printf("case%u mask%x count%d order%d state%d locals%d native%zu port%zu\n",trial,mask,count,order,state,locals,native.events.size(),port.events.size());
    }
    syscall(SYS_arch_prctl,ARCH_SET_GS,oldGs);
#ifdef TSE_BOOT_WORLD_FRAME
    for(unsigned i=0;i<33;++i)tse::boot::setExternalCallback((uint64_t)callbacks+32*i,{});
    std::printf("actual boot entity path (initialized TLS/deferred0): ");
#endif
#ifndef TSE_BOOT_WORLD_FRAME
    munmap(callbacks,4096);
#endif
    if(borrowed)std::printf("borrowed actual TEB: ");
    std::printf("entity-update100000 cases/%llu updates/%llu inits/%llu removals/%llu checks/%llu mismatches;empty%llu zeroMask%llu: %s\n",
        (unsigned long long)updates,(unsigned long long)inits,(unsigned long long)removals,(unsigned long long)checks,
        (unsigned long long)bad,(unsigned long long)empty,(unsigned long long)zeroMask,bad?"FAIL":"PASS");return bad?1:0;
}
