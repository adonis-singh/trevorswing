#include "shared_time.h"
#include <bit>
#include <cstring>
#include <stdexcept>

namespace tse::boot {
namespace {
int64_t signedBits(uint64_t value){return std::bit_cast<int64_t>(value);}
int64_t difference(int64_t a,int64_t b){return signedBits(uint64_t(a)-uint64_t(b));}
}
int64_t sampleMonotonicCounter(const SharedTimeState& state,SharedTimeServices& services){
    auto sample=services.monotonic(true);
    if(!sample)sample=services.monotonic(false);
    return sample ? signedBits(uint64_t(sample->seconds)*10000000+uint64_t(sample->subseconds/100))
                  : difference(state.currentTime,state.serverStartTime);
}
void refreshSharedTime(SharedTimeState& state,std::span<uint8_t> page,SharedTimeServices& services) {
    if(!page.empty()&&page.size()!=4096)throw std::invalid_argument("boot: shared clock page extent");
    const auto wall=services.wallTime();
    state.currentTime=signedBits(uint64_t(wall.seconds)*10000000+uint64_t(wall.subseconds)*10+0x19db1ded53e8000ull);
    state.monotonicTime=sampleMonotonicCounter(state,services);
    if(page.empty())return;
    const auto ticks=state.monotonicTime/10000;
    const auto write=[&](uint32_t offset,uint32_t value){
        std::memcpy(page.data()+offset,&value,4);services.wrote(offset,value);
    };
    const auto writeTime=[&](uint32_t offset,int64_t value){
        write(offset+8,uint32_t(uint64_t(value)>>32));
        write(offset,uint32_t(value));
        write(offset+4,uint32_t(uint64_t(value)>>32));
    };
    if(difference(state.monotonicTime,state.lastTimezoneUpdate)>10000000) {
        const auto now=services.calendarTime();
        auto universal=services.utc(now);
        const auto bias=difference(services.makeTime(universal),now);
        const auto local=services.local(now);
        int64_t adjusted;
        if(local.tm_year!=state.currentYear||bias!=state.lastTimezoneBias) {
            state.currentYear=local.tm_year;
            state.adjustedTimezoneBias=bias;
            state.lastTimezoneBias=bias;
            adjusted=bias;
            if(local.tm_isdst) {
                auto standard=local,daylight=local;standard.tm_isdst=0;daylight.tm_isdst=1;
                const auto first=services.makeTime(standard),second=services.makeTime(daylight);
                adjusted=signedBits(uint64_t(bias)+uint64_t(first<second ? 3600 : -3600));
                state.adjustedTimezoneBias=adjusted;
            }
        }else adjusted=state.adjustedTimezoneBias;
        state.lastTimezoneUpdate=state.monotonicTime;
        writeTime(0x20,signedBits(uint64_t(adjusted)*10000000));
    }
    writeTime(0x14,state.currentTime);
    writeTime(0x8,state.monotonicTime);
    writeTime(0x320,ticks);
    write(0,uint32_t(ticks));
}
}
