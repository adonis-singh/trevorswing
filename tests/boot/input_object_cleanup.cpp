// Original release→kernel/name cleanup composed, including real allocator/ref bodies.
#include "input_objects.h"
#include "native_elf.h"
#include <array>
#include <cstdio>
#include <random>

namespace {
using namespace tse::boot;
uint8_t* imageBase;std::array<uint8_t,0x4000> arena;
uint64_t base(){return reinterpret_cast<uint64_t>(imageBase);}
uint64_t at(unsigned off){return reinterpret_cast<uint64_t>(arena.data())+off;}
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
auto& objectList(){return *reinterpret_cast<std::array<uint64_t,2>*>(imageBase+0xb7920);}
uint64_t& current(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8b18);}
uint32_t& error(){return *reinterpret_cast<uint32_t*>(imageBase+0xb8b10);}
uint64_t nextAllocation;bool failAllocation,retainIrp,changeParent;
struct Globals {std::array<uint64_t,2> objects;uint64_t cursor;uint32_t error,count,maximum;bool operator==(const Globals&)const=default;};
Globals globals(){return {objectList(),nextAllocation,error(),read<uint32_t>(base()+0xb79c0,0x28),read<uint32_t>(base()+0xb79c0,0x30)};}
void restore(const Globals& g){objectList()=g.objects;nextAllocation=g.cursor;error()=g.error;write(base()+0xb79c0,0x28,g.count);write(base()+0xb79c0,0x30,g.maximum);}
struct Call {unsigned kind;std::array<uint64_t,3> args;Globals globals;decltype(arena) bytes;bool operator==(const Call&)const=default;};
std::vector<Call> calls;
void event(unsigned kind,std::array<uint64_t,3> args){calls.push_back({kind,args,globals(),arena});}
void* allocate(size_t bytes){
    event(0,{bytes});if(failAllocation)return nullptr;const auto p=nextAllocation;
    nextAllocation=(nextAllocation+bytes+7)&~uint64_t(7);
    if(nextAllocation>at(arena.size()))throw std::runtime_error("cleanup fixture capacity");return reinterpret_cast<void*>(p);
}
void freeMemory(void* p){event(1,{reinterpret_cast<uint64_t>(p)});}
uint64_t kernelList(uint64_t p){event(2,{p});return p==at(0x1000)?read<uint64_t>(at(0x800)):0;}
void unlinkName(uint64_t p,uint64_t name){
    event(3,{p,name});const auto next=read<uint64_t>(name),previous=read<uint64_t>(name,8);
    write(next,8,previous);write(previous,0,read<uint64_t>(name));if(changeParent)write(name,0x18,uint64_t(0));
}
void destroy(uint64_t p){event(4,{p});write(p,0x60,uint32_t(0x37fc280));}
uint64_t(*nativeGrab)(uint64_t);
void queueIrp(uint64_t manager,uint64_t irp,uint64_t completion){event(5,{manager,irp,completion});if(retainIrp)nativeGrab(irp);}
void removeTree(uint64_t root,uint64_t node){event(6,{root,node});write(root,0,read<uint64_t>(root)+1u);}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* address=image.memory+image.symbol(name);std::memcpy(address,jump,6);std::memcpy(address+6,&target,8);
}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);imageBase=image.memory;
    const std::array<std::pair<const char*,size_t>,9> roots{{
        {"free_kernel_objects",0x12e},{"unlink_named_object",0x4e},{"no_kernel_obj_list",3},{"default_unlink_name",0x12},
        {"release_object",0x8e},{"alloc_object",0xd1},{"mem_alloc",0x57},{"grab_object",0x16},{"mark_block_uninitialized",0xd}}};
    std::vector<std::vector<uint8_t>> bodies;for(const auto& [name,size]:roots){auto* p=image.memory+image.symbol(name);bodies.emplace_back(p,p+size);}
    image.bind("malloc",&allocate);image.bind("free",&freeMemory);image.bind("memset",&std::memset);
    bindLeaf(image,"add_irp_to_queue",reinterpret_cast<uint64_t>(&queueIrp));bindLeaf(image,"rb_remove",reinterpret_cast<uint64_t>(&removeTree));
    write(base()+0xb3660,8,base()+0xb79c0);write(base()+0xb3660,0x90,reinterpret_cast<uint64_t>(&kernelList));write(base()+0xb3660,0xa0,reinterpret_cast<uint64_t>(&destroy));
    using One=uint64_t(*)(uint64_t);using Drop=void(*)(uint64_t);
    const auto nativeAllocate=reinterpret_cast<One>(image.memory+image.symbol("alloc_object"));
    nativeGrab=reinterpret_cast<One>(image.memory+image.symbol("grab_object"));
    const auto nativeRelease=reinterpret_cast<Drop>(image.memory+image.symbol("release_object"));
    const auto nativeKernel=reinterpret_cast<Drop>(image.memory+image.symbol("free_kernel_objects"));
    const auto nativeUnlink=reinterpret_cast<Drop>(image.memory+image.symbol("unlink_named_object"));
    InputObjectCleanupServices cleanup;
    InputObjectServices objects{[](auto bytes){return reinterpret_cast<uint64_t>(allocate(bytes));},[](auto p){freeMemory(reinterpret_cast<void*>(p));},
        [&](auto p){freeInputKernelObjects(p,cleanup);},[&](auto p){unlinkInputNamedObject(p,cleanup);},
        [](auto function,auto p){if(function!=reinterpret_cast<uint64_t>(&destroy))throw std::runtime_error("cleanup destructor identity");destroy(p);}};
    cleanup.kernelList=[](auto function,auto p){if(function!=reinterpret_cast<uint64_t>(&kernelList))throw std::runtime_error("kernel getter identity");return kernelList(p);};
    cleanup.unlinkName=[](auto function,auto p,auto name){if(function!=reinterpret_cast<uint64_t>(&unlinkName))throw std::runtime_error("unlink identity");unlinkName(p,name);};
    cleanup.irpOps=base()+0xb3660;
    cleanup.allocateObject=[&](auto ops){InputObjectState state{objectList(),current(),error()};return allocateInputObject(ops,state,objects);};
    cleanup.queueIrp=queueIrp;cleanup.releaseObject=[&](auto p){releaseInputObject(p,objects);};cleanup.removeTree=removeTree;
    cleanup.freeMemory=[](auto p){freeMemory(reinterpret_cast<void*>(p));};
    std::mt19937_64 rng(0x26a103d9e0);uint64_t checks=0,bad=0,records=0,names=0,queued=0,failed=0;
    auto check=[&](bool value){++checks;if(!value)++bad;};
    for(unsigned trial=0;trial<8000;++trial){
        for(unsigned i=0;i<arena.size();i+=8)write(at(i),0,rng());
        current()=trial%11?at(0):0;error()=uint32_t(rng());objectList()={base()+0xb7920,base()+0xb7920};
        write(base()+0xb79c0,0x28,uint32_t(rng()));write(base()+0xb79c0,0x30,uint32_t(rng()));
        const auto ops=at(0x500);write(ops,0,uint64_t(0x170));write(ops,8,base()+0xb79c0);
        write(ops,0x90,reinterpret_cast<uint64_t>(&kernelList));write(ops,0x80,reinterpret_cast<uint64_t>(&unlinkName));write(ops,0xa0,reinterpret_cast<uint64_t>(&destroy));
        nextAllocation=at(0x1000);failAllocation=false;calls.clear();nativeAllocate(ops);
        nextAllocation=at(0x1400);nativeAllocate(ops);write(at(0x1400),0,uint32_t(2));
        const auto head=at(0x900);write(head,0,std::array<uint64_t,2>{head,head});
        const auto count=trial%4;for(unsigned i=0;i<count;++i){
            const auto node=at(0xa00+i*0x80),link=node+0x20;
            write(node,0,at(0x1800));write(node,8,rng());write(node,0x18,uint32_t(0));
            write(link,0,head);write(link,8,read<uint64_t>(head,8));write(read<uint64_t>(head,8),0,link);write(head,8,link);
        }
        write(at(0x800),0,trial%5?head:uint64_t(0));
        const auto name=at(0xc00),nameHead=at(0xc80);write(nameHead,0,std::array<uint64_t,2>{name,name});write(name,0,std::array<uint64_t,2>{nameHead,nameHead});
        write(name,0x18,trial%3?at(0x1400):uint64_t(0));write(at(0x1000),0x20,trial%2?name:uint64_t(0));
        nextAllocation=at(0x2000);failAllocation=trial%7==0;retainIrp=trial%3==0;changeParent=trial%13==0;
        const auto before=arena;const auto beforeGlobals=globals();calls.clear();const auto mode=trial%3;
        if(mode==0)nativeKernel(at(0x1000));else if(mode==1)nativeUnlink(at(0x1000));else nativeRelease(at(0x1000));
        const auto expectedArena=arena;const auto expectedGlobals=globals();const auto expectedCalls=calls;
        arena=before;restore(beforeGlobals);calls.clear();
        if(mode==0)freeInputKernelObjects(at(0x1000),cleanup);else if(mode==1)unlinkInputNamedObject(at(0x1000),cleanup);else releaseInputObject(at(0x1000),objects);
        check(arena==expectedArena);check(globals()==expectedGlobals);check(calls==expectedCalls);
        if(mode!=1&&trial%5)records+=count;if(mode!=0&&trial%2)++names;
        for(const auto& c:calls)if(c.kind==5)++queued;if(failAllocation)++failed;
        if(bad){std::fprintf(stderr,"cleanup mismatch trial%u mode%u\n",trial,mode);return 1;}
    }
    // Actual native no-kernel virtual and default unlink identities need no external answers.
    arena.fill(0);const auto p=at(0x1000),ops=at(0x500);write(p,8,ops);write(ops,0x90,base()+image.symbol("no_kernel_obj_list"));
    calls.clear();nativeKernel(p);check(calls.empty());write(ops,0x90,uint64_t(0x25370));
    auto emptyCleanup=InputObjectCleanupServices{};freeInputKernelObjects(p,emptyCleanup);check(calls.empty());
    const auto name=at(0xc00),head=at(0xc80);write(p,0x20,name);write(name,0,std::array<uint64_t,2>{head,head});write(head,0,std::array<uint64_t,2>{name,name});
    write(ops,0x80,base()+image.symbol("default_unlink_name"));const auto before=arena;calls.clear();nativeUnlink(p);const auto expectedArena=arena;const auto expectedCalls=calls;
    arena=before;write(ops,0x80,uint64_t(0x3d060));calls.clear();emptyCleanup.freeMemory=cleanup.freeMemory;unlinkInputNamedObject(p,emptyCleanup);
    write(ops,0x80,base()+image.symbol("default_unlink_name"));check(arena==expectedArena);check(calls.size()==expectedCalls.size());
    // Compare the declared virtual identity normalization only in this final direct leaf case.
    for(unsigned i=0;i<calls.size();++i){write(reinterpret_cast<uint64_t>(calls[i].bytes.data())+0x500,0x80,base()+image.symbol("default_unlink_name"));check(calls[i]==expectedCalls[i]);}
    for(unsigned i=0;i<roots.size();++i)check(std::memcmp(image.memory+image.symbol(roots[i].first),bodies[i].data(),bodies[i].size())==0);
    std::printf("input_cleanup roots8000 checks%llu mismatches%llu kernelrecords%llu names%llu queued%llu failed%llu\n",
        (unsigned long long)checks,(unsigned long long)bad,(unsigned long long)records,(unsigned long long)names,(unsigned long long)queued,(unsigned long long)failed);return bad?1:0;
}catch(const std::exception& e){std::fprintf(stderr,"input cleanup: %s\n",e.what());return 2;}
