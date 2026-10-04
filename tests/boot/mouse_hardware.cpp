// Original NtUserCallHwndParam1a -> send_hardware_message mouse parent, leaves bound.
#include "mouse_input.h"
#include "native_elf.h"
#include <array>
#include <cstdio>
#include <random>
#include <vector>
namespace {
using tse::boot::MouseInput;
using tse::boot::MouseHardwarePacket;
using tse::boot::MouseRectangle;
struct Event {
    uint32_t operation;
    std::array<uint64_t,5> arguments;
    MouseInput input;
    MouseHardwarePacket packet;
    bool hasPacket;
    uint32_t error;
    bool operator==(const Event&)const=default;
};
MouseInput input{};
MouseHardwarePacket* currentPacket;
std::vector<Event> events;
uint32_t status,replyWait,dpi,lastError,mutationMask;
std::array<uint32_t,4> replyPoints;
std::array<uint32_t,4> rawDelta,virtualDelta;
unsigned inputByte,packetByte;
uint8_t mutationByte;
template<class T>T read(const void* p,size_t offset){T value;std::memcpy(&value,static_cast<const uint8_t*>(p)+offset,sizeof value);return value;}
template<class T>void write(void* p,size_t offset,T value){std::memcpy(static_cast<uint8_t*>(p)+offset,&value,sizeof value);}
void record(unsigned operation,std::array<uint64_t,5> args){events.push_back({operation,args,input,currentPacket?*currentPacket:MouseHardwarePacket{},currentPacket!=nullptr,lastError});}
void mutate(unsigned operation){if(mutationMask&(1u<<operation)){
    reinterpret_cast<uint8_t*>(&input)[inputByte]=mutationByte;
    if(currentPacket)(*currentPacket)[packetByte]=mutationByte;
    lastError^=0x1234ab00|operation;
}}
void clip(uint64_t window,uint32_t reset){record(0,{window,reset});mutate(0);}
uint32_t threadDpi(){record(1,{});mutate(1);return dpi;}
MouseRectangle rawToVirtual(MouseRectangle rect,uint32_t dpi){record(2,{rect[0],rect[1],rect[2],rect[3],dpi});mutate(2);
    for(unsigned i=0;i<4;++i)rect[i]+=rawDelta[i];return rect;}
MouseRectangle virtualToRaw(MouseRectangle rect,uint32_t dpi){record(3,{rect[0],rect[1],rect[2],rect[3],dpi});mutate(3);
    for(unsigned i=0;i<4;++i)rect[i]+=virtualDelta[i];return rect;}
uint32_t server(MouseHardwarePacket& packet){currentPacket=&packet;record(4,{});mutate(4);
    write(packet.data(),8,replyWait);for(unsigned i=0;i<4;++i)write(packet.data(),12+i*4,replyPoints[i]);return status;}
uint32_t nativeServer(void* packet){if(read<uint32_t>(packet,0)!=0x7a)throw std::runtime_error("hardware server code");
    return server(*static_cast<MouseHardwarePacket*>(packet));}
void cursor(uint32_t x,uint32_t y){record(5,{x,y});mutate(5);}
void wait(uint32_t flags){record(6,{flags});mutate(6);}
void retrieve(uint64_t window,MouseHardwarePacket& packet){if(&packet!=currentPacket)throw std::runtime_error("hardware reply packet ownership");
    record(7,{window});mutate(7);}
uint32_t nativeRetrieve(void* frame,uint64_t size,void* packet){
    if(size||read<uint64_t>(frame,0)!=7||read<uint64_t>(frame,40)||read<uint64_t>(frame,72))
        throw std::runtime_error("hardware defined reply frame fields");
    // No uninitialized message/parameter/padding frame slots are read.
    retrieve(read<uint64_t>(frame,8),*static_cast<MouseHardwarePacket*>(packet));return status;
}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){const uint8_t jump[6]={0xff,0x25,0,0,0,0};
    auto* address=image.memory+image.symbol(name);std::memcpy(address,jump,6);std::memcpy(address+6,&target,8);}
