// Original server queue parent, update_key_state, find/merge helpers retained.
#include "hardware_message.h"
#include "native_elf.h"
#include <array>
#include <bit>
#include <cstdio>
#include <random>
namespace {
std::array<uint8_t,16384> arena{};
uint8_t* imageBase;
uint64_t base,desktop,shared,inputs[2],threads[2],queues[2],queueShared[2],processes[2],keys[2],message,payload,result;
unsigned mode;uint64_t targetThread;uint32_t targetWindow;
int64_t counterValue;
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,(void*)(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy((void*)(p+off),&v,sizeof v);}
struct Global {
    int64_t monotonic;
    uint32_t lastInput,index;
    std::array<uint8_t,1536> history;
    bool operator==(const Global&)const=default;
};
Global global(){Global v{read<int64_t>((uint64_t)imageBase,0xb8320),read<uint32_t>((uint64_t)imageBase,0xb8a60),
    read<uint32_t>((uint64_t)imageBase,0xb8458),{}};std::memcpy(v.history.data(),imageBase+0xb8460,1536);return v;}
void global(const Global& v){write((uint64_t)imageBase,0xb8320,v.monotonic);write((uint64_t)imageBase,0xb8a60,v.lastInput);
    write((uint64_t)imageBase,0xb8458,v.index);std::memcpy(imageBase+0xb8460,v.history.data(),1536);}
struct Event {
    uint32_t operation;
    std::array<uint64_t,5> args;
    std::array<uint8_t,16384> arena;
    Global globals;
    bool operator==(const Event&)const=default;
};
std::vector<Event> events;
uint64_t signals,releases,stores,locks,threadKeys,cursorCalls,finderCalls;
void record(unsigned op,std::array<uint64_t,5> args){events.push_back({op,args,arena,global()});}
void padding(){arena.back()^=uint8_t(1+mode);}
int64_t counter(){record(0,{});padding();return counterValue;}
uint32_t cursor(uint64_t d,uint32_t w,uint32_t x,uint32_t y){
    ++cursorCalls;record(1,{d,w,x,y});
    write(shared,4,x+uint32_t(mode%3));write(shared,8,y-uint32_t(mode%5));
    if(mode%7==0)write(message,0x20,read<uint64_t>(message,0x20)^0x10);
    return mode%4;
}
uint64_t windowThread(uint32_t w){record(2,{w});padding();return mode%5?threads[mode%2]:0;}
uint64_t nativeWindowThread(uint32_t w){record(2,{w});padding();return w&&mode%5?threads[(mode+w)%2]:0;}
uint32_t visible(uint32_t w){record(10,{w});padding();return w&&mode%3;}
uint32_t transparent(uint32_t w){record(11,{w});padding();return mode%2;}
uint32_t shallowWindow(uint64_t d,uint32_t x,uint32_t y){record(12,{d,x,y});padding();return mode%7?1+mode%3:0;}
uint64_t threadFromPoint(uint32_t w,uint32_t x,uint32_t y){record(13,{w,x,y});padding();return w&&mode%4?threads[(mode+w)%2]:0;}
void releaseObject(uint64_t p){++releases;record(3,{p});padding();}
uint32_t findWindow(uint64_t d,uint64_t input,uint64_t m,uint32_t* detail,uint64_t* t){
    ++finderCalls;record(4,{d,input,m});*detail=0xfeed0000|mode;*t=targetThread;
    if(mode%11==0)write(message,0x38,read<uint32_t>(message,0x38)+1);
    return targetWindow;
}
void store(uint64_t p,uint64_t value,uint32_t status){++stores;record(7,{p,value,status});
    write(p,0x30,status);padding();}
void releaseMemory(uint64_t p){record(8,{p});padding();}
void signal(uint64_t p){++signals;record(9,{p});padding();}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){const uint8_t jump[6]={0xff,0x25,0,0,0,0};
    auto* at=image.memory+image.symbol(name);std::memcpy(at,jump,6);std::memcpy(at+6,&target,8);}
