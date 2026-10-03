// Existing native boot leaves exercise frame callback integer/scalar arguments and caller-owned outputs.
#include "boot.h"
#include "../math/pe.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>
#include <thread>
#include <stdexcept>
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    auto image=pe::map(argv[1]);
    using Set=void(__attribute__((ms_abi)) *)(void*,float);
    using Within=uint8_t(__attribute__((ms_abi)) *)(void*,void*,float);
    using Point=void*(__attribute__((ms_abi)) *)(void*,void*,void*);
    const auto set=(Set)image.va(0x1082320);
    const auto within=(Within)image.va(0x112cca0);
    const auto point=(Point)image.va(0x1077360);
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
    }
    // A process binding is visible to a different host worker and supports nested
    // native dispatch. Its provider cannot disappear during an active invocation.
    alignas(16)std::array<uint32_t,256> workerState{};
    std::thread worker([&]{
        tse::boot::runCallback(rsp,storeWorker,(uint64_t)workerState.data(),0,0,0,{0,0xdeadbeef,0});
    });worker.join();
    if(workerState[18]!=0xdeadbeef||!activeRemovalRejected)return 1;
    tse::boot::setExternalCallback(storeWorker,{});tse::boot::setExternalCallback(pointWorker,{});
    std::printf("boot_callback_test:300000 native leaf calls/%u guarded output+return checks/0; external workers/lifetime/thread PASS\n",checks);
}
