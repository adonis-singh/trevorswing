// Native d69050/d4e8d0 on controlled allocator/config/pool/TLS services, retaining encoded pool state.
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <array>
#include <random>
#include <vector>
#include "../../tests/math/pe.h"
#include "../src/core/lifted/runtime.h"
#include "../src/core/lifted/teb.h"
#include "tse/traffic.h"
#ifdef TSE_BOOT_WORLD_FRAME
#include "tse/world_boot.h"
#include "boot.h"
#endif

extern "C" {
uint64_t poolTarget=0,poolRsp=0,poolHostRsp=0,poolCallbackRsp=0,poolReturn=0;
void __attribute__((ms_abi)) poolRoot(uint64_t,uint64_t,uint64_t);
void __attribute__((ms_abi)) poolCall();
uint64_t __attribute__((ms_abi)) poolBody(uint64_t,uint64_t,uint64_t,uint64_t);
}
asm(".text\n"
    "poolRoot:\n mov %rsp,poolHostRsp(%rip)\n mov poolRsp(%rip),%rsp\n"
    " lea poolDone(%rip),%rax\n mov %rax,(%rsp)\n jmp *poolTarget(%rip)\n"
    "poolDone:\n mov %rax,poolReturn(%rip)\n mov poolHostRsp(%rip),%rsp\n ret\n"
    "poolCall:\n mov %rsp,poolCallbackRsp(%rip)\n jmp poolBody\n");
