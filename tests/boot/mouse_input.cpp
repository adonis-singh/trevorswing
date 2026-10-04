// Intact installed X11 send parent; only actual window/server/hardware leaves bound.
#include "mouse_input.h"
#include "native_elf.h"
#include <array>
#include <cstdio>
#include <random>
#include <vector>

namespace {
using tse::boot::MouseInput;
struct alignas(16) InputStorage {
    std::array<uint8_t,16> before;
    MouseInput input;
    std::array<uint8_t,16> after;
    bool operator==(const InputStorage&)const=default;
};
struct Event {
    uint32_t operation;
    std::array<uint64_t,5> arguments;
    InputStorage input;
    std::array<uint8_t,96> thread;
    bool operator==(const Event&)const=default;
};
InputStorage storage{};
std::array<uint8_t,96> thread{};
std::array<uint8_t,0x808> teb{};
std::vector<Event> events;
uint64_t dataToken,lastWindow,windowReturn;
uint32_t mutationMask,serverStatus;
unsigned mutationByte;
uint8_t mutationValue;
uint64_t requestChecks=0;
template<class T>T read(const void* p,size_t offset){T value;std::memcpy(&value,static_cast<const uint8_t*>(p)+offset,sizeof value);return value;}
template<class T>void write(void* p,size_t offset,T value){std::memcpy(static_cast<uint8_t*>(p)+offset,&value,sizeof value);}
void event(uint32_t operation,std::array<uint64_t,5> arguments){events.push_back({operation,arguments,storage,thread});}
void mutate(unsigned operation){
    if(mutationMask&(1u<<operation)){
        reinterpret_cast<uint8_t*>(&storage.input)[mutationByte]=mutationValue;
        write(thread.data(),0x10,lastWindow);
    }
}
uint64_t windowData(uint64_t window){event(0,{window});mutate(0);return windowReturn?dataToken:0;}
void release(uint64_t data){event(1,{data});mutate(1);}
void* threadData(){event(2,{});mutate(2);return thread.data();}
void* nativeTeb(){threadData();return teb.data();}
uint32_t rectangle(uint32_t window,uint32_t x,uint32_t y,uint32_t right,uint32_t bottom){
    event(3,{window,x,y,right,bottom});mutate(3);return serverStatus;
}
uint32_t nativeServer(void* packet){
    if(read<uint32_t>(packet,0)!=0xa6)throw std::runtime_error("mouse server request code");
    ++requestChecks;
    for(unsigned i=4;i<68;++i)if(i<12||i>=32){++requestChecks;if(read<uint8_t>(packet,i))throw std::runtime_error("mouse server initialized bytes");}
    return rectangle(read<uint32_t>(packet,12),read<uint32_t>(packet,16),read<uint32_t>(packet,20),
                     read<uint32_t>(packet,24),read<uint32_t>(packet,28));
}
void hardware(uint64_t window,MouseInput& input){
    if(&input!=&storage.input)throw std::runtime_error("mouse input ownership");
    event(4,{window});mutate(4);
}
uint64_t nativeHardware(uint64_t window,void* descriptor,uint32_t code){
    if(code!=0x1a||read<uint32_t>(descriptor,0)!=2||read<uint64_t>(descriptor,16)!=0)
        throw std::runtime_error("mouse hardware descriptor");
    hardware(window,*reinterpret_cast<MouseInput*>(read<uint64_t>(descriptor,8)));return serverStatus;
}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* address=image.memory+image.symbol(name);
    std::memcpy(address,jump,6);std::memcpy(address+6,&target,8);
}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;
    NativeElf image(argv[1]);
    if(image.symbol("send_mouse_input")!=0x2a980)throw std::runtime_error("native mouse source changed");
    bindLeaf(image,"get_win_data",(uint64_t)&windowData);bindLeaf(image,"release_win_data",(uint64_t)&release);
    image.bind("NtCurrentTeb",&nativeTeb);image.bind("wine_server_call",&nativeServer);
    image.bind("NtUserCallHwndParam",&nativeHardware);
    using Send=void(*)(uint64_t,uint64_t,uint32_t,MouseInput*);
    const auto native=reinterpret_cast<Send>(image.memory+image.symbol("send_mouse_input"));
    const std::vector<uint8_t> savedImage(image.memory,image.memory+image.extent);
    tse::boot::MouseInputServices services{windowData,release,threadData,rectangle,hardware};
    const auto threadPointer=(uint64_t)thread.data();write(teb.data(),0x800,threadPointer);
    std::mt19937_64 rng(0x2a980);
    uint64_t checks=0,bad=0,rectangles=0,deliveries=0,dropped=0;
    auto check=[&](bool ok){++checks;if(!ok)++bad;};
    constexpr unsigned cases=100000;
    for(unsigned trial=0;trial<cases;++trial){
        if(trial%7==0){for(auto& byte:thread)byte=rng();for(auto& byte:storage.before)byte=rng();for(auto& byte:storage.after)byte=rng();
            auto* bytes=reinterpret_cast<uint8_t*>(&storage.input);for(unsigned i=0;i<sizeof storage.input;++i)bytes[i]=rng();}
        const uint64_t window=trial%3?rng():0,xWindow=rng();
        const uint32_t state=trial%4?uint32_t(rng()):0;
        dataToken=rng()|1;windowReturn=trial%5;lastWindow=trial%3?window:rng();
        mutationMask=rng()&31;mutationByte=rng()%sizeof(MouseInput);mutationValue=rng();serverStatus=rng();
        write(thread.data(),0x10,trial%4?window:rng());write(thread.data(),0x50,trial%2?xWindow:rng());
        write(thread.data(),0x58,uint32_t(trial%4));
        if(trial%17==0){storage.input.x=UINT32_MAX;storage.input.y=INT32_MAX;}
        const auto initialInput=storage;const auto initialThread=thread;
        events.clear();native(window,xWindow,state,&storage.input);
        const auto expectedInput=storage;const auto expectedThread=thread;const auto expectedEvents=events;
        storage=initialInput;thread=initialThread;events.clear();
        tse::boot::sendMouseInput(window,xWindow,state,storage.input,services);
        check(storage==expectedInput);check(thread==expectedThread);check(events==expectedEvents);
        check(teb==[&]{auto result=decltype(teb){};write(result.data(),0x800,threadPointer);return result;}());
        if(expectedEvents.empty()||expectedEvents.back().operation!=4)++dropped;
        for(const auto& e:expectedEvents){rectangles+=e.operation==3;deliveries+=e.operation==4;}
        if(bad){std::fprintf(stderr,"mouse_input first difference trial%u checks%llu\n",trial,(unsigned long long)checks);return 1;}
    }
    check(std::memcmp(savedImage.data(),image.memory,image.extent)==0);
    // Missing paths remain required; native early drops don't consult later services.
    storage.input.type=0xdead;windowReturn=0;
    auto early=services;early.releaseWindowData={};early.threadData={};early.cursorRectangle={};early.hardwareInput={};
    tse::boot::sendMouseInput(1,2,0,storage.input,early);check(storage.input.type==0);
    for(unsigned missing=0;missing<5;++missing){
        auto incomplete=services;windowReturn=1;mutationMask=0;write(thread.data(),0x10,uint64_t(0));
        if(missing==0)incomplete.windowData={};if(missing==1)incomplete.releaseWindowData={};
        if(missing==2)incomplete.threadData={};if(missing==3)incomplete.cursorRectangle={};if(missing==4)incomplete.hardwareInput={};
        bool rejected=false;try{tse::boot::sendMouseInput(1,2,0,storage.input,incomplete);}catch(const std::logic_error&){rejected=true;}
        check(rejected);check(storage.input.type==0);
    }
    auto nullThread=services;nullThread.threadData=[]()->void*{return nullptr;};
    bool rejected=false;try{tse::boot::sendMouseInput(0,2,0,storage.input,nullThread);}catch(const std::logic_error&){rejected=true;}check(rejected);
    std::printf("mouse_input: %u retained original parents/%llu deliveries/%llu rectangles/%llu drops/%llu request fields/%llu whole-input+thread+order+guard checks/%llu differences; hardware providers controlled\n",
        cases,(unsigned long long)deliveries,(unsigned long long)rectangles,(unsigned long long)dropped,
        (unsigned long long)requestChecks,(unsigned long long)checks,(unsigned long long)bad);
    return bad?1:0;
}catch(const std::exception& error){std::fprintf(stderr,"mouse_input: %s\n",error.what());return 2;}
