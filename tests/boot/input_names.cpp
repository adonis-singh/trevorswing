// Original3e210 plus lookup/allocator/ref parents intact; SD/link are required boundaries.
#include "input_names.h"
#include "input_token.h"
#include "native_elf.h"
#include <array>
#include <csetjmp>
#include <cstdio>
#include <random>

namespace {
using namespace tse::boot;
uint8_t* imageBase;
std::array<uint8_t,0x8000> arena;
uint64_t at(unsigned off){return reinterpret_cast<uint64_t>(arena.data())+off;}
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
uint64_t base(){return reinterpret_cast<uint64_t>(imageBase);}
uint64_t& current(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8b18);}
uint32_t& error(){return *reinterpret_cast<uint32_t*>(imageBase+0xb8b10);}
uint64_t& root(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8210);}
int32_t& recursion(){return *reinterpret_cast<int32_t*>(imageBase+0xb83ec);}
uint64_t& globalTable(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8380);}
int64_t& time(){return *reinterpret_cast<int64_t*>(imageBase+0xb8328);}
auto& objects(){return *reinterpret_cast<std::array<uint64_t,2>*>(imageBase+0xb7920);}
struct Globals {
    uint64_t current,root,table;uint32_t error;int32_t recursion;int64_t time;
    std::array<uint64_t,2> objects;
    bool operator==(const Globals&)const=default;
};
Globals globals(){return {current(),root(),globalTable(),error(),recursion(),time(),objects()};}
void restore(const Globals& g){current()=g.current;root()=g.root;globalTable()=g.table;
    error()=g.error;recursion()=g.recursion;time()=g.time;objects()=g.objects;}