namespace {
uint64_t base;
struct alignas(16) Heap {
    std::array<uint8_t,0x30> pool,extraPool;std::array<uint8_t,0x20> factory;
    std::array<uint8_t,0x20> config;std::array<std::array<uint8_t,0x2b0>,2> params;
    std::array<uint8_t,0xb0> settings;std::array<uint8_t,0x400> oldItems,newItems;
};
struct Event {uint64_t target,a,b,c,d,e,f,depth,after;bool operator==(const Event&) const=default;};
struct Services:tse::traffic::TrafficServices {
    std::vector<Event> events;Heap* heap;unsigned scenario=0,settingsCalls=0,allocCalls=0;bool vehicle=false;
    void call(LiftCpu& cpu,uint64_t target,bool import) final {
        if(import)std::abort();
        const auto r=target-base,rsp=cpu.g[4];
        uint64_t a=r==0xebb710?0:cpu.g[1],b=0,c=0,d=0,e=0,f=0;
        if(r==0x149060) {b=cpu.g[2];c=cpu.g[8];}
        if(r==0x18b0)b=cpu.g[2];
        if(r==0x15a490) {b=cpu.g[2];c=cpu.g[8];d=cpu.g[9];e=rd<uint32_t>(rsp+0x28);f=rd<uint64_t>(rsp+0x30);}
        events.push_back({target,a,b,c,d,e,f,poolRsp-rsp,rd<uint64_t>(rsp)-base});
        switch(r) {
        case 0x18a0:
            if(!vehicle)wr<uint32_t>(base+0x434ab4c,scenario^0xdead);
            cpu.g[0]=(uint64_t)((allocCalls++&1)?heap->extraPool.data():heap->pool.data());return;
        case 0x18b0: cpu.g[0]=(uint64_t)heap->newItems.data();return;
        case 0x18d0: std::memset(heap->oldItems.data(),0xdd,heap->oldItems.size());cpu.g[0]=0;return;
        case 0x149060: cpu.g[0]=scenario%1025;return;
        case 0xebb710: cpu.g[0]=rd<uint32_t>(base+0x436025c);return;
        case 0x15a490:
            wr<uint64_t>(a,base+0x282c656);wr<uint32_t>(a+8,uint32_t(b));wr<uint32_t>(a+12,uint32_t(d));
            wr<uint32_t>(a+16,uint32_t(e));wr<uint64_t>(a+24,f);cpu.g[0]=a;return;
        case 0x241a5bc: wr<int32_t>(a,scenario&1?-1:5);cpu.g[0]=0;return;
        case 0x241a7cc: cpu.g[0]=0;return;
        case 0x241a624: wr<int32_t>(a,5);wr<int32_t>((uint64_t)gTlsBlock+0x634,5);cpu.g[0]=0;return;
        case 0x507630: wr<uint64_t>(a,(uint64_t)heap->settings.data());cpu.g[0]=a;return;
        case 0x4b9000:
            if(!settingsCalls++) {
                if(scenario&4)wr<int32_t>((uint64_t)heap->params[0].data()+0x288,int32_t(scenario));
                if(scenario&8)wr<uint64_t>((uint64_t)heap->config.data()+0x18,(uint64_t)heap->params[1].data());
            }
            cpu.g[0]=(uint64_t)heap->settings.data();return;
        default: std::abort();
        }
    }
};
Services* active;
struct Span {uint32_t rva;std::vector<uint8_t> before,after;};
}
extern "C" uint64_t __attribute__((ms_abi)) poolBody(uint64_t a,uint64_t b,uint64_t c,uint64_t d) {
    const auto after=rd<uint64_t>(poolCallbackRsp)-base;
    uint32_t rva=0;
    switch(after) {
    case 0xd4e8e6:rva=0x18a0;break;case 0xd4e8fd:rva=0x149060;break;
    case 0xd4e94c:rva=0x15a490;break;case 0xd4e9cc:rva=0x241a5bc;break;
    case 0xd4e9e5:rva=0x241a7cc;break;case 0xd4e9f1:rva=0x241a624;break;
    case 0x13b9079:rva=0x4b9000;break;case 0x13b90b3:rva=0x241a5bc;break;
    case 0x13b90c8:rva=0x507630;break;case 0x13b90d4:rva=0x241a7cc;break;case 0x13b90e0:rva=0x241a624;break;
    case 0xf66613:case 0xf781f3:rva=0x18a0;break;
    case 0xf66622:rva=0xebb710;break;
    case 0xf66632:case 0xf7820d:rva=0x149060;break;
    case 0xf66681:case 0xf7825c:rva=0x15a490;break;
    case 0xf6670e:case 0xf782dc:rva=0x241a5bc;break;
    case 0xf66727:case 0xf782f5:rva=0x241a7cc;break;
    case 0xf66733:case 0xf78301:rva=0x241a624;break;
    case 0xd93abc:case 0xd93afe:case 0xf64d84:case 0xf64db5:rva=0x18b0;break;
    case 0xd93b7b:case 0xf64e09:rva=0x18d0;break;
    default:std::abort();
    }
    LiftCpu cpu{};cpu.g[4]=poolCallbackRsp;cpu.g[1]=a;cpu.g[2]=b;cpu.g[8]=c;cpu.g[9]=d;
    active->call(cpu,base+rva,false);return cpu.g[0];
}
uint64_t G(uint64_t rva) {return base+rva;}
uint64_t liftCode(uint64_t p) {return p-base;}
[[noreturn]] void liftBadTarget(uint64_t site,uint64_t target) {
    std::fprintf(stderr,"pool oracle: unknown%llx at%llx\n",(unsigned long long)target,(unsigned long long)site);std::abort();
}
[[noreturn]] void liftUnreached(uint64_t rva) {liftBadTarget(rva,rva);}
#ifdef TSE_BOOT_WORLD_FRAME
// The linked simulator's program clock is outside this controlled constructor test; any use is a failure.
uint32_t liftTimeGetTime() {std::fprintf(stderr,"pool oracle reached simulator clock\n");std::abort();}
#endif
int main(int argc,char** argv) {
    if(argc!=2&&argc!=3)return 2;
    const bool config=argc==3 && !std::strcmp(argv[2],"config");
    const bool vehicle=argc==3 && !std::strcmp(argv[2],"vehicle");
    const bool lod=argc==3 && !std::strcmp(argv[2],"lod");
    if(argc==3&&!config&&!vehicle&&!lod)return 2;
    base=pe::map(argv[1]).base;
    for(uint32_t r:{0x18a0,0x149060,0x15a490,0x241a5bc,0x241a7cc,0x241a624,0x4b9000,0x507630,0xebb710,0x18b0,0x18d0}) {
        const auto at=G(r);wr<uint8_t>(at,0x48);wr<uint8_t>(at+1,0xb8);
        wr<uint64_t>(at+2,(uint64_t)&poolCall);wr<uint8_t>(at+10,0xff);wr<uint8_t>(at+11,0xe0);
    }
    useTls((uint64_t)gTlsBlock);wr<uint32_t>(G(0x2e97518),7);
#ifdef TSE_BOOT_WORLD_FRAME
    struct Timer final:tse::timer::TimerHost {uint64_t counter() final {return 1000000;}} timer;
    tse::traffic::BootWorldFrame world(timer,(uint64_t)gTeb);
#endif
    uint64_t oldGs=0;
    if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,gTeb))return 2;
    alignas(16) static std::array<uint8_t,1<<16> stack{};
    poolRsp=(uint64_t)stack.data()+stack.size()-0x108;
    std::vector<Span> spans;
    const std::vector<std::pair<uint32_t,unsigned>> ranges=lod?std::vector<std::pair<uint32_t,unsigned>>{}:vehicle?
        std::vector<std::pair<uint32_t,unsigned>>{{0x4437458,24},{0x444a2a8,24},{0x28d2dd4,4},{0x29cafe8,4},{0x2e96fb0,8},{0x436025c,4}}:config?
        std::vector<std::pair<uint32_t,unsigned>>{{0x28c2408,16},{0x434eb94,8},{0x28c2328,4},{0x29caf38,4},{0x2e96fb0,8},{0x29c8818,8}}:
        std::vector<std::pair<uint32_t,unsigned>>{{0x434a938,24},{0x434ab4c,4},{0x28c67ac,4},{0x29cafe8,4},{0x2e96fb0,8}};
    for(auto [r,n]:ranges)
        spans.push_back({r,std::vector<uint8_t>(n),std::vector<uint8_t>(n)});
    std::mt19937_64 rng(0xd69050d4e8d0ull);Heap heap,before,nativeHeap;
    std::array<uint8_t,0x640> beforeTls{},nativeTls{};
    uint64_t checks=0,bad=0,callbacks=0,inits=0;
    for(unsigned trial=0;trial<20000;++trial) {
        for(auto& s:spans) {for(auto& b:s.before)b=uint8_t(rng());std::memcpy((void*)G(s.rva),s.before.data(),s.before.size());}
        for(auto* p=(uint8_t*)&heap;p!=(uint8_t*)&heap+sizeof heap;++p)*p=uint8_t(rng());
        wr<int32_t>(G(config?0x29caf38:0x29cafe8),trial%3==0?7:-5);wr<int32_t>((uint64_t)gTlsBlock+0x634,0);
        if(config) {
            wr<uint64_t>(G(0x2e96fb0),(uint64_t)heap.config.data());
            wr<uint64_t>((uint64_t)heap.config.data()+0x18,(uint64_t)heap.params[0].data());
            constexpr uint32_t quality[]={0,0x80000000,1,0x3f000000,0x3f800000,0xbf800000,0x7f800000,0x7fc12345};
            wr<uint32_t>((uint64_t)heap.settings.data()+0xa8,quality[trial%8]);
            for(auto& p:heap.params)for(unsigned i=0;i<p.size();i+=4)
                wr<uint32_t>((uint64_t)p.data()+i,trial%5?uint32_t(rng()):0);
        }
        const bool factory=trial&2;poolTarget=G(factory?0xd69050:0xd4e8d0);
        const auto count=uint32_t(rng()),flags=uint32_t(rng());
        if(config)poolTarget=G(factory?0x13b9040:0xd6a5a0);
        if(vehicle)poolTarget=G(trial%3==0?0xf781a0:trial%3==1?0xf66600:0xf781e0);
        if(lod) {
            poolTarget=G(factory?0xd93a80:0xf64d50);
            const auto capacity=uint16_t(trial%32),used=uint16_t((trial/32)%(capacity+1));
            wr<uint64_t>((uint64_t)heap.factory.data(),capacity?(uint64_t)heap.oldItems.data():0);
            wr<uint16_t>((uint64_t)heap.factory.data()+8,used);
            wr<uint16_t>((uint64_t)heap.factory.data()+10,capacity);
        }
        const auto a=lod?(uint64_t)heap.factory.data():vehicle?(uint64_t)heap.factory.data():config?(uint64_t)heap.params[0].data()+0x288:factory?(uint64_t)heap.factory.data():uint64_t(count);
        const auto b=lod?uint64_t(rng()%32):vehicle?uint64_t(flags):config?(uint64_t)heap.params[0].data()+0x284:factory?uint64_t(rng()):4;
        const auto c=factory?uint64_t(rng()):uint64_t(flags);
        before=heap;std::memcpy(beforeTls.data(),gTlsBlock,beforeTls.size());
        for(auto& s:spans)std::memcpy(s.before.data(),(void*)G(s.rva),s.before.size());
        Services native;native.heap=&heap;native.scenario=trial;native.vehicle=vehicle;active=&native;
        poolRoot(a,b,c);const auto expectedReturn=poolReturn;nativeHeap=heap;
        std::memcpy(nativeTls.data(),gTlsBlock,nativeTls.size());
        for(auto& s:spans) {std::memcpy(s.after.data(),(void*)G(s.rva),s.after.size());std::memcpy((void*)G(s.rva),s.before.data(),s.before.size());}
        heap=before;std::memcpy(gTlsBlock,beforeTls.data(),beforeTls.size());
        Services port;port.heap=&heap;port.scenario=trial;port.vehicle=vehicle;
        LiftCpu cpu{};cpu.g[4]=poolRsp;cpu.g[1]=a;cpu.g[2]=b;cpu.g[8]=c;
        {tse::traffic::TrafficServiceScope scope(port);
#ifdef TSE_BOOT_WORLD_FRAME
            tse::boot::CallbackRegisters registers;
            std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
            tse::boot::runCallback(poolRsp,poolTarget,registers);
            std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
#else
            if(lod)tse::traffic::PopulationLodResize(cpu,poolTarget);
            else if(config)tse::traffic::PopulationConfigInit(cpu,poolTarget);
            else if(vehicle)tse::traffic::VehicleIntelligenceInit(cpu,poolTarget);
            else tse::traffic::PedIntelligenceInit(cpu,poolTarget);
#endif
        }
        bool equal=native.events==port.events && !std::memcmp(&heap,&nativeHeap,sizeof heap) &&
            !std::memcmp(gTlsBlock,nativeTls.data(),nativeTls.size()) && cpu.g[0]==expectedReturn;checks+=4;
        for(auto& s:spans) {equal&=!std::memcmp(s.after.data(),(void*)G(s.rva),s.after.size());++checks;}
        callbacks+=native.events.size();for(auto& e:native.events)inits+=e.target==G(0x241a5bc);
        if(!equal && bad++<5)std::printf("case%u factory%d native%zu port%zu differ\n",trial,factory,native.events.size(),port.events.size());
    }
    syscall(SYS_arch_prctl,ARCH_SET_GS,oldGs);
    std::printf("%s20000 cases/%llu callbacks/%llu TLS inits/%llu checks/%llu mismatches: %s\n",
        lod?"population LOD resize":vehicle?"vehicle intelligence init":config?"population config":"ped intelligence init",
        (unsigned long long)callbacks,(unsigned long long)inits,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");
    return bad?1:0;
}