struct Descriptor{uint32_t flags,pad;uint64_t input,extra;};
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);
    if(image.symbol("send_hardware_message")!=0xdbbf0||image.symbol("NtUserCallHwndParam")!=0x15ccc0)
        throw std::runtime_error("hardware original sources changed");
    bindLeaf(image,"clip_fullscreen_window",(uint64_t)&clip);bindLeaf(image,"get_thread_dpi",(uint64_t)&threadDpi);
    bindLeaf(image,"map_rect_raw_to_virt",(uint64_t)&rawToVirtual);bindLeaf(image,"map_rect_virt_to_raw",(uint64_t)&virtualToRaw);
    bindLeaf(image,"wait_message_reply",(uint64_t)&wait);bindLeaf(image,"retrieve_reply",(uint64_t)&nativeRetrieve);
    image.bind("wine_server_call",&nativeServer);
    // Required native driver slot only; original indirect call stays unchanged.
    std::array<uint8_t,0x400> driver{};write(driver.data(),0x358,(uint64_t)&cursor);
    write(image.memory,image.symbol("user_driver"),(uint64_t)driver.data());
    const std::vector<uint8_t> savedImage(image.memory,image.memory+image.extent);
    using Native=uint64_t(*)(uint64_t,void*,uint32_t);
    const auto native=reinterpret_cast<Native>(image.memory+image.symbol("NtUserCallHwndParam"));
    tse::boot::MouseHardwareServices services{clip,threadDpi,rawToVirtual,virtualToRaw,server,cursor,wait,retrieve};
    std::mt19937_64 rng(0xdbbf015ccc0);uint64_t checks=0,bad=0,clipped=0,mapped=0,cursorCalls=0,waits=0,packetBytes=0;
    auto check=[&](bool ok){++checks;if(!ok)++bad;};
    constexpr unsigned cases=100000;
    const uint32_t statuses[]={0,0,1,0x40000001,0x80000001,0xc0000008,0xffffffff};
    for(unsigned trial=0;trial<cases;++trial){
        if(trial%5==0){auto* bytes=reinterpret_cast<uint8_t*>(&input);for(unsigned i=0;i<sizeof input;++i)bytes[i]=rng();}
        input.type=0;input.flags=trial%4==0?0:trial%4==1?0x8001:uint32_t(rng());
        const uint64_t window=rng();const uint32_t flags=trial%5==0?uint32_t(rng()):trial%4;
        status=statuses[trial%std::size(statuses)];replyWait=trial%3?uint32_t(rng()):0;dpi=rng();lastError=rng();
        for(auto& p:replyPoints)p=rng();if(trial%7==0){replyPoints[2]=replyPoints[0];replyPoints[3]=replyPoints[1];}
        for(auto& d:rawDelta)d=rng();for(auto& d:virtualDelta)d=rng();
        mutationMask=trial%2?uint32_t(rng())&255:0;inputByte=8+rng()%32;packetByte=rng()%68;mutationByte=rng();
        Descriptor descriptor{flags,uint32_t(rng()),(uint64_t)&input,rng()};const auto savedDescriptor=descriptor;
        const auto initialInput=input;const auto initialError=lastError;
        currentPacket=nullptr;events.clear();const auto expected=native(window,&descriptor,0x1a);
        const auto expectedInput=input;const auto expectedError=lastError;const auto expectedEvents=events;
        input=initialInput;lastError=initialError;currentPacket=nullptr;events.clear();
        const auto actual=tse::boot::callMouseHardware(window,flags,input,services);
        // currentPacket's lifetime ends on return; all provider-time bytes were
        // copied into events before it ended. Compare those, not dangling data.
        check(expected==actual);check(input==expectedInput);check(lastError==expectedError);check(events==expectedEvents);
        check(std::memcmp(&descriptor,&savedDescriptor,sizeof descriptor)==0);
        for(const auto& event:expectedEvents){clipped+=event.operation==0;mapped+=event.operation==1;cursorCalls+=event.operation==5;waits+=event.operation==6;}
        // The complete initialized wire request is independently compared at
        // the intact original server boundary, including every padding byte.
        packetBytes+=68;
        if(bad){std::fprintf(stderr,"mouse_hardware first difference trial%u result%llx/%llx input%d error%d events%d\n",
            trial,(unsigned long long)actual,(unsigned long long)expected,input==expectedInput,lastError==expectedError,events==expectedEvents);return 1;}
    }
    check(std::memcmp(savedImage.data(),image.memory,image.extent)==0);
    input.type=1;const auto before=input;events.clear();currentPacket=nullptr;bool rejected=false;
    try{tse::boot::sendHardwareMouse(1,2,input,services);}catch(const std::invalid_argument&){rejected=true;}
    check(rejected);check(input==before&&events.empty());
    for(unsigned missing=0;missing<8;++missing){
        auto incomplete=services;input={};input.flags=0x8003;mutationMask=0;status=0;replyWait=1;replyPoints={1,2,3,4};currentPacket=nullptr;
        if(missing==0)incomplete.clipFullscreen={};if(missing==1)incomplete.threadDpi={};if(missing==2)incomplete.rawToVirtual={};
        if(missing==3)incomplete.virtualToRaw={};if(missing==4)incomplete.server={};if(missing==5)incomplete.cursorPosition={};
        if(missing==6)incomplete.waitMessageReply={};if(missing==7)incomplete.retrieveReply={};
        rejected=false;try{tse::boot::sendHardwareMouse(1,3,input,incomplete);}catch(const std::logic_error&){rejected=true;}check(rejected);
    }
    std::printf("mouse_hardware: %u intact wrapper+mouse parents/%llu clips/%llu DPI paths/%llu cursor calls/%llu waits/%llu initialized wire bytes/%llu input+packet+order+error+status checks/%llu differences; native services controlled\n",
        cases,(unsigned long long)clipped,(unsigned long long)mapped,(unsigned long long)cursorCalls,(unsigned long long)waits,
        (unsigned long long)packetBytes,(unsigned long long)checks,(unsigned long long)bad);
    return bad?1:0;
}catch(const std::exception& error){std::fprintf(stderr,"mouse_hardware: %s\n",error.what());return 2;}
