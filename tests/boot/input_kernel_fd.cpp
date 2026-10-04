// Intact installed sync/handle/FD parents compose the original object allocator.
#include "input_kernel.h"
#include "input_objects.h"
#include "native_elf.h"
#include <bit>
#include <cstdio>
#include <random>

namespace {
using namespace tse::boot;
uint8_t* imageBase;
alignas(16) std::array<uint8_t,0x2000> arena{};
unsigned trial,mallocCalls,reallocCalls;
template<class T>T& global(unsigned off){return *reinterpret_cast<T*>(imageBase+off);}
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,(void*)(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy((void*)(p+off),&v,sizeof v);}
uint64_t pointer(unsigned off){return reinterpret_cast<uint64_t>(arena.data())+off;}
InputFdState fdState(){return {global<uint64_t>(0xb82f0),global<uint32_t>(0xb82f8),global<uint32_t>(0xb82fc),
    global<uint32_t>(0xb8300),global<uint64_t>(0xb8308),global<uint64_t>(0xb8310),global<int32_t>(0xb7704)};}
InputObjectState objectState(){return {global<std::array<uint64_t,2>>(0xb7920),global<uint64_t>(0xb8b18),global<uint32_t>(0xb8b10)};}
struct Globals {
    uint64_t freeList,descriptors,users,current;
    uint32_t capacity,active,used,error,typeCount,typeMax;
    int32_t pollFd;
    std::array<uint64_t,2> objects;
    unsigned mallocs,reallocs;
    bool operator==(const Globals&)const=default;
};
Globals globals(){auto s=fdState();auto o=objectState();return {s.freeList,s.pollDescriptors,s.pollUsers,o.currentThread,
    s.capacity,s.active,s.used,o.error,global<uint32_t>(0xb79e8),global<uint32_t>(0xb79f0),s.pollFd,o.objects,mallocCalls,reallocCalls};}
void globals(Globals v){auto s=fdState();auto o=objectState();s.freeList=v.freeList;s.pollDescriptors=v.descriptors;s.pollUsers=v.users;
    o.currentThread=v.current;s.capacity=v.capacity;s.active=v.active;s.used=v.used;o.error=v.error;
    global<uint32_t>(0xb79e8)=v.typeCount;global<uint32_t>(0xb79f0)=v.typeMax;s.pollFd=v.pollFd;o.objects=v.objects;
    mallocCalls=v.mallocs;reallocCalls=v.reallocs;}
struct Event {unsigned kind;std::array<uint64_t,3> args;decltype(arena) memory;Globals state;bool operator==(const Event&)const=default;};
std::vector<Event> order;
void event(unsigned kind,std::array<uint64_t,3> args={}){order.push_back({kind,args,arena,globals()});}
void* allocate(uint64_t bytes){
    event(0,{bytes});++mallocCalls;
    if((trial%19==0&&mallocCalls==1)||(trial%23==0&&mallocCalls==2))return nullptr;
    const auto off=(mallocCalls-1)*0x400;
    if(off+bytes>0x1000)throw std::runtime_error("FD fixture allocation range");return (void*)pointer(off);
}
void release(uint64_t p){event(1,{p});write(p,0,read<uint32_t>(p)-1u);}
int32_t device(){event(2);return trial%3?int32_t(-1):int32_t(trial%2?0x7eadfeef:73);}
uint64_t inProcessSync(uint32_t type,uint32_t signaled){event(3,{type,signaled});return trial%31?pointer(0xd00):0;}
void* reallocate(void* old,uint64_t bytes){
    event(4,{(uint64_t)old,bytes});++reallocCalls;
    if((trial%29==0&&reallocCalls==1)||(trial%37==0&&reallocCalls==2))return nullptr;
    const auto out=pointer(reallocCalls==1?0x1800:0x1c00);
    if(bytes>0x400)throw std::runtime_error("FD fixture poll allocation range");
    if(old)std::memcpy((void*)out,old,uint64_t(fdState().capacity)*8);
    return (void*)out;
}
void freeMemory(void* p){event(5,{(uint64_t)p});}
int32_t poll(int32_t size){event(6,{uint32_t(size)});return trial%41?int32_t(83):int32_t(-1);}
int32_t closeFd(int32_t fd){event(7,{uint32_t(fd)});return 0;}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){
    const auto site=image.symbol(name);const uint8_t prefix[]{0xff,0x25,0,0,0,0};
    std::memcpy(image.memory+site,prefix,6);std::memcpy(image.memory+site+6,&target,8);
}
}
int main(int argc,char** argv)try{
    if(argc!=2)throw std::runtime_error("installed wineserver path required");
    NativeElf image(argv[1]);imageBase=image.memory;
    const std::array<std::pair<unsigned,unsigned>,7> roots{{{0x28d40,0x56},{0x31aa0,0x7e},{0x2a4b0,0x2b1},
        {0x2ce50,0x6a},{0x16922,5},{0x3d500,0xd1},{0x3d3d0,0x57}}};
    std::array<std::vector<uint8_t>,roots.size()> bodies;
    for(unsigned k=0;k<roots.size();++k)bodies[k]={image.memory+roots[k].first,image.memory+roots[k].first+roots[k].second};
    bindLeaf(image,"release_object",(uint64_t)&release);bindLeaf(image,"get_inproc_device_fd",(uint64_t)&device);
    bindLeaf(image,"create_inproc_internal_sync",(uint64_t)&inProcessSync);
    image.bind("malloc",&allocate);image.bind("memset",&std::memset);image.bind("realloc",&reallocate);
    image.bind("free",&freeMemory);image.bind("close",&closeFd);image.bind("epoll_create",&poll);
    InputObjectServices objects;objects.allocate=[](uint64_t bytes){return (uint64_t)allocate(bytes);};
    const InputKernelObjectOps ops{(uint64_t)imageBase+0xb3ae0,(uint64_t)imageBase+0xb3fc0,(uint64_t)imageBase+0xb3de0};
    // Apply the actual ELF RELATIVE type relocation; all three share no_type.
    for(auto p:{ops.eventSync,ops.handleTable,ops.fd})write(p,8,(uint64_t)imageBase+0xb79c0);
    InputKernelObjectServices services{
        [&](uint64_t p){auto s=objectState();return allocateInputObject(p,s,objects);},
        [&](uint64_t bytes){auto s=objectState();return allocateInputMemory(bytes,s,objects);},release,device,inProcessSync,
        [](uint64_t old,uint64_t bytes){return (uint64_t)reallocate((void*)old,bytes);},
        [](uint64_t p){freeMemory((void*)p);},poll,[](int32_t fd){closeFd(fd);}};
    auto nativeSync=reinterpret_cast<uint64_t(*)(uint32_t,uint32_t)>(image.memory+0x28d40);
    auto nativeTable=reinterpret_cast<uint64_t(*)(uint64_t,int32_t)>(image.memory+0x31aa0);
    auto nativeFd=reinterpret_cast<uint64_t(*)()>(image.memory+0x2a4b0);
    auto nativeAnonymous=reinterpret_cast<uint64_t(*)(uint64_t,int32_t,uint64_t,uint32_t)>(image.memory+0x2ce50);
    std::mt19937_64 rng(0x28d4031aa02ce50);
    uint64_t checks=0,created=0,failed=0,growth=0,reuse=0,epollFailure=0,inproc=0;
    constexpr unsigned trials=12000;
    for(trial=1;trial<=trials;++trial){
        for(auto& b:arena)b=uint8_t(rng());
        const auto mode=trial%4;
        const uint32_t capacity=mode?uint32_t(16):0,used=mode==1?7:capacity;
        const auto head=(uint64_t)imageBase+0xb7920;
        globals({mode==3?pointer(0x1000+3*8):0,capacity?pointer(0x1400):0,capacity?pointer(0x1000):0,
            trial%2?pointer(0xe00):0,capacity,uint32_t(rng()),used,uint32_t(rng()),uint32_t(rng()),uint32_t(rng()),
            int32_t(rng()),{head,head},0,0});
        if(mode==3){write(pointer(0x1000),3*8,trial%2?pointer(0x1000+5*8):0);write(pointer(0x1000),5*8,uint64_t(0));}
        const auto type=uint32_t(rng()),signaled=uint32_t(rng()),options=uint32_t(rng());
        const std::array<int32_t,6> sizes{INT32_MIN,-1,0,31,32,127};const auto initialSize=sizes[trial%6];
        const auto before=arena;const auto beforeGlobals=globals();order.clear();
        const auto kind=(trial/4)%4;
        auto run=[&](bool native){
            auto s=fdState();
            if(kind==0)return native?nativeSync(type,signaled):createInputSync(type,signaled,ops,services);
            if(kind==1)return native?nativeTable(pointer(0xe00),initialSize):allocateInputHandleTable(pointer(0xe00),initialSize,ops,services);
            if(kind==2)return native?nativeFd():allocateInputFd(ops,s,services);
            return native?nativeAnonymous((uint64_t)imageBase+0xaf700,89,pointer(0xe00),options):
                createInputAnonymousFd((uint64_t)imageBase+0xaf700,89,pointer(0xe00),options,ops,s,services);
        };
        const auto expected=run(true);const auto expectedArena=arena;const auto expectedGlobals=globals();const auto expectedOrder=order;
        created+=expected!=0;failed+=expected==0;growth+=expectedGlobals.capacity!=beforeGlobals.capacity;
        reuse+=kind>=2&&mode==3&&expected!=0;
        for(const auto& e:order){epollFailure+=e.kind==6&&trial%41==0;inproc+=e.kind==3;}
        arena=before;globals(beforeGlobals);order.clear();const auto actual=run(false);checks+=4;
        if(actual!=expected||arena!=expectedArena||globals()!=expectedGlobals||order!=expectedOrder){
            std::fprintf(stderr,"input_fd trial%u kind%u mode%u result%d memory%d globals%d order%d\n",trial,kind,mode,
                actual==expected,arena==expectedArena,globals()==expectedGlobals,order==expectedOrder);
            if(arena!=expectedArena)for(unsigned k=0;k<arena.size();++k)if(arena[k]!=expectedArena[k]){
                std::fprintf(stderr,"byte%x expected%02x actual%02x\n",k,expectedArena[k],arena[k]);break;}
            if(order!=expectedOrder)for(unsigned k=0;k<std::min(order.size(),expectedOrder.size());++k)if(order[k]!=expectedOrder[k]){
                const auto& a=order[k];const auto& e=expectedOrder[k];
                std::fprintf(stderr,"event%u kind%u/%u args%d memory%d globals%d\n",k,e.kind,a.kind,e.args==a.args,e.memory==a.memory,e.state==a.state);break;}
            return 1;
        }
    }
    InputFdStorage cold;auto coldState=cold.state();checks+=7;
    if(coldState.freeList||coldState.capacity||coldState.active||coldState.used||coldState.pollDescriptors||coldState.pollUsers||coldState.pollFd!=-1)
        throw std::runtime_error("native cold FD state");
    for(unsigned k=0;k<roots.size();++k){++checks;if(std::memcmp(bodies[k].data(),image.memory+roots[k].first,roots[k].second))
        throw std::runtime_error("native FD/object root modified");}
    std::printf("input_fd:%u intact native roots/%llu created/%llu failed/%llu growth/%llu reuse/%llu epoll failures/%llu inproc calls;%llu whole-arena+poll+object+order checks/0; original object/memory parents retained; device/kernel/heap/release services controlled,no runtime FD seed\n",trials,
        (unsigned long long)created,(unsigned long long)failed,(unsigned long long)growth,(unsigned long long)reuse,
        (unsigned long long)epollFailure,(unsigned long long)inproc,(unsigned long long)checks);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"input_fd:%s\n",e.what());return 2;}
