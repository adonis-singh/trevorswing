// Intact original thread-input→queue construction; required object/shared/sync leaves.
#include "hardware_message.h"
#include "native_elf.h"
#include <array>
#include <bit>
#include <cstdio>
#include <random>
namespace {
std::array<uint8_t,8192> arena{};
uint8_t* imageBase;
uint64_t base,thread,desktop,desktopShared,input,queue,sync,sharedInput,sharedQueue;
unsigned mode,desktopCalls,objectCalls,sharedCalls;
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,(void*)(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy((void*)(p+off),&v,sizeof v);}
struct Event {uint32_t kind;std::array<uint64_t,3> args;std::array<uint8_t,8192> arena;int64_t clock;bool operator==(const Event&)const=default;};
std::vector<Event> events;
void record(unsigned k,std::array<uint64_t,3> a){events.push_back({k,a,arena,read<int64_t>((uint64_t)imageBase,0xb8320)});}
void padding(){arena.back()^=uint8_t(mode+1);}
uint64_t allocate(tse::boot::HardwareObjectKind kind){++objectCalls;record(0,{uint32_t(kind)});padding();
    if((kind==tse::boot::HardwareObjectKind::ThreadInput&&mode%11==0)||
       (kind==tse::boot::HardwareObjectKind::MessageQueue&&mode%13==0))return 0;
    const auto p=kind==tse::boot::HardwareObjectKind::ThreadInput?input:queue;
    std::memset((void*)p,0x55,kind==tse::boot::HardwareObjectKind::ThreadInput?0x190:0x108);
    write(p,0,uint64_t(1));return p;
}
uint64_t nativeAllocate(uint64_t ops){
    if(ops==(uint64_t)imageBase+0xb5400)return allocate(tse::boot::HardwareObjectKind::ThreadInput);
    if(ops==(uint64_t)imageBase+0xb54c0)return allocate(tse::boot::HardwareObjectKind::MessageQueue);
    throw std::runtime_error("unexpected native object type");
}
uint64_t shared(uint32_t bytes){++sharedCalls;record(1,{bytes});padding();
    if(mode%17==0)return 0;
    if(bytes==0x140)return sharedInput;if(bytes==0x60)return sharedQueue;
    throw std::runtime_error("unexpected shared allocation");
}
uint64_t getDesktop(uint64_t t,uint32_t access){++desktopCalls;record(2,{t,access});padding();
    if(mode%7==0||(desktopCalls>1&&mode%19==0))return 0;
    write(desktop,0,read<uint64_t>(desktop)+1);return desktop;
}
uint64_t grab(uint64_t p){record(3,{p});padding();write(p,0,read<uint64_t>(p)+1);return p;}
void release(uint64_t p){record(4,{p});padding();write(p,0,read<uint64_t>(p)-1);}
uint64_t createSync(uint32_t type,uint32_t signaled){record(5,{type,signaled});padding();return mode%23?sync:0;}
void hooks(uint64_t d,uint64_t t,uint32_t amount){record(6,{d,t,amount});padding();write(d,0x20,read<uint32_t>(d,0x20)+amount);}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){const uint8_t jump[6]={0xff,0x25,0,0,0,0};
    auto* at=image.memory+image.symbol(name);std::memcpy(at,jump,6);std::memcpy(at+6,&target,8);}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);imageBase=image.memory;
    if(image.symbol("create_thread_input")!=0x44600||image.symbol("create_msg_queue")!=0x44840)
        throw std::runtime_error("native queue constructor changed");
    bindLeaf(image,"alloc_object",(uint64_t)&nativeAllocate);bindLeaf(image,"alloc_shared_object",(uint64_t)&shared);
    bindLeaf(image,"get_thread_desktop",(uint64_t)&getDesktop);bindLeaf(image,"grab_object",(uint64_t)&grab);
    bindLeaf(image,"release_object",(uint64_t)&release);bindLeaf(image,"create_internal_sync",(uint64_t)&createSync);
    bindLeaf(image,"add_desktop_hook_count",(uint64_t)&hooks);
    const std::vector<uint8_t> savedImage(image.memory,image.memory+image.extent);
    const auto originalClock=read<int64_t>((uint64_t)imageBase,0xb8320);
    using NativeInput=uint64_t(*)(uint64_t);using NativeQueue=uint64_t(*)(uint64_t,uint64_t);
    const auto nativeInput=reinterpret_cast<NativeInput>(image.memory+image.symbol("create_thread_input"));
    const auto nativeQueue=reinterpret_cast<NativeQueue>(image.memory+image.symbol("create_msg_queue"));
    tse::boot::HardwareQueueCreationServices services{allocate,shared,getDesktop,grab,release,createSync,hooks};
    auto& time=*reinterpret_cast<int64_t*>(imageBase+0xb8320);
    base=(uint64_t)arena.data();thread=base+0x40;desktop=base+0x200;desktopShared=base+0x400;
    input=base+0x800;queue=base+0xb00;sync=base+0xd00;sharedInput=base+0xe00;sharedQueue=base+0x1000;
    const auto supplied=base+0x1200;
    std::mt19937_64 rng(0x4460044840);uint64_t checks=0,bad=0,positiveInput=0,positiveQueue=0,created=0,borrowed=0,releases=0;
    auto check=[&](bool value){++checks;if(!value)++bad;};
    constexpr unsigned cases=40000;
    for(unsigned trial=0;trial<cases;++trial){
        mode=trial/2;
        if(trial%5==0)for(auto& b:arena)b=rng();
        write(desktop,0x150,desktopShared);write(sharedInput-16,0,uint64_t(rng()&~1ull));
        write(sharedQueue-16,0,uint64_t(rng()&~1ull));write(desktop,0,uint64_t(1));write(supplied,0,uint64_t(1));
        time=std::bit_cast<int64_t>(rng());
        const auto incoming=mode%2?supplied:0;
        const auto before=arena;const auto oldTime=time;events.clear();desktopCalls=objectCalls=sharedCalls=0;
        const auto expected=trial%2?nativeQueue(thread,incoming):nativeInput(thread);
        const auto expectedArena=arena;const auto expectedOrder=events;const auto expectedTime=time;
        const auto expectedCounts=std::array{desktopCalls,objectCalls,sharedCalls};
        if(trial%2){positiveQueue+=expected!=0;borrowed+=incoming!=0;created+=incoming==0;}else positiveInput+=expected!=0;
        releases+=std::count_if(events.begin(),events.end(),[](const Event& e){return e.kind==4;});
        arena=before;time=oldTime;events.clear();desktopCalls=objectCalls=sharedCalls=0;
        const auto actual=trial%2?tse::boot::createHardwareQueue(thread,incoming,time,services):tse::boot::createHardwareThreadInput(thread,services);
        check(actual==expected);check(arena==expectedArena);check(events==expectedOrder);
        check(time==expectedTime&&std::array{desktopCalls,objectCalls,sharedCalls}==expectedCounts);
        if(bad){std::fprintf(stderr,"hardware_creation first difference trial%u mode%u queue%u ptr%d arena%d order%d\n",
            trial,mode,trial%2,actual==expected,arena==expectedArena,events==expectedOrder);
            for(size_t i=0;i<arena.size();++i)if(arena[i]!=expectedArena[i]){std::fprintf(stderr,"arena+%zx native%02x port%02x\n",i,expectedArena[i],arena[i]);if(i>0xc00)break;}
            for(size_t i=0;i<std::max(events.size(),expectedOrder.size());++i)
                std::fprintf(stderr,"event%zu native%u port%u\n",i,i<expectedOrder.size()?expectedOrder[i].kind:99,i<events.size()?events[i].kind:99);
            return 1;}
    }
    time=originalClock;check(std::memcmp(savedImage.data(),image.memory,image.extent)==0);
    std::printf("hardware_creation: %u intact retained input+queue roots/%llu positive-input/%llu positive-queue/%llu own-input/%llu borrowed-input/%llu required releases/%llu whole-arena+order+lifetime checks/%llu differences; actual allocation/shared/sync/desktop providers controlled\n",
        cases,(unsigned long long)positiveInput,(unsigned long long)positiveQueue,(unsigned long long)created,
        (unsigned long long)borrowed,(unsigned long long)releases,(unsigned long long)checks,(unsigned long long)bad);return bad?1:0;
}catch(const std::exception& e){std::fprintf(stderr,"hardware_creation:%s\n",e.what());return 2;}