struct Event {
    unsigned kind;std::array<uint64_t,6> args;decltype(arena) memory;Globals state;
    bool operator==(const Event&)const=default;
};
std::vector<Event> events;
void event(unsigned kind,std::array<uint64_t,6> args={}){events.push_back({kind,args,arena,globals()});}
unsigned allocationIndex,lookupIndex,trialNumber;
int failureIndex;
uint64_t lastObject,existing;
bool remainingName,lookupError,securityFailure,linkFailure,mutateCurrent,mutateSecurity,mutateFree,mutateLink,overflow;
bool actualSecurity;
std::jmp_buf assertionJump;
unsigned assertionLine;
void setError(uint32_t value){error()=value;if(current())write(current(),0x170,value);}
void* allocate(size_t bytes){
    event(0,{bytes,allocationIndex});
    const auto index=allocationIndex++;
    if(mutateCurrent){current()=at(0x400);write(current(),0x170,uint32_t(0xc00000aa));}
    // The original name record captures its byte count before calling malloc.
    if(trialNumber%19==0)write(at(0x2600),8,uint32_t(0));
    if(int(index)==failureIndex)return nullptr;
    if(index>=8||bytes>0x300)throw std::runtime_error("named allocation extent");
    const auto p=at(0x4000+index*0x300);if(bytes==0x50)lastObject=p;
    return reinterpret_cast<void*>(p);
}
void deallocate(void* p){
    event(1,{reinterpret_cast<uint64_t>(p)});
    if(mutateFree&&lastObject&&reinterpret_cast<uint64_t>(p)==read<uint64_t>(lastObject,0x28)){
        write(lastObject,8,at(0x1200));write(lastObject,0x28,at(0x3400));
    }
}
uint64_t security(uint64_t descriptor,uint64_t previous,uint32_t mask,uint64_t token){
    event(2,{descriptor,previous,mask,token});
    if(mask!=15)throw std::runtime_error("named security mask");
    if(mutateSecurity){write(lastObject,0x28,at(0x3200));current()=at(0x400);write(current(),0x170,uint32_t(0xc00000ab));}
    if(securityFailure){setError(0xc0000022);return 0;}
    return trialNumber%3==0?previous:at(0x3000);
}
uint64_t lookup(uint64_t object,InputUnicodeString* name,uint32_t attrs,uint64_t originalRoot){
    event(3,{object,uint64_t(name!=nullptr),name?name->data:0,name?name->bytes:0,attrs,originalRoot});
    if(lookupIndex++>2)throw std::runtime_error("named lookup cycle");
    if(existing&&lookupIndex==1){write(existing,0,read<uint32_t>(existing)+1u);return existing;}
    if(name&&name->bytes>=2){name->data+=2;name->bytes-=2;}
    if(!remainingName&&name){name->data+=name->bytes;name->bytes=0;}
    if(lookupError)setError(0xc000003a);
    return 0;
}
int32_t link(uint64_t object,uint64_t name,uint64_t directory){
    event(4,{object,name,directory});
    if(mutateLink){write(object,8,at(0x1200));write(name,0x20,uint32_t(7));write(object,0x30,uint8_t(0x82));}
    if(overflow)write(object,0,uint32_t(0x7fffffff));
    if(linkFailure){setError(0xc0000035);return 0;}
    // Controlled required virtual writes its actual intrusive link/parent state.
    write(name,0,name);write(name,8,name);write(name,0x18,directory);
    write(directory,0,read<uint32_t>(directory)+1u);
    return trialNumber%2?-7:0x100;
}
[[noreturn]]void failAssert(const char*,const char*,unsigned line,const char*){
    assertionLine=line;event(5,{line});std::longjmp(assertionJump,1);
}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* p=image.memory+image.symbol(name);
    std::memcpy(p,jump,6);std::memcpy(p+6,&target,8);
}
size_t functionSize(const NativeElf& image,const char* name){
    const auto h=image.read<Elf64_Ehdr>(0);
    for(unsigned i=0;i<h.e_shnum;++i){const auto table=image.read<Elf64_Shdr>(h.e_shoff+i*sizeof(Elf64_Shdr));
        if(table.sh_type!=SHT_SYMTAB)continue;
        const auto strings=image.read<Elf64_Shdr>(h.e_shoff+table.sh_link*sizeof(Elf64_Shdr));
        for(size_t off=0;off<table.sh_size;off+=sizeof(Elf64_Sym)){const auto s=image.read<Elf64_Sym>(table.sh_offset+off);
            if(image.name(strings,s.st_name)==name)return s.st_size;}}
    throw std::runtime_error("named original size missing");
}
void resetCalls(){events.clear();allocationIndex=lookupIndex=assertionLine=0;lastObject=0;}
InputDesktopState handles(){return {{objects(),current(),error()},globalTable(),time()};}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);imageBase=image.memory;
    const char* roots[]={"create_named_object","create_named_object.cold","lookup_named_object",
        "lookup_named_object.cold","get_root_directory","alloc_object","mem_alloc","grab_object",
        "grab_object.part.0","release_object"};
    std::vector<std::vector<uint8_t>> bodies;
    for(auto name:roots){const auto p=image.memory+image.symbol(name);const auto n=functionSize(image,name);
        if(!n)throw std::runtime_error("named original empty root");bodies.emplace_back(p,p+n);}
    image.bind("malloc",&allocate);image.bind("free",&deallocate);image.bind("memset",&std::memset);
    image.bind("memcpy",&std::memcpy);image.bind("__assert_fail",&failAssert);
    const auto securityCode=image.memory+image.symbol("set_sd_from_token_internal");
    const std::vector<uint8_t> securityBody(securityCode,securityCode+functionSize(image,"set_sd_from_token_internal"));
    bindLeaf(image,"set_sd_from_token_internal",reinterpret_cast<uint64_t>(&security));
    InputObjectServices objectServices;
    objectServices.allocate=[](auto bytes){return reinterpret_cast<uint64_t>(allocate(bytes));};
    objectServices.free=[](auto p){deallocate(reinterpret_cast<void*>(p));};
    InputDesktopServices handleServices;
    InputDirectoryServices directoryServices{handleServices,objectServices,[](auto callback,auto object,auto name,auto attrs,auto root){
        if(callback!=reinterpret_cast<uint64_t>(&lookup))throw std::runtime_error("named lookup identity");
        return lookup(object,name,attrs,root);}};
    InputNamedObjectServices namedServices{[&](auto descriptor,auto previous,auto mask,auto token){
        if(!actualSecurity)return security(descriptor,previous,mask,token);
        InputObjectState state{objects(),current(),error()};
        return mergeInputSecurityDescriptor(descriptor,previous,mask,token,state,objectServices);
    },[](auto callback,auto object,auto name,auto directory){
        if(callback!=reinterpret_cast<uint64_t>(&link))throw std::runtime_error("named link identity");
        return link(object,name,directory);}};
    using Original=uint64_t(*)(uint64_t,uint64_t,const InputUnicodeString*,uint32_t,uint64_t);
    const auto original=reinterpret_cast<Original>(image.memory+image.symbol("create_named_object"));
    uint64_t checks=0,positive=0,existingCount=0,allocations=0,releases=0,securityCalls=0,links=0,assertions=0,composed=0,composedPositive=0;
    auto check=[&](bool value,const char* message){++checks;if(!value){std::fprintf(stderr,"named trial%u: %s\n",trialNumber,message);throw std::runtime_error(message);}};
    std::mt19937_64 rng(0x3e2101745e);
    for(trialNumber=0;trialNumber<33000;++trialNumber){
        actualSecurity=trialNumber>=30000;
        if(trialNumber==30000)std::memcpy(securityCode,securityBody.data(),securityBody.size());
        for(auto& b:arena)b=uint8_t(rng());
        current()=trialNumber%17?at(0):0;root()=at(0x1800);error()=uint32_t(rng());
        recursion()=trialNumber%29==0?33:0;globalTable()=at(0x7600);time()=int64_t(rng());
        objects()={base()+0xb7920,base()+0xb7920};
        for(auto t:{at(0),at(0x400)})write(t,0x88,at(0x800));
        write(at(0x800),0x170,at(0x3600));
        for(auto ops:{at(0x1000),at(0x1200)}){write(ops,0,uint64_t(0x50));
            write(ops,8,ops==at(0x1000)?at(0x1400):at(0x1500));
            write(ops,0x70,reinterpret_cast<uint64_t>(&lookup));write(ops,0x78,reinterpret_cast<uint64_t>(&link));}
        for(auto p:{at(0x1800),at(0x1c00),at(0x2000)}){write(p,0,uint32_t(20));write(p,8,at(0x1000));}
        for(auto type:{at(0x1400),at(0x1500)}){write(type,0x28,uint32_t(20));write(type,0x30,uint32_t(trialNumber%2?40:0));}
        auto* name=reinterpret_cast<InputUnicodeString*>(at(0x2600));name->data=at(0x2700);name->bytes=uint32_t(2*(1+trialNumber%64));
        write(name->data,0,uint16_t('\\'));
        const auto selectedRoot=trialNumber%2?at(0x1800):uint64_t(0);
        if(selectedRoot)write(name->data,0,uint16_t('S'));
        if(trialNumber%31==0)write(name->data,0,uint16_t(selectedRoot?'\\':'S'));
        const unsigned mode=actualSecurity?(trialNumber%2?11:0):trialNumber%12;
        const auto selectedName=mode==0?nullptr:name;
        if(mode==1)name->bytes=0;
        remainingName=mode>=6;existing=mode==4||mode==5?at(0x2000):0;
        if(mode==5)write(at(0x2000),8,at(0x1200));
        uint32_t attrs=uint32_t(rng());
        if(mode==2||mode==5)attrs|=0x80;if(mode==3||mode==4)attrs&=~0x80u;
        if(trialNumber%3)attrs|=0x10;else attrs&=~0x10u;
        if(actualSecurity){current()=at(0);recursion()=0;
            write(name->data,0,uint16_t(selectedRoot?'S':'\\'));
            // Actual descriptor lengths/control; the original helper constructs ownership.
            write(at(0x3800),0,std::array<uint32_t,5>{4,12,12,0,8});}
        const auto descriptor=actualSecurity|| (current()&&trialNumber%4)?at(0x3800):uint64_t(0);
        failureIndex=mode==7?0:mode==8?1:-1;
        lookupError=trialNumber%37==0;securityFailure=mode==9;
        linkFailure=mode==10;mutateCurrent=trialNumber%11==0&&current();
        mutateSecurity=trialNumber%13==0;mutateFree=trialNumber%7==0;
        mutateLink=trialNumber%5==0;overflow=trialNumber%79==0;
        if(actualSecurity){existing=0;remainingName=true;lookupError=false;
            failureIndex=trialNumber%7==0?(mode?2:1):-1;
            mutateSecurity=mutateFree=overflow=false;securityFailure=false;linkFailure=trialNumber%11==0;}
        const auto before=arena;const auto beforeGlobals=globals();resetCalls();uint64_t expected=0;
        if(!setjmp(assertionJump))expected=original(selectedRoot,at(0x1000),selectedName,attrs,descriptor);
        const auto after=arena;const auto afterGlobals=globals();const auto expectedEvents=events;const auto expectedAssertion=assertionLine;
        arena=before;restore(beforeGlobals);resetCalls();auto h=handles();InputDirectoryState state{h,root(),recursion(),at(0x1000)};
        uint64_t actual=0;
        if(!setjmp(assertionJump))try{actual=createInputNamedObject(selectedRoot,at(0x1000),selectedName,attrs,descriptor,state,directoryServices,namedServices);}
        catch(const std::logic_error& e){
            if(std::string_view(e.what())!="input object reference overflow")throw;
            assertionLine=0x21c;event(5,{assertionLine});
        }
        check(actual==expected,"return");
        if(arena!=after){for(unsigned i=0;i<arena.size();++i)if(arena[i]!=after[i]){
            std::fprintf(stderr,"first memory +%x %02x/%02x mode%u\n",i,arena[i],after[i],mode);break;}}
        check(arena==after,"whole arena/guards");check(globals()==afterGlobals,"whole globals");
        if(events!=expectedEvents){std::fprintf(stderr,"events %zu/%zu\n",events.size(),expectedEvents.size());
            for(unsigned i=0;i<std::min(events.size(),expectedEvents.size());++i)if(events[i]!=expectedEvents[i]){
                std::fprintf(stderr,"first event%u kind%u/%u\n",i,events[i].kind,expectedEvents[i].kind);break;}}
        check(events==expectedEvents,"callback arguments/state/order");check(assertionLine==expectedAssertion,"cold assertion");
        positive+=actual!=0;existingCount+=error()==0x40000000;assertions+=assertionLine!=0;
        composed+=actualSecurity;composedPositive+=actualSecurity&&actual!=0;
        for(const auto& e:events){allocations+=e.kind==0;releases+=e.kind==1;securityCalls+=e.kind==2;links+=e.kind==4;}
    }
    for(unsigned i=0;i<bodies.size();++i)check(std::memcmp(image.memory+image.symbol(roots[i]),bodies[i].data(),bodies[i].size())==0,"original parent changed");
    check(std::memcmp(securityCode,securityBody.data(),securityBody.size())==0,"original security parent changed");
    check(positive>5000,"positive coverage");check(existingCount>2000,"open existing coverage");
    check(allocations>20000&&releases>10000,"allocation rollback coverage");
    check(securityCalls>3000&&links>3000&&assertions>20,"security/link/cold coverage");
    check(composed==3000&&composedPositive>2000&&composedPositive<2700,"actual security success/rollback coverage");
    // Missing native providers stop before substituting a security result or link.
    auto h=handles();InputDirectoryState state{h,root(),recursion(),at(0x1000)};
    InputNamedObjectServices missing;resetCalls();failureIndex=-1;mutateCurrent=mutateFree=false;current()=at(0);
    bool stopped=false;
    try{createInputNamedObject(0,at(0x1000),nullptr,0,at(0x3800),state,directoryServices,missing);}
    catch(const std::logic_error& e){stopped=std::string_view(e.what())=="input named object provider required";}
    check(stopped,"missing security provider");
    std::printf("input_names roots33000 composed%llu composedPositive%llu checks%llu mismatches0 positive%llu existing%llu allocations%llu frees%llu security%llu links%llu assertions%llu originals11\n",
        (unsigned long long)composed,(unsigned long long)composedPositive,(unsigned long long)checks,(unsigned long long)positive,(unsigned long long)existingCount,(unsigned long long)allocations,
        (unsigned long long)releases,(unsigned long long)securityCalls,(unsigned long long)links,(unsigned long long)assertions);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"input names: %s\n",e.what());return 2;}
