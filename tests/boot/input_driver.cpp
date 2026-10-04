// Original record allocation/lookup/position/destruction; only required service leaves bound.
#include "input_driver.h"
#include "native_elf.h"
#include <cstdio>
#include <random>
#include <tuple>

namespace {
using namespace tse::boot;
std::array<uint8_t,0x438> record{};
std::array<uint8_t,0x100> thread{};
std::array<uint8_t,0x808> teb{};
uint8_t* imageBase;
struct Call {
    unsigned kind;
    std::array<uint64_t,4> args;
    decltype(record) data;
    decltype(thread) owner;
    bool operator==(const Call&)const=default;
};
std::vector<Call> order;
std::map<std::tuple<uint64_t,uint64_t,uint32_t>,uint64_t> contexts;
uint32_t saveStatus,deleteStatus;
bool allocationFails,lookupFails;
uint64_t parent,grandparent,windowThreadId,wholeWindow;
uint32_t desktop;
int lockDepth;
unsigned mutationOffset;
uint8_t mutationByte;
template<class T>T read(const void* p,size_t offset=0){T value;std::memcpy(&value,static_cast<const uint8_t*>(p)+offset,sizeof value);return value;}
template<class T>void write(void* p,size_t offset,T value){std::memcpy(static_cast<uint8_t*>(p)+offset,&value,sizeof value);}
void call(unsigned kind,std::array<uint64_t,4> args={}){order.push_back({kind,args,record,thread});}
void* allocate(uint64_t count,uint64_t bytes){
    call(0,{count,bytes});if(count!=1||bytes!=record.size())throw std::runtime_error("native driver allocation size");
    if(allocationFails)return nullptr;record.fill(0);return record.data();
}
void release(void* pointer){call(1,{(uint64_t)pointer});}
int lock(void* mutex){
    if(mutex!=imageBase+0x782a0)throw std::runtime_error("native driver mutex identity");
    call(2);++lockDepth;return 0;
}
int unlock(void* mutex){
    if(mutex!=imageBase+0x782a0)throw std::runtime_error("native driver mutex identity");
    call(3);--lockDepth;return 0;
}
uint32_t save(uint64_t display,uint64_t key,uint32_t context,uint64_t data){
    call(4,{display,key,context,data});
    if(!saveStatus)contexts[{display,key,context}]=data;return saveStatus;
}
uint32_t find(uint64_t display,uint64_t key,uint32_t context,uint64_t* data){
    call(5,{display,key,context});if(lookupFails)return 1;
    const auto found=contexts.find({display,key,context});if(found==contexts.end())return 1;
    *data=found->second;return 0;
}
uint32_t erase(uint64_t display,uint64_t key,uint32_t context){
    call(6,{display,key,context});if(!deleteStatus)contexts.erase({display,key,context});return deleteStatus;
}
uint64_t ancestor(uint64_t window,uint32_t kind){call(7,{window,kind});return window==parent?grandparent:parent;}
uint64_t noParam(uint32_t kind){if(kind)throw std::runtime_error("native desktop query selector");call(8);return desktop;}
uint64_t hwndParam(uint64_t window,uint64_t value,uint32_t kind){
    if(kind!=0x11||value)throw std::runtime_error("native window thread query selector");
    call(9,{window});return windowThreadId;
}
void* nativeTeb(){call(10);return teb.data();}
uint64_t initializeThread(){call(11);return (uint64_t)thread.data();}
void initializeClip(){call(12);thread.back()^=mutationByte;}
void createWhole(uint64_t data){
    if(data!=(uint64_t)record.data())throw std::runtime_error("native whole producer record");
    call(13,{data});write(record.data(),0x58,wholeWindow);record[mutationOffset]^=mutationByte;
}
void destroyWhole(uint64_t data,uint32_t destroyed){
    if(data!=(uint64_t)record.data())throw std::runtime_error("native whole destruction record");
    call(14,{data,destroyed});write(record.data(),0x58,uint64_t(0));
    record[mutationOffset]^=mutationByte;
}
void freePixmap(uint64_t display,uint64_t pixmap){call(15,{display,pixmap});record[mutationOffset]^=mutationByte;}
void hostRelease(uint64_t host){call(16,{host});thread.back()^=mutationByte;}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* address=image.memory+image.symbol(name);
    std::memcpy(address,jump,6);std::memcpy(address+6,&target,8);
}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;
    NativeElf image(argv[1]);imageBase=image.memory;
    const std::array<std::pair<const char*,uint64_t>,5> names{{
        {"alloc_win_data",0x37c60},{"get_win_data",0x3bb40},{"release_win_data",0x3bbb0},
        {"X11DRV_WindowPosChanging",0x40540},{"X11DRV_DestroyWindow",0x3b3f0}}};
    for(const auto& [name,rva]:names)if(image.symbol(name)!=rva)throw std::runtime_error("installed driver source changed");
    const std::array<size_t,5> sizes{0x9b,0x6b,0x19,0x2f7,0x17f};
    std::array<std::vector<uint8_t>,5> bodies;
    for(unsigned i=0;i<5;++i)bodies[i]={image.memory+names[i].second,image.memory+names[i].second+sizes[i]};
    image.bind("calloc",&allocate);image.bind("free",&release);
    image.bind("pthread_mutex_lock",&lock);image.bind("pthread_mutex_unlock",&unlock);
    image.bind("XSaveContext",&save);image.bind("XFindContext",&find);image.bind("XDeleteContext",&erase);
    image.bind("NtUserGetAncestor",&ancestor);image.bind("NtUserCallNoParam",&noParam);
    image.bind("NtUserCallHwndParam",&hwndParam);image.bind("NtCurrentTeb",&nativeTeb);
    image.bind("XFreePixmap",&freePixmap);
    bindLeaf(image,"x11drv_init_thread_data",(uint64_t)&initializeThread);
    bindLeaf(image,"init_clip_window",(uint64_t)&initializeClip);
    bindLeaf(image,"create_whole_window",(uint64_t)&createWhole);
    bindLeaf(image,"destroy_whole_window",(uint64_t)&destroyWhole);
    bindLeaf(image,"host_window_release",(uint64_t)&hostRelease);
    // The ELF has six local channels with this name. These original parents
    // read the window.c channel767c0, not the first duplicate symbol entry.
    image.memory[0x767c0]=0; // Actual isolated SDK WINEDEBUG=-all policy.
    DriverWindowServices services;
    services.calloc=[](auto count,auto bytes){return (uint64_t)allocate(count,bytes);};
    services.free=[](auto p){release((void*)p);};
    services.lock=[]{lock(imageBase+0x782a0);};services.unlock=[]{unlock(imageBase+0x782a0);};
    services.saveContext=save;services.findContext=[](auto d,auto w,auto c,uint64_t& data){return find(d,w,c,&data);};
    services.deleteContext=erase;services.ancestor=ancestor;services.desktopWindow=[]{return uint32_t(noParam(0));};
    services.windowThread=[](auto w){return hwndParam(w,0,0x11);};
    services.currentThreadId=[]{return read<uint32_t>(nativeTeb(),0x48);};
    services.initializeThreadData=initializeThread;
    services.threadData=[]{return read<uint64_t>(nativeTeb(),0x800);};
    services.initializeClipWindow=initializeClip;services.createWholeWindow=createWhole;
    services.destroyWholeWindow=destroyWhole;services.freePixmap=freePixmap;services.releaseHostWindow=hostRelease;
    auto visual=reinterpret_cast<DriverWindowVisual*>(image.memory+image.symbol("default_visual"));
    using Allocate=uint64_t(*)(uint64_t,uint64_t);
    using Get=uint64_t(*)(uint64_t);
    using Release=void(*)(uint64_t);
    using Position=uint32_t(*)(uint64_t,uint32_t,uint32_t,const DriverWindowRectangles*);
    using Destroy=void(*)(uint64_t);
    const auto nativeAllocate=reinterpret_cast<Allocate>(image.memory+0x37c60);
    const auto nativeGet=reinterpret_cast<Get>(image.memory+0x3bb40);
    const auto nativeRelease=reinterpret_cast<Release>(image.memory+0x3bbb0);
    const auto nativePosition=reinterpret_cast<Position>(image.memory+0x40540);
    const auto nativeDestroy=reinterpret_cast<Destroy>(image.memory+0x3b3f0);
    write(teb.data(),0x800,(uint64_t)thread.data());
    std::mt19937_64 rng(0x37c6040540);
    uint64_t checks=0,bad=0,allocated=0,positions=0,destroyed=0,failed=0,wholeProducers=0,pixmaps=0;
    auto check=[&](bool condition){++checks;if(!condition)++bad;};
    constexpr unsigned trials=30000;
    for(unsigned trial=0;trial<trials;++trial){
        if(trial%23==0){for(auto& b:record)b=uint8_t(rng());for(auto& b:thread)b=uint8_t(rng());}
        for(auto& b:*visual)b=uint8_t(rng());
        const uint64_t window=trial%11?rng():0,display=rng();const uint32_t context=uint32_t(rng());
        write(image.memory,image.symbol("gdi_display"),display);
        write(image.memory,image.symbol("win_data_context"),context);
        allocationFails=trial%17==0;lookupFails=trial%13==0;
        saveStatus=trial%7?0:uint32_t(rng())|1;deleteStatus=trial%7?0:uint32_t(rng())|1;
        desktop=uint32_t(rng());parent=trial%3==0?0:trial%3==1?uint64_t(desktop):rng();
        grandparent=trial%5?rng():0;
        const auto tid=uint32_t(rng());write(teb.data(),0x48,tid);
        windowThreadId=uint64_t(trial%5?tid:tid^0x80000000u)|(rng()<<32);
        write(thread.data(),0x18,trial%3?window:rng());write(thread.data(),0x30,trial%4?window:rng());
        wholeWindow=trial%5?rng():0;mutationOffset=0xa8;mutationByte=uint8_t(rng());
        if(trial%5==0){write(record.data(),0xb8,trial%3?rng():0);write(record.data(),0xc0,trial%2?rng():0);
            write(record.data(),0x98,trial%7?rng():0);write(record.data(),0xc8,trial%7?rng():0);}
        DriverWindowRectangles rectangles;for(auto& r:rectangles)for(auto& x:r)x=uint32_t(rng());
        const uint32_t flags=uint32_t(rng()),shape=uint32_t(rng());
        contexts.clear();if(trial%4)contexts[{display,window,context}]=(uint64_t)record.data();
        // XFindContext success with a null data pointer has its native borrowed
        // lock behavior; exercise it separately from the not-found return.
        if(trial%29==0)contexts[{display,window,context}]=0;
        lockDepth=int(trial%3);
        const auto beforeRecord=record;const auto beforeThread=thread;
        const auto beforeContexts=contexts;const auto beforeTeb=teb;const int beforeDepth=lockDepth;
        const DriverWindowState state{display,context,*visual};order.clear();
        uint64_t expected=0,actual=0;const unsigned operation=trial%5;
        if(operation==0){expected=nativeAllocate(read<uint64_t>(thread.data()),window);++allocated;failed+=!expected;}
        if(operation==1)expected=nativeGet(window);
        if(operation==2)nativeRelease(trial%7?(uint64_t)record.data():0);
        if(operation==3){expected=nativePosition(window,flags,shape,&rectangles);++positions;}
        if(operation==4){nativeDestroy(window);++destroyed;}
        const auto expectedRecord=record;const auto expectedThread=thread;const auto expectedContexts=contexts;
        const auto expectedTeb=teb;const auto expectedOrder=order;const auto expectedDepth=lockDepth;
        for(const auto& e:order){wholeProducers+=e.kind==13;pixmaps+=e.kind==15;}
        record=beforeRecord;thread=beforeThread;contexts=beforeContexts;teb=beforeTeb;lockDepth=beforeDepth;order.clear();
        if(operation==0)actual=allocateDriverWindow(read<uint64_t>(thread.data()),window,state,services);
        if(operation==1)actual=getDriverWindow(window,state,services);
        if(operation==2)releaseDriverWindow(trial%7?(uint64_t)record.data():0,services);
        if(operation==3)actual=changingDriverWindowPosition(window,flags,shape,rectangles,state,services);
        if(operation==4)destroyDriverWindow(window,state,services);
        check(actual==expected);check(record==expectedRecord);check(thread==expectedThread);
        check(contexts==expectedContexts);check(teb==expectedTeb);check(lockDepth==expectedDepth);check(order==expectedOrder);
        if(bad){std::fprintf(stderr,"input_driver difference trial%u op%u return%llx/%llx record%d thread%d context%d teb%d lock%d order%d\n",
            trial,operation,(unsigned long long)expected,(unsigned long long)actual,record==expectedRecord,thread==expectedThread,
            contexts==expectedContexts,teb==expectedTeb,lockDepth==expectedDepth,order==expectedOrder);return 1;}
    }
    for(unsigned i=0;i<5;++i)check(!std::memcmp(bodies[i].data(),image.memory+names[i].second,sizes[i]));
    // Missing reached providers fail; native early edges require no unrelated
    // service. A null release and null lookup leave the mutex untouched.
    DriverWindowServices absent;
    const DriverWindowState state{1,2,*visual};
    releaseDriverWindow(0,absent);check(getDriverWindow(0,state,absent)==0);
    bool rejected=false;try{allocateDriverWindow(1,2,state,absent);}catch(const std::logic_error&){rejected=true;}check(rejected);
    auto allocationFailure=services;allocationFails=true;allocationFailure.lock={};allocationFailure.saveContext={};
    check(allocateDriverWindow(1,2,state,allocationFailure)==0);
    std::printf("input_driver: %u retained original parents/%llu allocation/%llu failure/%llu position/%llu destruction/%llu whole producers/%llu pixmaps; %llu whole-record+thread+context+TEB+mutex+order checks/%llu differences; platform/lifetime providers controlled\n",
        trials,(unsigned long long)allocated,(unsigned long long)failed,(unsigned long long)positions,(unsigned long long)destroyed,
        (unsigned long long)wholeProducers,(unsigned long long)pixmaps,(unsigned long long)checks,(unsigned long long)bad);
    return bad?1:0;
}catch(const std::exception& e){std::fprintf(stderr,"input_driver:%s\n",e.what());return 2;}
