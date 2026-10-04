// Existing native boot leaves exercise frame callback integer/scalar arguments and caller-owned outputs.
#include "boot.h"
#include "host.h"
#include "../../engine/src/core/lifted/teb.h"
#include "../../engine/src/core/lifted/runtime.h"
#include "../../engine/tests/gta_dump.h"
#include "tse/ambient_audio.h"
#include "../math/pe.h"
#include "../math/site.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>
#include <thread>
#include <stdexcept>
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
static uint64_t showHandle,showCommand;
__attribute__((ms_abi)) uint64_t nativeShow(uint64_t handle,uint64_t command) {
    showHandle=handle;showCommand=command;
    return tse::boot::host::hostShowWindow(handle,command);
}
__attribute__((ms_abi)) uint64_t nativeOnce(uint64_t once,uint64_t flags,uint64_t pending,uint64_t context) {
    return tse::boot::host::hostInitOnceBeginInitialize(once,flags,pending,context);
}

static bool checkAmbientMath(const pe::Image& image) {
    static_assert(sizeof(site::Ctx)==sizeof(LiftCpu));
    uint64_t priorGs=0;if(syscall(SYS_arch_prctl,ARCH_GET_GS,&priorGs))return false;
    struct RestoreGs {uint64_t value;~RestoreGs(){if(syscall(SYS_arch_prctl,ARCH_SET_GS,value))std::abort();}} restore{priorGs};
    gd::thread_setup();
    struct NativeMath final:tse::audio::AmbientMathServices {
        unsigned calls=0;
        void call(tse::audio::AmbientRegisters registers,uint32_t importRva) override {
            site::Ctx input{},output{};
            std::memcpy(input.xmm,registers.x,sizeof input.xmm);std::memcpy(input.gpr,registers.g,sizeof input.gpr);
            uint64_t continuation=0;std::memcpy(&continuation,reinterpret_cast<void*>(registers.g[4]),8);
            site::Patch returned(continuation);
            // Original installed CRT is a required oracle service only; production never executes this DLL.
            site::run(gd::g_ucrt.export_va(importRva==0x51226d4?"powf":"sinf"),input,output);
            if(output.gpr[site::RSP]!=input.gpr[site::RSP]+8)std::abort();
            output.gpr[site::RSP]-=8;
            std::memcpy(registers.x,output.xmm,sizeof output.xmm);std::memcpy(registers.g,output.gpr,sizeof output.gpr);
            ++calls;
        }
    } math;
    using Math=std::function<void(tse::audio::AmbientRegisters)>;
    const std::array<std::pair<uint64_t,Math>,2> roots={{{0xa859e0,[&](auto registers){tse::audio::interpolateCurve(registers,&math);}},
                                                      {0xa9ccc0,tse::audio::updateLinearRamp}}};
    for(auto [root,routine]:roots)tse::boot::setExternalCallback(image.va(root),[routine](auto& regs){
        LiftCpu cpu;std::memcpy(cpu.x,regs.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,regs.gpr.data(),sizeof cpu.g);
        routine({cpu.x,cpu.g});std::memcpy(regs.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(regs.gpr.data(),cpu.g,sizeof cpu.g);
    });
    std::mt19937_64 rng(0xa859e0);
    alignas(16)std::array<uint8_t,4096> stack{};
    const uint64_t rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-256)+8;
    alignas(16)std::array<uint8_t,64> object{};
    alignas(16)std::array<uint8_t,160> knots{};
    const auto put=[](void* out,auto value){std::memcpy(out,&value,sizeof value);};
    const auto scalar=[&](){return float(int32_t(rng()%20001)-10000)/4096.0f;};
    const std::array<uint32_t,12> special={0,0x80000000,1,0x80000001,0x007fffff,0x807fffff,
                                         0x7f800000,0xff800000,0x7fc12345,0x7fa12345,0xffc54321,0x3f800000};
    unsigned checks=0;
    for(unsigned path=0;path!=3;++path){
        // a9cd3f and a9cd40 overlap a14-byte patch: exercise the two original exits separately.
        const uint64_t root=path==0?0xa859e0:0xa9ccc0;
        site::Patch end(image.va(path==0?0xa85a5d:path==1?0xa9cd3f:0xa9cd51));
        const auto routine=roots[path==0?0:1].second;
        for(unsigned trial=0;trial!=50000;++trial){
            tse::simd::setcsr(0x1f80|((trial&1)?0x40:0)|((trial&2)?0x8000:0));
            site::Ctx input{},expected{};
            for(auto& lane:input.xmm)for(auto& word:lane)put(&word,uint32_t(rng()));
            for(auto& reg:input.gpr)reg=rng();
            input.gpr[site::RSP]=rsp;input.gpr[site::RCX]=reinterpret_cast<uint64_t>(object.data());
            for(auto& byte:object)byte=uint8_t(rng());
            if(path==0){
                for(auto& byte:knots)byte=uint8_t(rng());
                put(object.data(),trial%5?reinterpret_cast<uint64_t>(knots.data()):uint64_t(0));
                put(knots.data()+0x10,uint32_t(2+trial%14));
                for(unsigned k=0;k!=16;++k){put(knots.data()+0x14+k*8,float(k)/4-1);put(knots.data()+0x18+k*8,scalar());}
                for(unsigned offset=8;offset<0x20;offset+=4)put(object.data()+offset,scalar());
                put(object.data()+0x20,-0.5f);put(object.data()+0x24,1.5f);
                object[0x28]=uint8_t(trial%16);object[0x29]=uint8_t((trial>>4)&1);object[0x2a]=uint8_t((trial>>5)&1);
            }else{
                object[0xc]=uint8_t((object[0xc]&~3u)|(path==2?3u:trial%3));
                put(object.data(),trial%5?std::bit_cast<uint32_t>(scalar()):special[trial%special.size()]);
                put(object.data()+4,trial%7?std::bit_cast<uint32_t>(scalar()):special[(trial/7)%special.size()]);
                put(object.data()+8,uint32_t(rng()));
            }
            for(unsigned lane=1;lane!=4;++lane)put(&input.xmm[lane][0],trial%11?std::bit_cast<uint32_t>(scalar()):special[(trial+lane)%special.size()]);
            for(auto& byte:stack)byte=uint8_t(rng());
            put(reinterpret_cast<void*>(rsp+0x28),scalar());put(reinterpret_cast<void*>(rsp+0x30),scalar());
            const auto initialObject=object;const auto initialStack=stack;const auto initialKnots=knots;
            site::run(image.va(root),input,expected);
            const auto expectedObject=object;const auto expectedStack=stack;
            object=initialObject;stack=initialStack;
            LiftCpu direct;std::memcpy(&direct,&input,sizeof direct);routine({direct.x,direct.g});
            checks+=3;
            if(std::memcmp(&direct,&expected,sizeof direct)||object!=expectedObject||stack!=expectedStack||knots!=initialKnots){
                for(unsigned k=0;k!=16;++k)if(direct.g[k]!=expected.gpr[k])std::fprintf(stderr," GPR%u %llx/%llx\n",k,(unsigned long long)direct.g[k],(unsigned long long)expected.gpr[k]);
                for(unsigned k=0;k!=16;++k)if(std::memcmp(&direct.x[k],expected.xmm[k],16))std::fprintf(stderr," XMM%u differs\n",k);
                std::fprintf(stderr," object%d stack%d knots%d\n",object==expectedObject,stack==expectedStack,knots==initialKnots);
                std::fprintf(stderr,"ambient math direct root%llx case%u\n",(unsigned long long)root,trial);return false;
            }
            object=initialObject;stack=initialStack;
            tse::boot::CallbackRegisters hosted;
            std::memcpy(hosted.xmm.data(),input.xmm,sizeof input.xmm);std::memcpy(hosted.gpr.data(),input.gpr,sizeof input.gpr);
            tse::boot::runCallback(rsp,image.va(root),hosted);
            checks+=3;
            if(std::memcmp(hosted.xmm.data(),expected.xmm,sizeof expected.xmm)||std::memcmp(hosted.gpr.data(),expected.gpr,sizeof expected.gpr)||
               object!=expectedObject||stack!=expectedStack||knots!=initialKnots){
                std::fprintf(stderr,"ambient math hosted root%llx case%u\n",(unsigned long long)root,trial);return false;
            }
            if(path==0&&trial==7){
                object=initialObject;stack=initialStack;
                LiftCpu missing;std::memcpy(&missing,&input,sizeof missing);bool rejected=false;
                try{tse::audio::interpolateCurve({missing.x,missing.g});}catch(const std::logic_error&){rejected=true;}
                ++checks;if(!rejected)return false;
            }
        }
    }
    for(auto [root,routine]:roots)tse::boot::setExternalCallback(image.va(root),{});
    tse::simd::setcsr(0x1f80);
    std::printf("ambient math callbacks:150000 native roots/%u direct+hosted wholeCPU-stack-object checks/0; %u required originalCRT service calls; unbound rejected\n",checks,math.calls);
    return true;
}

