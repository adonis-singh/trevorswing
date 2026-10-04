// Intact installed process destruction→handle/ID/object parents; required leaves only.
#include "input_process.h"
#include "native_elf.h"
#include <csetjmp>
#include <cstdio>
#include <random>

namespace {
using namespace tse::boot;
uint8_t* imageBase;
std::array<uint8_t,0x5000> arena;
uint64_t base(){return reinterpret_cast<uint64_t>(imageBase);}
uint64_t at(unsigned off){return reinterpret_cast<uint64_t>(arena.data())+off;}
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
template<class T>T& global(unsigned off){return *reinterpret_cast<T*>(imageBase+off);}
InputProcessIds ids(){return {global<uint32_t>(0xb83f8),global<uint32_t>(0xb83fc),global<uint32_t>(0xb8400),
    global<uint32_t>(0xb8404),global<uint32_t>(0xb8408),global<uint64_t>(0xb8410)};}
uint64_t allocation;
unsigned trial;
int32_t supportResult;
bool mutations;
struct Globals {
    std::array<uint64_t,2> objects;
    uint64_t current,entries,allocation;
    uint32_t error,freeCount,lastFree,nextFree,capacity,used;
    std::array<uint32_t,4> counts;
    int32_t fsync;
    bool operator==(const Globals&)const=default;
};
Globals globals(){auto bank=ids();return {global<std::array<uint64_t,2>>(0xb7920),global<uint64_t>(0xb8b18),bank.entries,allocation,
    global<uint32_t>(0xb8b10),bank.freeCount,bank.lastFree,bank.nextFree,bank.capacity,bank.used,
    {global<uint32_t>(0xb7a68),global<uint32_t>(0xb7a70),global<uint32_t>(0xb79e8),global<uint32_t>(0xb79f0)},global<int32_t>(0xb7778)};}
void restore(const Globals& g){auto bank=ids();global<std::array<uint64_t,2>>(0xb7920)=g.objects;
    global<uint64_t>(0xb8b18)=g.current;bank.entries=g.entries;allocation=g.allocation;global<uint32_t>(0xb8b10)=g.error;
    bank.freeCount=g.freeCount;bank.lastFree=g.lastFree;bank.nextFree=g.nextFree;bank.capacity=g.capacity;bank.used=g.used;
    global<uint32_t>(0xb7a68)=g.counts[0];global<uint32_t>(0xb7a70)=g.counts[1];
    global<uint32_t>(0xb79e8)=g.counts[2];global<uint32_t>(0xb79f0)=g.counts[3];global<int32_t>(0xb7778)=g.fsync;}
struct Call {unsigned kind;std::array<uint64_t,3> args;Globals state;decltype(arena) bytes;bool operator==(const Call&)const=default;};
std::vector<Call> calls;
void event(unsigned kind,std::array<uint64_t,3> args={}){calls.push_back({kind,args,globals(),arena});}
void* allocate(size_t bytes){event(0,{bytes});const auto p=allocation;allocation=(allocation+bytes+7)&~uint64_t(7);
    if(allocation>at(arena.size()))throw std::runtime_error("process fixture capacity");return reinterpret_cast<void*>(p);}
void freeMemory(void* p){event(1,{reinterpret_cast<uint64_t>(p)});}
void childDestroy(uint64_t p){event(2,{p});write(p,0x60,uint32_t(0x3f5d0));
    // A prior destructor may change the later process payload fields. Preserve
    // native rereads rather than caching the release/free tuple at entry.
    if(mutations&&p==at(0x2000)){write(at(0x1000),0x150,uint32_t(0));write(at(0x1000),0x1a0,at(0x4680));}}
void signal(uint64_t sync){event(3,{sync});if(mutations)write(at(0x1000),0x158,at(0x2600));}
int32_t support(){event(4);if(mutations)write(at(0x1000),0x190,at(0x46a0));return supportResult;}
void cleanupFsync(uint32_t id){event(5,{id});if(mutations)write(at(0x1000),0xf8,at(0x46c0));}
std::jmp_buf faultJump;
uint32_t faultLine;
void assertion(const char*,const char*,unsigned line,const char*){faultLine=line;std::longjmp(faultJump,1);}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* p=image.memory+image.symbol(name);std::memcpy(p,jump,6);std::memcpy(p+6,&target,8);
}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);imageBase=image.memory;
    const std::array<std::pair<const char*,size_t>,12> roots{{
        {"process_get_kernel_obj_list",8},{"process_destroy",0x19d},{"process_destroy.cold",0x7c},
        {"close_process_handles",0x21},{"free_ptid",0x5b},{"release_object",0x8e},
        {"free_kernel_objects",0x12e},{"unlink_named_object",0x4e},{"no_kernel_obj_list",3},
        {"alloc_object",0xd1},{"mem_alloc",0x57},{"grab_object",0x16}}};
    if(image.symbol("process_destroy")!=0x3f5d0||image.symbol("process_get_kernel_obj_list")!=0x3e870||
       read<uint64_t>(base(),0xb5340)!=0x2c8)throw std::runtime_error("installed process source changed");
    std::vector<std::vector<uint8_t>> bodies;for(const auto& [name,size]:roots){auto* p=image.memory+image.symbol(name);bodies.emplace_back(p,p+size);}
    image.bind("malloc",&allocate);image.bind("free",&freeMemory);image.bind("memset",&std::memset);image.bind("__assert_fail",&assertion);
    bindLeaf(image,"signal_sync",reinterpret_cast<uint64_t>(&signal));
    bindLeaf(image,"fsync_check_support",reinterpret_cast<uint64_t>(&support));
    bindLeaf(image,"fsync_cleanup_process_shm_indices",reinterpret_cast<uint64_t>(&cleanupFsync));
    using One=uint64_t(*)(uint64_t);using Drop=void(*)(uint64_t);using Id=void(*)(uint32_t);
    const auto nativeAllocate=reinterpret_cast<One>(image.memory+image.symbol("alloc_object"));
    const auto nativeRelease=reinterpret_cast<Drop>(image.memory+image.symbol("release_object"));
    const auto nativeDestroy=reinterpret_cast<Drop>(image.memory+image.symbol("process_destroy"));
    const auto nativeClose=reinterpret_cast<Drop>(image.memory+image.symbol("close_process_handles"));
    const auto nativeFreeId=reinterpret_cast<Id>(image.memory+image.symbol("free_ptid"));
    const auto nativeGetter=reinterpret_cast<One>(image.memory+image.symbol("process_get_kernel_obj_list"));
    write(base()+0xb5340,8,base()+0xb7a40);write(base()+0xb5340,0x90,base()+0x3e870);write(base()+0xb5340,0xa0,base()+0x3f5d0);
    InputObjectCleanupServices objectCleanup;
    InputObjectServices objects{[](auto bytes){return reinterpret_cast<uint64_t>(allocate(bytes));},[](auto p){freeMemory(reinterpret_cast<void*>(p));},
        [&](auto p){freeInputKernelObjects(p,objectCleanup);},[&](auto p){unlinkInputNamedObject(p,objectCleanup);}, {}};
    InputProcessLifetimeServices services{objects,signal,cleanupFsync,support};
    objects.destroy=[&](auto function,auto p){
        if(function==base()+0x3f5d0){auto bank=ids();destroyInputProcess(p,base()+0xb5340,bank,global<int32_t>(0xb7778),services);}
        else if(function==reinterpret_cast<uint64_t>(&childDestroy))childDestroy(p);
        else throw std::runtime_error("process fixture destructor identity");};
    objectCleanup.kernelList=[&](auto function,auto p){
        if(function==base()+image.symbol("no_kernel_obj_list"))return uint64_t(0);
        if(function!=base()+0x3e870)throw std::runtime_error("process fixture kernel getter identity");return inputProcessKernelObjectList(p);};
    std::mt19937_64 rng(0x3f5d03e870);uint64_t checks=0,bad=0,destructions=0,signals=0,queries=0,cleanups=0;
    auto check=[&](bool value){++checks;if(!value)++bad;};
    constexpr unsigned trials=8000;
    for(trial=0;trial<trials;++trial){
        for(unsigned off=0;off<arena.size();off+=8)write(at(off),0,rng());
        const auto head=base()+0xb7920;
        restore({{head,head},trial%3?at(0x400):0,at(0x3800),at(0x1000),uint32_t(rng()),
            trial%17?uint32_t(rng()):UINT32_MAX,trial%3?uint32_t(8+trial%32):0,uint32_t(rng()),32,32,
            {uint32_t(rng()),uint32_t(rng()),uint32_t(rng()),uint32_t(rng())},int32_t(trial%3)-1});
        mutations=false;calls.clear();nativeAllocate(base()+0xb5340);
        const auto childOps=at(0x800);write(childOps,0,uint64_t(0x80));write(childOps,8,base()+0xb79c0);
        write(childOps,0x90,base()+image.symbol("no_kernel_obj_list"));write(childOps,0xa0,reinterpret_cast<uint64_t>(&childDestroy));
        for(unsigned child=0;child<8;++child){allocation=at(0x2000+child*0x100);nativeAllocate(childOps);write(at(0x2000+child*0x100),0,uint32_t(3));}
        const auto p=at(0x1000);
        write(p,0x68,std::array<uint64_t,2>{p+0x68,p+0x68});write(p,0x118,std::array<uint64_t,2>{p+0x118,p+0x118});write(p,0xa8,uint64_t(0));
        write(p,0x1d0,std::array<uint64_t,2>{p+0x1d0,p+0x1d0});
        const auto processList=at(0x600);write(processList,0,std::array<uint64_t,2>{p+0x1c0,p+0x1c0});write(p,0x1c0,std::array<uint64_t,2>{processList,processList});
        const auto jobList=at(0x680);write(jobList,0,std::array<uint64_t,2>{p+0x108,p+0x108});write(p,0x108,std::array<uint64_t,2>{jobList,jobList});
        const std::array<unsigned,8> fields{0x88,0x100,0x148,0x90,0x160,0x170,0x48,0x158};
        for(unsigned k=0;k<fields.size();++k)write(p,fields[k],trial%unsigned(k+2)?at(0x2000+k*0x100):0);
        // The sync payload contains an actual mandatory signal target. Several
        // refs stay alive; a subset runs the full canonical last-owner path.
        write(at(0x2700),0x48,at(0x4700));
        for(unsigned k=0;k<8;++k)write(at(0x2000+k*0x100),0,uint32_t(trial%4&&trial%5?3:1));
        if(trial%11==0){write(p,0x160,at(0x2200));write(at(0x2200),0,uint32_t(4));}
        write(p,0x150,trial%5?uint32_t(rng()):0);write(p,0x98,trial%7?uint32_t(32+(trial%32)*4+(trial%4)):0);
        write(p,0x1a0,trial%2?at(0x4600):0);write(p,0x190,trial%3?at(0x4620):0);write(p,0xf8,trial%5?at(0x4640):0);
        mutations=trial%13==0;supportResult=trial%2?1:0;
        if(mutations)write(at(0x2600),0,uint32_t(5));
        const auto before=arena;const auto beforeGlobals=globals();calls.clear();
        const auto mode=trial%4;const auto id=uint32_t(32+(trial%32)*4+(trial%4));
        check(nativeGetter(p)==inputProcessKernelObjectList(p));
        if(mode==0)nativeRelease(p);else if(mode==1)nativeDestroy(p);else if(mode==2)nativeClose(p);else nativeFreeId(id);
        const auto expectedArena=arena;const auto expectedGlobals=globals();const auto expectedCalls=calls;
        for(const auto& c:calls){signals+=c.kind==3;queries+=c.kind==4;cleanups+=c.kind==5;}destructions+=mode<2;
        arena=before;restore(beforeGlobals);calls.clear();auto bank=ids();
        if(mode==0)releaseInputObject(p,objects);else if(mode==1)destroyInputProcess(p,base()+0xb5340,bank,global<int32_t>(0xb7778),services);
        else if(mode==2)closeInputProcessHandles(p,objects);else freeInputProcessId(id,bank);
        check(arena==expectedArena);check(globals()==expectedGlobals);check(calls==expectedCalls);
        if(bad){std::fprintf(stderr,"process mismatch trial%u mode%u arena%d globals%d order%d\n",trial,mode,arena==expectedArena,globals()==expectedGlobals,calls==expectedCalls);
            if(arena!=expectedArena)for(unsigned off=0;off<arena.size();++off)if(arena[off]!=expectedArena[off]){std::fprintf(stderr," byte%x expected%02x actual%02x\n",off,expectedArena[off],arena[off]);break;}
            if(calls!=expectedCalls)for(unsigned k=0;k<std::min(calls.size(),expectedCalls.size());++k)if(calls[k]!=expectedCalls[k]){std::fprintf(stderr," event%u kind%u/%u args%d state%d bytes%d\n",k,expectedCalls[k].kind,calls[k].kind,calls[k].args==expectedCalls[k].args,calls[k].state==expectedCalls[k].state,calls[k].bytes==expectedCalls[k].bytes);break;}return 1;}
    }
    // Original cold assertions remain intact. Four separate invalid inputs must
    // stop before any provider or state write, with the same whole-state result.
    mutations=false;const auto p=at(0x1000);
    for(unsigned fault=0;fault<4;++fault){
        write(p,8,base()+0xb5340);write(p,0x68,p+0x68);write(p,0x118,p+0x118);write(p,0xa8,uint64_t(0));
        const std::array<unsigned,4> offsets{8,0x68,0x118,0xa8};write(p,offsets[fault],uint64_t(1));
        const auto before=arena;const auto beforeGlobals=globals();calls.clear();faultLine=0;
        if(setjmp(faultJump)==0)nativeDestroy(p);
        check(faultLine==std::array<uint32_t,4>{0x322,0x325,0x326,0x328}[fault]);check(arena==before&&globals()==beforeGlobals&&calls.empty());
        bool rejected=false;try{auto bank=ids();destroyInputProcess(p,base()+0xb5340,bank,global<int32_t>(0xb7778),services);}catch(const std::logic_error&){rejected=true;}
        check(rejected);check(arena==before&&globals()==beforeGlobals&&calls.empty());
    }
    for(unsigned k=0;k<roots.size();++k)check(std::memcmp(image.memory+image.symbol(roots[k].first),bodies[k].data(),bodies[k].size())==0);
    std::printf("input_process roots%u checks%llu mismatches%llu destructions%llu signals%llu supportqueries%llu fsynccleanups%llu;12 original parents intact\n",trials,
        (unsigned long long)checks,(unsigned long long)bad,(unsigned long long)destructions,(unsigned long long)signals,(unsigned long long)queries,(unsigned long long)cleanups);
    return bad?1:0;
}catch(const std::exception& e){std::fprintf(stderr,"input process: %s\n",e.what());return 2;}
