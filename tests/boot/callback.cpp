// Existing native boot leaves exercise frame callback integer/scalar arguments and caller-owned outputs.
#include "boot.h"
#include "host.h"
#include "../../engine/src/core/lifted/teb.h"
#include "../math/pe.h"
#include <array>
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
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    auto image=pe::map(argv[1]);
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
    if(syscall(SYS_arch_prctl,ARCH_SET_GS,oldGs))std::abort();
    std::printf("boot_callback_test:1700000 native calls/%u guarded output+return checks/0; external workers/lifetime/thread PASS\n",checks);
}
