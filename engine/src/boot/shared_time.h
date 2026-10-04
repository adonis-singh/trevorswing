// Installed GE-Proton11-3 wineserver: set_current_time2af40, monotonic_counter58370.
#pragma once
#include <cstdint>
#include <ctime>
#include <optional>
#include <span>

namespace tse::boot {
struct ClockSample {int64_t seconds,subseconds;};
struct SharedTimeState {
    int64_t currentTime=0,monotonicTime=0,serverStartTime=0;
    int64_t lastTimezoneUpdate=0,adjustedTimezoneBias=0,lastTimezoneBias=65535;
    int32_t currentYear=-1; // Native .data b76f8/b7700 sentinels; other fields are .bss zero.
};
class SharedTimeServices {
public:
    virtual ~SharedTimeServices()=default;
    virtual ClockSample wallTime()=0; // actual gettimeofday: seconds, microseconds
    virtual std::optional<ClockSample> monotonic(bool raw)=0; // actual clock_gettime: seconds, nanoseconds
    virtual int64_t calendarTime()=0; // time(NULL), sampled separately from gettimeofday
    virtual std::tm utc(int64_t)=0;
    virtual std::tm local(int64_t)=0;
    virtual int64_t makeTime(std::tm&)=0;
    virtual void wrote(uint32_t,uint32_t) {} // optional observation of the original ordered page writes
};
// Native58370 samples RAW, then MONOTONIC, then the retained wall/start delta.
// Sampling does not write the shared cache/page; actual OS leaves are required.
int64_t sampleMonotonicCounter(const SharedTimeState&,SharedTimeServices&);
// Caller owns native server/cache lifetime and schedules refresh at startup and
// after actual event waits. Empty page retains the original pre-page branch.
// This never substitutes a fresh wall query when the game reads cached+0x14.
void refreshSharedTime(SharedTimeState&,std::span<uint8_t> page,SharedTimeServices&);
}
