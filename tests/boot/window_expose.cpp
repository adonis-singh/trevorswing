// Original reached X11DRV_Expose parent, with only its required external leaves bound.
#include "window_events.h"
#include "native_elf.h"
#include "../math/site.h"
#include <array>
#include <cstdio>
#include <random>
#include <vector>
extern "C" void site_ret();
namespace {
using tse::boot::WindowRedraw;
std::array<uint8_t,64> event;
std::array<uint8_t,160> driver;
uint64_t rootWindow;
uint8_t* imageRoot;
uint64_t lookupResult;
uint32_t dpi,status,mutations;
std::array<uint32_t,2> rootOffset;
struct Operation {
    uint32_t kind;
    std::array<uint64_t,5> arguments;
    std::array<uint8_t,64> event;
    std::array<uint8_t,160> driver;
    uint64_t root;
    bool operator==(const Operation&)const=default;
};
std::vector<Operation> operations;
template<class T>T read(const void* p,size_t offset){T out;std::memcpy(&out,static_cast<const uint8_t*>(p)+offset,sizeof out);return out;}
template<class T>void write(void* p,size_t offset,T value){std::memcpy(static_cast<uint8_t*>(p)+offset,&value,sizeof value);}
void record(uint32_t kind,std::array<uint64_t,5> arguments={}){operations.push_back({kind,arguments,event,driver,rootWindow});}
void mutate(unsigned kind){
    if(!(mutations&(1u<<kind)))return;
    write(event.data(),0x20,read<uint64_t>(event.data(),0x20)^0x31415926ull);
    write(event.data(),0x30,read<uint32_t>(event.data(),0x30)+0x9e3779b9u);
    write(driver.data(),0x78,read<uint32_t>(driver.data(),0x78)^0x76543210u);
    rootWindow=read<uint64_t>(event.data(),0x20);
    write(imageRoot,0,rootWindow);
}
uint64_t windowData(uint64_t window){record(0,{window});mutate(0);return lookupResult?(uint64_t)driver.data():0;}
void clearPadding(uint64_t data){record(1,{data});mutate(1);}
void release(uint64_t data){record(2,{data});mutate(2);}
std::array<uint32_t,2> rootMap(uint32_t x,uint32_t y){record(3,{x,y});mutate(3);return {x+rootOffset[0],y+rootOffset[1]};}
uint64_t nativeRoot(uint32_t x,uint32_t y){const auto out=rootMap(x,y);return uint64_t(out[0])|(uint64_t(out[1])<<32);}
uint32_t rectangle(uint32_t window,const std::array<uint32_t,4>& rect){record(4,{window,rect[0],rect[1],rect[2],rect[3]});mutate(4);return status;}
uint32_t nativeServer(const void* packet){
    if(read<uint32_t>(packet,0)!=0xa6)throw std::runtime_error("expose server code");
    for(size_t i=4;i<68;++i)if((i<12||i>=32)&&read<uint8_t>(packet,i))throw std::runtime_error("expose server initialized bytes");
    return rectangle(read<uint32_t>(packet,12),read<std::array<uint32_t,4>>(packet,16));
}
uint32_t windowDpi(uint64_t window,uint32_t request){record(5,{window,request});mutate(5);return dpi;}
void redraw(uint64_t window,const WindowRedraw& redraw){
    record(6,{window});
    const auto* fields=reinterpret_cast<const uint32_t*>(&redraw);
    for(unsigned i=0;i<7;++i)record(7,{i,fields[i]});
    mutate(6);
}
uint64_t nativeHwnd(uint64_t window,uint64_t param,uint32_t code){
    if(code==0x1c)return windowDpi(window,uint32_t(param));
    if(code!=0x1b)throw std::runtime_error("expose HwndParam code");
    redraw(window,*reinterpret_cast<const WindowRedraw*>(param));return status;
}
void bindLeaf(NativeElf& image,const char* name,uint64_t function){
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* address=image.memory+image.symbol(name);
    std::memcpy(address,jump,sizeof jump);std::memcpy(address+6,&function,8);
}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);
    if(image.symbol("X11DRV_Expose")!=0x1dcb0)throw std::runtime_error("expose source changed");
    bindLeaf(image,"get_win_data",(uint64_t)&windowData);
    bindLeaf(image,"clear_emulated_fullscreen_padding",(uint64_t)&clearPadding);
    bindLeaf(image,"release_win_data",(uint64_t)&release);
    bindLeaf(image,"root_to_virtual_screen",(uint64_t)&nativeRoot);
    image.bind("wine_server_call",&nativeServer);image.bind("NtUserCallHwndParam",&nativeHwnd);
    image.memory[image.symbol("__wine_dbch_event")]=0; // Isolated SDK WINEDEBUG=-all policy.
    imageRoot=image.memory+image.symbol("root_window");
    const std::vector<uint8_t> savedImage(image.memory,image.memory+image.extent);
    tse::boot::WindowExposeServices services{windowData,clearPadding,release,rootMap,rectangle,windowDpi,redraw};
    auto cpu=site::fresh();cpu.gpr[site::RSP]+=8;write((void*)cpu.gpr[site::RSP],0,(uint64_t)&site_ret);
    std::mt19937_64 rng(0x1dcb012);uint64_t checks=0,serverCalls=0,rootCalls=0,redraws=0,drops=0;
    constexpr unsigned trials=20000;
    for(unsigned trial=0;trial<trials;++trial){
        for(auto& byte:event)byte=rng();for(auto& byte:driver)byte=rng();
        const uint64_t window=trial%7?rng():0,xWindow=rng();
        write(event.data(),0x20,xWindow);rootWindow=trial%4?uint64_t(rng()):xWindow;
        write(driver.data(),0x60,trial%3?xWindow:uint64_t(rng()));
        lookupResult=trial%5;mutations=trial%2?uint32_t(rng())&0x7f:0;
        dpi=rng();status=rng();rootOffset={uint32_t(rng()),uint32_t(rng())};
        write(imageRoot,0,rootWindow);
        const auto initialEvent=event;const auto initialDriver=driver;const auto initialRoot=rootWindow;
        operations.clear();cpu.gpr[site::RDI]=window;cpu.gpr[site::RSI]=(uint64_t)event.data();site::Ctx out;
        site::run((uint64_t)image.memory+0x1dcb0,cpu,out);
        const auto expectedEvent=event;const auto expectedDriver=driver;const auto expectedRoot=rootWindow;
        const auto expectedOperations=operations;
        event=initialEvent;driver=initialDriver;rootWindow=initialRoot;write(imageRoot,0,rootWindow);operations.clear();
        const auto result=tse::boot::handleWindowExpose(window,event.data(),rootWindow,services);
        const bool equal[]={result==uint32_t(out.gpr[site::RAX]),event==expectedEvent,driver==expectedDriver,
            rootWindow==expectedRoot,operations==expectedOperations};
        for(bool same:equal){++checks;if(!same){std::fprintf(stderr,"window_expose first difference trial%u result%u/%llu event%d driver%d root%d order%d\n",
            trial,result,(unsigned long long)out.gpr[site::RAX],equal[1],equal[2],equal[3],equal[4]);return 1;}}
        for(const auto& call:expectedOperations){serverCalls+=call.kind==4;rootCalls+=call.kind==3;redraws+=call.kind==6;}
        drops+=!result;
    }
    auto wanted=savedImage;write(wanted.data(),image.symbol("root_window"),rootWindow);
    ++checks;if(std::memcmp(wanted.data(),image.memory,image.extent))throw std::runtime_error("expose original parent/helper bytes changed");
    std::printf("window_expose: %u intact original parents/%llu whole-event+driver+root+order checks/0, %llu server rectangles/%llu root transforms/%llu redraws/%llu no-record returns; actual providers controlled\n",
        trials,(unsigned long long)checks,(unsigned long long)serverCalls,(unsigned long long)rootCalls,(unsigned long long)redraws,(unsigned long long)drops);
    return 0;
}catch(const std::exception& error){std::fprintf(stderr,"window_expose: %s\n",error.what());return 2;}
