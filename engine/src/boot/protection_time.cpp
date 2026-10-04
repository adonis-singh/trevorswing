#include "protection_time.h"
#include "shared_time.h"
#include "tse/platform_window.h"
#include "tse/simd.h"
#include <cstring>
#include <stdexcept>

namespace tse::boot {
struct ProtectionTimeSource::Impl : SharedTimeServices {
    PlatformVideo& video;UiInvoke invoke;
    SharedTimeState state;
    std::array<uint8_t,4096> page{};
    bool attempted=false,ready=false;
    Impl(PlatformVideo& owner,UiInvoke executor):video(owner),invoke(std::move(executor)) {
        if(!invoke)throw std::invalid_argument("boot: shared clock needs an actual UI executor");
    }
    ClockSample wallTime()override {
        std::optional<WindowTimeSample> sample;invoke([&]{sample=video.wallTime();});
        if(!sample)throw std::logic_error("boot: actual wall clock is unavailable");
        return {sample->seconds,sample->subseconds};
    }
    std::optional<ClockSample> monotonic(bool raw)override {
        std::optional<WindowTimeSample> sample;invoke([&]{sample=video.monotonicTime(raw);});
        if(!sample)return {};return ClockSample{sample->seconds,sample->subseconds};
    }
    int64_t calendarTime()override {
        int64_t result;invoke([&]{result=std::time(nullptr);});return result;
    }
    std::tm utc(int64_t value)override {
        std::tm result{};invoke([&]{const time_t input=value;const auto* p=std::gmtime(&input);
            if(!p)throw std::logic_error("boot: actual UTC calendar unavailable");result=*p;});return result;
    }
    std::tm local(int64_t value)override {
        std::tm result{};invoke([&]{const time_t input=value;const auto* p=std::localtime(&input);
            if(!p)throw std::logic_error("boot: actual local calendar unavailable");result=*p;});return result;
    }
    int64_t makeTime(std::tm& value)override {
        int64_t result;invoke([&]{result=std::mktime(&value);});return result;
    }
    void requireReady()const{if(!ready)throw std::logic_error("boot: shared clock was not initialised");}
};
ProtectionTimeSource::ProtectionTimeSource(PlatformVideo& video,UiInvoke invoke)
    :impl_(std::make_unique<Impl>(video,std::move(invoke))){}
ProtectionTimeSource::~ProtectionTimeSource()=default;
void ProtectionTimeSource::initialise() {
    auto& i=*impl_;if(i.attempted)throw std::logic_error("boot: shared clock initialisation already attempted");
    i.attempted=true;
    refreshSharedTime(i.state,{},i); // native main19494, before shared-page creation
    refreshSharedTime(i.state,i.page,i); // main_loop2b547 with the actual page
    i.state.serverStartTime=i.state.currentTime;i.ready=true;
}
void ProtectionTimeSource::refresh(){auto& i=*impl_;i.requireReady();refreshSharedTime(i.state,i.page,i);}
uint32_t ProtectionTimeSource::systemTimeLow()const {
    impl_->requireReady();uint32_t result;std::memcpy(&result,impl_->page.data()+0x14,4);return result;
}
uint32_t ProtectionTimeSource::tickCountLow()const {
    impl_->requireReady();uint32_t result;std::memcpy(&result,impl_->page.data()+0x320,4);return result;
}
int64_t ProtectionTimeSource::monotonicCounter()const {
    impl_->requireReady();return sampleMonotonicCounter(impl_->state,*impl_);
}
int64_t ProtectionTimeSource::cachedMonotonicTime()const {
    impl_->requireReady();return impl_->state.monotonicTime;
}
int64_t ProtectionTimeSource::cachedCurrentTime()const {
    impl_->requireReady();return impl_->state.currentTime;
}
uint64_t ProtectionTimeSource::timestampCounter()const {
    impl_->requireReady();const auto sample=simd::hardwareTimestampCounter();
    if(!sample)throw std::logic_error("boot: physical RDTSC is unavailable");return *sample;
}
}
