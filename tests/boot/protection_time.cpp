// Actual OS brackets, retained cache, physical counter and boot-worker/UI marshalling.
#include "protection_time.h"
#include "host.h"
#include "tse/platform_window.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <exception>
#include <stdexcept>
#include <thread>
#include <sys/time.h>
#include <time.h>

namespace {
void check(bool value){if(!value)throw std::runtime_error("actual protection clock contract");}
uint64_t wall(){timeval v{};if(gettimeofday(&v,nullptr))throw std::runtime_error("independent wall clock");
    return uint64_t(v.tv_sec)*10000000+uint64_t(v.tv_usec)*10+0x19db1ded53e8000ull;}
uint64_t monotonic(bool raw){timespec v{};if(clock_gettime(raw?CLOCK_MONOTONIC_RAW:CLOCK_MONOTONIC,&v))
    throw std::runtime_error("independent monotonic clock");return uint64_t(v.tv_sec)*1000000000+uint64_t(v.tv_nsec);}
bool within(uint32_t value,uint32_t first,uint32_t last){return uint32_t(value-first)<=uint32_t(last-first);}
}
int main()try {
    tse::PlatformVideo video;tse::PlatformExecutor executor;
    unsigned checks=0,uiQueries=0,waits=0;std::exception_ptr failure;
    // Platform getters are independently bracketed before any native window.
    for(unsigned trial=0;trial<64;++trial){
        const auto before=wall();const auto value=video.wallTime();const auto after=wall();
        check(bool(value));const auto actual=uint64_t(value->seconds)*10000000+uint64_t(value->subseconds)*10+0x19db1ded53e8000ull;
        check(actual>=before&&actual<=after);checks+=2;
        for(bool raw:{true,false}) {
            const auto first=monotonic(raw);const auto sample=video.monotonicTime(raw);const auto last=monotonic(raw);
            check(bool(sample));const auto count=uint64_t(sample->seconds)*1000000000+uint64_t(sample->subseconds);
            check(count>=first&&count<=last);checks+=2;
        }
    }
    tse::boot::ProtectionTimeSource source(video,[&](auto operation){
        executor.invoke([&]{++uiQueries;operation();});
    });
    std::atomic<bool> done=false;
    std::thread worker([&]{try {
        for(unsigned kind=0;kind<7;++kind) {
            bool rejected=false;try {if(!kind)source.systemTimeLow();else if(kind==1)source.timestampCounter();else if(kind==2)source.refresh();else if(kind==3)source.tickCountLow();else if(kind==4)source.monotonicCounter();else if(kind==5)source.cachedMonotonicTime();else source.cachedCurrentTime();}
            catch(const std::logic_error&){rejected=true;}check(rejected);++checks;
        }
        bool affinity=false;try{video.wallTime();}catch(const std::runtime_error&){affinity=true;}check(affinity);++checks;
        const auto initialWall=wall();const auto initialFirst=uint32_t(monotonic(true)/1000000);
        source.initialise();
        check(within(source.tickCountLow(),initialFirst,uint32_t(monotonic(true)/1000000)));++checks;
        check(uint64_t(source.cachedCurrentTime())>=initialWall&&uint64_t(source.cachedCurrentTime())<=wall());++checks;
        bool duplicate=false;const auto queried=uiQueries;
        try{source.initialise();}catch(const std::logic_error&){duplicate=true;}
        check(duplicate&&uiQueries==queried);++checks;
        for(unsigned trial=0;trial<64;++trial) {
            const auto old=source.systemTimeLow(),oldTick=source.tickCountLow(),calls=uiQueries;const auto ticks=source.timestampCounter();
            const auto oldMonotonic=source.cachedMonotonicTime();
            const auto oldCurrent=source.cachedCurrentTime();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));++waits;
            check(source.systemTimeLow()==old&&uiQueries==calls);
            check(source.tickCountLow()==oldTick&&uiQueries==calls);
            check(source.cachedCurrentTime()==oldCurrent&&uiQueries==calls);++checks;
            check(source.timestampCounter()>ticks);checks+=3;
            const auto counterFirst=monotonic(true)/100;
            const auto fresh=source.monotonicCounter();const auto counterLast=monotonic(true)/100;
            check(uint64_t(fresh)>=counterFirst&&uint64_t(fresh)<=counterLast);
            check(uiQueries>calls);
            check(source.cachedMonotonicTime()==oldMonotonic&&source.systemTimeLow()==old&&source.tickCountLow()==oldTick);checks+=3;
            const auto fullBefore=wall();const auto before=uint32_t(fullBefore),firstTick=uint32_t(monotonic(true)/1000000);source.refresh();const auto fullAfter=wall();const auto after=uint32_t(fullAfter);
            check(within(source.systemTimeLow(),before,after));check(uiQueries>calls);checks+=2;
            check(uint64_t(source.cachedCurrentTime())>=fullBefore&&uint64_t(source.cachedCurrentTime())<=fullAfter);++checks;
            check(within(source.tickCountLow(),firstTick,uint32_t(monotonic(true)/1000000)));++checks;
        }
        const auto calls=uiQueries;auto previous=source.timestampCounter();
        for(unsigned trial=0;trial<1024;++trial){
            const auto first=source.timestampCounter(),boot=tse::boot::host::rdtsc(),last=source.timestampCounter();
            check(first>previous);check(boot>=first&&boot<=last);previous=last;checks+=2;
        }
        check(uiQueries==calls);++checks;
    }catch(...){failure=std::current_exception();}done=true;});
    while(!done)executor.pump(50);worker.join();executor.close();
    if(failure)std::rethrow_exception(failure);
    std::printf("actual protection clocks:64 wall/raw/monotonic brackets,64 retained-cache waits/refreshes,1024 physicalRDTSC reads/%u checks/0; %u actualUI calls/%u waits; startup scheduling and fullboot remain required\n",checks,uiQueries,waits);
    return 0;
}catch(const std::exception& error){std::fprintf(stderr,"actual protection clocks:%s\n",error.what());return 1;}
