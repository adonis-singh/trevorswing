// Original wineserver2af40/58370 intact; controlled libc leaves and observed page stores.
#include "shared_time.h"
#include "native_elf.h"
#include <array>
#include <bit>
#include <cstdio>
#include <random>
#include <signal.h>
#include <sys/time.h>
#include <ucontext.h>
#include <unistd.h>

namespace {
using namespace tse::boot;
struct Event {int64_t kind,a,b;bool operator==(const Event&)const=default;};
struct Fixture : SharedTimeServices {
    ClockSample wall{},raw{},ordinary{};
    std::tm utcValue{},localValue{};
    int64_t calendar=0;
    std::array<int64_t,3> converted{};
    unsigned failureMode=0,makeCalls=0,eventCount=0;
    std::array<Event,32> events{};
    void event(int64_t kind,int64_t a=0,int64_t b=0){
        if(eventCount==events.size())_exit(5);events[eventCount++]={kind,a,b};
    }
    void reset(){makeCalls=eventCount=0;events={};}
    ClockSample wallTime()override{event(1,wall.seconds,wall.subseconds);return wall;}
    std::optional<ClockSample> monotonic(bool useRaw)override {
        event(2,useRaw);
        if((useRaw&&failureMode)||(!useRaw&&failureMode==2))return {};
        return useRaw?raw:ordinary;
    }
    int64_t calendarTime()override{event(3,calendar);return calendar;}
    std::tm utc(int64_t value)override{event(4,value);return utcValue;}
    std::tm local(int64_t value)override{event(5,value);return localValue;}
    int64_t makeTime(std::tm& value)override {
        uint64_t hash=1469598103934665603ull;
        for(const auto b:std::span(reinterpret_cast<const uint8_t*>(&value),sizeof value))hash=(hash^b)*1099511628211ull;
        event(6,value.tm_isdst,std::bit_cast<int64_t>(hash));
        if(makeCalls==converted.size())_exit(6);
        value.tm_sec+=1; // Native callbacks can mutate their actual calendar object.
        return converted[makeCalls++];
    }
    void wrote(uint32_t offset,uint32_t value)override{event(7,offset,value);}
};
Fixture* fixture;
std::tm nativeCalendar;
extern "C" int wallClock(timeval* output,void*) {
    const auto v=fixture->wallTime();output->tv_sec=v.seconds;output->tv_usec=v.subseconds;return 0;
}
extern "C" int monotonicClock(int clock,timespec* output) {
    if(clock!=4&&clock!=1)_exit(7);
    const auto v=fixture->monotonic(clock==4);if(!v)return -1;
    output->tv_sec=v->seconds;output->tv_nsec=v->subseconds;return 0;
}
extern "C" time_t calendarClock(time_t* output) {
    if(output)_exit(8);return fixture->calendarTime();
}
extern "C" std::tm* utcClock(const time_t* value){nativeCalendar=fixture->utc(*value);return &nativeCalendar;}
extern "C" std::tm* localClock(const time_t* value){nativeCalendar=fixture->local(*value);return &nativeCalendar;}
extern "C" time_t makeClock(std::tm* value){return fixture->makeTime(*value);}

uint64_t nativeBase,nativePage;
std::array<uint8_t,4096>* pageBytes;
struct Store {uint32_t pc,offset,length,reg;};
constexpr std::array<Store,13> stores{{
    {0x2b0b0,0x28,3,REG_RAX},{0x2b0b3,0x20,4,REG_R12},{0x2b0b7,0x24,3,REG_RAX},
    {0x2afe5,0x1c,3,REG_RAX},{0x2afe8,0x14,3,REG_RDX},{0x2afeb,0x18,3,REG_RAX},
    {0x2aff5,0x10,3,REG_RAX},{0x2aff8,0x08,3,REG_RSI},{0x2affb,0x0c,3,REG_RAX},
    {0x2b005,0x328,6,REG_RAX},{0x2b00b,0x320,6,REG_RBX},{0x2b011,0x324,6,REG_RAX},
    {0x2b017,0x00,2,REG_RBX}
}};
void pageStore(int,siginfo_t* info,void* context) {
    auto& r=static_cast<ucontext_t*>(context)->uc_mcontext.gregs;
    for(const auto& s:stores)if(uint64_t(r[REG_RIP])==nativeBase+s.pc&&
                               uint64_t(info->si_addr)==nativePage+s.offset&&uint64_t(r[REG_RCX])==nativePage) {
        const auto value=uint32_t(r[s.reg]);std::memcpy(pageBytes->data()+s.offset,&value,4);
        fixture->wrote(s.offset,value);r[REG_RIP]+=s.length;return;
    }
    char message[160];const auto count=std::snprintf(message,sizeof message,"unexpected shared-clock fault pc%llx address%llx\n",
        (unsigned long long)(uint64_t(r[REG_RIP])-nativeBase),(unsigned long long)info->si_addr);
    (void)write(2,message,size_t(count));_exit(9);
}
struct FaultPage {
    struct sigaction prior{};
    FaultPage(){
        const auto pointer=mmap(nullptr,4096,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
        if(pointer==MAP_FAILED)throw std::runtime_error("clock oracle observed page");nativePage=uint64_t(pointer);
        struct sigaction action{};action.sa_sigaction=pageStore;action.sa_flags=SA_SIGINFO|SA_NODEFER;
        sigemptyset(&action.sa_mask);
        if(sigaction(SIGSEGV,&action,&prior)){munmap(pointer,4096);throw std::runtime_error("clock oracle store observer");}
    }
    ~FaultPage(){sigaction(SIGSEGV,&prior,nullptr);munmap(reinterpret_cast<void*>(nativePage),4096);}
};
struct StateFields {
    NativeElf& image;
    struct Field {uint64_t address;size_t offset,size;};
    std::array<Field,7> fields;
    explicit StateFields(NativeElf& elf):image(elf),fields{{
        {elf.symbol("current_time"),offsetof(SharedTimeState,currentTime),8},
        {elf.symbol("monotonic_time"),offsetof(SharedTimeState,monotonicTime),8},
        {elf.symbol("server_start_time"),offsetof(SharedTimeState,serverStartTime),8},
        {elf.symbol("last_timezone_update.18"),offsetof(SharedTimeState,lastTimezoneUpdate),8},
        {elf.symbol("adjusted_timezone_bias.15"),offsetof(SharedTimeState,adjustedTimezoneBias),8},
        {elf.symbol("last_timezone_bias.16"),offsetof(SharedTimeState,lastTimezoneBias),8},
        {elf.symbol("current_year.17"),offsetof(SharedTimeState,currentYear),4}
    }}{}
    void write(uint8_t* memory,const SharedTimeState& state)const {
        for(const auto& f:fields)std::memcpy(memory+f.address,reinterpret_cast<const uint8_t*>(&state)+f.offset,f.size);
    }
};
}
int main(int argc,char** argv)try {
    if(argc!=2)return 2;
    NativeElf elf(argv[1]);nativeBase=uint64_t(elf.memory);
    if(elf.symbol("set_current_time")!=0x2af40||elf.symbol("monotonic_counter")!=0x58370)
        throw std::runtime_error("installed server clock source changed");
    elf.bind("gettimeofday",wallClock);elf.bind("clock_gettime",monotonicClock);elf.bind("time",calendarClock);
    elf.bind("gmtime",utcClock);elf.bind("localtime",localClock);elf.bind("mktime",makeClock);
    StateFields fields(elf);FaultPage observed;
    const auto entry=reinterpret_cast<void(*)()>(elf.memory+elf.symbol("set_current_time"));
    const auto counterEntry=reinterpret_cast<int64_t(*)()>(elf.memory+elf.symbol("monotonic_counter"));
    std::vector<uint8_t> before(elf.extent),wanted(elf.extent);
    std::array<uint8_t,4096> nativeBytes,portedBytes;
    std::mt19937_64 random(0x2af4058370);
    unsigned checks=0,retained=0,noPage=0,raw=0,ordinary=0,fallback=0,timezone=0,daylight=0,writeCount=0;
    unsigned counterChecks=0;
    SharedTimeState state;
    std::memcpy(before.data(),elf.memory,elf.extent);fields.write(before.data(),state);
    if(std::memcmp(before.data(),elf.memory,elf.extent))throw std::runtime_error("native cold shared-clock sentinels differ");
    ++checks;
    for(unsigned trial=0;trial<20000;++trial) {
        if(trial%4==0) {
            state.currentTime=std::bit_cast<int64_t>(random());state.monotonicTime=std::bit_cast<int64_t>(random());
            state.serverStartTime=std::bit_cast<int64_t>(random());state.lastTimezoneUpdate=std::bit_cast<int64_t>(random());
            state.adjustedTimezoneBias=int64_t(random()%86400)-43200;state.lastTimezoneBias=int64_t(random()%86400)-43200;
            state.currentYear=int32_t(random()%250);
        }else ++retained;
        Fixture values;values.failureMode=trial%3;
        values.wall={int64_t(random()%5000000000ull)-2500000000ll,int64_t(random()%1000000)};
        values.raw={int64_t(random()%20000000)-10000000,int64_t(random()%2000000000ull)-1000000000};
        values.ordinary={int64_t(random()%20000000)-10000000,int64_t(random()%2000000000ull)-1000000000};
        values.calendar=int64_t(random()%5000000000ull)-2500000000ll;
        std::memset(&values.utcValue,0,sizeof values.utcValue);std::memset(&values.localValue,0,sizeof values.localValue);
        values.utcValue.tm_year=values.localValue.tm_year=trial%7==0?state.currentYear:int32_t(random()%250);
        values.localValue.tm_isdst=int(trial%3)-1;
        values.utcValue.tm_sec=int(random()%60);values.localValue.tm_sec=int(random()%60);
        const auto bias=trial%7==0?state.lastTimezoneBias:int64_t(random()%86400)-43200;
        values.converted={values.calendar+bias,int64_t(random()%1000000),int64_t(random()%1000000)};
        const bool page=trial%5!=0;
        fields.write(elf.memory,state);
        const uint64_t pointer=page?nativePage:0;std::memcpy(elf.memory+elf.symbol("user_shared_data"),&pointer,8);
        for(auto& byte:nativeBytes)byte=uint8_t(random());portedBytes=nativeBytes;
        std::memcpy(before.data(),elf.memory,elf.extent);
        std::array<uint8_t,sizeof state> initialState;
        std::memcpy(initialState.data(),&state,sizeof state);
        fixture=&values;values.reset();const auto expectedCounter=counterEntry();
        const auto expectedCounterEvents=values.events;
        values.reset();const auto actualCounter=sampleMonotonicCounter(state,values);
        counterChecks+=4;
        if(expectedCounter!=actualCounter||expectedCounterEvents!=values.events||
           std::memcmp(before.data(),elf.memory,elf.extent)||std::memcmp(&state,initialState.data(),sizeof state)){
            std::fprintf(stderr,"shared counter first difference trial%u\n",trial);return 1;
        }
        fixture=&values;pageBytes=&nativeBytes;values.reset();entry();
        std::memcpy(wanted.data(),elf.memory,elf.extent);
        const auto nativeEvents=values.events;const auto nativeCount=values.eventCount;const auto nativeMakeCalls=values.makeCalls;
        values.reset();refreshSharedTime(state,page?std::span<uint8_t>(portedBytes):std::span<uint8_t>{},values);
        fields.write(before.data(),state);checks+=4;
        if(before!=wanted||nativeBytes!=portedBytes||nativeEvents!=values.events||nativeMakeCalls!=values.makeCalls) {
            std::fprintf(stderr,"shared clock trial%u image%d page%d events%d calls%u/%u\n",trial,before==wanted,nativeBytes==portedBytes,nativeEvents==values.events,nativeMakeCalls,values.makeCalls);
            for(unsigned k=0;k<std::max(nativeCount,values.eventCount);++k)if(nativeEvents[k]!=values.events[k]){
                const auto a=nativeEvents[k],b=values.events[k];std::fprintf(stderr,"event%u native%lld/%lld/%llx port%lld/%lld/%llx\n",k,(long long)a.kind,(long long)a.a,(unsigned long long)a.b,(long long)b.kind,(long long)b.a,(unsigned long long)b.b);break;}
            return 1;
        }
        noPage+=!page;raw+=values.failureMode==0;ordinary+=values.failureMode==1;fallback+=values.failureMode==2;
        timezone+=nativeMakeCalls!=0;daylight+=nativeMakeCalls==3;
        for(unsigned k=0;k<nativeCount;++k)writeCount+=nativeEvents[k].kind==7;
    }
    Fixture values;bool rejected=false;
    try{refreshSharedTime(state,std::span<uint8_t>(portedBytes).first(32),values);}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected||values.eventCount)throw std::runtime_error("short page accepted or consumed a clock");++checks;
    std::printf("shared clock:20000 original writer+counter/%u retained/%u wholeELF-page-clock-call-write-order checks/0; %u noPage/%u raw/%u monotonic/%u wallFallback/%u timezone/%u daylight/%u observed stores; actual OS providers and scheduling still required\n",
        retained,checks,noPage,raw,ordinary,fallback,timezone,daylight,writeCount);
    std::printf("shared counter:20000 intact fresh roots/%u wholeELF-state-clock-order checks/0; original writer80002 retained\n",counterChecks);return 0;
}catch(const std::exception& error){std::fprintf(stderr,"shared clock oracle:%s\n",error.what());return 1;}
