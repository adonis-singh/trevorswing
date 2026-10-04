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
int nativeErrno;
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
    int32_t deviceFd=-2,fsync=-1,errnoValue=0;
    bool operator==(const Globals&)const=default;
};
Globals globals(){auto s=fdState();auto o=objectState();return {s.freeList,s.pollDescriptors,s.pollUsers,o.currentThread,
    s.capacity,s.active,s.used,o.error,global<uint32_t>(0xb79e8),global<uint32_t>(0xb79f0),s.pollFd,o.objects,mallocCalls,reallocCalls,
    global<int32_t>(0xb777c),global<int32_t>(0xb7778),nativeErrno};}
void globals(Globals v){auto s=fdState();auto o=objectState();s.freeList=v.freeList;s.pollDescriptors=v.descriptors;s.pollUsers=v.users;
    o.currentThread=v.current;s.capacity=v.capacity;s.active=v.active;s.used=v.used;o.error=v.error;
    global<uint32_t>(0xb79e8)=v.typeCount;global<uint32_t>(0xb79f0)=v.typeMax;s.pollFd=v.pollFd;o.objects=v.objects;
    mallocCalls=v.mallocs;reallocCalls=v.reallocs;
    global<int32_t>(0xb777c)=v.deviceFd;global<int32_t>(0xb7778)=v.fsync;nativeErrno=v.errnoValue;}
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
InputSyncState syncState(){return {global<int32_t>(0xb777c),global<int32_t>(0xb7778),global<uint64_t>(0xb8b18),global<uint32_t>(0xb8b10)};}
char* environment(const char* name){
    const bool ntsync=std::string_view(name)=="PROTON_NO_NTSYNC";
    if(!ntsync&&std::string_view(name)!="WINEFSYNC")throw std::runtime_error("sync fixture environment name");
    event(8,{ntsync?0u:1u});
    const std::array<const char*,5> values{nullptr,"0","1","4294967296","-1"};
    return const_cast<char*>(values[(trial/(ntsync?1:5))%values.size()]);
}
int64_t parseSigned(const char* text,char** end,int32_t base){
    if(end||base!=10)throw std::runtime_error("sync fixture parse arguments");
    const auto value=std::strtoll(text,nullptr,base);event(9,{uint64_t(value),uint32_t(base)});
    // Changes between the kernel probe and errno read must remain observable.
    if(trial%11==0)nativeErrno=38;return value;
}
int32_t openDevice(const char* path,int32_t flags,...){
    if(std::string_view(path)!="/dev/ntsync"||flags!=0x80000)throw std::runtime_error("sync fixture device open");
    event(10,{uint32_t(flags)});return trial%7?int32_t(97):int32_t(-1);
}
uint64_t diagnostic(const void* p,uint64_t size,uint64_t count,FILE* file){
    if(size!=1||file!=stderr)throw std::runtime_error("sync fixture fwrite");
    const auto text=std::string_view(static_cast<const char*>(p),count);
    if(text!="ntsync: up and running.\n"&&text!="wineserver: using server-side synchronization.\n")
        throw std::runtime_error("sync fixture diagnostic");
    event(11,{count});return count;
}
int64_t futexProbe(int64_t number,int64_t a1,int64_t a2,int64_t a3,int64_t a4,int64_t a5){
    if(number!=449||a1||a2||a3||a4||a5)throw std::runtime_error("sync fixture futex probe");
    event(12,{uint64_t(number)});const std::array<int,4> errors{1,38,22,0};nativeErrno=errors[trial%4];return -1;
}
int* errorNumber(){event(13);return &nativeErrno;}
int32_t ioctlEvent(int32_t fd,uint32_t request,const void* input){
    if(request!=0x40084e87)throw std::runtime_error("sync fixture ioctl request");
    const auto words=read<std::array<uint32_t,2>>((uint64_t)input);
    event(14,{uint32_t(fd),request,uint64_t(words[0])|(uint64_t(words[1])<<32)});return trial%13?int32_t(101):int32_t(-1);
}
int32_t fsyncAllocate(uint32_t signaled,uint32_t value){
    if(value!=0xdeadbeef)throw std::runtime_error("sync fixture fsync value");
    event(15,{signaled,value});return trial%17?int32_t(109):int32_t(-1);
}
void fsyncFree(uint32_t index){event(16,{index});}
int32_t pollControl(int32_t pollFd,uint32_t operation,int32_t fd,const void* input){
    const auto words=read<std::array<uint32_t,3>>((uint64_t)input);
    if(words[2])throw std::runtime_error("poll fixture packed high-index word");
    event(17,{uint32_t(pollFd),uint64_t(operation)|(uint64_t(uint32_t(fd))<<32),uint64_t(words[0])|(uint64_t(words[1])<<32)});
    if(trial%11==0)fdState().pollDescriptors=pointer(0x1c00);
    const auto object=read<uint64_t>(fdState().pollUsers,uint32_t(words[1])*8);write(object,0xc4,uint32_t(107));
    nativeErrno=trial%2?12:22;return trial%7?0:-1;
}
void reportError(const char* name){
    if(std::string_view(name)!="epoll_ctl")throw std::runtime_error("poll fixture diagnostic");event(18);
    if(trial%13==0)fdState().pollDescriptors=pointer(0x1800);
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
    InputKernelObjectOps ops{(uint64_t)imageBase+0xb3ae0,(uint64_t)imageBase+0xb3fc0,(uint64_t)imageBase+0xb3de0,(uint64_t)imageBase+0xb4140};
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
    // Separate original image keeps the earlier12k providers/inputs unchanged.
    NativeElf syncImage(argv[1]);imageBase=syncImage.memory;
    const std::array<std::pair<unsigned,unsigned>,12> syncRoots{{{0x30d30,0x7e},{0x34940,0x108},{0x34a60,0xec},
        {0x28d40,0x56},{0x3d500,0xd1},{0x3d3d0,0x57},{0x348d0,0x6d},{0x16d6a,0x1f},
        {0x2ba80,0x171},{0x168e2,0x37},{0x2ce50,0x6a},{0x2a4b0,0x2b1}}};
    std::array<std::vector<uint8_t>,syncRoots.size()> syncBodies;
    for(unsigned k=0;k<syncRoots.size();++k)syncBodies[k]={imageBase+syncRoots[k].first,imageBase+syncRoots[k].first+syncRoots[k].second};
    ops={(uint64_t)imageBase+0xb3ae0,(uint64_t)imageBase+0xb3fc0,(uint64_t)imageBase+0xb3de0,(uint64_t)imageBase+0xb4140};
    for(auto p:{ops.eventSync,ops.handleTable,ops.fd,ops.inProcessSync})write(p,8,(uint64_t)imageBase+0xb79c0);
    global<FILE*>(0xb7dc0)=stderr;
    bindLeaf(syncImage,"release_object",(uint64_t)&release);bindLeaf(syncImage,"fsync_alloc_shm",(uint64_t)&fsyncAllocate);
    bindLeaf(syncImage,"fsync_free_shm_idx",(uint64_t)&fsyncFree);syncImage.bind("close",&closeFd);
    syncImage.bind("malloc",&allocate);syncImage.bind("memset",&std::memset);syncImage.bind("getenv",&environment);
    syncImage.bind("__isoc23_strtol",&parseSigned);syncImage.bind("open",&openDevice);syncImage.bind("fwrite",&diagnostic);
    syncImage.bind("syscall",&futexProbe);syncImage.bind("__errno_location",&errorNumber);syncImage.bind("ioctl",&ioctlEvent);
    syncImage.bind("realloc",&reallocate);syncImage.bind("free",&freeMemory);syncImage.bind("epoll_create",&poll);
    syncImage.bind("epoll_ctl",&pollControl);syncImage.bind("perror",&reportError);
    InputSyncServices syncServices{
        [](std::string_view name){return environment(name.data());},[](const char* text,int32_t base){return parseSigned(text,nullptr,base);},
        [](std::string_view name,uint32_t flags){return openDevice(name.data(),int32_t(flags));},
        [](std::string_view text){diagnostic(text.data(),1,text.size(),stderr);},
        []{futexProbe(449,0,0,0,0,0);},[]{return *errorNumber();},
        [](int32_t fd,uint32_t request,const auto& input){return ioctlEvent(fd,request,input.data());},fsyncAllocate,fsyncFree};
    services.inProcessDeviceFd=[&]{auto s=syncState();return inputSyncDevice(s,syncServices);};
    services.inProcessSync=[&](uint32_t type,uint32_t signaled){auto s=syncState();return createInputInProcessSync(type,signaled,ops,s,services,syncServices);};
    auto nativeSupport=reinterpret_cast<int32_t(*)()>(imageBase+0x30d30);
    auto nativeDevice=reinterpret_cast<int32_t(*)()>(imageBase+0x34940);
    auto nativeInproc=reinterpret_cast<uint64_t(*)(uint32_t,uint32_t)>(imageBase+0x34a60);
    auto nativeDestroy=reinterpret_cast<void(*)(uint64_t)>(imageBase+0x348d0);
    nativeSync=reinterpret_cast<uint64_t(*)(uint32_t,uint32_t)>(imageBase+0x28d40);
    uint64_t syncChecks=0,deviceOpens=0,ioctls=0,fsyncCalls=0;
    constexpr unsigned syncTrials=8000;
    for(unsigned n=0;n<syncTrials;++n){
        trial=n+1;for(auto& b:arena)b=uint8_t(rng());const auto head=(uint64_t)imageBase+0xb7920;
        const std::array<int32_t,4> devices{-2,-1,0,97},fsyncValues{-1,0,1,2};
        globals({0,0,0,trial%2?pointer(0xe00):0,0,0,0,uint32_t(rng()),uint32_t(rng()),uint32_t(rng()),-1,{head,head},0,0,
            devices[(trial/5)%4],fsyncValues[(trial/20)%4],int32_t(trial%2?22:38)});
        const auto type=trial%3==0?0:uint32_t(rng()),signaled=uint32_t(rng());
        const auto before=arena;const auto beforeGlobals=globals();order.clear();
        const auto kind=(trial/80)%4;
        auto run=[&](bool native)->uint64_t{
            auto s=syncState();
            if(kind==0)return uint32_t(native?nativeSupport():inputFsyncSupported(syncServices));
            if(kind==1)return uint32_t(native?nativeDevice():inputSyncDevice(s,syncServices));
            if(kind==2)return native?nativeInproc(type,signaled):createInputInProcessSync(type,signaled,ops,s,services,syncServices);
            return native?nativeSync(type,signaled):createInputSync(type,signaled,ops,services);
        };
        const auto expected=run(true);const auto expectedArena=arena;const auto expectedGlobals=globals();const auto expectedOrder=order;
        for(const auto& e:order){deviceOpens+=e.kind==10;ioctls+=e.kind==14;fsyncCalls+=e.kind==15;}
        arena=before;globals(beforeGlobals);order.clear();const auto actual=run(false);syncChecks+=4;
        if(actual!=expected||arena!=expectedArena||globals()!=expectedGlobals||order!=expectedOrder){
            std::fprintf(stderr,"input_sync trial%u kind%u result%d memory%d globals%d order%d\n",trial,kind,
                actual==expected,arena==expectedArena,globals()==expectedGlobals,order==expectedOrder);return 1;}
    }
    uint64_t destroyChecks=0,released=0,closed=0;
    constexpr unsigned lifetimes=2000;
    for(unsigned n=0;n<lifetimes;++n){
        trial=n+1;for(auto& b:arena)b=uint8_t(rng());const auto head=(uint64_t)imageBase+0xb7920;
        globals({0,0,0,trial%2?pointer(0xe00):0,0,0,0,uint32_t(rng()),uint32_t(rng()),uint32_t(rng()),-1,{head,head},0,0,
            trial%2?int32_t(97):int32_t(-2),trial%3?int32_t(0):int32_t(1),22});
        const auto type=uint32_t(rng()),signaled=uint32_t(rng());
        const auto before=arena;const auto beforeGlobals=globals();order.clear();
        auto run=[&](bool native){
            auto s=syncState();const auto object=native?nativeInproc(type,signaled):createInputInProcessSync(type,signaled,ops,s,services,syncServices);
            if(object){
                // Actual constructor supplies the header; retained live link
                // neighbors exercise both reads after the unlink write.
                if(trial%2){write(object,0x50,pointer(0x900));write(object,0x58,pointer(0x940));}
                if(trial%5==0)global<int32_t>(0xb7778)=-1;
                if(native)nativeDestroy(object);else destroyInputInProcessSync(object,ops,s,services,syncServices);
            }
            return object;
        };
        const auto expected=run(true);const auto expectedArena=arena;const auto expectedGlobals=globals();const auto expectedOrder=order;
        released+=expected!=0;for(const auto& e:order)closed+=e.kind==7;
        arena=before;globals(beforeGlobals);order.clear();const auto actual=run(false);destroyChecks+=4;
        if(actual!=expected||arena!=expectedArena||globals()!=expectedGlobals||order!=expectedOrder){
            std::fprintf(stderr,"input_sync lifetime%u result%d memory%d globals%d order%d\n",trial,actual==expected,
                arena==expectedArena,globals()==expectedGlobals,order==expectedOrder);return 1;}
    }
    InputFdEventServices eventServices{
        [](int32_t pollFd,uint32_t operation,int32_t fd,const auto& input){return pollControl(pollFd,operation,fd,input.data());},
        []{return *errorNumber();},[](std::string_view name){reportError(name.data());},[](int32_t fd){closeFd(fd);}};
    auto nativeEvents=reinterpret_cast<void(*)(uint64_t,uint32_t)>(imageBase+0x2ba80);
    nativeAnonymous=reinterpret_cast<uint64_t(*)(uint64_t,int32_t,uint64_t,uint32_t)>(imageBase+0x2ce50);
    uint64_t eventChecks=0,registered=0,controls=0,pollClosed=0;
    constexpr unsigned registrations=4000;
    for(unsigned n=0;n<registrations;++n){
        trial=n+1;for(auto& b:arena)b=uint8_t(rng());const auto head=(uint64_t)imageBase+0xb7920;
        globals({0,pointer(0x1400),pointer(0x1000),trial%2?pointer(0xe00):0,16,0,3,uint32_t(rng()),uint32_t(rng()),uint32_t(rng()),
            trial%3?int32_t(83):int32_t(-1),{head,head},0,0,97,0,22});
        const std::array<uint32_t,6> masks{UINT32_MAX,0,1,0x8001,0xffff8001,0x10001};const auto events=masks[trial%6];
        const auto before=arena;const auto beforeGlobals=globals();order.clear();
        auto run=[&](bool native){
            auto s=fdState();const auto object=native?nativeAnonymous((uint64_t)imageBase+0xaf700,89,pointer(0xe00),0):
                createInputAnonymousFd((uint64_t)imageBase+0xaf700,89,pointer(0xe00),0,ops,s,services);
            if(object){
                const auto descriptor=s.pollDescriptors+uint64_t(read<uint32_t>(object,0xd0))*8;
                write(descriptor,0,trial%5?int32_t(89):int32_t(-1));
                write(descriptor,4,trial%2?uint16_t(events):uint16_t(rng()));
                if(native)nativeEvents(object,events);else setInputFdEvents(object,events,s,eventServices);
            }
            return object;
        };
        // Preserve the independent event mask input on both executions.
        const auto beforeRng=rng;const auto expected=run(true);const auto afterRng=rng;
        const auto expectedArena=arena;const auto expectedGlobals=globals();const auto expectedOrder=order;
        registered+=expected!=0;for(const auto& e:order){controls+=e.kind==17;pollClosed+=e.kind==7&&e.args[0]==83;}
        arena=before;globals(beforeGlobals);order.clear();rng=beforeRng;const auto actual=run(false);rng=afterRng;eventChecks+=4;
        if(actual!=expected||arena!=expectedArena||globals()!=expectedGlobals||order!=expectedOrder){
            std::fprintf(stderr,"input_fd events%u result%d memory%d globals%d order%d\n",trial,actual==expected,
                arena==expectedArena,globals()==expectedGlobals,order==expectedOrder);return 1;}
    }
    InputSyncStorage coldSync;auto coldSyncState=coldSync.state(global<uint64_t>(0xb8b18),global<uint32_t>(0xb8b10));
    syncChecks+=2;if(coldSyncState.deviceFd!=-2||coldSyncState.fsync!=-1)throw std::runtime_error("native cold sync state");
    for(unsigned k=0;k<syncRoots.size();++k){++syncChecks;if(std::memcmp(syncBodies[k].data(),imageBase+syncRoots[k].first,syncRoots[k].second))
        throw std::runtime_error("native sync root modified");}
    std::printf("input_fd:%u intact native roots/%llu created/%llu failed/%llu growth/%llu reuse/%llu epoll failures/%llu inproc calls;%llu whole-arena+poll+object+order checks/0; original object/memory parents retained; device/kernel/heap/release services controlled,no runtime FD seed\n",trials,
        (unsigned long long)created,(unsigned long long)failed,(unsigned long long)growth,(unsigned long long)reuse,
        (unsigned long long)epollFailure,(unsigned long long)inproc,(unsigned long long)checks);
    std::printf("input_sync:%u native support/device/inproc/composed roots;%llu opens/%llu ioctls/%llu fsync calls;%llu whole-arena+globals+order checks/0; prior12000 inputs retained,actual environment/kernel/IO/fsync/storage services required\n",syncTrials,
        (unsigned long long)deviceOpens,(unsigned long long)ioctls,(unsigned long long)fsyncCalls,(unsigned long long)syncChecks);
    std::printf("input_sync_lifetime:%u intact create-to-destroy roots/%llu released/%llu close calls;%llu whole-arena+globals+order checks/0; actual destructor/type assertion retained\n",lifetimes,
        (unsigned long long)released,(unsigned long long)closed,(unsigned long long)destroyChecks);
    std::printf("input_fd_events:%u actual anonymous-FD-to-registration roots/%llu registered/%llu controls/%llu closes;%llu whole-arena+poll+globals+order checks/0; real polling/kernel/error services required\n",registrations,
        (unsigned long long)registered,(unsigned long long)controls,(unsigned long long)pollClosed,(unsigned long long)eventChecks);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"input_fd:%s\n",e.what());return 2;}
