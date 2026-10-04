// Original Enter/Motion/Button -> coordinate/send -> converter parents all intact.
#include "mouse_input.h"
#include "native_elf.h"
#include "../math/site.h"
#include <array>
#include <cstdio>
#include <random>
#include <vector>
extern "C" void site_ret();
namespace {
using tse::boot::MouseInput;
struct Event {
    uint32_t operation;
    std::array<uint64_t,5> arguments;
    MouseInput input;
    std::array<uint8_t,96> thread;
    std::array<uint8_t,160> window;
    bool operator==(const Event&)const=default;
};
MouseInput* currentInput;
std::array<uint8_t,96> thread{};
std::array<uint8_t,160> window{};
std::array<uint8_t,0x808> teb{};
std::vector<Event> events;
uint64_t lookupResult,lastMouse;
uint32_t ticks,mutationMask,serverStatus;
unsigned mutationByte;
uint8_t mutationValue;
std::array<uint32_t,2> virtualOrigin;
uint64_t requestChecks=0;
template<class T>T read(const void* p,size_t offset){T value;std::memcpy(&value,static_cast<const uint8_t*>(p)+offset,sizeof value);return value;}
template<class T>void write(void* p,size_t offset,T value){std::memcpy(static_cast<uint8_t*>(p)+offset,&value,sizeof value);}
void record(uint32_t operation,std::array<uint64_t,5> args){events.push_back({operation,args,*currentInput,thread,window});}
void mutate(unsigned operation){if(mutationMask&(1u<<operation)){
    reinterpret_cast<uint8_t*>(currentInput)[mutationByte]=mutationValue;write(thread.data(),0x10,lastMouse);}}
uint64_t windowData(uint64_t hwnd){record(0,{hwnd});mutate(0);return lookupResult?(uint64_t)window.data():0;}
void release(uint64_t data){record(1,{data});mutate(1);}
void* threadData(){record(2,{});mutate(2);return thread.data();}
void* nativeTeb(){threadData();return teb.data();}
uint32_t rectangle(uint32_t hwnd,uint32_t x,uint32_t y,uint32_t right,uint32_t bottom){record(3,{hwnd,x,y,right,bottom});mutate(3);return serverStatus;}
uint32_t nativeServer(void* packet){
    if(read<uint32_t>(packet,0)!=0xa6)throw std::runtime_error("event native server code");
    ++requestChecks;for(unsigned i=4;i<68;++i)if(i<12||i>=32){++requestChecks;if(read<uint8_t>(packet,i))throw std::runtime_error("event native server initialized bytes");}
    return rectangle(read<uint32_t>(packet,12),read<uint32_t>(packet,16),read<uint32_t>(packet,20),read<uint32_t>(packet,24),read<uint32_t>(packet,28));
}
void hardware(uint64_t hwnd,MouseInput& input){if(&input!=currentInput)throw std::runtime_error("event INPUT pointer");record(4,{hwnd});mutate(4);}
uint64_t nativeHardware(uint64_t hwnd,void* descriptor,uint32_t code){
    if(code!=0x1a||read<uint32_t>(descriptor,0)!=2||read<uint64_t>(descriptor,16))throw std::runtime_error("event native hardware descriptor");
    hardware(hwnd,*reinterpret_cast<MouseInput*>(read<uint64_t>(descriptor,8)));return serverStatus;
}
uint32_t cachedTick(){record(5,{});mutate(5);return ticks;}
std::array<uint32_t,2> rootToVirtual(uint32_t x,uint32_t y){record(6,{x,y});mutate(6);return {x+virtualOrigin[0],y+virtualOrigin[1]};}
uint64_t nativeRoot(uint32_t x,uint32_t y){const auto value=rootToVirtual(x,y);return uint64_t(value[0])|(uint64_t(value[1])<<32);}
void userTime(uint64_t data,uint64_t time,uint32_t force){record(7,{data,time,force});mutate(7);}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){const uint8_t jump[6]={0xff,0x25,0,0,0,0};
    auto* address=image.memory+image.symbol(name);std::memcpy(address,jump,6);std::memcpy(address+6,&target,8);}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;
    NativeElf image(argv[1]);
    const char* names[]={"X11DRV_MotionNotify","X11DRV_EnterNotify","X11DRV_ButtonPress","X11DRV_ButtonRelease"};
    const uint64_t sources[]={0x2e500,0x2e650,0x2e2b0,0x2e3e0};
    for(unsigned i=0;i<4;++i)if(image.symbol(names[i])!=sources[i])throw std::runtime_error("native event source changed");
    bindLeaf(image,"get_win_data",(uint64_t)&windowData);bindLeaf(image,"release_win_data",(uint64_t)&release);
    bindLeaf(image,"root_to_virtual_screen",(uint64_t)&nativeRoot);bindLeaf(image,"window_set_user_time",(uint64_t)&userTime);
    image.bind("NtCurrentTeb",&nativeTeb);image.bind("NtGetTickCount",&cachedTick);
    image.bind("wine_server_call",&nativeServer);image.bind("NtUserCallHwndParam",&nativeHardware);
    image.memory[image.symbol("__wine_dbch_cursor")]=0; // Actual isolated SDK WINEDEBUG=-all policy.
    const auto adjust=image.symbol("adjust.1"),root=image.symbol("root_window"),clip=image.symbol("clip_rect");
    const std::vector<uint8_t> savedImage(image.memory,image.memory+image.extent);
    tse::boot::MouseEventServices services{{windowData,release,threadData,rectangle,hardware},cachedTick,rootToVirtual,userTime};
    write(teb.data(),0x800,(uint64_t)thread.data());
    std::mt19937_64 rng(0x2e5002e650);uint64_t checks=0,bad=0,tickCalls=0,deliveries=0,serialDrops=0;
    auto check=[&](bool ok){++checks;if(!ok)++bad;};
    auto cpu=site::fresh();cpu.gpr[site::RSP]+=8;
    const auto rsp=cpu.gpr[site::RSP];auto* nativeInput=reinterpret_cast<MouseInput*>(rsp-0x58);
    write((void*)rsp,0,(uint64_t)&site_ret);
    constexpr unsigned trials=25000;
    for(unsigned kind=0;kind<4;++kind){
        tse::boot::WindowMessageClock clock;
        for(unsigned trial=0;trial<trials;++trial){
            std::array<uint8_t,104> event;
            for(auto& b:event)b=rng();
            if(trial%5==0){for(auto& b:thread)b=rng();for(auto& b:window)b=rng();}
            MouseInput input;auto* bytes=reinterpret_cast<uint8_t*>(&input);for(unsigned i=0;i<sizeof input;++i)bytes[i]=rng();
            const uint64_t hwnd=trial%3?rng():0,xid=rng();
            const uint64_t pending=trial%4?rng():0;
            const uint64_t serial=pending+(trial%3==0?0:trial%3==1?uint64_t(-1):uint64_t(1)<<63);
            write(event.data(),8,serial);write(event.data(),0x20,xid);
            write(event.data(),0x38,trial%11?uint64_t(uint32_t(rng())):uint64_t(0));
            write(event.data(),0x54,uint32_t(trial%11+1));
            write(event.data(),0x50,uint32_t(trial%4?rng():0));write(event.data(),0x60,uint32_t(trial%4?rng():0));
            write(thread.data(),0x10,trial%4?hwnd:rng());write(thread.data(),0x48,pending);
            write(thread.data(),0x50,trial%2?xid:rng());write(thread.data(),0x58,uint32_t(trial%4));
            write(window.data(),0x60,trial%2?xid:rng());
            lookupResult=trial%5;lastMouse=trial%3?hwnd:rng();
            mutationMask=trial%2?uint32_t(rng())&255:0;mutationByte=rng()%sizeof input;mutationValue=rng();
            ticks=trial%7==0?UINT32_MAX:uint32_t(rng());serverStatus=rng();virtualOrigin={uint32_t(rng()),uint32_t(rng())};
            tse::boot::MouseGeometry geometry{trial%5==0?xid:rng(),{uint32_t(rng()),uint32_t(rng())}};
            write(image.memory,root,geometry.rootWindow);write(image.memory,clip,geometry.clipOrigin);
            if(trial%5==0)clock.adjustment=trial%2?uint32_t(rng()):0;
            write(image.memory,adjust,clock.adjustment);
            std::array<uint8_t,12> clockGuard;std::memcpy(clockGuard.data(),image.memory+adjust-4,clockGuard.size());
            const auto initialThread=thread;const auto initialWindow=window;const auto initialEvent=event;
            *nativeInput=input;currentInput=nativeInput;events.clear();
            cpu.gpr[site::RDI]=hwnd;cpu.gpr[site::RSI]=(uint64_t)event.data();site::Ctx out;
            site::run((uint64_t)image.memory+sources[kind],cpu,out);
            const auto expectedInput=*nativeInput;const auto expectedThread=thread;const auto expectedWindow=window;
            const auto expectedEvent=event;const auto expectedEvents=events;const auto expectedAdjust=read<uint32_t>(image.memory,adjust);
            std::array<uint8_t,12> expectedClockGuard;std::memcpy(expectedClockGuard.data(),image.memory+adjust-4,expectedClockGuard.size());
            thread=initialThread;window=initialWindow;event=initialEvent;currentInput=&input;events.clear();
            const auto actual=tse::boot::handleMouseEvent(tse::boot::MouseEventKind(kind),hwnd,event.data(),input,clock,geometry,services);
            write(clockGuard.data(),4,clock.adjustment);
            check(actual==uint32_t(out.gpr[site::RAX]));check(input==expectedInput);check(thread==expectedThread);
            check(window==expectedWindow);check(event==expectedEvent);check(events==expectedEvents);
            check(clock.adjustment==expectedAdjust);check(clockGuard==expectedClockGuard);
            for(const auto& e:expectedEvents){tickCalls+=e.operation==5;deliveries+=e.operation==4;}
            if(kind<2&&!actual&&clock.adjustment==expectedAdjust)++serialDrops;
            if(bad){std::fprintf(stderr,"mouse_events first difference kind%u trial%u result%u/%llu input%d thread%d window%d events%d clock%u/%u\n",
                kind,trial,actual,(unsigned long long)out.gpr[site::RAX],input==expectedInput,thread==expectedThread,window==expectedWindow,events==expectedEvents,clock.adjustment,expectedAdjust);return 1;}
        }
    }
    // All original parent/helper instruction bytes remain intact. Only their
    // actual adjustment/root/clip data fields differ from this saved image.
    auto wanted=savedImage;
    std::memcpy(wanted.data()+adjust,image.memory+adjust,4);std::memcpy(wanted.data()+root,image.memory+root,8);std::memcpy(wanted.data()+clip,image.memory+clip,8);
    check(std::memcmp(wanted.data(),image.memory,image.extent)==0);
    for(unsigned kind=2;kind<4;++kind){
        std::array<uint8_t,104> event{};write(event.data(),0x54,uint32_t(0));
        MouseInput input{};const auto before=input;const auto beforeThread=thread;const auto beforeWindow=window;
        tse::boot::WindowMessageClock clock;events.clear();bool rejected=false;
        try{tse::boot::handleMouseEvent(tse::boot::MouseEventKind(kind),1,event.data(),input,clock,{1,{2,3}},services);}
        catch(const std::invalid_argument&){rejected=true;}
        check(rejected);check(input==before&&thread==beforeThread&&window==beforeWindow&&events.empty()&&!clock.adjustment);
    }
    std::printf("mouse_events: %u intact retained event roots/%llu cached ticks/%llu deliveries/%llu early Motion+Enter returns/%llu request fields/%llu whole-input+thread+window+clock+order checks/%llu differences; native services controlled\n",
        trials*4,(unsigned long long)tickCalls,(unsigned long long)deliveries,(unsigned long long)serialDrops,
        (unsigned long long)requestChecks,(unsigned long long)checks,(unsigned long long)bad);
    return bad?1:0;
}catch(const std::exception& error){std::fprintf(stderr,"mouse_events: %s\n",error.what());return 2;}
