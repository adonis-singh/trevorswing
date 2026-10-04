// Original user-handle producer/lookup/release; actual shared-locator service is required.
#include "input_server.h"
#include "native_elf.h"
#include <cstdio>
#include <random>

namespace {
uint8_t* imageBase;
std::array<uint8_t,0x400> caller{};
std::array<uint64_t,2> locator;
std::vector<uint64_t> serviceOrder;
template<class T>T read(uint64_t p,unsigned offset=0){T v;std::memcpy(&v,(void*)(p+offset),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned offset,T v){std::memcpy((void*)(p+offset),&v,sizeof v);}
std::array<uint64_t,2> sharedLocator(uint64_t shared){
    serviceOrder.push_back(shared);caller.back()^=uint8_t(shared);
    return locator;
}
struct Globals {
    int32_t count;
    uint32_t error;
    uint64_t freeList,current;
    bool operator==(const Globals&)const=default;
};
Globals globals(){const auto p=(uint64_t)imageBase;
    return {read<int32_t>(p,0xb8b80),read<uint32_t>(p,0xb8b10),read<uint64_t>(p,0xb7ce0),read<uint64_t>(p,0xb8b18)};
}
void globals(const Globals& value){const auto p=(uint64_t)imageBase;
    write(p,0xb8b80,value.count);write(p,0xb8b10,value.error);write(p,0xb7ce0,value.freeList);write(p,0xb8b18,value.current);
}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;
    NativeElf image(argv[1]);imageBase=image.memory;
    if(image.symbol("alloc_user_handle")!=0x7eb30||image.symbol("get_user_object")!=0x7ec30||
       image.symbol("get_user_full_handle")!=0x7eca0||image.symbol("free_user_handle")!=0x7ed80||
       image.symbol("server_objects")!=0xb8ba0||image.symbol("nb_handles")!=0xb8b80)
        throw std::runtime_error("installed user-handle source changed");
    const std::array<std::pair<uint64_t,size_t>,4> bodies{{{0x7eb30,0xf3},{0x7ec30,0x66},{0x7eca0,0x44},{0x7ed80,0x9a}}};
    std::array<std::vector<uint8_t>,4> original;
    for(size_t i=0;i<bodies.size();++i)original[i]={image.memory+bodies[i].first,image.memory+bodies[i].first+bodies[i].second};
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};
    auto* leaf=image.memory+image.symbol("get_shared_object_locator");std::memcpy(leaf,jump,6);
    const auto target=(uint64_t)&sharedLocator;std::memcpy(leaf+6,&target,8);
    using Allocate=uint32_t(*)(uint64_t,uint64_t,uint32_t);
    using Object=uint64_t(*)(uint32_t,uint32_t);
    using Full=uint32_t(*)(uint32_t);
    using Free=uint64_t(*)(uint32_t);
    const auto nativeAllocate=reinterpret_cast<Allocate>(image.memory+0x7eb30);
    const auto nativeObject=reinterpret_cast<Object>(image.memory+0x7ec30);
    const auto nativeFull=reinterpret_cast<Full>(image.memory+0x7eca0);
    const auto nativeFree=reinterpret_cast<Free>(image.memory+0x7ed80);
    constexpr auto capacity=tse::boot::InputServerHandles::capacity;
    std::vector<tse::boot::InputUserHandleEntry> entries(capacity);
    auto objects=std::span<uint64_t>(reinterpret_cast<uint64_t*>(image.memory+0xb8ba0),capacity);
    write((uint64_t)imageBase,0xb83b0,(uint64_t)entries.data());
    auto state=[&]{return tse::boot::InputUserHandleState{
        *reinterpret_cast<int32_t*>(image.memory+0xb8b80),*reinterpret_cast<uint64_t*>(image.memory+0xb7ce0),
        entries,objects,read<uint64_t>((uint64_t)imageBase,0xb8b18),*reinterpret_cast<uint32_t*>(image.memory+0xb8b10)};};
    tse::boot::InputUserHandleServices services{sharedLocator};
    std::mt19937_64 rng(0x7eb307ed80);
    uint64_t checks=0,allocations=0,lookups=0,frees=0,failedFrees=0,reuses=0,locators=0,wrapped=0,bad=0;
    auto check=[&](bool condition){++checks;if(!condition)++bad;};
    // Cold bank storage comes from the installed BSS count/table and data freelist.
    tse::boot::InputServerHandles owned;uint32_t ownedError=0x12345678;
    auto ownedState=owned.state((uint64_t)caller.data(),ownedError);
    check(ownedState.count==globals().count&&ownedState.freeList==globals().freeList);
    check(std::equal(ownedState.objects.begin(),ownedState.objects.end(),objects.begin()));
    constexpr uint16_t generations[]={0,1,0x7fff,0x8000,0xfffd,0xfffe,0xffff};
    constexpr unsigned trials=12000;
    for(unsigned trial=0;trial<trials;++trial){
        if(trial%701==0){
            auto g=globals();g.count=0;g.freeList=~uint64_t(0);globals(g);
            std::fill(objects.begin(),objects.end(),0);
            for(auto& row:entries)for(auto& b:row)b=uint8_t(rng());
        }
        for(auto& b:caller)b=uint8_t(rng());
        const auto thread=(uint64_t)caller.data(),process=thread+0x200;
        write(thread,0x88,process);write(thread,0x90,uint32_t(rng()));write(process,0x98,uint32_t(rng()));
        auto g=globals();g.current=trial%11?thread:0;g.error=uint32_t(rng());globals(g);
        auto operation=trial%8;
        if(operation<2){g.current=thread;globals(g);}
        if(operation<2&&g.freeList!=~uint64_t(0)){
            auto& row=entries.at(g.freeList);
            const auto generation=generations[trial%std::size(generations)];
            write((uint64_t)row.data(),0x1a,generation);wrapped+=generation>=0xfffe;
        }
        const auto index=g.count?uint32_t(rng()%uint32_t(g.count)):0;
        const auto row=(uint64_t)entries[index].data();
        uint32_t handle=(uint32_t(read<uint16_t>(row,0x1a))<<16)+index*2+0x20;
        switch(trial%7){
        case 0:handle=uint16_t(handle);break;
        case 1:handle=0xffff0000|uint16_t(handle);break;
        case 2:handle^=0x10000;break;
        case 3:handle|=1;break;
        case 4:handle=uint32_t(rng());break;
        default:break;
        }
        const auto type=operation<2?uint32_t(1+rng()%4):
            uint32_t(read<uint16_t>(row,0x18))|(uint32_t(rng())&0xffff0000);
        const auto object=rng(),shared=trial%3?process:0;
        locator={rng(),rng()};
        const auto beforeEntries=entries;
        const auto beforeObjects=std::vector<uint64_t>(objects.begin(),objects.end());
        const auto beforeCaller=caller;const auto beforeGlobals=globals();serviceOrder.clear();
        uint64_t expected;
        if(operation<2){expected=nativeAllocate(object,shared,type);++allocations;reuses+=beforeGlobals.freeList!=~uint64_t(0);locators+=shared!=0;}
        else if(operation<4){expected=nativeObject(handle,type);++lookups;}
        else if(operation<6){expected=nativeFull(handle);++lookups;}
        else{expected=nativeFree(handle);++frees;failedFrees+=globals().error==0xc0000008;}
        const auto expectedEntries=entries;
        const auto expectedObjects=std::vector<uint64_t>(objects.begin(),objects.end());
        const auto expectedCaller=caller;const auto expectedGlobals=globals();const auto expectedOrder=serviceOrder;
        entries=beforeEntries;std::copy(beforeObjects.begin(),beforeObjects.end(),objects.begin());
        caller=beforeCaller;globals(beforeGlobals);serviceOrder.clear();
        // vector assignment can relocate entries; retain the actual current bank pointer.
        write((uint64_t)imageBase,0xb83b0,(uint64_t)entries.data());
        auto portableState=state();uint64_t actual;
        if(operation<2)actual=tse::boot::allocateInputUserHandle(object,shared,type,portableState,services);
        else if(operation<4)actual=tse::boot::inputUserObject(handle,type,portableState);
        else if(operation<6)actual=tse::boot::fullInputUserHandle(handle,portableState);
        else actual=tse::boot::freeInputUserHandle(handle,portableState);
        check(actual==expected);check(entries==expectedEntries);
        check(std::equal(objects.begin(),objects.end(),expectedObjects.begin()));
        check(caller==expectedCaller);check(globals()==expectedGlobals);check(serviceOrder==expectedOrder);
        if(bad){std::fprintf(stderr,"input_server first difference trial%u operation%u handle%x return%llx/%llx bank%d objects%d caller%d globals%d order%d\n",
            trial,operation,handle,(unsigned long long)expected,(unsigned long long)actual,entries==expectedEntries,
            std::equal(objects.begin(),objects.end(),expectedObjects.begin()),caller==expectedCaller,globals()==expectedGlobals,serviceOrder==expectedOrder);return 1;}
    }
    // Exercise the same original parents against the production-owned cold bank.
    // Each native input mirrors that bank's current count/free-list, not outputs.
    const auto thread=(uint64_t)caller.data(),process=thread+0x200;
    write(thread,0x88,process);write(thread,0x90,uint32_t(0x1234));write(process,0x98,uint32_t(0x5678));
    write((uint64_t)imageBase,0xb83b0,(uint64_t)ownedState.sharedEntries.data());
    std::vector<uint32_t> handles;uint64_t ownedChecks=0;
    for(unsigned trial=0;trial<64;++trial){
        Globals g{ownedState.count,ownedError,ownedState.freeList,thread};globals(g);
        std::copy(ownedState.objects.begin(),ownedState.objects.end(),objects.begin());
        const auto beforeEntries=std::vector<tse::boot::InputUserHandleEntry>(ownedState.sharedEntries.begin(),ownedState.sharedEntries.end());
        const auto beforeCaller=caller;serviceOrder.clear();
        const bool release=trial%4==3;
        const auto shared=trial%3?process:0;const auto object=thread+trial;
        const auto handle=release?handles.back():0;
        locator={rng(),rng()};
        const uint64_t expected=release?nativeFree(handle):nativeAllocate(object,shared,1);
        const auto expectedEntries=std::vector<tse::boot::InputUserHandleEntry>(ownedState.sharedEntries.begin(),ownedState.sharedEntries.end());
        const auto expectedObjects=std::vector<uint64_t>(objects.begin(),objects.end());
        const auto expectedGlobals=globals();const auto expectedCaller=caller;const auto expectedOrder=serviceOrder;
        std::copy(beforeEntries.begin(),beforeEntries.end(),ownedState.sharedEntries.begin());
        caller=beforeCaller;serviceOrder.clear();
        const uint64_t actual=release?tse::boot::freeInputUserHandle(handle,ownedState):
            tse::boot::allocateInputUserHandle(object,shared,1,ownedState,services);
        check(actual==expected);check(std::equal(ownedState.sharedEntries.begin(),ownedState.sharedEntries.end(),expectedEntries.begin()));
        check(std::equal(ownedState.objects.begin(),ownedState.objects.end(),expectedObjects.begin()));
        check(ownedState.count==expectedGlobals.count&&ownedState.freeList==expectedGlobals.freeList&&ownedError==expectedGlobals.error);
        check(caller==expectedCaller);check(serviceOrder==expectedOrder);ownedChecks+=6;
        if(bad){std::fprintf(stderr,"input_server owned bank difference trial%u\n",trial);return 1;}
        if(release)handles.pop_back();else handles.push_back(uint32_t(actual));
    }
    for(size_t i=0;i<bodies.size();++i)check(!std::memcmp(original[i].data(),image.memory+bodies[i].first,bodies[i].second));
    std::printf("input_server: %u retained operations/%llu allocations/%llu reuse/%llu lookup-full/%llu free/%llu invalid/%llu locator/%llu wrap;%llu whole-bank+objects+caller+globals+order checks/%llu differences; live record/shared providers required\n",
        trials,(unsigned long long)allocations,(unsigned long long)reuses,(unsigned long long)lookups,(unsigned long long)frees,
        (unsigned long long)failedFrees,(unsigned long long)locators,(unsigned long long)wrapped,(unsigned long long)checks,(unsigned long long)bad);
    std::printf("input_server: production-owned cold bank64 original allocation/free parents/%llu whole-state+order checks0\n",(unsigned long long)ownedChecks);
    return bad?1:0;
}catch(const std::exception& e){std::fprintf(stderr,"input_server:%s\n",e.what());return 2;}
