// Intact installed request/name/root/handle parents; namespace lookup and security are required services.
#include "input_directory.h"
#include "native_elf.h"
#include <array>
#include <bit>
#include <csetjmp>
#include <cstdio>
#include <random>

namespace {
using namespace tse::boot;
uint8_t* imageBase;
std::array<uint8_t,0x8000> arena;
uint64_t at(unsigned off){return reinterpret_cast<uint64_t>(arena.data())+off;}
template<class T>T read(uint64_t p,uint64_t off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,uint64_t off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
uint64_t base(){return reinterpret_cast<uint64_t>(imageBase);}
uint64_t& current(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8b18);}
uint32_t& error(){return *reinterpret_cast<uint32_t*>(imageBase+0xb8b10);}
uint64_t& root(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8210);}
int32_t& recursion(){return *reinterpret_cast<int32_t*>(imageBase+0xb83ec);}
uint64_t& globalTable(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8380);}
int64_t& time(){return *reinterpret_cast<int64_t*>(imageBase+0xb8328);}
InputDesktopState desktopState(){return {{*reinterpret_cast<std::array<uint64_t,2>*>(imageBase+0xb7920),current(),error()},globalTable(),time()};}
struct Event {
    unsigned kind;std::array<uint64_t,6> args;decltype(arena) memory;
    uint64_t current,root,table;uint32_t error;int32_t recursion;
    bool operator==(const Event&)const=default;
};
std::vector<Event> events;
unsigned callIndex,chainLength;
bool leaveRemaining,lookupError,mutateCurrent,mutateRecursion,mutateRoot,deniedAccess,missingRealloc,mutateAccess;
std::jmp_buf assertionJump;
uint32_t assertionLine;
void event(unsigned kind,std::array<uint64_t,6> args={}){
    events.push_back({kind,args,arena,current(),root(),globalTable(),error(),recursion()});
}
void setError(uint32_t value){error()=value;if(current())write(current(),0x170,value);}
uint64_t lookup(uint64_t object,InputUnicodeString* name,uint32_t attributes,uint64_t originalRoot){
    // Capture only the defined name fields; request28500 has unspecified stack padding.
    event(0,{object,uint64_t(name!=nullptr),name?name->data:0,name?name->bytes:0,attributes,originalRoot});
    if(callIndex>3)throw std::runtime_error("directory fixture lookup cycle");
    if(name&&name->bytes>=2){name->data+=2;name->bytes-=2;}
    if(callIndex++<chainLength){const auto next=at(0x1800+(callIndex-1)*0x400);
        write(next,0,read<uint32_t>(next)+1);return next;}
    if(name&&!leaveRemaining){name->data+=name->bytes;name->bytes=0;}
    if(mutateCurrent){current()=at(0x2800);write(current(),0x170,uint32_t(0));}
    if(mutateRecursion)recursion()=std::numeric_limits<int32_t>::min();
    if(mutateRoot)root()=at(0x1c00);
    if(lookupError)setError(0xc0000034);
    else if(current()){error()=0xc0000022;write(current(),0x170,uint32_t(0));}
    return 0;
}
uint32_t mapAccess(uint64_t object,uint32_t access){event(1,{object,access});return access;}
int32_t checkAccess(uint64_t token,uint64_t object,uint32_t* access){
    event(2,{token,object,*access});if(deniedAccess){setError(0xc0000022);return 0;}
    if(mutateAccess)*access=(*access&0xf3ffffff)^1u;return 1;
}
void* reallocate(void* old,size_t bytes){
    event(3,{reinterpret_cast<uint64_t>(old),bytes});if(missingRealloc)return nullptr;
    if(bytes!=0x100)throw std::runtime_error("directory fixture handle growth");
    std::memcpy(reinterpret_cast<void*>(at(0x4000)),old,0x80);
    return reinterpret_cast<void*>(at(0x4000));
}
[[noreturn]] void failAssert(const char*,const char*,unsigned line,const char*){
    assertionLine=line;event(4,{line});std::longjmp(assertionJump,1);
}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* address=image.memory+image.symbol(name);
    std::memcpy(address,jump,6);std::memcpy(address+6,&target,8);
}
size_t functionSize(const NativeElf& image,const char* target){
    const auto h=image.read<Elf64_Ehdr>(0);
    for(unsigned i=0;i<h.e_shnum;++i){const auto table=image.read<Elf64_Shdr>(h.e_shoff+i*sizeof(Elf64_Shdr));
        if(table.sh_type!=SHT_SYMTAB)continue;
        const auto strings=image.read<Elf64_Shdr>(h.e_shoff+table.sh_link*sizeof(Elf64_Shdr));
        for(size_t off=0;off<table.sh_size;off+=sizeof(Elf64_Sym)){const auto symbol=image.read<Elf64_Sym>(table.sh_offset+off);
            if(image.name(strings,symbol.st_name)==target)return symbol.st_size;}}
    throw std::runtime_error("directory root size missing");
}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);imageBase=image.memory;
    const char* roots[]={"req_open_directory","open_object","open_named_object","lookup_named_object",
        "lookup_named_object.cold","get_root_directory","get_directory_obj","get_handle.isra.0","get_handle_obj",
        "alloc_entry","alloc_handle_entry","alloc_handle_entry.cold","alloc_handle","grab_object",
        "grab_object.part.0","release_object"};
    std::vector<std::vector<uint8_t>> bodies;
    for(auto name:roots){const auto p=image.memory+image.symbol(name);const auto bytes=functionSize(image,name);
        if(!bytes)throw std::runtime_error("directory empty original root");bodies.emplace_back(p,p+bytes);}
    uint64_t checks=0,bad=0,positive=0,allocations=0,chains=0,assertions=0,growth=0,denied=0;
    auto check=[&](bool value){++checks;if(!value)++bad;};
    const auto directoryOps=base()+image.symbol("directory_ops"),otherOps=at(0x7000);
    // Compare exact installed schema before relocating type/name pointers or binding required virtuals.
    InputObjectTypes types;const auto owned=types.ops(InputObjectKind::Directory);
    for(unsigned i=0;i<21;++i)if(i!=1)check(read<uint64_t>(owned,i*8)==read<uint64_t>(directoryOps,i*8));
    const auto nativeType=base()+read<uint64_t>(directoryOps,8),ownedType=read<uint64_t>(owned,8);
    for(unsigned i=2;i<14;++i)check(read<uint32_t>(ownedType,i*4)==read<uint32_t>(nativeType,i*4));
    check(std::memcmp(reinterpret_cast<void*>(read<uint64_t>(ownedType)),
        image.memory+read<uint64_t>(nativeType),read<uint32_t>(nativeType,8))==0);
    bindLeaf(image,"check_object_access",reinterpret_cast<uint64_t>(&checkAccess));
    image.bind("realloc",&reallocate);image.bind("__assert_fail",&failAssert);
    write(directoryOps,8,at(0x7400));write(directoryOps,0x50,reinterpret_cast<uint64_t>(&mapAccess));
    write(directoryOps,0x70,reinterpret_cast<uint64_t>(&lookup));
    InputObjectServices objects;
    InputDesktopServices handles;
    handles.mapAccess=[](auto source,auto object,auto access){
        if(source!=reinterpret_cast<uint64_t>(&mapAccess))throw std::runtime_error("directory map identity");return mapAccess(object,access);};
    handles.checkAccess=[](auto token,auto object,auto& access){return checkAccess(token,object,&access);};
    handles.reallocate=[](auto old,auto bytes){return reinterpret_cast<uint64_t>(reallocate(reinterpret_cast<void*>(old),bytes));};
    handles.assertion=[](auto line){failAssert(nullptr,nullptr,line,nullptr);};
    InputDirectoryServices services{handles,objects,[](auto source,auto object,auto name,auto attrs,auto root){
        if(source!=reinterpret_cast<uint64_t>(&lookup))throw std::runtime_error("directory lookup identity");return lookup(object,name,attrs,root);}};
    using Root=uint64_t(*)();using Lookup=uint64_t(*)(uint64_t,const InputUnicodeString*,uint32_t,InputUnicodeString*);
    using Named=uint64_t(*)(uint64_t,uint64_t,const InputUnicodeString*,uint32_t);
    using Open=uint32_t(*)(uint64_t,uint32_t,uint32_t,uint64_t,const InputUnicodeString*,uint32_t);
    using Request=void(*)(uint64_t,uint64_t);
    const auto getRoot=reinterpret_cast<Root>(image.memory+image.symbol("get_root_directory"));
    const auto lookupName=reinterpret_cast<Lookup>(image.memory+image.symbol("lookup_named_object"));
    const auto openName=reinterpret_cast<Named>(image.memory+image.symbol("open_named_object"));
    const auto openObject=reinterpret_cast<Open>(image.memory+image.symbol("open_object"));
    const auto request=reinterpret_cast<Request>(image.memory+image.symbol("req_open_directory"));
    std::mt19937_64 rng(0x285003d770);
    for(unsigned trial=0;trial<24000;++trial){
        for(auto& b:arena)b=uint8_t(rng());const auto mode=trial%6;
        const auto process=at(0x500),table=at(0x900),global=at(0xc00),entries=at(0x3000);
        current()=(mode!=4&&trial%17==0)?0:at(0);error()=uint32_t(rng());root()=at(0x1400);
        recursion()=trial%11==0?33:trial%13==0?32:trial%7==0?-1:0;globalTable()=global;time()=int64_t(rng());
        for(auto ops:{directoryOps,otherOps}){write(ops,8,at(0x7400));
            write(ops,0x50,reinterpret_cast<uint64_t>(&mapAccess));write(ops,0x70,reinterpret_cast<uint64_t>(&lookup));}
        for(auto p:{at(0x1400),at(0x1800),at(0x1c00),at(0x2000)}){
            write(p,0,uint32_t(20));write(p,4,uint32_t(rng()));write(p,8,directoryOps);}
        if(trial%5==0)write(at(0x1c00),8,otherOps);
        write(at(0x7400),0x2c,uint32_t(rng()));write(at(0x7400),0x34,uint32_t(rng()));
        write(at(0),0x88,process);write(at(0x2800),0x88,process);write(at(0x2800),0x170,uint32_t(rng()));
        write(process,0x88,trial%23?table:uint64_t(0));
        for(auto p:{table,global}){write(p,0x50,uint32_t(8));write(p,0x54,int32_t(7));
            write(p,0x58,uint32_t(trial%3?2:8));write(p,0x60,entries);}
        for(unsigned i=0;i<8;++i){write(entries+i*16,0,i<2?at(i?0x1c00:0x1400):uint64_t(0));write(entries+i*16,8,uint32_t(rng()));}
        auto* name=reinterpret_cast<InputUnicodeString*>(at(0x6000));name->data=at(0x6100);name->bytes=uint32_t(2*(trial%9));
        if((mode==3||mode==4)&&trial%19==0)name->bytes=0xfffe;
        std::memcpy(reinterpret_cast<void*>(name->data),u"\\Sessions\\1\\Windows\\WindowStations",68);
        const auto selectedRoot=trial%2?at(0x1400):uint64_t(0);
        if(selectedRoot)write(name->data,0,uint16_t(trial%7?'S':'\\'));
        if(trial%29==0)write(name->data,0,uint16_t('x'));
        auto rootHandle=trial%4?uint32_t(trial%3?4:8):uint32_t(0);
        if(trial%31==0)rootHandle=44;if(trial%37==0)rootHandle^=0x544a4def;
        if(rootHandle)write(name->data,0,uint16_t(trial%7?'S':'\\'));
        const auto access=trial%8?uint32_t(rng()):uint32_t(0),attrs=uint32_t(rng());
        const auto wanted=trial%5==0?otherOps:trial%5==1?uint64_t(0):directoryOps;
        const auto req=at(0x6400),reply=at(0x6480);write(req,0xc,access);write(req,0x10,attrs);write(req,0x14,rootHandle);
        write(at(0),0x1b8,name->data);write(at(0),0x17c,name->bytes|(trial%2));
        const auto remaining=trial%3?reinterpret_cast<InputUnicodeString*>(trial%2?at(0x6040):at(0x6000)):nullptr;
        chainLength=trial%4;leaveRemaining=trial%6==2;lookupError=trial%13==0;mutateCurrent=trial%11==0;
        mutateRecursion=trial%17==0;mutateRoot=trial%19==0;deniedAccess=trial%9==0;missingRealloc=trial%7==0;mutateAccess=trial%3==0;
        if(mode==5){name->bytes=0;write(at(0x1400),0,uint32_t(0x7fffffff));}
        const auto before=arena;const auto beforeCurrent=current(),beforeRoot=root(),beforeTable=globalTable();
        const auto beforeError=error();const auto beforeRecursion=recursion();const auto beforeTime=time();
        events.clear();callIndex=0;assertionLine=0;uint64_t expected=0;
        if(!setjmp(assertionJump)){
            if(mode==0)expected=getRoot();
            if(mode==1||mode==5)expected=lookupName(mode==5?at(0x1400):selectedRoot,name,attrs,remaining);
            if(mode==2)expected=openName(selectedRoot,wanted,name,attrs);
            if(mode==3)expected=openObject(process,rootHandle,access,wanted,name,attrs);
            if(mode==4)request(req,reply);
        }
        const auto expectedArena=arena;const auto expectedEvents=events;const auto expectedCurrent=current(),expectedRoot=root(),expectedTable=globalTable();
        const auto expectedError=error(),expectedLine=assertionLine;const auto expectedRecursion=recursion();const auto expectedTime=time();
        arena=before;current()=beforeCurrent;root()=beforeRoot;globalTable()=beforeTable;error()=beforeError;recursion()=beforeRecursion;time()=beforeTime;
        events.clear();callIndex=0;assertionLine=0;uint64_t actual=0;auto hs=desktopState();InputDirectoryState s{hs,root(),recursion(),directoryOps};
        if(!setjmp(assertionJump))try{
            if(mode==0)actual=inputRootDirectory(s);
            if(mode==1||mode==5)actual=lookupInputNamedObject(mode==5?at(0x1400):selectedRoot,*name,attrs,remaining,s,services);
            if(mode==2)actual=openInputNamedObject(selectedRoot,wanted,*name,attrs,s,services);
            if(mode==3)actual=openInputObject(process,rootHandle,access,wanted,*name,attrs,s,services);
            if(mode==4)openInputDirectory(req,reply,s,services);
        }catch(const std::logic_error& e){
            if(mode!=5||std::string_view(e.what())!="input object reference overflow")throw;
            assertionLine=0x21c;event(4,{assertionLine});
        }
        check(actual==expected);check(arena==expectedArena);check(events==expectedEvents);check(current()==expectedCurrent);
        check(root()==expectedRoot);check(globalTable()==expectedTable);check(error()==expectedError);check(recursion()==expectedRecursion);
        check(time()==expectedTime);check(assertionLine==expectedLine);
        positive+=actual!=0;allocations+=(mode==3&&actual!=0)||(mode==4&&read<uint32_t>(reply,8)!=0);
        chains+=callIndex>1;assertions+=assertionLine!=0;growth+=read<uint32_t>(table,0x50)>8;denied+=error()==0xc0000022;
        if(bad){std::fprintf(stderr,"directory mismatch trial%u mode%u checks%llu result%llx/%llx events%zu/%zu assert%u/%u\n",
            trial,mode,(unsigned long long)checks,(unsigned long long)actual,(unsigned long long)expected,events.size(),expectedEvents.size(),assertionLine,expectedLine);
            for(size_t i=0;i<arena.size();++i)if(arena[i]!=expectedArena[i]){std::fprintf(stderr,"first arena +%zx %02x/%02x\n",i,arena[i],expectedArena[i]);break;}
            return 1;}
    }
    for(unsigned i=0;i<bodies.size();++i)check(std::memcmp(image.memory+image.symbol(roots[i]),bodies[i].data(),bodies[i].size())==0);
    check(allocations>1000);check(chains>3000);check(assertions==4000);check(growth>100);check(denied>100);
    auto hs=desktopState();InputDirectoryStorage storage;auto cold=storage.state(hs,owned);
    check(cold.rootDirectory==0&&cold.recursion==0);bool stopped=false;
    try{inputRootDirectory(cold);}catch(const std::logic_error& e){stopped=std::string_view(e.what())=="input directory root producer required";}check(stopped);
    cold.rootDirectory=at(0x1800);write(cold.rootDirectory,0,uint32_t(20));InputDirectoryServices missing{handles,objects,{}};
    InputUnicodeString empty{};stopped=false;
    try{lookupInputNamedObject(cold.rootDirectory,empty,0,nullptr,cold,missing);}catch(const std::logic_error& e){stopped=std::string_view(e.what())=="input directory lookup provider required";}check(stopped);
    std::printf("input_directory roots24000 checks%llu mismatches%llu positive%llu handles%llu chains%llu assertions%llu growth%llu denied%llu originals16\n",
        (unsigned long long)checks,(unsigned long long)bad,(unsigned long long)positive,(unsigned long long)allocations,
        (unsigned long long)chains,(unsigned long long)assertions,(unsigned long long)growth,(unsigned long long)denied);
    return bad?1:0;
}catch(const std::exception& e){std::fprintf(stderr,"input directory: %s\n",e.what());return 2;}
