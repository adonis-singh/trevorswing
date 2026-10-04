// Intact mouse request→allocator→queue→finder/key/coalescing composition.
#include "hardware_message.h"
#include "native_elf.h"
#include <array>
#include <bit>
#include <cstdio>
#include <random>
namespace {
std::array<uint8_t,32768> arena{};
uint8_t* imageBase;
uint64_t base,desktop,alternate,shared,input,thread,otherThread,queue,otherQueue,queueShared,process,keys,request,reply;
unsigned mode,allocations,failure;
int64_t counterValue;
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,(void*)(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy((void*)(p+off),&v,sizeof v);}
struct Global {
    int64_t monotonic;
    uint64_t current;
    uint32_t error,lastInput,index;
    std::array<uint64_t,2> processes;
    std::array<uint8_t,1536> history;
    bool operator==(const Global&)const=default;
};
Global globals(){Global v{read<int64_t>((uint64_t)imageBase,0xb8320),read<uint64_t>((uint64_t)imageBase,0xb8b18),
    read<uint32_t>((uint64_t)imageBase,0xb8b10),read<uint32_t>((uint64_t)imageBase,0xb8a60),
    read<uint32_t>((uint64_t)imageBase,0xb8458),{}, {}};
    std::memcpy(v.processes.data(),imageBase+0xb7a90,16);std::memcpy(v.history.data(),imageBase+0xb8460,1536);return v;}
void globals(const Global& v){write((uint64_t)imageBase,0xb8320,v.monotonic);write((uint64_t)imageBase,0xb8b18,v.current);
    write((uint64_t)imageBase,0xb8b10,v.error);write((uint64_t)imageBase,0xb8a60,v.lastInput);
    write((uint64_t)imageBase,0xb8458,v.index);std::memcpy(imageBase+0xb7a90,v.processes.data(),16);
    std::memcpy(imageBase+0xb8460,v.history.data(),1536);}
struct Event {
    uint32_t operation;
    std::array<uint64_t,5> args;
    std::array<uint8_t,32768> arena;
    Global state;
    std::array<uint8_t,80> packet{};
    bool operator==(const Event&)const=default;
};
std::vector<Event> events;
uint64_t rawCalls,hookCalls,waits,delivered,denied,rolledBack;
void record(unsigned op,std::array<uint64_t,5> args){events.push_back({op,args,arena,globals(),{}});}
void padding(){arena.back()^=uint8_t(mode+1);}
uint64_t allocate(uint64_t size){record(0,{size});++allocations;padding();
    if(allocations==failure)return 0;
    if(size!=88&&size!=48)throw std::runtime_error("unexpected server allocation");
    return base+0x4000+allocations*128;
}
void freeMemory(uint64_t p){record(1,{p});padding();}
int64_t counter(){record(2,{});padding();return counterValue;}
uint64_t windowThread(uint32_t w){record(3,{w});padding();return w&&mode%9?otherThread:0;}
uint64_t grab(uint64_t p){record(4,{p});padding();return p;}
void release(uint64_t p){record(5,{p});padding();}
uint64_t createQueue(uint64_t t,uint32_t f){record(6,{t,f});write(t,0xc0,queue);padding();return queue;}
uint64_t station(){record(7,{});padding();return mode%19?base+0x50:0;}
uint64_t inputDesktop(uint64_t s){record(8,{s});padding();return mode%23?desktop:0;}
uint32_t setDesktop(uint64_t s,uint64_t d){record(9,{s,d});padding();return mode%13;}
uint32_t fullHandle(uint32_t w){record(10,{w});padding();return w?0x10000|w:0;}
void rawInput(uint64_t d,uint64_t p,void* packet){++rawCalls;record(11,{d,p});
    std::memcpy(events.back().packet.data(),packet,80);padding();
    if(mode%7==0)write(request,0x28,read<uint64_t>(request,0x28)^0x10);
}
uint32_t hook(uint64_t d,uint64_t m,uint32_t id,uint64_t param,uint64_t q){++hookCalls;record(12,{d,m,id,param,q});padding();
    return mode%5==0?1:0;
}
uint32_t cursor(uint64_t d,uint32_t w,uint32_t x,uint32_t y){record(13,{d,w,x,y});
    write(shared,4,x);write(shared,8,y);padding();return mode%2;
}
uint32_t visible(uint32_t w){record(14,{w});padding();return w&&mode%3;}
uint32_t transparent(uint32_t w){record(15,{w});padding();return mode%2;}
uint32_t shallow(uint64_t d,uint32_t x,uint32_t y){record(16,{d,x,y});padding();return mode%11?1:0;}
uint64_t pointThread(uint32_t w,uint32_t x,uint32_t y){record(17,{w,x,y});padding();return w&&mode%4?otherThread:0;}
void store(uint64_t p,uint64_t value,uint32_t status){record(18,{p,value,status});padding();}
void signal(uint64_t p){record(19,{p});padding();}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){const uint8_t jump[6]={0xff,0x25,0,0,0,0};
    auto* at=image.memory+image.symbol(name);std::memcpy(at,jump,6);std::memcpy(at+6,&target,8);}
