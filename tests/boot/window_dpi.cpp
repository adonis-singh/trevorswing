// Differential API inputs/results from wine_probe --window-metadata/--window-dpi.
// Display-dependent metrics use actual SDL geometry on the reference1920x1080 display.
#include "boot.h"
#include "host.h"
#include "tse/platform_window.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
using namespace tse;
using namespace tse::boot::host;
struct Counter:timer::TimerHost {uint64_t counter()override{return 0;}};
int main(int argc,char** argv)try {
    if(argc!=4)return 2;
    Counter counter;init(argv[3],"",counter,10000000);
    PlatformVideo video;PlatformExecutor executor;
    boot::setWindowServices(&video,[&](auto operation){executor.invoke(std::move(operation));});
    unsigned checks=0,rectangles=0,metrics=0,contexts=0,hosting=0;
    auto check=[&](bool ok){++checks;if(!ok)throw std::runtime_error("DPI contract "+std::to_string(checks));};
    alignas(16)std::array<uint8_t,4096> stack{};const uint64_t rsp=(uint64_t)stack.data()+stack.size()-256+8;
    auto invoke=[&](uint64_t slot,uint64_t a=0,uint64_t b=0,uint64_t c=0,uint64_t d=0){
        const auto before=stack;boot::CallbackRegisters registers{};
        registers.gpr[1]=a;registers.gpr[2]=b;registers.gpr[8]=c;registers.gpr[9]=d;
        boot::runImportCallback(rsp,slot,registers);
        check(registers.gpr[4]==rsp&&stack==before);return registers.gpr[0];
    };
    hostSetLastError(0xdeadbeef);check(invoke(0x512196c,uint64_t(-4))==1);
    check(hostGetLastError()==0xdeadbeef);const auto context=invoke(0x512186c);
    check(context==34&&hostGetLastError()==0xdeadbeef);
    std::ifstream metadata(argv[1]);check(bool(metadata));std::string line;bool complete=false;
    while(std::getline(metadata,line)) {
        if(line=="COMPLETE"){complete=true;continue;}
        unsigned dpi,style,extended,error;int result;
        if(std::sscanf(line.c_str(),"WindowRect dpi%u style%x ex%x result%d error%u",&dpi,&style,&extended,&result,&error)==5) {
            const auto bytesAt=line.find(" bytes ");check(bytesAt!=std::string::npos);
            std::istringstream bytes(line.substr(bytesAt+7));std::array<uint8_t,24> expected{};
            for(auto& byte:expected){unsigned value;check(bool(bytes>>std::hex>>value)&&value<256);byte=uint8_t(value);}
            struct Guarded {uint32_t before;int32_t rect[4];uint32_t after;};
            Guarded actual{0x11223344,{-100,40,1180,760},0xaabbccdd};
            const uint64_t argument=uint64_t(dpi)|uint64_t(0xbadc0ffe)<<32;
            std::memcpy(reinterpret_cast<void*>(rsp+0x28),&argument,8);
            hostSetLastError(0xdeadbeef);
            check(invoke(0x51217d4,(uint64_t)actual.rect,uint64_t(style)|(uint64_t(0xbadc0ffe)<<32),
                uint64_t(0xbadc0ffe)<<32,uint64_t(extended)|(uint64_t(0xbadc0ffe)<<32))==uint32_t(result));
            check(hostGetLastError()==error&&sizeof actual==expected.size()&&!std::memcmp(&actual,expected.data(),expected.size()));
            ++rectangles;
        }
        unsigned metric;
        if(std::sscanf(line.c_str(),"WindowMetric dpi%u index%u value%d error%u",&dpi,&metric,&result,&error)==4) {
            hostSetLastError(0xdeadbeef);check(invoke(0x51218b4,metric,dpi)==uint32_t(result));
            check(hostGetLastError()==error);++metrics;
        }
    }
    check(complete&&rectangles==243&&metrics==6);
    std::ifstream states(argv[2]);check(bool(states));complete=false;
    while(std::getline(states,line)) {
        if(line=="COMPLETE"){complete=true;continue;}
        long long compared;unsigned error;int result,behavior,previous;
        if(std::sscanf(line.c_str(),"DpiEqual context%lld result%d error%u",&compared,&result,&error)==3) {
            hostSetLastError(0xdeadbeef);check(invoke(0x51217dc,context,uint64_t(compared))==uint32_t(result));
            check(hostGetLastError()==error);++contexts;
        }
        if(std::sscanf(line.c_str(),"DpiHosting request%d previous%d error%u",&behavior,&previous,&error)==3) {
            hostSetLastError(0xdeadbeef);check(invoke(0x5121974,uint64_t(int64_t(behavior)))==uint32_t(previous));
            check(hostGetLastError()==error);++hosting;
        }
    }
    check(complete&&contexts==7&&hosting==5);
    boot::setWindowServices(nullptr);executor.close();
    std::printf("boot_window_dpi_test:%u native rectangle/%u actual display/%u context/%u hosting calls/%u checks/0; guards, high-word masking and LastError PASS\n",rectangles,metrics,contexts,hosting,checks);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"boot_window_dpi_test:%s\n",e.what());return 1;}
