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
#ifdef TSE_BOOT_WORLD_FRAME
#include "tse/world_boot.h"
#include "boot.h"
#endif

extern "C" {
uint64_t entityNativeTarget=0,entityStackRsp=0,entityHostRsp=0;
void __attribute__((ms_abi)) entityNativeRoot(uint32_t,uint64_t);
void __attribute__((ms_abi)) entityNativeCall();
uint64_t __attribute__((ms_abi)) entityNativeBody(uint64_t,uint64_t,uint64_t,uint64_t);
}
asm(".text\n"
    "entityNativeRoot:\n mov %rsp,entityHostRsp(%rip)\n mov entityStackRsp(%rip),%rsp\n"
    " lea entityNativeDone(%rip),%rax\n mov %rax,(%rsp)\n jmp *entityNativeTarget(%rip)\n"
    "entityNativeDone:\n mov entityHostRsp(%rip),%rsp\n ret\n"
    "entityNativeCall:\n mov %rsp,%r9\n jmp entityNativeBody\n");
namespace {
uint64_t base;
uint8_t* oracleTls=gTlsBlock;
template<class T> T rd(uint64_t p) {T v;std::memcpy(&v,(void*)p,sizeof v);return v;}
template<class T> void wr(uint64_t p,T v) {std::memcpy((void*)p,&v,sizeof v);}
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
int main(int argc,char** argv) {
    const bool borrowed=argc==3&&!std::strcmp(argv[2],"borrowed");
    if(argc!=2&&!borrowed)return 2;
    const auto image=pe::map(argv[1]);base=image.base;entityNativeTarget=G(0xfed690);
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
