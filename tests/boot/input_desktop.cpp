// Intact installed handle/Desktop roots; declared name/security/storage services only.
#include "input_desktop.h"
#include "native_elf.h"
#include <csetjmp>
#include <cstdio>
#include <random>

namespace {
using namespace tse::boot;
uint8_t* imageBase;
std::array<uint8_t,0x9000> arena;
uint64_t at(unsigned off){return reinterpret_cast<uint64_t>(arena.data())+off;}
template<class T>T read(uint64_t p,uint64_t off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,uint64_t off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
uint64_t base(){return reinterpret_cast<uint64_t>(imageBase);}
uint64_t& current(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8b18);}
uint32_t& error(){return *reinterpret_cast<uint32_t*>(imageBase+0xb8b10);}
uint64_t& globalTable(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8380);}
int64_t& time(){return *reinterpret_cast<int64_t*>(imageBase+0xb8328);}
InputDesktopState state(){return {{*reinterpret_cast<std::array<uint64_t,2>*>(imageBase+0xb7920),current(),error()},globalTable(),time()};}
struct Event {
    unsigned kind;std::array<uint64_t,5> args;std::vector<uint8_t> text;
    decltype(arena) memory;uint64_t current,table;uint32_t error;
    bool operator==(const Event&)const=default;
};
std::vector<Event> events;
bool missingName,existingName,missingShared,missingRealloc,deniedAccess,missingToken,mutate;
std::jmp_buf assertionJump;
uint32_t assertionLine;
void event(unsigned kind,std::array<uint64_t,5> args={},const InputUnicodeString* name=nullptr){
    std::vector<uint8_t> bytes;if(name){
        if(name->bytes>64)throw std::runtime_error("Desktop fixture name range");
        const auto p=reinterpret_cast<const uint8_t*>(name->data);bytes={p,p+name->bytes};
    }
    events.push_back({kind,args,std::move(bytes),arena,current(),globalTable(),error()});
}
void setError(uint32_t value){error()=value;if(current())write(current(),0x170,value);}
uint64_t token(uint64_t thread){event(0,{thread});return missingToken?0:at(0x2800);}
uint32_t mapAccess(uint64_t object,uint32_t access){event(1,{object,access});return access;}
int32_t checkAccess(uint64_t objectToken,uint64_t object,uint32_t* access){
    event(2,{objectToken,object,*access});
    if(deniedAccess){setError(0xc0000022);return 0;}
    if(mutate)*access=(*access&0xf3ffffff)^1u;return 1;
}
void* reallocate(void* old,size_t bytes){
    event(3,{reinterpret_cast<uint64_t>(old),bytes});if(missingRealloc)return nullptr;
    if(bytes>0x1000)throw std::runtime_error("Desktop fixture realloc size");
    std::memmove(reinterpret_cast<void*>(at(0x4000)),old,0x80);
    // Actual realloc retains prior bytes; newly acquired bytes are explicit fixture input.
    std::memset(reinterpret_cast<void*>(at(0x4080)),0x6b,bytes-0x80);return reinterpret_cast<void*>(at(0x4000));
}
uint64_t named(uint64_t root,uint64_t ops,const InputUnicodeString* name,uint32_t attributes,uint64_t descriptor){
    event(4,{root,ops,attributes,descriptor},name);
    if(missingName){setError(0xc0000017);return 0;}
    setError(existingName?0x40000000:0);
    if(mutate)write(at(0x6800),0x10,uint32_t(read<uint32_t>(at(0x6800),0x10)^2));
    return at(0x1400);
}
uint64_t shared(uint64_t bytes){
    event(5,{bytes});if(missingShared)return 0;
    if(bytes!=0x130)throw std::runtime_error("Desktop fixture shared size");
    std::memset(reinterpret_cast<void*>(at(0x5030)),0x55,bytes);return at(0x5030);
}
void hooks(uint64_t desktop,uint64_t thread,int32_t delta){
    event(6,{desktop,thread,uint64_t(int64_t(delta))});
    if(mutate)write(read<uint64_t>(thread,0x88),0xf0,uint8_t(read<uint8_t>(read<uint64_t>(thread,0x88),0xf0)^1));
}
void timeout(uint64_t value){event(7,{value});}
void rawInput(uint64_t process,int32_t enabled){event(8,{process,uint64_t(int64_t(enabled))});}
[[noreturn]] void failAssert(const char*,const char*,unsigned line,const char*){
    assertionLine=line;event(9,{line});std::longjmp(assertionJump,1);
}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* address=image.memory+image.symbol(name);
    std::memcpy(address,jump,6);std::memcpy(address+6,&target,8);
}
size_t functionSize(const NativeElf& image,const char* target){
    const auto h=image.read<Elf64_Ehdr>(0);
    for(unsigned i=0;i<h.e_shnum;++i){
        const auto table=image.read<Elf64_Shdr>(h.e_shoff+i*sizeof(Elf64_Shdr));
        if(table.sh_type!=SHT_SYMTAB)continue;
        const auto strings=image.read<Elf64_Shdr>(h.e_shoff+table.sh_link*sizeof(Elf64_Shdr));
        for(size_t off=0;off<table.sh_size;off+=sizeof(Elf64_Sym)){
            const auto symbol=image.read<Elf64_Sym>(table.sh_offset+off);
            if(image.name(strings,symbol.st_name)==target)return symbol.st_size;
        }
    }
    throw std::runtime_error("Desktop root size missing");
}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);imageBase=image.memory;
    const char* rootNames[]={"get_handle.isra.0","get_handle_obj","alloc_entry","alloc_handle_entry",
        "alloc_handle_entry.cold","alloc_handle","get_desktop_obj","get_thread_desktop","add_desktop_thread",
        "set_thread_default_desktop","set_process_default_desktop","set_input_desktop","req_create_desktop",
        "req_create_desktop.cold","grab_object","release_object"};
    std::vector<std::vector<uint8_t>> bodies;
    for(auto name:rootNames){const auto p=image.memory+image.symbol(name);const auto bytes=functionSize(image,name);
        if(!bytes)throw std::runtime_error("Desktop empty root");bodies.emplace_back(p,p+bytes);}
    const std::pair<const char*,uint64_t> leaves[]={
        {"thread_get_impersonation_token",reinterpret_cast<uint64_t>(&token)},
        {"check_object_access",reinterpret_cast<uint64_t>(&checkAccess)},
        {"create_named_object",reinterpret_cast<uint64_t>(&named)},
        {"alloc_shared_object",reinterpret_cast<uint64_t>(&shared)},
        {"add_desktop_hook_count",reinterpret_cast<uint64_t>(&hooks)},
        {"remove_timeout_user",reinterpret_cast<uint64_t>(&timeout)},
        {"set_rawinput_process",reinterpret_cast<uint64_t>(&rawInput)}};
    for(auto [name,target]:leaves)bindLeaf(image,name,target);
    image.bind("realloc",&reallocate);image.bind("__assert_fail",&failAssert);
    const InputDesktopOps ops{base()+image.symbol("desktop_ops"),base()+image.symbol("winstation_ops")};
    for(auto objectOps:{ops.desktop,ops.winstation}){
        write(objectOps,8,at(0x7400));write(objectOps,0x50,reinterpret_cast<uint64_t>(&mapAccess));
    }
    InputObjectServices objectServices;
    InputDesktopServices services;
    services.impersonationToken=token;
    services.mapAccess=[](auto callback,auto object,auto access){
        if(callback!=reinterpret_cast<uint64_t>(&mapAccess))throw std::runtime_error("Desktop wrong mapAccess identity");
        return mapAccess(object,access);};
    services.checkAccess=[](auto token,auto object,auto& access){return checkAccess(token,object,&access);};
    services.reallocate=[](auto old,auto bytes){return reinterpret_cast<uint64_t>(reallocate(reinterpret_cast<void*>(old),bytes));};
    services.namedObject=[](auto root,auto ops,const auto& name,auto attributes,auto descriptor){return named(root,ops,&name,attributes,descriptor);};
    services.allocateShared=shared;
    services.releaseObject=[&](auto object){releaseInputObject(object,objectServices);};
    services.removeTimeout=timeout;services.hookCount=hooks;services.rawInputProcess=rawInput;
    services.assertion=[](auto line){failAssert(nullptr,nullptr,line,nullptr);};
    using Handle=uint64_t(*)(uint64_t,uint32_t);
    using Object=uint64_t(*)(uint64_t,uint32_t,uint32_t,uint64_t);
    using Alloc=uint32_t(*)(uint64_t,uint64_t,uint32_t,uint32_t);
    using Attach=void(*)(uint64_t,uint64_t,uint32_t);
    using Set=uint32_t(*)(uint64_t,uint64_t);
    using Request=void(*)(uint64_t,uint64_t);
    auto handle=reinterpret_cast<Handle>(image.memory+image.symbol("get_handle.isra.0"));
    auto object=reinterpret_cast<Object>(image.memory+image.symbol("get_handle_obj"));
    auto entry=reinterpret_cast<Alloc>(image.memory+image.symbol("alloc_handle_entry"));
    auto allocate=reinterpret_cast<Alloc>(image.memory+image.symbol("alloc_handle"));
    auto threadDesktop=reinterpret_cast<Handle>(image.memory+image.symbol("get_thread_desktop"));
    auto attachThread=reinterpret_cast<Attach>(image.memory+image.symbol("set_thread_default_desktop"));
    auto attachProcess=reinterpret_cast<Attach>(image.memory+image.symbol("set_process_default_desktop"));
    auto set=reinterpret_cast<Set>(image.memory+image.symbol("set_input_desktop"));
    auto create=reinterpret_cast<Request>(image.memory+image.symbol("req_create_desktop"));
    std::mt19937_64 rng(0x31630888c0);uint64_t checks=0,bad=0,positive=0,allocations=0,attachments=0,composed=0,assertions=0;
    auto check=[&](bool value){++checks;if(!value)++bad;};
    for(unsigned trial=0;trial<20000;++trial){
        for(auto& b:arena)b=uint8_t(rng());current()=at(0);error()=uint32_t(rng());time()=int64_t(rng());
        const auto process=at(0x500),table=at(0x900),global=at(0xa00),entries=at(0x3000);
        const auto station=at(0x1000),desktop=at(0x1400),prior=at(0x1800),request=at(0x6800),reply=at(0x6840);
        const std::array<uint64_t,3> threads{at(0),at(0x2000),at(0x2400)};
        const auto mode=trial%10;
        for(auto p:{process,station,desktop,prior,at(0x2800)}){
            write(p,0,uint32_t(20));write(p,4,uint32_t(rng()));write(p,8,ops.desktop);
        }
        write(station,8,ops.winstation);write(at(0x7400),0x2c,uint32_t(rng()));write(at(0x7400),0x34,uint32_t(rng()));
        write(process,0x88,trial%29?table:uint64_t(0));write(process,0x170,trial%11?at(0x2800):uint64_t(0));
        write(process,0x168,uint32_t(trial%17?4:0));write(process,0x16c,uint32_t(trial%7?0:12));
        write(process,0xf0,uint8_t(trial%2));
        write(process,0x68,std::array<uint64_t,2>{threads[0]+0x68,threads[2]+0x68});
        for(unsigned i=0;i<threads.size();++i){const auto t=threads[i];
            write(t,0,uint32_t(20));write(t,8,ops.desktop);write(t,0x88,process);
            write(t,0x68,std::array<uint64_t,2>{i==2?process+0x68:threads[i+1]+0x68,i?threads[i-1]+0x68:process+0x68});
            write(t,0x240,uint32_t((trial+i)%3?0:8));write(t,0x268,trial%13?at(0x2800):uint64_t(0));
        }
        if(mode==9){write(process,0x16c,uint32_t(0));for(auto t:threads)write(t,0x240,uint32_t(0));}
        write(station,0x48,uint8_t(trial%3?1:0));write(station,0x60,std::array<uint64_t,2>{station+0x60,station+0x60});
        write(station,0x70,trial%4?uint64_t(0):prior);write(station,0xa0,rng());
        for(auto p:{desktop,prior}){
            write(p,0x48,station);write(p,0x68,std::array<uint64_t,2>{p+0x68,p+0x68});
            write(p,0xd0,trial%5?at(0x7f00):uint64_t(0));write(p,0x150,p==desktop?at(0x5030):at(0x5430));
        }
        // Retain one real intrusive member when testing old/new input selection.
        if(mode==7&&trial%4==0){write(prior,0x68,std::array<uint64_t,2>{threads[2]+0x78,threads[2]+0x78});
            write(threads[2],0x78,std::array<uint64_t,2>{prior+0x68,prior+0x68});}
        for(auto p:{table,global}){write(p,0x50,uint32_t(8));write(p,0x54,int32_t(7));write(p,0x58,uint32_t(trial%9));
            write(p,0x60,p==table?entries:entries+0x100);}
        for(unsigned i=0;i<16;++i){write(entries+i*16,0,i%3==0?station:i%3==1?desktop:prior);
            write(entries+i*16,8,uint32_t(i==0?8:trial%7?0xffffffff:0));}
        if(mode==2||mode==3){if(trial%4==0)write(entries+(trial%8)*16,0,uint64_t(0));
            if(trial%23==0){write(table,0x50,uint32_t(0xffffff));write(table,0x54,int32_t(-1));write(table,0x58,uint32_t(0xffffff));}}
        globalTable()=trial%19?global:uint64_t(0);
        uint32_t selectedHandle=uint32_t(4*(trial%12));
        if(trial%4==0)selectedHandle^=0x544a4def;
        if(mode==1){const uint32_t pseudo[]={0xfffffffa,0xfffffffb,0xfffffffc,0xfffffffd,0xfffffffe,0xffffffff,0x7fffffff};
            if(trial%3)selectedHandle=pseudo[(trial/10)%7];}
        const auto requiredOps=trial%5==0?ops.winstation:trial%5==1?uint64_t(0):ops.desktop;
        uint32_t access=mode==2||mode==3?uint32_t(rng()&0xf3ffffff):uint32_t(trial%3?2:0);
        if(mode==2&&trial%41==0)access|=0xc000000;
        const uint32_t attributes=uint32_t(rng());
        write(at(0),0x1b8,at(0x6900));write(at(0),0x17c,uint32_t(trial%37?16:1));
        std::memcpy(reinterpret_cast<void*>(at(0x6900)),u"Desktop",16);
        write(request,0xc,trial%3?uint32_t(rng()&0x3fffffff):uint32_t(rng()|0xc0000000));
        write(request,0x10,uint32_t(trial%31?0x1fffff:0));write(request,0x14,attributes);
        write(at(0x5030)-0x10,0,rng()&~uint64_t(1));write(at(0x5430),0,uint32_t(rng()));
        missingName=trial%43==0;existingName=trial%4==0;missingShared=trial%47==0;missingRealloc=trial%7==0;
        deniedAccess=trial%11==0;missingToken=trial%13==0;mutate=trial%3==0;
        if((mode==8||mode==9)&&trial%53==0)write(at(0x5030)-0x10,0,rng()|1);
        const auto before=arena;const auto beforeCurrent=current(),beforeTable=globalTable();const auto beforeError=error();
        const auto beforeTime=time();events.clear();assertionLine=0;uint64_t expected=0;
        if(!setjmp(assertionJump)){
            if(mode==0)expected=handle(trial%7?table:0,selectedHandle);
            if(mode==1)expected=object(process,selectedHandle,access,requiredOps);
            if(mode==2)expected=entry(process,desktop,access,attributes);
            if(mode==3)expected=allocate(process,desktop,access,attributes);
            if(mode==4)expected=threadDesktop(threads[0],access);
            if(mode==5)attachThread(threads[0],desktop,12);
            if(mode==6)attachProcess(process,desktop,12);
            if(mode==7)expected=set(station,trial%13?desktop:0);
            if(mode==8||mode==9)create(request,reply);
            if(mode==9&&read<uint32_t>(reply,8)){
                attachProcess(process,desktop,read<uint32_t>(reply,8));
                expected=threadDesktop(threads[1],2);
            }
        }
        const auto expectedLine=assertionLine;const auto expectedArena=arena;const auto expectedError=error();
        const auto expectedCurrent=current(),expectedTable=globalTable();const auto expectedTime=time();const auto expectedEvents=events;
        arena=before;current()=beforeCurrent;globalTable()=beforeTable;error()=beforeError;time()=beforeTime;
        events.clear();assertionLine=0;uint64_t actual=0;auto s=state();
        if(!setjmp(assertionJump)){
            if(mode==0)actual=inputKernelHandle(trial%7?table:0,selectedHandle,s);
            if(mode==1)actual=inputKernelObject(process,selectedHandle,access,requiredOps,s,services);
            if(mode==2)actual=allocateInputHandleEntry(process,desktop,access,attributes,s,services);
            if(mode==3)actual=allocateInputHandle(process,desktop,access,attributes,s,services);
            if(mode==4)actual=inputThreadDesktop(threads[0],access,ops,s,services);
            if(mode==5)setInputThreadDefaultDesktop(threads[0],desktop,12,services);
            if(mode==6)setInputProcessDefaultDesktop(process,desktop,12,services);
            if(mode==7)actual=setInputDesktop(station,trial%13?desktop:0,s,services);
            if(mode==8||mode==9)createInputDesktop(request,reply,ops,s,services);
            if(mode==9&&read<uint32_t>(reply,8)){
                setInputProcessDefaultDesktop(process,desktop,read<uint32_t>(reply,8),services);
                actual=inputThreadDesktop(threads[1],2,ops,s,services);
            }
        }
        check(actual==expected);check(arena==expectedArena);check(error()==expectedError);check(current()==expectedCurrent);
        check(globalTable()==expectedTable);check(time()==expectedTime);check(events==expectedEvents);check(assertionLine==expectedLine);
        positive+=actual!=0;allocations+=(mode==2||mode==3)&&actual!=0;
        attachments+=(mode==5||mode==6||mode==9)&&read<uint32_t>(threads[0],0x240)!=read<uint32_t>(reinterpret_cast<uint64_t>(before.data()),0x240);
        composed+=mode==9&&actual==desktop&&read<uint32_t>(threads[1],0x240)==read<uint32_t>(reply,8);
        assertions+=assertionLine!=0;
        if(bad){std::fprintf(stderr,"Desktop mismatch trial%u mode%u checks%llu events%zu/%zu result%llx/%llx assert%u/%u\n",
            trial,mode,(unsigned long long)checks,events.size(),expectedEvents.size(),(unsigned long long)actual,
            (unsigned long long)expected,assertionLine,expectedLine);
            for(size_t i=0;i<arena.size();++i)if(arena[i]!=expectedArena[i]){
                std::fprintf(stderr,"first arena difference +%zx %02x/%02x\n",i,arena[i],expectedArena[i]);break;}
            return 1;}
    }
    for(unsigned i=0;i<bodies.size();++i)check(std::memcmp(image.memory+image.symbol(rootNames[i]),bodies[i].data(),bodies[i].size())==0);
    check(composed>700);check(allocations>2000);check(attachments>1000);check(assertions>100);
    std::printf("input_desktop trials20000 checks%llu mismatches%llu positive%llu allocations%llu attachments%llu composed%llu assertions%llu\n",
        (unsigned long long)checks,(unsigned long long)bad,(unsigned long long)positive,(unsigned long long)allocations,
        (unsigned long long)attachments,(unsigned long long)composed,(unsigned long long)assertions);
    return bad?1:0;
}catch(const std::exception& e){std::fprintf(stderr,"input Desktop: %s\n",e.what());return 2;}