// a9b510: packed unsigned-key lookup; caller supplies output pointer, not a scalar-return ABI.
static bool checkPackedKeys(const pe::Image& image) {
    std::mt19937_64 random(0xa9b510);
    alignas(16)std::array<uint8_t,32> object;
    alignas(16)std::array<uint8_t,320> table;
    alignas(16)std::array<uint8_t,1024> stack;
    const auto address=[](auto& value){return reinterpret_cast<uint64_t>(&value);};
    const auto put=[](uint64_t pointer,auto value){std::memcpy(reinterpret_cast<void*>(pointer),&value,sizeof value);};
    const auto rsp=address(stack)+stack.size()-128+8;
    site::Patch finish(image.va(0xa9b56b)); // Only this leaf's return is reached; no overlapping live entry.
    unsigned checks=0,hits=0,aliases=0,missing=0;
    for(unsigned trial=0;trial<100000;++trial) {
        for(auto& byte:object)byte=uint8_t(random());for(auto& byte:table)byte=uint8_t(random());
        for(auto& byte:stack)byte=uint8_t(random());
        const auto data=address(table)+3;
        const int32_t count=trial%7==0?-1:trial%7==1?INT32_MIN:int32_t(trial%33);
        put(data+5,count);
        std::array<uint32_t,32> keys{};
        for(unsigned k=0;k<keys.size();++k)keys[k]=uint32_t(random()%1024);
        std::sort(keys.begin(),keys.end());
        for(unsigned k=0;k<keys.size();++k){put(data+9+k*8,keys[k]);put(data+0xd+k*8,uint32_t(random()));}
        const uint64_t pointer=trial%11?data:0;put(address(object)+8,pointer);
        site::Ctx input{},expected{};
        for(auto& x:input.xmm)for(auto& word:x)put(address(word),uint32_t(random()));
        for(auto& g:input.gpr)g=random();input.gpr[site::RSP]=rsp;input.gpr[site::RCX]=address(object)+8;
        input.gpr[site::RDX]=trial%4==0?address(table)+8:trial%4==1?address(table)+12+8*(trial%32):
                             trial%4==2?address(object)+24:rsp+0x28;
        const uint32_t key=trial%5==0?UINT32_MAX:trial%5==1?0:keys[trial%keys.size()];
        input.gpr[site::R8]=(random()&0xffffffff00000000ull)|key;
        const auto beforeObject=object;const auto beforeTable=table;const auto beforeStack=stack;
        site::run(image.va(0xa9b510),input,expected);
        const auto wantedObject=object;const auto wantedTable=table;const auto wantedStack=stack;
        uint32_t value;std::memcpy(&value,reinterpret_cast<void*>(input.gpr[site::RDX]),4);
        hits+=value!=UINT32_MAX;missing+=pointer==0||count<=0;aliases+=trial%4<2;
        object=beforeObject;table=beforeTable;stack=beforeStack;
        tse::boot::CallbackRegisters actual;
        std::memcpy(actual.xmm.data(),input.xmm,sizeof input.xmm);std::memcpy(actual.gpr.data(),input.gpr,sizeof input.gpr);
        tse::boot::runCallback(rsp,image.va(0xa9b510),actual);checks+=4;
        if(std::memcmp(actual.xmm.data(),expected.xmm,sizeof expected.xmm)||std::memcmp(actual.gpr.data(),expected.gpr,sizeof expected.gpr)||
           object!=wantedObject||table!=wantedTable||stack!=wantedStack){
            std::fprintf(stderr,"packed key trial%u count%d key%x\n",trial,count,key);return false;
        }
    }
    std::printf("packed-key callback:100000 original roots/%u wholeCPU-stack-table-object checks/0; %u hits/%u null-empty-negative/%u output aliases\n",checks,hits,missing,aliases);
    return true;
}
// a91950 owns only its atomic count; stack aliases and every register remain caller-owned.
static bool checkSoundRetain(const pe::Image& image) {
    tse::boot::setExternalCallback(image.va(0xa91950),[](auto& registers){
        LiftCpu cpu;std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
        tse::audio::retainSound({cpu.x,cpu.g});
        std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
    });
    std::mt19937_64 random(0xa91950);
    alignas(16)std::array<uint8_t,160> object;
    alignas(16)std::array<uint8_t,1024> stack;
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-128)+8;
    unsigned checks=0,aliases=0;
    {
        site::Patch finish(image.va(0xa91954));
        for(unsigned trial=0;trial<100000;++trial) {
            for(auto& byte:object)byte=uint8_t(random());for(auto& byte:stack)byte=uint8_t(random());
            site::Ctx input{},expected{};
            for(auto& x:input.xmm)for(auto& word:x){const auto bits=uint32_t(random());std::memcpy(&word,&bits,4);}
            for(auto& g:input.gpr)g=random();input.gpr[site::RSP]=rsp;
            input.gpr[site::RCX]=trial%2?reinterpret_cast<uint64_t>(object.data())+16+(trial%4):rsp+0x28+(trial%4)-0x50;
            aliases+=trial%2==0;
            const uint32_t count=trial%5==0?UINT32_MAX:trial%5==1?0x7fffffffu:uint32_t(random());
            std::memcpy(reinterpret_cast<void*>(input.gpr[site::RCX]+0x50),&count,4);
            for(unsigned retained=0;retained<3;++retained){
                const auto beforeObject=object;const auto beforeStack=stack;
                site::run(image.va(0xa91950),input,expected);
                const auto wantedObject=object;const auto wantedStack=stack;
                object=beforeObject;stack=beforeStack;
                LiftCpu direct;std::memcpy(&direct,&input,sizeof direct);tse::audio::retainSound({direct.x,direct.g});checks+=3;
                if(std::memcmp(&direct,&expected,sizeof direct)||object!=wantedObject||stack!=wantedStack)
                    return std::fprintf(stderr,"sound retain direct trial%u retained%u\n",trial,retained),false;
                object=beforeObject;stack=beforeStack;
                tse::boot::CallbackRegisters actual;
                std::memcpy(actual.xmm.data(),input.xmm,sizeof input.xmm);std::memcpy(actual.gpr.data(),input.gpr,sizeof input.gpr);
                tse::boot::runCallback(rsp,image.va(0xa91950),actual);checks+=3;
                if(std::memcmp(actual.xmm.data(),expected.xmm,sizeof expected.xmm)||std::memcmp(actual.gpr.data(),expected.gpr,sizeof expected.gpr)||
                   object!=wantedObject||stack!=wantedStack)
                    return std::fprintf(stderr,"sound retain hosted trial%u retained%u\n",trial,retained),false;
            }
        }
    }
    tse::boot::setExternalCallback(image.va(0xa91950),{});
    for(auto& byte:object)byte=uint8_t(random());
    const auto before=object;
    auto concurrent=[&](bool original){
        object=before;std::vector<std::thread> workers;
        for(unsigned k=0;k<8;++k)workers.emplace_back([&]{
            alignas(16)std::array<uint8_t,256> workerStack{};
            LiftCpu cpu{};cpu.g[1]=reinterpret_cast<uint64_t>(object.data())+16;cpu.g[4]=reinterpret_cast<uint64_t>(workerStack.data())+232;
            for(unsigned call=0;call<25000;++call){
                if(original)reinterpret_cast<void(__attribute__((ms_abi)) *)(void*)>(image.va(0xa91950))(object.data()+16);
                else tse::audio::retainSound({cpu.x,cpu.g});
            }
        });
        for(auto& worker:workers)worker.join();return object;
    };
    const auto native=concurrent(true),portable=concurrent(false);++checks;
    if(native!=portable)return std::fprintf(stderr,"sound retain concurrent count/guards\n"),false;
    std::printf("sound retain:300000 original roots/%u direct+hosted wholeCPU-stack-object checks/0; %u caller-stack aliases; 8-worker/200000 native+ported atomic updates each\n",checks,aliases);
    return true;
}
// Known boot roots162d430/380 used to ignore the canonical vehicle provider.
// This is an API/ownership fixture; the vehicle owner's original-code oracle
// checks those bodies. Poisoned vehicle arguments must never reach boot's copy.
static bool checkCallbackOverrides(const pe::Image& image) {
    using namespace tse::boot;
    const std::array roots{image.va(0x162d430),image.va(0x162d380)};
    unsigned guards=0;
    for(const auto bad:{uint64_t(0),uint64_t(0x162d430),image.va(0x1c39f90),image.base+uint64_t(UINT32_MAX)+1}) {
        bool rejected=false;
        try{setCallbackOverride(bad,[](auto&){});}catch(const std::invalid_argument&){rejected=true;}
        ++guards;if(!rejected)return false;
    }
    // A fallback and an override share one retained binding, including removal.
    setExternalCallback(roots[0],[](auto&){});
    bool rejected=false;
    try{setCallbackOverride(roots[0],[](auto&){});}catch(const std::logic_error&){rejected=true;}
    ++guards;if(!rejected)return false;
    setExternalCallback(roots[0],{});
    std::atomic<unsigned> calls{0},activeGuards{0};
    for(unsigned index=0;index<roots.size();++index) {
        setCallbackOverride(roots[index],[&,index](auto& registers){
            if(calls.fetch_add(1)==0) {
                for(unsigned action=0;action<4;++action) {
                    bool refused=false;
                    try {
                        if(action==0)setCallbackOverride(roots[index],{});
                        if(action==1)setExternalCallback(roots[index],{});
                        if(action==2)setCallbackOverride(roots[index],[](auto&){});
                        if(action==3)setExternalCallback(roots[index],[](auto&){});
                    }catch(const std::logic_error&){refused=true;}
                    if(!refused)throw std::logic_error("callback override lost active binding guard");
                    ++activeGuards;
                }
            }
            // Nested dispatch remains the existing translated scalar store1082320.
            // Its object belongs to the caller/worker; no global fixture state.
            auto nested=registers;nested.gpr[1]=registers.gpr[9];
            runCallback(registers.gpr[4],image.va(0x1082320),nested);
            std::memcpy(reinterpret_cast<void*>(registers.gpr[1]),registers.xmm[5].data(),8);
            for(unsigned reg=0;reg<16;++reg) {
                if(reg!=4)registers.gpr[reg]^=0x1827364554637281ull+reg+index;
                for(unsigned lane=0;lane<4;++lane)registers.xmm[reg][lane]^=uint32_t(0x91827364u+17*reg+lane+index);
            }
        });
    }
    const auto run=[&](unsigned count,uint64_t seed) {
        std::mt19937_64 random(seed);
        alignas(16)std::array<uint8_t,4096> stack;
        alignas(16)std::array<uint32_t,32> object;
        const auto rsp=reinterpret_cast<uint64_t>(stack.data())+stack.size()-256+8;
        for(unsigned trial=0;trial<count;++trial) {
            const auto index=unsigned((trial+seed)&1);
            for(auto& byte:stack)byte=uint8_t(random());
            for(auto& word:object)word=uint32_t(random());
            CallbackRegisters actual;
            for(auto& reg:actual.gpr)reg=random();
            for(auto& reg:actual.xmm)for(auto& lane:reg)lane=uint32_t(random());
            actual.gpr[1]=rsp+0x28+8*(trial%4);
            actual.gpr[9]=reinterpret_cast<uint64_t>(object.data());
            // runCallback owns entry RSP, even when the supplied register slot differs.
            actual.gpr[4]=random();auto expected=actual;expected.gpr[4]=rsp;
            auto expectedStack=stack;auto expectedObject=object;
            expectedObject[18]=actual.xmm[1][0];
            std::memcpy(expectedStack.data()+size_t(actual.gpr[1]-reinterpret_cast<uint64_t>(stack.data())),actual.xmm[5].data(),8);
            for(unsigned reg=0;reg<16;++reg) {
                if(reg!=4)expected.gpr[reg]^=0x1827364554637281ull+reg+index;
                for(unsigned lane=0;lane<4;++lane)expected.xmm[reg][lane]^=uint32_t(0x91827364u+17*reg+lane+index);
            }
            runCallback(rsp,roots[index],actual);
            if(actual.gpr!=expected.gpr||actual.xmm!=expected.xmm||stack!=expectedStack||object!=expectedObject)return false;
        }
        return true;
    };
    if(!run(4096,0x162d430))return false;
    std::array<bool,8> workerResults{};std::vector<std::thread> workers;
    for(unsigned index=0;index<workerResults.size();++index)
        workers.emplace_back([&,index]{workerResults[index]=run(256,0x162d380+index);});
    for(auto& worker:workers)worker.join();
    for(bool success:workerResults)if(!success)return false;
    if(calls!=6144||activeGuards!=4)return false;
    // Throwing providers release their retained reference too; both removal APIs work.
    setExternalCallback(roots[0],{});setCallbackOverride(roots[1],{});
    setCallbackOverride(roots[0],[](auto&){throw std::runtime_error("controlled callback failure");});
    alignas(16)std::array<uint8_t,256> stack{};CallbackRegisters registers;
    bool propagated=false;
    try{runCallback(reinterpret_cast<uint64_t>(stack.data())+232,roots[0],registers);}
    catch(const std::runtime_error&){propagated=true;}
    ++guards;if(!propagated)return false;
    setCallbackOverride(roots[0],{});
    setExternalCallback(roots[0],[](auto&){});setCallbackOverride(roots[0],{});
    std::printf("callback overrides:6144 API calls/18432 wholeCPU-stack-object checks/0; 8 workers/nested dispatch/%u invalid-duplicate-active-throw guards PASS; no original vehicle-body claim\n",guards+activeGuards.load());
    return true;
}

