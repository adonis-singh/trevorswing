// Complete original class parents composed with canonical ref/shared helpers.
#include "input_classes.h"
#include "native_elf.h"
#include <cstdio>
#include <random>

namespace {
using namespace tse::boot;
uint8_t* imageBase;
std::array<uint8_t,0x9000> arena;
uint64_t at(unsigned off){return reinterpret_cast<uint64_t>(arena.data())+off;}
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
uint64_t& current(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8b18);}
uint32_t& error(){return *reinterpret_cast<uint32_t*>(imageBase+0xb8b10);}
auto& freeList(){return *reinterpret_cast<std::array<uint64_t,2>*>(imageBase+0xb7850);}
uint64_t base(){return reinterpret_cast<uint64_t>(imageBase);}
struct Event {
    unsigned kind;
    std::array<uint64_t,3> args;
    std::vector<uint8_t> name;
    decltype(arena) memory;
    uint32_t error;
    bool operator==(const Event&)const=default;
};
std::vector<Event> events;
bool addMissing,memoryMissing,sharedMissing;
void event(unsigned kind,std::array<uint64_t,3> args={},const InputUnicodeString* text=nullptr){
    std::vector<uint8_t> bytes;
    if(text){
        if(text->bytes>64)throw std::runtime_error("class fixture name range");
        auto* p=reinterpret_cast<uint8_t*>(text->data);bytes={p,p+text->bytes};
    }
    events.push_back({kind,args,std::move(bytes),arena,error()});
}
uint64_t atomTable(){event(0);return at(0x600);}
uint32_t nameAtom(const InputUnicodeString& name){
    uint32_t h=0x811c9dc5;for(uint32_t i=0;i<name.bytes;++i)h=(h^read<uint8_t>(name.data,i))*0x1000193u;
    return 0xc000u+(h%0x3ffeu);
}
uint32_t addAtom(uint64_t table,const InputUnicodeString* name){event(1,{table},name);return addMissing?0:nameAtom(*name);}
uint32_t findAtom(uint64_t table,const InputUnicodeString* name){event(2,{table},name);return nameAtom(*name);}
uint32_t grabAtom(uint64_t table,uint32_t atom){event(3,{table,atom});return atom;}
void releaseAtom(uint64_t table,uint32_t atom){event(4,{table,atom});}
void* allocate(size_t bytes){event(5,{bytes});if(bytes!=0x40)throw std::runtime_error("class native allocation size");return memoryMissing?nullptr:reinterpret_cast<void*>(at(0x8000));}
void deallocate(void* p){event(6,{reinterpret_cast<uint64_t>(p)});}
uint64_t allocateShared(uint64_t bytes){
    event(7,{bytes});if(sharedMissing)return 0;std::memset(reinterpret_cast<void*>(at(0x6000)),0x55,bytes);return at(0x6000);
}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* address=image.memory+image.symbol(name);
    std::memcpy(address,jump,6);std::memcpy(address+6,&target,8);
}
InputObjectState objectState(){return {*reinterpret_cast<std::array<uint64_t,2>*>(imageBase+0xb7920),current(),error()};}
InputSharedState sharedState(){
    return {*reinterpret_cast<std::array<uint64_t,2>*>(imageBase+0xb7840),freeList(),
        *reinterpret_cast<uint64_t*>(imageBase+0xb7860),*reinterpret_cast<uint64_t*>(imageBase+0xb83a8),0xfff};
}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);imageBase=image.memory;
    const std::array<std::pair<const char*,size_t>,12> roots{{
        {"find_class",0x60},{"grab_class",0x70},{"release_class",0x11},{"is_desktop_class",0x23},
        {"is_message_class",0x4c},{"destroy_class",0x5f},{"req_create_class",0x3ee},{"req_destroy_class",0xce},
        {"grab_object",0x16},{"release_object",0x8e},{"free_shared_object",0x79},{"get_shared_object_locator",9}}};
    std::vector<std::vector<uint8_t>> bodies;
    for(auto [name,size]:roots){auto* p=image.memory+image.symbol(name);bodies.emplace_back(p,p+size);}
    const std::pair<const char*,uint64_t> leaves[]={
        {"get_user_atom_table",reinterpret_cast<uint64_t>(&atomTable)},
        {"add_atom",reinterpret_cast<uint64_t>(&addAtom)},{"find_atom",reinterpret_cast<uint64_t>(&findAtom)},
        {"grab_atom",reinterpret_cast<uint64_t>(&grabAtom)},{"release_atom",reinterpret_cast<uint64_t>(&releaseAtom)},
        {"alloc_shared_object",reinterpret_cast<uint64_t>(&allocateShared)}};
    for(const auto& [name,target]:leaves)bindLeaf(image,name,target);
    image.bind("malloc",&allocate);image.bind("free",&deallocate);image.bind("memset",&std::memset);
    image.bind("memcpy",&std::memcpy);image.bind("snprintf",&std::snprintf);
    // Relocate the original Message descriptor pointer, preserving its UTF16 bytes.
    write(base(),0xaf140,base()+0x92e38);
    using Query=uint64_t(*)(uint64_t,uint32_t,uint64_t);
    using Grab=uint64_t(*)(uint64_t,uint32_t,uint64_t,int32_t*,void*);
    using One=uint32_t(*)(uint64_t);using Drop=void(*)(uint64_t);using Request=void(*)(uint64_t,uint64_t);
    auto find=reinterpret_cast<Query>(image.memory+image.symbol("find_class"));
    auto grab=reinterpret_cast<Grab>(image.memory+image.symbol("grab_class"));
    auto release=reinterpret_cast<Drop>(image.memory+image.symbol("release_class"));
    auto desktop=reinterpret_cast<One>(image.memory+image.symbol("is_desktop_class"));
    auto message=reinterpret_cast<One>(image.memory+image.symbol("is_message_class"));
    auto destroy=reinterpret_cast<Drop>(image.memory+image.symbol("destroy_class"));
    auto create=reinterpret_cast<Request>(image.memory+image.symbol("req_create_class"));
    auto remove=reinterpret_cast<Request>(image.memory+image.symbol("req_destroy_class"));
    InputObjectServices heap{[](auto bytes){return reinterpret_cast<uint64_t>(allocate(bytes));},
        [](auto p){deallocate(reinterpret_cast<void*>(p));},{},{},{}};
    InputClassServices services{atomTable,
        [](auto table,const auto& name){return addAtom(table,&name);},[](auto table,const auto& name){return findAtom(table,&name);},
        grabAtom,releaseAtom,[&](auto bytes){auto state=objectState();return allocateInputMemory(bytes,state,heap);},
        allocateShared,[](auto p){deallocate(reinterpret_cast<void*>(p));},
        [](auto p){auto state=sharedState();freeInputShared(p,state);},grabInputObject,
        [&](auto p){releaseInputObject(p,heap);},inputSharedLocator};
    std::mt19937_64 rng(0x1e4001e2c0);uint64_t checks=0,bad=0,created=0,found=0,removed=0;
    auto check=[&](bool v){++checks;if(!v)++bad;};
    for(unsigned trial=0;trial<12000;++trial){
        for(auto& b:arena)b=uint8_t(rng());current()=at(0);error()=uint32_t(rng());
        freeList()={base()+0xb7850,base()+0xb7850};write(at(0),0x88,at(0x300));write(at(0x300),0,uint64_t(20));
        const auto process=at(0x300),head=process+0x138;
        const std::array<uint64_t,3> rows{at(0x800),at(0x880),at(0x900)};
        const std::array<uint64_t,3> data{at(0x1030),at(0x1830),at(0x2030)};
        write(head,0,std::array<uint64_t,2>{rows[0],rows[2]});
        const InputUnicodeString messageName{reinterpret_cast<uint64_t>(u"Message"),14};
        uint32_t selectedAtom;
        for(unsigned i=0;i<3;++i){
            const auto type=rows[i],shared=data[i];
            write(type,0,std::array<uint64_t,2>{i==2?head:rows[i+1],i?rows[i-1]:head});
            write(type,0x18,process);write(type,0x20,uint32_t(trial%7?1:0));write(type,0x24,uint32_t((trial+i)%2));
            write(type,0x28,uint32_t(0xc100+i));write(type,0x38,shared);
            write(shared,0,uint32_t(trial%5==0?0x8001:trial%5==1?nameAtom(messageName):0xc100+i));
            write(shared-0x18,0,uint64_t(0x250));write(shared-0x10,0,rng()&~uint64_t(1));
            write(shared-8,0,rng());write(shared-0x20,0,rng());
            write(shared,0x10,trial%3==0?uint64_t(0x1234):trial%3==1?uint64_t(0x180001234):rng());
        }
        const auto selected=rows[trial%3];selectedAtom=read<uint32_t>(selected,0x28);
        const auto instance=trial%4?read<uint64_t>(read<uint64_t>(selected,0x38),0x10)^(trial%4==1?uint64_t(0xabcd):0):uint64_t(0);
        const auto atom=trial%11?selectedAtom:uint32_t(0xffffffff);
        const auto request=at(0x7500),reply=at(0x7540);const char16_t className[]=u"Module.Message";
        std::memcpy(reinterpret_cast<void*>(at(0x7400)),className,sizeof className);
        write(at(0),0x1b8,at(0x7400));write(at(0),0x17c,uint32_t(trial%4?sizeof(className)-2:0));
        write(request,0xc,uint32_t(trial%3));write(request,0x10,trial%5==0?uint32_t(0):trial%5==1?selectedAtom:uint32_t(rng()));
        write(request,0x18,instance);write(request,0x28,uint16_t(trial%17?trial%65:0x1001));
        write(request,0x2a,uint16_t(trial%19?trial%81:0x1001));write(request,0x2c,uint32_t(trial%4?7:0));
        write(at(0x6000)-0x10,0,rng()&~uint64_t(1));
        addMissing=trial%31==0;memoryMissing=trial%29==0;sharedMissing=trial%23==0;
        const auto mode=trial%8;
        if(mode==2)write(selected,0x20,trial%13?uint32_t(rng()):UINT32_MAX);
        if(mode==3)write(selected,0x20,uint32_t(trial%3+1));
        if(mode==6){write(request,0xc,trial%5?atom:uint32_t(0));write(request,0x10,instance);write(selected,0x20,uint32_t(trial%3?0:1));}
        const auto before=arena;const auto beforeError=error();const auto beforeFree=freeList();
        int32_t extra=int32_t(rng());std::array<uint8_t,16> descriptor;for(auto& b:descriptor)b=uint8_t(rng());
        const auto beforeExtra=extra;const auto beforeDescriptor=descriptor;events.clear();uint64_t expected=0;
        if(mode==0)create(request,reply);
        if(mode==1)expected=find(process,atom,instance);
        if(mode==2)expected=grab(process,atom,instance,&extra,descriptor.data());
        if(mode==3)release(selected);
        if(mode==4)expected=desktop(selected);
        if(mode==5)expected=message(selected);
        if(mode==6)remove(request,reply);
        if(mode==7)destroy(selected);
        const auto expectedArena=arena;const auto expectedError=error();const auto expectedFree=freeList();const auto expectedEvents=events;
        const auto expectedExtra=extra;const auto expectedDescriptor=descriptor;
        arena=before;error()=beforeError;freeList()=beforeFree;extra=beforeExtra;descriptor=beforeDescriptor;events.clear();auto state=objectState();uint64_t actual=0;
        if(mode==0)createInputClass(request,reply,state,services);
        if(mode==1)actual=findInputClass(process,atom,instance);
        if(mode==2)actual=grabInputClass(process,atom,instance,extra,descriptor,state,services);
        if(mode==3)releaseInputClass(selected);
        if(mode==4)actual=inputDesktopClass(selected);
        if(mode==5)actual=inputMessageClass(selected,services);
        if(mode==6)removeInputClass(request,reply,state,services);
        if(mode==7)destroyInputClass(selected,services);
        check(actual==expected);check(arena==expectedArena);check(error()==expectedError);check(freeList()==expectedFree);
        check(events==expectedEvents);check(extra==expectedExtra&&descriptor==expectedDescriptor);
        if(mode==0&&(read<uint64_t>(head)==at(0x8000)||read<uint64_t>(head,8)==at(0x8000)))++created;
        if((mode==1||mode==2)&&actual)++found;
        if(mode==7||(mode==6&&std::any_of(events.begin(),events.end(),[&](const auto& e){return e.kind==6&&e.args[0]==selected;})))++removed;
        if(bad){std::fprintf(stderr,"class mismatch trial%u mode%u checks%llu\n",trial,mode,(unsigned long long)checks);return 1;}
    }
    for(unsigned i=0;i<roots.size();++i)check(std::memcmp(image.memory+image.symbol(roots[i].first),bodies[i].data(),bodies[i].size())==0);
    std::printf("input_classes trials12000 checks%llu mismatches%llu created%llu found%llu removed%llu\n",
        (unsigned long long)checks,(unsigned long long)bad,(unsigned long long)created,(unsigned long long)found,(unsigned long long)removed);return bad?1:0;
}catch(const std::exception& e){std::fprintf(stderr,"input classes: %s\n",e.what());return 2;}