void list(uint64_t sentinel,const std::vector<uint64_t>& nodes){
    write(sentinel,0,nodes.empty()?sentinel:nodes.front());write(sentinel,8,nodes.empty()?sentinel:nodes.back());
    for(size_t i=0;i<nodes.size();++i){write(nodes[i],0,i+1<nodes.size()?nodes[i+1]:sentinel);write(nodes[i],8,i?nodes[i-1]:sentinel);}
}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);imageBase=image.memory;
    if(image.symbol("req_send_hardware_message")!=0x4b380||image.symbol("alloc_hardware_message")!=0x444f0||
       image.symbol("queue_hardware_message")!=0x45700||image.symbol("find_hardware_message_window")!=0x44cf0)
        throw std::runtime_error("native server chain changed");
    bindLeaf(image,"mem_alloc",(uint64_t)&allocate);image.bind("free",&freeMemory);
    image.bind("memset",static_cast<void*(*)(void*,int,size_t)>(&std::memset));
    bindLeaf(image,"monotonic_counter",(uint64_t)&counter);bindLeaf(image,"get_window_thread",(uint64_t)&windowThread);
    bindLeaf(image,"grab_object",(uint64_t)&grab);bindLeaf(image,"release_object",(uint64_t)&release);
    bindLeaf(image,"create_msg_queue",(uint64_t)&createQueue);bindLeaf(image,"get_visible_winstation",(uint64_t)&station);
    bindLeaf(image,"get_input_desktop",(uint64_t)&inputDesktop);bindLeaf(image,"set_input_desktop",(uint64_t)&setDesktop);
    bindLeaf(image,"get_user_full_handle",(uint64_t)&fullHandle);bindLeaf(image,"queue_rawinput_message",(uint64_t)&rawInput);
    bindLeaf(image,"send_hook_ll_message",(uint64_t)&hook);bindLeaf(image,"update_desktop_cursor_pos",(uint64_t)&cursor);
    bindLeaf(image,"is_window_visible",(uint64_t)&visible);bindLeaf(image,"is_window_transparent",(uint64_t)&transparent);
    bindLeaf(image,"shallow_window_from_point",(uint64_t)&shallow);bindLeaf(image,"window_thread_from_point",(uint64_t)&pointThread);
    bindLeaf(image,"store_message_result",(uint64_t)&store);bindLeaf(image,"signal_sync",(uint64_t)&signal);
    const std::vector<uint8_t> savedImage(image.memory,image.memory+image.extent);const auto savedGlobal=globals();
    using Native=void(*)(const void*,void*);const auto native=reinterpret_cast<Native>(image.memory+image.symbol("req_send_hardware_message"));
    tse::boot::HardwareMessageHeap heap{allocate,freeMemory};
    tse::boot::HardwareWindowServices windows{windowThread,visible,transparent,shallow,pointThread};
    tse::boot::HardwareQueueServices queueServices{counter,cursor,windowThread,release,
        [&](uint64_t d,uint64_t i,uint64_t m,uint32_t& detail,uint64_t& t){return tse::boot::findHardwareMessageWindow(d,i,m,detail,t,windows);},store,freeMemory,signal};
    tse::boot::HardwareMouseServerServices server{createQueue,grab,station,inputDesktop,setDesktop,fullHandle,
        [](uint64_t d,uint64_t p,tse::boot::HardwareRawMousePacket& packet){rawInput(d,p,packet.data());},hook};
    tse::boot::HardwareQueueState queueState{*reinterpret_cast<int64_t*>(imageBase+0xb8320),
        *reinterpret_cast<uint32_t*>(imageBase+0xb8a60),*reinterpret_cast<uint32_t*>(imageBase+0xb8458),
        std::span<uint8_t,1536>(imageBase+0xb8460,1536)};
    tse::boot::HardwareMouseServerState serverState{*reinterpret_cast<uint64_t*>(imageBase+0xb8b18),
        *reinterpret_cast<uint32_t*>(imageBase+0xb8b10),(uint64_t)imageBase+0xb7a90};
    base=(uint64_t)arena.data();desktop=base+0x100;alternate=base+0x300;shared=base+0x600;input=base+0xa00;
    thread=base+0x1000;otherThread=base+0x1200;queue=base+0x1400;otherQueue=base+0x1600;queueShared=base+0x1900;
    process=base+0x1d00;keys=base+0x2400;request=base+0x2a00;reply=base+0x2b00;
    std::mt19937_64 rng(0x4b38045700);uint64_t checks=0,bad=0,allocCount=0,early=0;
    auto check=[&](bool ok){++checks;if(!ok)++bad;};
    constexpr unsigned cases=20000;
    const uint32_t mouseFlags[]={0,1,0x8001,0xc001,0x2,0x4,0x8,0x10,0x20,0x40,0x80,0x100,0x180,
        0x800,0x1000,0x1800,0x1fff,0xffff,0x2000,0x8000,0x4000,0x6001};
    for(unsigned trial=0;trial<cases;++trial){
        mode=trial/std::size(mouseFlags);
        if(trial%5==0)for(auto& b:arena)b=rng();
        queueState.monotonicTime=std::bit_cast<int64_t>(rng());counterValue=std::bit_cast<int64_t>(rng());
        if(trial%7==0){queueState.lastInputTime=rng();queueState.cursorHistoryLatest=rng();for(auto& b:queueState.cursorHistory)b=rng();}
        serverState.currentThread=thread;serverState.error=rng();
        write(thread,0xc0,mode%7?queue:0);write(otherThread,0xc0,otherQueue);
        write(queue,0xe8,input);write(otherQueue,0xe8,input);write(thread,0x88,process);write(otherThread,0x88,process);
        write(input,0x48,mode%17?desktop:alternate);write(input,0x188,keys);write(desktop,0x48,base+0x50);write(alternate,0x48,base+0x50);
        write(desktop,0x150,shared);write(alternate,0x150,shared);write(desktop,0xe0,mode%11?input:0);write(alternate,0xe0,input);
        write(desktop,0x14c,uint32_t(3));write(alternate,0x14c,uint32_t(3));
        write(shared-16,0,uint64_t(rng()&~1ull));write(keys-16,0,uint64_t(rng()&~1ull));
        write(shared,4,mode%3?uint32_t(rng()):0);write(shared,8,mode%3?uint32_t(rng()):0);
        write(keys,4,uint32_t(mode%4));write(keys,8,uint32_t(mode%3));write(keys,0xc,uint32_t(mode%2));
        write(process,0x1b0,uint64_t(0));write(process,0x1b8,uint64_t(0));
        for(auto q:{queue,otherQueue}){write(q,0x100,queueShared);write(q,0xf8,uint32_t(mode%2));write(q,0x50,base+0x3800);list(q+0x80,{});}
        write(queueShared-16,0,uint64_t(rng()&~1ull));write(queueShared,0x18,uint32_t(0));
        list(input+0x58,{});list(desktop+0xb0,{});list(alternate+0xb0,{});
        const auto rawSentinel=(uint64_t)imageBase+0xb7a90;
        std::vector<uint64_t> rawNodes;
        for(unsigned n=0;n<mode%3;++n)rawNodes.push_back(base+0x3000+n*0x240+0x1c0);
        list(rawSentinel,rawNodes);
        write(request,0x10,uint32_t(0));write(request,0xc,uint32_t(mode%4));write(request,0x38,uint32_t(mode%8));
        write(request,0x20,mouseFlags[trial%std::size(mouseFlags)]);write(request,0x24,mode%2?uint32_t(rng()):0);
        write(request,0x1c,uint32_t(mode%4==3?0xffffff88:mode%4));
        if(mode%3==0){write(request,0x14,uint32_t(0));write(request,0x18,uint32_t(0));}
        write(request,0x28,rng());failure=mode%7==0?1+mode%12:100;
        const auto before=arena;const auto beforeGlobal=globals();events.clear();allocations=0;
        native((void*)request,(void*)reply);
        const auto expected=arena;const auto expectedGlobal=globals();const auto expectedOrder=events;const auto expectedAllocations=allocations;
        waits+=read<uint32_t>(reply,8)==1;denied+=expectedGlobal.error==0xc0000022;
        early+=std::none_of(events.begin(),events.end(),[](const auto& e){return e.operation==2;});
        delivered+=read<uint64_t>(input,0x60)!=input+0x58;allocCount+=allocations;
        rolledBack+=std::any_of(events.begin(),events.end(),[](const auto& e){return e.operation==1;});
        arena=before;globals(beforeGlobal);events.clear();allocations=0;
        tse::boot::sendServerMouse(std::span<const uint8_t,68>((uint8_t*)request,68),std::span<uint8_t,28>((uint8_t*)reply,28),
                                  serverState,server,heap,queueState,queueServices);
        check(arena==expected);check(globals()==expectedGlobal);check(events==expectedOrder);check(allocations==expectedAllocations);
        if(bad){
            std::fprintf(stderr,"hardware_server first difference trial%u flags%x mode%u arena%d global%d order%d allocations%u/%u\n",
                trial,mouseFlags[trial%std::size(mouseFlags)],mode,arena==expected,globals()==expectedGlobal,events==expectedOrder,allocations,expectedAllocations);
            for(size_t i=0;i<arena.size();++i)if(arena[i]!=expected[i]){std::fprintf(stderr,"arena+%zx native%02x port%02x\n",i,expected[i],arena[i]);if(i>0x2b00)break;}
            for(size_t i=0;i<std::max(events.size(),expectedOrder.size());++i){
                std::fprintf(stderr,"event%zu native%u port%u\n",i,i<expectedOrder.size()?expectedOrder[i].operation:99,i<events.size()?events[i].operation:99);
                if(i<events.size()&&i<expectedOrder.size()&&events[i].packet!=expectedOrder[i].packet)
                    for(size_t j=0;j<80;++j)if(events[i].packet[j]!=expectedOrder[i].packet[j])
                        std::fprintf(stderr,"packet+%zx native%02x port%02x\n",j,expectedOrder[i].packet[j],events[i].packet[j]);
            }
            return 1;
        }
    }
    globals(savedGlobal);check(std::memcmp(savedImage.data(),image.memory,image.extent)==0);
    std::printf("hardware_server: %u intact mouse request+allocator+queue+finder chains/%llu allocations/%llu delivered/%llu hook-waits/%llu denied/%llu early/%llu freed paths/%llu raw calls/%llu hooks/%llu whole-arena+globals+order checks/%llu differences; external desktop/window/hook/raw/heap services controlled\n",
        cases,(unsigned long long)allocCount,(unsigned long long)delivered,(unsigned long long)waits,(unsigned long long)denied,
        (unsigned long long)early,(unsigned long long)rolledBack,(unsigned long long)rawCalls,(unsigned long long)hookCalls,
        (unsigned long long)checks,(unsigned long long)bad);
    return bad?1:0;
}catch(const std::exception& error){std::fprintf(stderr,"hardware_server: %s\n",error.what());return 2;}