void list(uint64_t sentinel,const std::vector<uint64_t>& nodes){
    write(sentinel,0,nodes.empty()?sentinel:nodes.front());write(sentinel,8,nodes.empty()?sentinel:nodes.back());
    for(size_t i=0;i<nodes.size();++i){write(nodes[i],0,i+1<nodes.size()?nodes[i+1]:sentinel);
        write(nodes[i],8,i?nodes[i-1]:sentinel);}
}
}
int main(int argc,char** argv)try{
    if(argc<2||argc>3)return 2;const bool composed=argc==3&&std::string_view(argv[2])=="--window";
    if(argc==3&&!composed)return 2;NativeElf image(argv[1]);imageBase=image.memory;
    if(image.symbol("queue_hardware_message")!=0x45700||image.symbol("update_key_state")!=0x451c0||
       image.symbol("find_mouse_message")!=0x44240||image.symbol("merge_unique_message")!=0x442c0)
        throw std::runtime_error("native queue sources changed");
    bindLeaf(image,"monotonic_counter",(uint64_t)&counter);
    bindLeaf(image,"update_desktop_cursor_pos",(uint64_t)&cursor);
    bindLeaf(image,"get_window_thread",composed?(uint64_t)&nativeWindowThread:(uint64_t)&windowThread);
    bindLeaf(image,"release_object",(uint64_t)&releaseObject);
    if(!composed)bindLeaf(image,"find_hardware_message_window",(uint64_t)&findWindow);
    else{
        bindLeaf(image,"is_window_visible",(uint64_t)&visible);
        bindLeaf(image,"is_window_transparent",(uint64_t)&transparent);
        bindLeaf(image,"shallow_window_from_point",(uint64_t)&shallowWindow);
        bindLeaf(image,"window_thread_from_point",(uint64_t)&threadFromPoint);
    }
    bindLeaf(image,"store_message_result",(uint64_t)&store);
    bindLeaf(image,"signal_sync",(uint64_t)&signal);image.bind("free",&releaseMemory);
    const std::vector<uint8_t> savedImage(image.memory,image.memory+image.extent);
    const auto savedGlobals=global();
    using Native=void(*)(uint64_t,uint64_t,uint32_t);
    const auto native=reinterpret_cast<Native>(image.memory+image.symbol("queue_hardware_message"));
    using NativeFind=uint32_t(*)(uint64_t,uint64_t,uint64_t,uint32_t*,uint64_t*);
    const auto nativeFind=reinterpret_cast<NativeFind>(image.memory+image.symbol("find_hardware_message_window"));
    tse::boot::HardwareWindowServices windows{nativeWindowThread,visible,transparent,shallowWindow,threadFromPoint};
    tse::boot::HardwareQueueServices services{counter,cursor,windowThread,releaseObject,
        [](uint64_t d,uint64_t i,uint64_t m,uint32_t& detail,uint64_t& t){return findWindow(d,i,m,&detail,&t);},
        store,releaseMemory,signal};
    if(composed){
        services.windowThread=nativeWindowThread;
        services.findWindow=[&](uint64_t d,uint64_t i,uint64_t m,uint32_t& detail,uint64_t& t){
            return tse::boot::findHardwareMessageWindow(d,i,m,detail,t,windows);};
    }
    tse::boot::HardwareQueueState state{*reinterpret_cast<int64_t*>(imageBase+0xb8320),
        *reinterpret_cast<uint32_t*>(imageBase+0xb8a60),*reinterpret_cast<uint32_t*>(imageBase+0xb8458),
        std::span<uint8_t,1536>(imageBase+0xb8460,1536)};
    base=(uint64_t)arena.data();desktop=base+0x100;shared=base+0x400;
    inputs[0]=base+0x800;inputs[1]=base+0xa00;
    threads[0]=base+0x1000;threads[1]=base+0x1200;queues[0]=base+0x1400;queues[1]=base+0x1600;
    queueShared[0]=base+0x1900;queueShared[1]=base+0x1b00;
    processes[0]=base+0x1d00;processes[1]=base+0x2000;keys[0]=base+0x2400;keys[1]=base+0x2600;
    message=base+0x2a00;payload=base+0x2b00;result=base+0x2c00;
    std::mt19937_64 rng(0x45700444f0);uint64_t checks=0,bad=0,hotkeys=0,merged=0,queued=0;
    auto check=[&](bool ok){++checks;if(!ok)++bad;};
    constexpr unsigned cases=100000;
    constexpr uint32_t ids[]={0x200,0xa0,0x201,0x202,0x204,0x205,0x207,0x208,0x20a,0x20b,0x20c,
        0x100,0x101,0x104,0x105,0x106,0x109,0xfe,0xff,0x245,0x246,0x247,0x248,0x249,0x24a,
        0x80001000,0x80001fff,0x80001ff0,0x80001ff1,0x300};
    for(unsigned trial=0;trial<cases;++trial){
        mode=trial/std::size(ids);const auto id=ids[trial%std::size(ids)];
        if(trial%5==0)for(auto& b:arena)b=rng();
        counterValue=std::bit_cast<int64_t>(rng());state.monotonicTime=std::bit_cast<int64_t>(rng());
        if(trial%7==0){state.lastInputTime=rng();state.cursorHistoryLatest=rng();for(auto& b:state.cursorHistory)b=rng();}
        write(desktop,0x150,shared);write(shared-16,0,uint64_t(rng()&~1ull));
        write(shared,0x128,rng());write(desktop,0xe0,mode%13?inputs[mode%2]:0);
        for(unsigned i=0;i<2;++i){
            write(threads[i],0xc0,queues[i]);write(threads[i],0x88,processes[i]);
            write(queues[i],0xe8,mode%17?inputs[i]:0);write(queues[i],0x100,queueShared[i]);
            if(composed)write(queues[i],0xe8,inputs[i]);
            write(queues[i],0x50,base+0x3800+i*32);write(queues[i],0xf8,uint32_t(mode%2));
            write(queueShared[i]-16,0,uint64_t(rng()&~1ull));write(queueShared[i],0x18,uint32_t(mode%3?0:0xc0000000));
            write(inputs[i],0x188,keys[i]);
            write(keys[i]-16,0,uint64_t(rng()&~1ull));
            if(composed){write(keys[i],4,uint32_t(mode%4));write(keys[i],8,uint32_t(mode%3));write(keys[i],0xc,uint32_t(mode%2));}
            write(processes[i],0x1b0,mode%3?base+0x2300:0);write(processes[i],0x1b8,mode%4?base+0x2340:0);
            write(base+0x2300,4,uint32_t((mode%5)*0x10));write(base+0x2340,4,uint32_t((mode%5)*0x10));
            std::vector<uint64_t> nodes;
            for(unsigned n=0;n<mode%5;++n){const auto node=base+0x3000+(i*5+n)*96;
                nodes.push_back(node);write(node,0x10,uint32_t(7));write(node,0x14,uint32_t(mode%4));
                write(node,0x18,mode%2?id:ids[(trial+n+1)%std::size(ids)]);
                write(node,0x50,mode%7?0:result);write(node,0x40,base+0x3500+(i*5+n)*32);
                write(node,0x20,uint64_t(mode%3?0x00780001:0x7fff0001));
                write(node,0x28,uint64_t(mode%2));write(node,0x30,read<uint32_t>(shared,4));write(node,0x34,read<uint32_t>(shared,8));
            }
            list(inputs[i]+0x58,nodes);list(queues[i]+0x80,{});
        }
        const uint32_t requested=mode%4;targetWindow=mode%7?requested:0;
        targetThread=mode%6?threads[mode%2]:0;
        if(!targetThread||!read<uint64_t>(queues[mode%2],0xe8))targetWindow=0;
        write(message,0x10,uint32_t(mode%5?7:6));write(message,0x14,requested);write(message,0x18,id);
        write(message,0x40,payload);write(message,0x50,mode%3?result:0);
        write(message,0x20,id==0x20a?uint64_t(0x780000):uint64_t(mode%2?0x41:0xa0));
        write(message,0x28,uint64_t(mode%2));
        const auto hotkey=base+0x2800;
        if(mode%5==0){
            list(desktop+0xb0,{hotkey});write(hotkey,0x10,queues[mode%2]);write(hotkey,0x18,requested);
            write(hotkey,0x1c,uint32_t(rng()));write(hotkey,0x20,uint32_t(read<uint64_t>(message,0x20)));
            uint32_t mods=read<uint8_t>(shared,0x32)>>7;
            if(read<uint8_t>(shared,0x31)&0x80)mods|=2;
            if(read<uint8_t>(shared,0x30)&0x80)mods|=4;
            if((read<uint8_t>(shared,0x7b)|read<uint8_t>(shared,0x7c))&0x80)mods|=8;
            write(hotkey,0x24,mods);
        }else list(desktop+0xb0,{});
        if(composed){
            const auto initial=arena;const auto initialGlobal=global();
            uint32_t expectedDetail=0xcafe0102;uint64_t expectedThread=UINT64_MAX;
            const auto input=mode%13?inputs[mode%2]:0;
            events.clear();const auto expectedWindow=nativeFind(desktop,input,message,&expectedDetail,&expectedThread);
            const auto expectedArena=arena;const auto expectedOrder=events;
            arena=initial;global(initialGlobal);events.clear();
            uint32_t actualDetail=0xcafe0102;uint64_t actualThread=UINT64_MAX;
            const auto actualWindow=tse::boot::findHardwareMessageWindow(desktop,input,message,actualDetail,actualThread,windows);
            check(expectedWindow==actualWindow&&expectedDetail==actualDetail&&expectedThread==actualThread);
            check(arena==expectedArena);check(events==expectedOrder);
            if(bad){std::fprintf(stderr,"hardware_queue finder first difference trial%u id%x\n",trial,id);return 1;}
            arena=initial;global(initialGlobal);
        }
        const auto before=arena;const auto beforeGlobal=global();events.clear();
        native(desktop,message,mode%4);
        const auto expected=arena;const auto expectedGlobal=global();const auto expectedEvents=events;
        for(unsigned i=0;i<2;++i){
            const uint32_t lockDelta=read<uint32_t>(keys[i],0x134)-read<uint32_t>((uint64_t)before.data()+keys[i]-base,0x134);
            const auto sequenceDelta=read<uint64_t>(keys[i]-16)-read<uint64_t>((uint64_t)before.data()+keys[i]-base-16);
            locks+=lockDelta;threadKeys+=sequenceDelta/2-lockDelta;
        }
        hotkeys+=read<uint32_t>(message,0x18)==0x312;
        queued+=read<uint64_t>(inputs[0],0x60)==message||read<uint64_t>(inputs[1],0x60)==message;
        merged+=events.size()&&events.back().operation==3&&std::any_of(events.begin(),events.end(),[](const Event& e){return e.operation==8;});
        arena=before;global(beforeGlobal);events.clear();
        tse::boot::queueHardwareMessage(desktop,message,mode%4,state,services);
        check(arena==expected);check(global()==expectedGlobal);check(events==expectedEvents);
        if(bad){
            std::fprintf(stderr,"hardware_queue first difference trial%u id%x mode%u arena%d globals%d events%d counts%zu/%zu\n",
                trial,id,mode,arena==expected,global()==expectedGlobal,events==expectedEvents,events.size(),expectedEvents.size());
            for(size_t i=0;i<arena.size();++i)if(arena[i]!=expected[i]){
                std::fprintf(stderr,"arena+%zx native%02x port%02x\n",i,expected[i],arena[i]);if(i>0x2000)break;}
            for(size_t i=0;i<std::max(events.size(),expectedEvents.size());++i)
                std::fprintf(stderr,"event%zu native%u port%u\n",i,i<expectedEvents.size()?expectedEvents[i].operation:99,i<events.size()?events[i].operation:99);
            return 1;
        }
    }
    global(savedGlobals);check(std::memcmp(savedImage.data(),image.memory,image.extent)==0);
    std::printf("hardware_queue%s: %u intact retained parents/%llu hotkeys/%llu queued/%llu disposed-with-target/%llu signals/%llu object-releases/%llu results/%llu key-locks/%llu thread-key updates/%llu cursor/%llu find/%llu whole-arena+globals+order checks/%llu differences; required services controlled\n",
        composed?"+window":"",cases,(unsigned long long)hotkeys,(unsigned long long)queued,(unsigned long long)merged,
        (unsigned long long)signals,(unsigned long long)releases,(unsigned long long)stores,(unsigned long long)locks,
        (unsigned long long)threadKeys,(unsigned long long)cursorCalls,(unsigned long long)finderCalls,
        (unsigned long long)checks,(unsigned long long)bad);
    return bad?1:0;
}catch(const std::exception& error){std::fprintf(stderr,"hardware_queue: %s\n",error.what());return 2;}