int main(int argc,char** argv) {
    if(argc!=2)return 2;
    gd::load_images(argv[1]);const auto& image=gd::g_exe;
    if(!checkCallbackOverrides(image))return std::fprintf(stderr,"callback override contract failed\n"),1;
    if(!checkAmbientMath(image)||!checkPackedKeys(image)||!checkSoundRetain(image))return 1;
    using Set=void(__attribute__((ms_abi)) *)(void*,float);
    using Within=uint8_t(__attribute__((ms_abi)) *)(void*,void*,float);
    using Point=void*(__attribute__((ms_abi)) *)(void*,void*,void*);
    const auto set=(Set)image.va(0x1082320);
    const auto within=(Within)image.va(0x112cca0);
    const auto point=(Point)image.va(0x1077360);
    using Style=uint32_t(__attribute__((ms_abi)) *)(void*,uint64_t,uint64_t);
    const auto style=(Style)image.va(0x1c393b0),extended=(Style)image.va(0x1c39410);
    using Monitor=uint64_t(__attribute__((ms_abi)) *)(void*,uint64_t);
    const auto monitor=(Monitor)image.va(0x148bc0);
    using Show=void(__attribute__((ms_abi)) *)(void*,uint64_t);
    const auto show=(Show)image.va(0x1c39a90);
    using Fullscreen=uint32_t(__attribute__((ms_abi)) *)(void*);
    const auto fullscreenQuery=(Fullscreen)image.va(0x1e97440);
    using Rect=void(__attribute__((ms_abi)) *)(void*,const void*);
    const auto rectangle=(Rect)image.va(0x1c39340);
    // Native caller guards require its own current TLS state. Both CPU paths
    // use the same measured invalid-HWND API boundary, preserving all object bytes.
    useTls((uint64_t)gTlsBlock);gTlsBlock[0x638]=1;gTlsBlock[0x590]=0;
    uint64_t oldGs=0;if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,gTeb))std::abort();
    const uint32_t tlsIndex=3;const uint64_t invalidWindow=0,showImport=(uint64_t)&nativeShow;
    std::memcpy((void*)image.va(0x2e97518),&tlsIndex,4);
    std::memcpy((void*)image.va(0x2e1db08),&invalidWindow,8);
    std::memcpy((void*)image.va(0x51219a4),&showImport,8);
    std::memcpy((void*)image.va(0x4e87ac0),&invalidWindow,8); // Native pre-swapchain fallback, not a hosted GPU answer.
    const uint64_t completedOnce=2,onceImport=(uint64_t)&nativeOnce;
    std::memcpy((void*)image.va(0x479fc48),&completedOnce,8);
    std::memcpy((void*)image.va(0x5121564),&onceImport,8);
    std::memcpy((void*)image.va(0x2e1db10),&invalidWindow,8); // Early monitor branch has no current HWND.
    alignas(16)std::array<uint8_t,4096> stack{};
    const auto rsp=(uint64_t)stack.data()+stack.size()-256+8;
    const auto storeWorker=image.va(0xf02a30),pointWorker=image.va(0x94ec30);
    bool activeRemovalRejected=false;
    tse::boot::setExternalCallback(storeWorker,[&](auto& registers){
        try {tse::boot::setExternalCallback(storeWorker,{});}
        catch(const std::logic_error&){activeRemovalRejected=true;}
        tse::boot::runCallback(registers.gpr[4],image.va(0x1082320),registers);
    });
    tse::boot::setExternalCallback(pointWorker,[&](auto& registers){
        tse::boot::runCallback(registers.gpr[4],image.va(0x1077360),registers);
    });
    bool duplicateRejected=false,invalidRejected=false;
    try {tse::boot::setExternalCallback(storeWorker,[](auto&){});}
    catch(const std::logic_error&){duplicateRejected=true;}
    try {tse::boot::setExternalCallback(0,[](auto&){});}
    catch(const std::invalid_argument&){invalidRejected=true;}
    if(!duplicateRejected||!invalidRejected)return 1;
    std::mt19937_64 rng(0x1077360);
    unsigned fallbackCalls=0;
    tse::boot::setExternalCallback(image.va(0x1c39f90),[&](auto&){++fallbackCalls;});
    unsigned checks=0;
    for(unsigned i=0;i<100000;++i) {
        alignas(16)std::array<uint32_t,256> expected{},actual{};
        for(auto& word:expected)word=std::bit_cast<uint32_t>(float(int(rng()%20001)-10000)/128);
        actual=expected;
        const uint32_t scalar=uint32_t(rng()); // Preserve all payload bits in the native scalar store.
        set(expected.data(),std::bit_cast<float>(scalar));
        tse::boot::runCallback(rsp,storeWorker,(uint64_t)actual.data(),0,0,0,{0,scalar,0});
        ++checks;if(actual!=expected)return std::fprintf(stderr,"XMM1/store case%u\n",i),1;
        const float radius=float(rng()%8193)/128;
        const auto native=within(expected.data(),expected.data()+160,radius);
        const auto result=tse::boot::runCallback(rsp,image.va(0x112cca0),(uint64_t)actual.data(),
            (uint64_t)(actual.data()+160),0,0,{0,0,std::bit_cast<uint32_t>(radius)});
        ++checks;if(uint8_t(result)!=native)return std::fprintf(stderr,"XMM2/AL case%u\n",i),1;
        alignas(16)std::array<uint32_t,12> nativeOut{},hostOut{};
        nativeOut.fill(0xdeadbeef);hostOut=nativeOut;
        auto ret=point(expected.data(),nativeOut.data()+4,expected.data()+160);
        const auto hostRet=tse::boot::runCallback(rsp,pointWorker,(uint64_t)actual.data(),
            (uint64_t)(hostOut.data()+4),(uint64_t)(actual.data()+160));
        ++checks;if(nativeOut!=hostOut||ret!=nativeOut.data()+4||hostRet!=(uint64_t)(hostOut.data()+4))
            return std::fprintf(stderr,"RCX/RDX/R8/RAX case%u\n",i),1;
        // Actual window virtuals read both live native parent flags and object bytes.
        uint64_t parent=(i&1)?rng():0,mode=(i&2)?rng():0;
        std::memcpy((void*)image.va(0x2e1db18),&parent,8);
        std::memcpy((void*)image.va(0x4f07578),&mode,8);
        auto* nativeBytes=reinterpret_cast<uint8_t*>(expected.data());
        nativeBytes[0x54]=uint8_t(rng()&1);nativeBytes[0x55]=uint8_t(rng()&1);nativeBytes[0x61]=uint8_t(rng()&1);
        actual=expected;
        const uint64_t displayMode=(rng()&~uint64_t(255))|(uint64_t(i>>2)&1);
        const uint64_t fullscreen=(rng()&~uint64_t(255))|(uint64_t(i>>3)&1);
        const auto guardedStack=stack;
        for(const auto target:{uint64_t(0x1c393b0),uint64_t(0x1c39410)}) {
            const uint32_t nativeStyle=(target==0x1c393b0?style:extended)(expected.data(),displayMode,fullscreen);
            const auto hostStyle=tse::boot::runCallback(rsp,image.va(target),(uint64_t)actual.data(),displayMode,fullscreen);
            ++checks;if(uint32_t(hostStyle)!=nativeStyle||actual!=expected||stack!=guardedStack)
                return std::fprintf(stderr,"window style%llx case%u\n",(unsigned long long)target,i),1;
        }
        const uint32_t count=uint32_t(rng()%17);
        const uint64_t base=rng(); // This leaf computes an opaque identity; it never dereferences the record.
        std::memcpy(nativeBytes+0x194,&count,4);std::memcpy(nativeBytes+0x198,&base,8);actual=expected;
        const uint64_t index=(rng()&~uint64_t(0xffffffff))|uint64_t(i%19);
        const auto nativeMonitor=monitor(expected.data(),index);
        const auto hostMonitor=tse::boot::runCallback(rsp,image.va(0x148bc0),(uint64_t)actual.data(),index);
        ++checks;if(hostMonitor!=nativeMonitor||actual!=expected||stack!=guardedStack)
            return std::fprintf(stderr,"native monitor index case%u\n",i),1;
        using Size=void(__attribute__((ms_abi)) *)(void*,uint64_t,uint64_t);
        const auto setSize=(Size)image.va(0x1c39690);
        const auto width=rng(),height=rng();
        setSize(expected.data(),width,height);
        tse::boot::runCallback(rsp,image.va(0x1c39690),(uint64_t)actual.data(),width,height);
        ++checks;if(actual!=expected||stack!=guardedStack)
            return std::fprintf(stderr,"native window size case%u\n",i),1;
        const auto showMode=rng();tse::boot::host::hostSetLastError(0xdeadbeef);
        show(expected.data(),showMode);
        if(showHandle||showCommand!=(uint8_t(showMode)?3:9)||tse::boot::host::hostGetLastError()!=1400)return 1;
        const auto beforeTls=std::array{gTlsBlock[0x590],gTlsBlock[0x638]};
        tse::boot::host::hostSetLastError(0xdeadbeef);
        tse::boot::runCallback(rsp,image.va(0x1c39a90),(uint64_t)actual.data(),showMode);
        auto afterStack=stack;const auto frame=size_t(rsp-(uint64_t)stack.data());
        std::memcpy(afterStack.data()+frame-64,guardedStack.data()+frame-64,64);
        ++checks;if(actual!=expected||afterStack!=guardedStack||
                   beforeTls!=std::array{gTlsBlock[0x590],gTlsBlock[0x638]}||tse::boot::host::hostGetLastError()!=1400)
            return std::fprintf(stderr,"native window show virtual case%u\n",i),1;
        const uint8_t full=uint8_t(rng());std::memcpy((void*)image.va(0x44c3a2e),&full,1);
        const auto beforeFullscreen=stack;
        const auto nativeFullscreen=fullscreenQuery(expected.data());
        const auto hostFullscreen=tse::boot::runCallback(rsp,image.va(0x1e97440),(uint64_t)actual.data());
        afterStack=stack;std::memcpy(afterStack.data()+frame-64,beforeFullscreen.data()+frame-64,64);
        ++checks;if(uint32_t(hostFullscreen)!=nativeFullscreen||actual!=expected||afterStack!=beforeFullscreen)
            return std::fprintf(stderr,"native pre-swapchain fullscreen case%u\n",i),1;
        // Vtable2708e00's adjacent flag methods read/write live bytes481db08..0b,
        // not the window object's bytes. Preserve surrounding native storage too.
        std::array<uint8_t,32> initialFlags{};for(auto& byte:initialFlags)byte=uint8_t(rng());
        const auto flagArgument=rng(),flagStorage=image.va(0x481db00);
        for(const auto target:{uint64_t(0x1c39f90),uint64_t(0x1c39fa0),uint64_t(0x1c39fb0),
                               uint64_t(0x1c39fe0),uint64_t(0x1c3a300),uint64_t(0x1c3a310),uint64_t(0x1c3a320)}){
            std::memcpy((void*)flagStorage,initialFlags.data(),initialFlags.size());
            const bool writes=target==0x1c39f90||target==0x1c3a300||target==0x1c3a310;
            uint32_t nativeFlag=0;
            if(writes)((Show)image.va(target))(expected.data(),flagArgument);
            else nativeFlag=((Style)image.va(target))(expected.data(),flagArgument,0);
            std::array<uint8_t,32> nativeFlags{};std::memcpy(nativeFlags.data(),(void*)flagStorage,nativeFlags.size());
            std::memcpy((void*)flagStorage,initialFlags.data(),initialFlags.size());
            const auto flagStack=stack;
            const auto hostFlag=tse::boot::runCallback(rsp,image.va(target),(uint64_t)actual.data(),flagArgument);
            std::array<uint8_t,32> actualFlags{};std::memcpy(actualFlags.data(),(void*)flagStorage,actualFlags.size());
            ++checks;if(nativeFlags!=actualFlags||(!writes&&uint32_t(hostFlag)!=nativeFlag)||actual!=expected||stack!=flagStack)
                return std::fprintf(stderr,"native window flag%llx case%u\n",(unsigned long long)target,i),1;
        }
        // Actual WM_SIZE virtual, with overlapping RECT sources and both native
        // flag branches. False reaches the real getter/monitor routine's NULL
        // HWND edge; a live monitor lookup is a separate platform contract.
        const auto table=image.va(0x2708e00);std::memcpy(nativeBytes,&table,8);
        actual=expected;const auto rectOffset=std::array{0x10u,0x18u,0x20u,0x28u,0x80u}[i%5];
        const uint8_t heldFlag=(i%17)?uint8_t(1+rng()%255):0;
        std::memcpy((void*)image.va(0x481db0a),&heldFlag,1);
        const auto rectangleStack=stack;
        rectangle(expected.data(),nativeBytes+rectOffset);
        tse::boot::runCallback(rsp,image.va(0x1c39340),(uint64_t)actual.data(),(uint64_t)actual.data()+rectOffset);
        afterStack=stack;std::memcpy(afterStack.data()+frame-256,rectangleStack.data()+frame-256,256);
        uint8_t afterFlag=0;uint64_t afterOnce=0;
        std::memcpy(&afterFlag,(void*)image.va(0x481db0a),1);std::memcpy(&afterOnce,(void*)image.va(0x479fc48),8);
        ++checks;if(actual!=expected||afterStack!=rectangleStack||afterFlag!=heldFlag||afterOnce!=completedOnce)
            return std::fprintf(stderr,"native window rectangle case%u\n",i),1;
    }
    // A process binding is visible to a different host worker and supports nested
    // native dispatch. Its provider cannot disappear during an active invocation.
    alignas(16)std::array<uint32_t,256> workerState{};
    std::thread worker([&]{
        tse::boot::runCallback(rsp,storeWorker,(uint64_t)workerState.data(),0,0,0,{0,0xdeadbeef,0});
    });worker.join();
    if(workerState[18]!=0xdeadbeef||!activeRemovalRejected)return 1;
    tse::boot::setExternalCallback(storeWorker,{});tse::boot::setExternalCallback(pointWorker,{});
    tse::boot::setExternalCallback(image.va(0x1c39f90),{});
    if(fallbackCalls)return std::fprintf(stderr,"ordinary callback replaced known boot body\n"),1;
    if(syscall(SYS_arch_prctl,ARCH_SET_GS,oldGs))std::abort();
    std::printf("boot_callback_test:1700000 native calls/%u guarded output+return checks/0; external workers/lifetime/thread PASS\n",checks);
}
