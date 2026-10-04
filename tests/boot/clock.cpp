// Live Wine WinMM queries independently bracketed by raw POSIX time before any window.
#include "boot.h"
#include "host.h"
#include "tse/platform_window.h"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <thread>
#include <time.h>

int main(int argc,char** argv) try {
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
