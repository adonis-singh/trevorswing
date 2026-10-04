// Original allocator/ref/shared roots intact; compare whole records and service order.
#include "input_objects.h"
#include "native_elf.h"
#include <cstdio>
#include <random>

namespace {
using namespace tse::boot;
uint8_t* imageBase;
std::array<uint8_t,0x1800> arena;
std::array<uint8_t,0x20000> mapped;
uint64_t at(unsigned off){return reinterpret_cast<uint64_t>(arena.data())+off;}
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
uint64_t base(){return reinterpret_cast<uint64_t>(imageBase);}
uint64_t& current(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8b18);}
uint32_t& error(){return *reinterpret_cast<uint32_t*>(imageBase+0xb8b10);}
auto& objectList(){return *reinterpret_cast<std::array<uint64_t,2>*>(imageBase+0xb7920);}
auto& session(){return *reinterpret_cast<std::array<uint64_t,5>*>(imageBase+0xb7840);}
uint64_t& mapping(){return *reinterpret_cast<uint64_t*>(imageBase+0xb83a8);}
// Store the actual values rather than references in callback snapshots.
struct Call {
    unsigned kind;
    std::array<uint64_t,4> args;
    decltype(arena) state;
    std::array<uint64_t,5> globals;
    std::array<uint64_t,2> objects;
    uint32_t error;
    bool operator==(const Call&)const=default;
};
std::vector<Call> calls;
bool allocationFailure,writeFailure,mapFailure;
uint64_t allocation;
uint64_t (*nativeObjectAllocator)(uint64_t);
bool namedMissing,namedExisting,temporaryMissing,fdMissing;
void event(unsigned kind,std::array<uint64_t,4> args={}){calls.push_back({kind,args,arena,session(),objectList(),error()});}
void* allocate(size_t bytes){event(0,{bytes});return allocationFailure?nullptr:reinterpret_cast<void*>(allocation);}
void deallocate(void* p){event(1,{reinterpret_cast<uint64_t>(p)});}
void freeKernel(uint64_t p){event(2,{p});}
void unlinkName(uint64_t p){event(3,{p});}
void destroy(uint64_t p){event(4,{p});write(p,0x48,uint32_t(0x87654321));}
int32_t unixFd(uint64_t p){event(5,{p});return 73;}
int64_t writeZero(int32_t fd,const void* value,size_t bytes,int64_t offset){
    if(bytes!=1||*reinterpret_cast<const uint8_t*>(value)!=0)throw std::runtime_error("original shared backing write");
    event(6,{uint64_t(fd),uint64_t(offset)});return writeFailure?-1:1;
}
int32_t truncate(int32_t fd,int64_t bytes){event(7,{uint64_t(fd),uint64_t(bytes)});return -1;}
void* mapMemory(void* p,size_t bytes,int prot,int flags,int fd,int64_t offset){
    if(p||prot!=3||flags!=1||bytes>mapped.size())throw std::runtime_error("original shared map inputs");
    event(8,{uint64_t(fd),uint64_t(offset),bytes});return mapFailure?MAP_FAILED:mapped.data();
}
void fileError(){event(9);error()=0xc0000001;if(current())write(current(),0x170,error());}
uint64_t named(uint64_t root,uint64_t ops,uint64_t name,uint32_t attributes,uint64_t descriptor){
    if(ops!=base()+0xb4680)throw std::runtime_error("native session mapping type");
    event(10,{root,name,attributes,descriptor});
    error()=namedExisting?0x40000000:0;if(current())write(current(),0x170,error());
    if(namedMissing)return 0;
    if(namedExisting)return at(0x1000);
    return nativeObjectAllocator(at(0x400));
}
int32_t temporary(uint64_t bytes){event(11,{bytes});return temporaryMissing?-1:96;}
uint64_t anonymous(uint64_t ops,int32_t fd,uint64_t user,uint32_t options){
    if(ops!=base()+0xb4620)throw std::runtime_error("native mapping fd ops");
    event(12,{uint64_t(fd),user,options});return fdMissing?0:at(0x900);
}
void caching(uint64_t fd){event(13,{fd});}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* address=image.memory+image.symbol(name);
    std::memcpy(address,jump,6);std::memcpy(address+6,&target,8);
}
InputObjectState objectState(){return {objectList(),current(),error()};}
InputSharedState sharedState(){
    auto* rows=reinterpret_cast<std::array<uint64_t,2>*>(imageBase+0xb7840);
    return {rows[0],rows[1],session()[4],mapping(),0xfff};
}
struct Globals {
    std::array<uint64_t,2> objects;
    std::array<uint64_t,5> session;
    uint64_t current,mapping;
    uint32_t error;
    bool operator==(const Globals&)const=default;
};
Globals globals(){return {objectList(),session(),current(),mapping(),error()};}
void restore(const Globals& g){objectList()=g.objects;session()=g.session;current()=g.current;mapping()=g.mapping;error()=g.error;}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);imageBase=image.memory;
    const std::array<std::pair<const char*,size_t>,11> roots{{
        {"alloc_object",0xd1},{"mem_alloc",0x57},{"grab_object",0x16},{"release_object",0x8e},
        {"alloc_shared_object",0x2aa},{"free_shared_object",0x79},{"get_shared_object_locator",9},
        {"mark_block_uninitialized",0xd},{"mark_block_noaccess",0xd},
        {"create_session_mapping",0x2f},{"create_mapping",0x47d}}};
    std::vector<std::vector<uint8_t>> bodies;
    for(const auto& [name,size]:roots){auto* p=image.memory+image.symbol(name);bodies.emplace_back(p,p+size);}
    image.bind("malloc",&allocate);image.bind("free",&deallocate);image.bind("memset",&std::memset);
    image.bind("pwrite",&writeZero);image.bind("ftruncate",&truncate);image.bind("mmap",&mapMemory);
    bindLeaf(image,"free_kernel_objects",reinterpret_cast<uint64_t>(&freeKernel));
    bindLeaf(image,"unlink_named_object",reinterpret_cast<uint64_t>(&unlinkName));
    bindLeaf(image,"get_unix_fd",reinterpret_cast<uint64_t>(&unixFd));bindLeaf(image,"file_set_error",reinterpret_cast<uint64_t>(&fileError));
    bindLeaf(image,"create_named_object",reinterpret_cast<uint64_t>(&named));
    bindLeaf(image,"create_temp_file",reinterpret_cast<uint64_t>(&temporary));
    bindLeaf(image,"create_anonymous_fd",reinterpret_cast<uint64_t>(&anonymous));
    bindLeaf(image,"allow_fd_caching",reinterpret_cast<uint64_t>(&caching));
    using One=uint64_t(*)(uint64_t);using Drop=void(*)(uint64_t);using Locator=std::array<uint64_t,2>(*)(uint64_t);
    auto nativeAllocate=reinterpret_cast<One>(image.memory+image.symbol("alloc_object"));
    nativeObjectAllocator=nativeAllocate;
    auto nativeMemory=reinterpret_cast<One>(image.memory+image.symbol("mem_alloc"));
    auto nativeGrab=reinterpret_cast<One>(image.memory+image.symbol("grab_object"));
    auto nativeRelease=reinterpret_cast<Drop>(image.memory+image.symbol("release_object"));
    auto nativeShared=reinterpret_cast<One>(image.memory+image.symbol("alloc_shared_object"));
    auto nativeFreeShared=reinterpret_cast<Drop>(image.memory+image.symbol("free_shared_object"));
    auto nativeLocator=reinterpret_cast<Locator>(image.memory+image.symbol("get_shared_object_locator"));
    using Session=uint64_t(*)(uint64_t,uint64_t,uint32_t,uint64_t);
    auto nativeSession=reinterpret_cast<Session>(image.memory+image.symbol("create_session_mapping"));
    InputObjectServices objects{
        [](auto size){return reinterpret_cast<uint64_t>(allocate(size));},
        [](auto p){deallocate(reinterpret_cast<void*>(p));},freeKernel,unlinkName,
        [](auto function,auto p){if(function!=reinterpret_cast<uint64_t>(&destroy))throw std::runtime_error("object destructor identity");destroy(p);}};
    InputSharedServices shared{unixFd,
        [](auto fd,auto offset){const uint8_t zero=0;return writeZero(fd,&zero,1,offset);},
        [](auto fd,auto bytes){return truncate(fd,bytes);},
        [&](auto bytes){auto state=objectState();return allocateInputMemory(bytes,state,objects);},
        [](auto p){deallocate(reinterpret_cast<void*>(p));},
        [](auto fd,auto offset,auto bytes){return reinterpret_cast<uint64_t>(mapMemory(nullptr,bytes,3,1,fd,offset));},fileError};
    InputSessionMappingServices sessionServices{named,temporary,anonymous,caching,
        [&](auto p){releaseInputObject(p,objects);}};
    write(base(),0xb83e0,uint64_t(0xfff));
    std::mt19937_64 rng(0x3d50038520);uint64_t checks=0,bad=0,allocations=0,destructions=0,reuses=0,growth=0,failures=0;
    auto check=[&](bool v){++checks;if(!v)++bad;};
    constexpr unsigned trials=16000;
    for(unsigned trial=0;trial<trials;++trial){
        for(auto& b:arena)b=uint8_t(rng());for(auto& b:mapped)b=uint8_t(rng());
        current()=trial%11?at(0):0;error()=uint32_t(rng());mapping()=at(0x600);
        objectList()={base()+0xb7920,base()+0xb7920};
        session()={base()+0xb7840,base()+0xb7840,base()+0xb7850,base()+0xb7850,trial%17?uint64_t(rng()):UINT64_MAX};
        const auto ops=at(0x400),type=at(0x500),obj=at(0x1000);
        write(ops,0,uint64_t(0x170));write(ops,8,type);write(ops,0xa0,reinterpret_cast<uint64_t>(&destroy));
        write(type,0x28,trial%19?uint32_t(rng()):UINT32_MAX);write(type,0x30,uint32_t(rng()));
        const unsigned mode=trial%5;allocation=mode>=3?at(0x700):obj;allocationFailure=trial%31==0;
        writeFailure=trial%37==0;mapFailure=trial%41==0;
        const uint64_t requested=trial%13?uint64_t(rng()%1024):0;
        // Allocation/ref modes start with a native header, not a fabricated object.
        if(mode==1||mode==2){
            allocationFailure=false;calls.clear();nativeAllocate(ops);calls.clear();
            if(mode==1)write(obj,0,trial%7?uint32_t(rng()%0x7ffffffeu):uint32_t(0x7ffffffe));
            else write(obj,0,trial%3?uint32_t(1):uint32_t(2));
        }
        if(mode>=3){
            auto* payload=mapped.data()+0x30;write(at(0x600),0x48,uint64_t(0x10000));
            write(at(0x600),0x58,at(0x900));
            if(trial%3==0){
                // Reuse a previously released native-size block; preserve arbitrary even clocks.
                const auto block=reinterpret_cast<uint64_t>(mapped.data());
                const auto size=uint64_t(requested<=0x220?0x250:0x800);
                write(block,0,base()+0xb7850);write(block,8,base()+0xb7850);
                write(block,0x10,uint64_t(rng()));write(block,0x18,size);write(block,0x20,rng()&~uint64_t(1));
                session()[2]=block;session()[3]=block;
                if(mode==4){session()[2]=base()+0xb7850;session()[3]=base()+0xb7850;}
            }
            if(mode==4){
                const auto block=reinterpret_cast<uint64_t>(mapped.data());
                write(block,0x18,uint64_t(0x250));write(block,0x20,rng()&~uint64_t(1));write(block,0x28,rng());
            }else if(trial%3==1){
                // Existing region takes the strict used < length-size branch.
                const auto region=at(0x700);session()[0]=region;session()[1]=region;
                write(region,0,base()+0xb7840);write(region,8,base()+0xb7840);
                write(region,0x10,reinterpret_cast<uint64_t>(mapped.data()));write(region,0x18,uint64_t(0x10000));
                write(region,0x20,uint64_t(0x100));write(region,0x28,uint64_t(mapped.size()));
                write(reinterpret_cast<uint64_t>(mapped.data())+0x100,0x20,uint64_t(0));
            }else if(trial%3==2)write(reinterpret_cast<uint64_t>(mapped.data()),0x20,uint64_t(0));
            (void)payload;
        }
        const auto beforeArena=arena;const auto beforeMapped=mapped;const auto before=globals();calls.clear();
        uint64_t expected=0;std::array<uint64_t,2> expectedLocator{};
        if(mode==0)expected=nativeAllocate(ops);
        if(mode==1)expected=nativeGrab(obj);
        if(mode==2)nativeRelease(obj);
        if(mode==3){expected=nativeShared(requested);if(expected)expectedLocator=nativeLocator(expected);}
        if(mode==4)nativeFreeShared(reinterpret_cast<uint64_t>(mapped.data())+0x30);
        const auto expectedArena=arena;const auto expectedMapped=mapped;const auto expectedGlobals=globals();const auto expectedCalls=calls;
        arena=beforeArena;mapped=beforeMapped;restore(before);calls.clear();auto os=objectState();auto ss=sharedState();
        uint64_t actual=0;std::array<uint64_t,2> actualLocator{};
        if(mode==0)actual=allocateInputObject(ops,os,objects);
        if(mode==1)actual=grabInputObject(obj);
        if(mode==2)releaseInputObject(obj,objects);
        if(mode==3){actual=allocateInputShared(requested,ss,shared);if(actual)actualLocator=inputSharedLocator(actual);}
        if(mode==4)freeInputShared(reinterpret_cast<uint64_t>(mapped.data())+0x30,ss);
        check(expected==actual);check(arena==expectedArena);check(mapped==expectedMapped);
        check(globals()==expectedGlobals);check(calls==expectedCalls);check(actualLocator==expectedLocator);
        if(mode==0){if(actual)++allocations;else ++failures;}
        if(mode==2&&read<uint32_t>(obj)==0)++destructions;
        if(mode==3){if(!actual)++failures;for(const auto& c:calls){if(c.kind==8)++growth;}if(actual&&calls.empty())++reuses;}
        if(bad){std::fprintf(stderr,"first mismatch trial%u mode%u checks%llu\n",trial,mode,(unsigned long long)checks);return 1;}
    }
    uint64_t sessions=0,existing=0;
    for(unsigned trial=0;trial<4000;++trial){
        for(auto& b:arena)b=uint8_t(rng());
        current()=trial%11?at(0):0;error()=uint32_t(rng());objectList()={base()+0xb7920,base()+0xb7920};
        const auto ops=at(0x400),type=at(0x500);
        write(ops,0,uint64_t(0xe0));write(ops,8,type);write(ops,0xa0,reinterpret_cast<uint64_t>(&destroy));
        write(type,0x28,uint32_t(rng()));write(type,0x30,uint32_t(rng()));allocation=at(0x1000);
        namedMissing=trial%31==0;namedExisting=trial%17==0;temporaryMissing=trial%13==0;fdMissing=trial%11==0;
        allocationFailure=trial%23==0;
        const auto mask=uint64_t((uint64_t(1)<<(12+trial%5))-1);write(base(),0xb83e0,mask);
        const uint64_t root=rng(),name=rng(),sd=rng();const uint32_t attributes=uint32_t(rng());
        const auto before=arena;const auto beforeGlobals=globals();calls.clear();
        const auto expected=nativeSession(root,name,attributes,sd);
        const auto expectedArena=arena;const auto expectedGlobals=globals();const auto expectedCalls=calls;
        arena=before;restore(beforeGlobals);calls.clear();auto state=objectState();
        const auto actual=createInputSessionMapping(root,name,attributes,sd,mask,base()+0xb4680,base()+0xb4620,state,sessionServices);
        check(expected==actual);check(arena==expectedArena);check(globals()==expectedGlobals);check(calls==expectedCalls);
        if(actual){++sessions;if(namedExisting)++existing;}
        if(bad){std::fprintf(stderr,"session mismatch trial%u\n",trial);return 1;}
    }
    for(unsigned i=0;i<roots.size();++i)check(std::memcmp(image.memory+image.symbol(roots[i].first),bodies[i].data(),bodies[i].size())==0);
    // The production storage supplies only the original cold globals, never headers.
    uint64_t thread=0,map=0;uint32_t err=0;InputObjectStorage storage;auto cold=storage.objects(thread,err);auto coldShared=storage.shared(map,0xfff);
    check(cold.objects[0]==reinterpret_cast<uint64_t>(cold.objects.data())&&cold.objects[1]==cold.objects[0]);
    check(coldShared.blocks[0]==reinterpret_cast<uint64_t>(coldShared.blocks.data())&&coldShared.blocks[1]==coldShared.blocks[0]);
    check(coldShared.freeBlocks[0]==reinterpret_cast<uint64_t>(coldShared.freeBlocks.data())&&coldShared.freeBlocks[1]==coldShared.freeBlocks[0]&&coldShared.nextId==0);
    InputObjectTypes definitions;
    const uint64_t opsAddresses[]={0xb5340,0xb67e0,0xb6ba0,0xb6c60,0xb4680,0xb3ae0,0xb3de0,0xb3fc0,0xb4140,0xb2340,0xb6d20,0xb6ae0};
    for(unsigned i=0;i<12;++i){
        const auto owned=definitions.ops(InputObjectKind(i));const auto installed=base()+opsAddresses[i];
        for(unsigned word=0;word<21;++word)if(word!=1)check(read<uint64_t>(owned,word*8)==read<uint64_t>(installed,word*8));
        const auto expectedType=base()+read<uint64_t>(installed,8),actualType=read<uint64_t>(owned,8);
        check(std::memcmp(reinterpret_cast<void*>(expectedType+8),reinterpret_cast<void*>(actualType+8),48)==0);
        const auto nameBytes=read<uint32_t>(expectedType,8);
        check(nameBytes==0||std::memcmp(reinterpret_cast<void*>(base()+read<uint64_t>(expectedType)),reinterpret_cast<void*>(read<uint64_t>(actualType)),nameBytes)==0);
    }
    for(unsigned i=5;i<10;++i)check(read<uint64_t>(definitions.ops(InputObjectKind(i)),8)==read<uint64_t>(definitions.ops(InputObjectKind::Window),8));
    std::printf("input_objects trials%u sessions%llu existing%llu checks%llu mismatches%llu allocations%llu destructors%llu reuse%llu growth%llu failures%llu\n",trials,
        (unsigned long long)sessions,(unsigned long long)existing,
        (unsigned long long)checks,(unsigned long long)bad,(unsigned long long)allocations,(unsigned long long)destructions,
        (unsigned long long)reuses,(unsigned long long)growth,(unsigned long long)failures);return bad?1:0;
}catch(const std::exception& e){std::fprintf(stderr,"input objects: %s\n",e.what());return 2;}
