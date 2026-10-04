// Live Wine WinMM queries independently bracketed by raw POSIX time before any window.
#include "boot.h"
#include "host.h"
#include "native_elf.h"
#include "tse/platform_window.h"
#include <chrono>
#include <array>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <thread>
#include <random>
#include <string_view>
#include <time.h>

namespace {
uint32_t nativeTicks;
uint64_t nativeTickCalls;
extern "C" uint32_t controlledTicks(){++nativeTickCalls;return nativeTicks;}
// Reuse the segment/import mapper for the installed X11 and server clock oracles.
struct NativeClock : NativeElf {
    uint64_t entry,adjust;
    explicit NativeClock(const char* file) : NativeElf(file),
        entry(symbol("EVENT_x11_time_to_win32_time")),adjust(symbol("adjust.1")) {
        if(adjust<4||adjust+12>extent)throw std::runtime_error("clock ELF native state extent");
        bind("NtGetTickCount",&controlledTicks);
    }
};
int checkConversion(const char* file){
    NativeClock native(file);
    const auto convert=reinterpret_cast<uint32_t(*)(uint64_t)>(native.memory+native.entry);
    std::mt19937_64 random(0x1d380);uint64_t checks=0;
    unsigned zero=0,future=0,adjusted=0,cold=0;
    for(unsigned trial=0;trial<100000;++trial){
        std::array<uint8_t,16> state;for(auto& byte:state)byte=uint8_t(random());
        tse::boot::WindowMessageClock port;port.adjustment=trial%3?uint32_t(random()):0;
        std::memcpy(state.data()+4,&port.adjustment,4);std::memcpy(native.memory+native.adjust-4,state.data(),state.size());
        for(unsigned retained=0;retained<5;++retained){
            nativeTicks=trial%7==0?0:trial%7==1?UINT32_MAX:uint32_t(random());
            const auto ahead=std::array<uint32_t,5>{0,1,9999,10000,UINT32_MAX}[retained];
            uint64_t stamp=uint32_t(nativeTicks+port.adjustment+ahead);
            if(trial%11==0)stamp=0;
            if(trial%11==1)stamp|=0x100000000ull;
            if(trial%11==2)stamp=random();
            const auto before=port.adjustment;zero+=!stamp;cold+=!before;
            future+=uint32_t(stamp)-before>nativeTicks;
            const auto expected=convert(stamp),actual=port.convert(stamp,nativeTicks);
            std::array<uint8_t,16> wanted;std::memcpy(wanted.data(),native.memory+native.adjust-4,wanted.size());
            std::memcpy(state.data()+4,&port.adjustment,4);checks+=2;adjusted+=port.adjustment!=before;
            if(actual!=expected||state!=wanted){
                std::fprintf(stderr,"clock conversion trial%u retained%u stamp%llx tick%u adjustment%u/%u result%u/%u\n",trial,retained,
                    (unsigned long long)stamp,nativeTicks,before,port.adjustment,expected,actual);return 1;
            }
        }
    }
    if(nativeTickCalls!=500000)throw std::runtime_error("clock original tick call count");
    std::printf("boot clock conversion:500000 retained original ELF calls/%llu result-state-guard checks/0; %u zero/%u cold/%u future/%u adjustments; actual clock producer remains required\n",
        (unsigned long long)checks,zero,cold,future,adjusted);return 0;
}
}
int main(int argc,char** argv) try {
    if(argc==3&&std::string_view(argv[1])=="--conversion")return checkConversion(argv[2]);
    if(argc!=2)return 2;
    std::setvbuf(stdout,nullptr,_IOLBF,0);
    const std::string prefix=argv[1];
    tse::PlatformVideo video;
    tse::boot::setWindowServices(&video,[](auto operation){operation();});
    unsigned checks=0,failures=0;
    auto clock=[&]{
        timespec sample{};
        if(clock_gettime(CLOCK_MONOTONIC_RAW,&sample))throw std::runtime_error("actual raw monotonic clock unavailable");
        return uint32_t(uint64_t(sample.tv_sec)*1000+sample.tv_nsec/1000000);
    };
    auto within=[](uint32_t value,uint32_t before,uint32_t after){return uint32_t(value-before)<=uint32_t(after-before);};
    for(unsigned sequence=1;sequence<=32;++sequence){
        const auto before=clock();
        std::printf("clock request%u before%u\n",sequence,before);
        const auto temporary=prefix+".request.tmp";
        {std::ofstream output(temporary);output<<sequence<<'\n';if(!output)throw std::runtime_error("clock request write");}
        std::filesystem::rename(temporary,prefix+".request");
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        unsigned observed=0;uint32_t nativeClock=0,error=0;uint64_t tick=0;
        do {
            std::ifstream input(prefix+".answer");
            if(!(input>>observed>>nativeClock>>tick>>error))observed=0;
            if(observed==sequence)break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }while(std::chrono::steady_clock::now()<deadline);
        if(observed!=sequence)throw std::runtime_error("native WinMM clock handshake timeout");
        const auto after=clock();
        const bool nativeMatch=within(nativeClock,before,after),tickMatch=within(uint32_t(tick),before,after);
        tse::boot::host::hostSetLastError(0xdeadbeef);
        const auto hosted=tse::boot::host::hostTimeGetTime(),hostAfter=clock();
        const bool hostedMatch=within(hosted,after,hostAfter);
        checks+=5;
        failures+=!nativeMatch+!tickMatch+!hostedMatch+(error!=0xdeadbeef)+(tse::boot::host::hostGetLastError()!=0xdeadbeef);
        std::printf("clock sequence%u before%u native%u tick%llu after%u hosted%u hostAfter%u error%u match%d/%d/%d\n",
                    sequence,before,nativeClock,(unsigned long long)tick,after,hosted,hostAfter,error,nativeMatch,tickMatch,hostedMatch);
    }
    tse::boot::setWindowServices(nullptr);
    std::printf("boot_clock_test:32 original WinMM/prewindow platform brackets %u checks/%u differences\n",checks,failures);
    return failures?1:0;
}catch(const std::exception& error){std::fprintf(stderr,"boot_clock_test:%s\n",error.what());return 1;}
