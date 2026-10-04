// Intact installed directory startup/creation/allocation/reference parents, required child services only.
#include "input_directory_startup.h"
#include "native_elf.h"
#include <array>
#include <cstdio>
#include <random>

namespace {
using namespace tse::boot;
uint8_t* imageBase;
std::array<uint8_t,0x10000> arena;
uint64_t at(unsigned off){return reinterpret_cast<uint64_t>(arena.data())+off;}
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
uint64_t base(){return reinterpret_cast<uint64_t>(imageBase);}
uint64_t& current(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8b18);}
uint32_t& error(){return *reinterpret_cast<uint32_t*>(imageBase+0xb8b10);}
uint64_t& root(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8210);}
uint64_t& typesDirectory(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8208);}
int32_t& recursion(){return *reinterpret_cast<int32_t*>(imageBase+0xb83ec);}
uint64_t& globalTable(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8380);}
int64_t& time(){return *reinterpret_cast<int64_t*>(imageBase+0xb8328);}
std::array<uint64_t,22> typePointers;
using TypeBytes=std::array<std::array<uint8_t,56>,22>;
TypeBytes typeBytes(){TypeBytes out;for(unsigned i=0;i<22;++i)std::memcpy(out[i].data(),reinterpret_cast<void*>(typePointers[i]),56);return out;}
void restoreTypes(const TypeBytes& out){for(unsigned i=0;i<22;++i)std::memcpy(reinterpret_cast<void*>(typePointers[i]),out[i].data(),56);}
struct Event {
    uint64_t kind;std::array<uint64_t,5> args;std::vector<uint8_t> text,target;
    decltype(arena) memory;TypeBytes types;uint64_t current,root,typesDirectory;uint32_t error;
    bool operator==(const Event&)const=default;
};
std::vector<Event> events;
bool missingName,existingName,missingAllocation,mutate;
unsigned objectIndex,allocationIndex;
std::vector<uint8_t> text(const InputUnicodeString* value){
    if(!value)return {};if(value->bytes>128)throw std::runtime_error("directory startup fixture text");
    const auto p=reinterpret_cast<const uint8_t*>(value->data);return {p,p+value->bytes};
}
void event(uint64_t kind,std::array<uint64_t,5> args={},const InputUnicodeString* name=nullptr,const InputUnicodeString* target=nullptr){
    events.push_back({kind,args,text(name),text(target),arena,typeBytes(),current(),root(),typesDirectory(),error()});
}
void setError(uint32_t value){error()=value;if(current())write(current(),0x170,value);}
uint64_t object(){
    if(objectIndex>=80)throw std::runtime_error("directory startup fixture objects");
    const auto p=at(0x2000+objectIndex++*0x80);write(p,0,uint32_t(20));write(p,8,base()+0xb37e0);return p;
}
uint64_t named(uint64_t parent,uint64_t ops,const InputUnicodeString* name,uint32_t attributes,uint64_t descriptor){
    event(0x3e210,{parent,ops,attributes,descriptor},name);setError(existingName?0x40000000:0);
    if(missingName){setError(0xc0000017);return 0;}
    const auto result=object();
    if(mutate&&objectIndex==2)root()=at(0x1400);
    if(mutate&&objectIndex==20)typesDirectory()=at(0x1400);
    return result;
}
void* allocate(size_t bytes){
    event(0x15580,{bytes});if(missingAllocation||bytes>0x1000)return nullptr;
    if(allocationIndex>=32)throw std::runtime_error("directory startup fixture allocations");
    return reinterpret_cast<void*>(at(0xa000+allocationIndex++*0x200));
}
uint64_t device(uint64_t source,uint64_t parent,const InputUnicodeString* name,uint32_t attributes,uint64_t descriptor,const char* path){
    event(source,{parent,attributes,descriptor},name);
    if(source==0x269b0&&std::string_view(path)!="/dev/null")throw std::runtime_error("directory actual unix path");return object();
}
template<uint64_t source>uint64_t plainDevice(uint64_t parent,const InputUnicodeString* name,uint32_t attrs,uint64_t sd){return device(source,parent,name,attrs,sd,nullptr);}
uint64_t unixDevice(uint64_t parent,const InputUnicodeString* name,uint32_t attrs,uint64_t sd,const char* path){return device(0x269b0,parent,name,attrs,sd,path);}
void session(uint32_t id){event(0x27b90,{id});}
uint64_t objectLink(uint64_t parent,const InputUnicodeString* name,uint32_t attrs,uint64_t target,uint64_t sd){event(0x62600,{parent,attrs,target,sd},name);return object();}
uint64_t rootLink(uint64_t parent,const InputUnicodeString* name,uint32_t attrs,uint64_t sd){event(0x62520,{parent,attrs,sd},name);return object();}
uint64_t pathLink(uint64_t parent,const InputUnicodeString* name,uint32_t attrs,const InputUnicodeString* target,uint64_t sd){event(0x62550,{parent,attrs,sd},name,target);return object();}
uint64_t makeEvent(uint64_t parent,const InputUnicodeString* name,uint32_t attrs,uint32_t manual,uint32_t signaled,uint64_t sd){event(0x28da0,{parent,attrs,manual,signaled,sd},name);return object();}
template<uint64_t source>uint64_t mapping(uint64_t parent,const InputUnicodeString* name,uint32_t attrs,uint64_t sd){event(source,{parent,attrs,sd},name);return object();}
uint64_t fdMapping(uint64_t parent,const InputUnicodeString* name,uint64_t fd,uint32_t attrs,uint64_t sd){event(0x37ed0,{parent,fd,attrs,sd},name);return object();}
template<uint64_t source>void setter(uint64_t object){event(source,{object});if(mutate){write(object,0,read<uint32_t>(object)+1);}}
uint64_t atoms(){event(0x1b3d0);return object();}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* address=image.memory+image.symbol(name);std::memcpy(address,jump,6);std::memcpy(address+6,&target,8);}
size_t functionSize(const NativeElf& image,const char* target){
    const auto h=image.read<Elf64_Ehdr>(0);for(unsigned i=0;i<h.e_shnum;++i){const auto table=image.read<Elf64_Shdr>(h.e_shoff+i*sizeof(Elf64_Shdr));
        if(table.sh_type!=SHT_SYMTAB)continue;const auto strings=image.read<Elf64_Shdr>(h.e_shoff+table.sh_link*sizeof(Elf64_Shdr));
        for(size_t off=0;off<table.sh_size;off+=sizeof(Elf64_Sym)){const auto sym=image.read<Elf64_Sym>(table.sh_offset+off);if(image.name(strings,sym.st_name)==target)return sym.st_size;}}
    throw std::runtime_error("directory startup source size");
}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);imageBase=image.memory;
    const char* roots[]={"init_directories","create_directory","create_namespace","grab_object","release_object","mem_alloc"};
    std::vector<std::vector<uint8_t>> bodies;for(auto name:roots){const auto p=image.memory+image.symbol(name);bodies.emplace_back(p,p+functionSize(image,name));}
    InputObjectTypes ownTypes;const auto owned=ownTypes.namedTypes();uint64_t checks=0,bad=0,initialized=0,allocations=0,existing=0,failed=0;
    auto check=[&](bool v){++checks;if(!v)++bad;};
    for(unsigned i=0;i<22;++i){const auto p=base()+read<uint64_t>(base()+0xb3720,i*8);typePointers[i]=p;
        for(unsigned j=2;j<14;++j)check(read<uint32_t>(p,j*4)==read<uint32_t>(owned[i],j*4));
        check(std::memcmp(image.memory+read<uint64_t>(p),reinterpret_cast<void*>(read<uint64_t>(owned[i])),read<uint32_t>(p,8))==0);
        write(p,0,base()+read<uint64_t>(p));write(base()+0xb3720,i*8,p);
    }
    for(auto [kind,index]:{std::pair{InputObjectKind::Process,5u},std::pair{InputObjectKind::Thread,6u},std::pair{InputObjectKind::Desktop,14u},std::pair{InputObjectKind::Mapping,18u},std::pair{InputObjectKind::WinStation,13u},std::pair{InputObjectKind::Token,3u},std::pair{InputObjectKind::Directory,1u},std::pair{InputObjectKind::ObjectType,0u}})
        check(read<uint64_t>(ownTypes.ops(kind),8)==owned[index]);
    const auto ownOps=ownTypes.ops(InputObjectKind::ObjectType);for(unsigned i=0;i<21;++i)if(i!=1)check(read<uint64_t>(ownOps,i*8)==read<uint64_t>(base()+0xb38a0,i*8));
    InputDirectoryStartupDefinitions defs(typePointers,base()+0xb38a0);
    for(uint32_t source=0xaf1b0;source<=0xaf440;source+=16){
        const auto native=base()+source,p=base()+read<uint64_t>(native);const auto& value=defs.name(source);
        check(value.bytes==read<uint32_t>(native,8));check(std::memcmp(reinterpret_cast<void*>(value.data),reinterpret_cast<void*>(p),value.bytes)==0);
        write(native,0,p);
    }
    const std::pair<const char*,uint64_t> required[]={
        {"create_named_object",reinterpret_cast<uint64_t>(&named)},
        {"create_named_pipe_device",reinterpret_cast<uint64_t>(&plainDevice<0x3c650>)},
        {"create_mailslot_device",reinterpret_cast<uint64_t>(&plainDevice<0x35a80>)},
        {"create_unix_device",reinterpret_cast<uint64_t>(&unixDevice)},
        {"create_console_device",reinterpret_cast<uint64_t>(&plainDevice<0x228d0>)},
        {"create_socket_device",reinterpret_cast<uint64_t>(&plainDevice<0x61640>)},
        {"create_session",reinterpret_cast<uint64_t>(&session)},
        {"create_obj_symlink",reinterpret_cast<uint64_t>(&objectLink)},
        {"create_root_symlink",reinterpret_cast<uint64_t>(&rootLink)},
        {"create_symlink",reinterpret_cast<uint64_t>(&pathLink)},
        {"create_event",reinterpret_cast<uint64_t>(&makeEvent)},
        {"create_keyed_event",reinterpret_cast<uint64_t>(&mapping<0x28ee0>)},
        {"create_fd_mapping",reinterpret_cast<uint64_t>(&fdMapping)},
        {"create_user_data_mapping",reinterpret_cast<uint64_t>(&mapping<0x388b0>)},
        {"create_session_mapping",reinterpret_cast<uint64_t>(&mapping<0x38430>)},
        {"set_session_mapping",reinterpret_cast<uint64_t>(&setter<0x38460>)},
        {"create_atom_table",reinterpret_cast<uint64_t>(&atoms)},
        {"set_global_atom_table",reinterpret_cast<uint64_t>(&setter<0x1b6d0>)},
        {"set_user_atom_table",reinterpret_cast<uint64_t>(&setter<0x1b8b0>)}};
    for(auto [name,p]:required)bindLeaf(image,name,p);image.bind("malloc",&allocate);image.bind("memset",&std::memset);
    InputObjectServices objects;objects.allocate=[](auto bytes){return reinterpret_cast<uint64_t>(allocate(bytes));};
    InputDirectoryCreationServices creation{objects,named};InputDirectoryStartupServices services{creation};
    services.device=[](auto source,auto root,const auto& name,auto attrs,auto sd,auto path){return device(source,root,&name,attrs,sd,path.data());};
    services.session=session;services.objectLink=[](auto root,const auto& name,auto attrs,auto target,auto sd){return objectLink(root,&name,attrs,target,sd);};
    services.rootLink=[](auto root,const auto& name,auto attrs,auto sd){return rootLink(root,&name,attrs,sd);};
    services.pathLink=[](auto root,const auto& name,auto attrs,const auto& target,auto sd){return pathLink(root,&name,attrs,&target,sd);};
    services.event=[](auto root,const auto& name,auto attrs,auto manual,auto signaled,auto sd){return makeEvent(root,&name,attrs,manual,signaled,sd);};
    services.keyedEvent=[](auto root,const auto& name,auto attrs,auto sd){return mapping<0x28ee0>(root,&name,attrs,sd);};
    services.fdMapping=[](auto root,const auto& name,auto fd,auto attrs,auto sd){return fdMapping(root,&name,fd,attrs,sd);};
    services.userMapping=[](auto root,const auto& name,auto attrs,auto sd){return mapping<0x388b0>(root,&name,attrs,sd);};
    services.sessionMapping=[](auto root,const auto& name,auto attrs,auto sd){return mapping<0x38430>(root,&name,attrs,sd);};
    services.setSessionMapping=setter<0x38460>;services.createAtoms=atoms;services.setGlobalAtoms=setter<0x1b6d0>;services.setUserAtoms=setter<0x1b8b0>;
    using Namespace=uint64_t(*)(uint32_t);using Directory=uint64_t(*)(uint64_t,const InputUnicodeString*,uint32_t,uint32_t,uint64_t);using Startup=void(*)(uint64_t);
    const auto nativeNamespace=reinterpret_cast<Namespace>(image.memory+image.symbol("create_namespace"));
    const auto nativeDirectory=reinterpret_cast<Directory>(image.memory+image.symbol("create_directory"));
    const auto nativeStartup=reinterpret_cast<Startup>(image.memory+image.symbol("init_directories"));
    std::mt19937_64 rng(0x27f8027b10);
    for(unsigned trial=0;trial<3600;++trial){
        for(auto& b:arena)b=uint8_t(rng());current()=trial%3?at(0):0;root()=at(0x1400);typesDirectory()=at(0x1800);error()=uint32_t(rng());
        write(at(0x1400),0,uint32_t(20));write(at(0x1400),8,base()+0xb37e0);
        write(at(0x1800),0,uint32_t(20));write(at(0x1800),8,base()+0xb37e0);
        const auto mode=trial<3000?trial%2:2;missingName=mode!=2&&trial%13==0;existingName=mode!=2&&trial%7==0;
        missingAllocation=mode!=2&&trial%11==0;mutate=trial%3==0;
        const uint32_t counts[]={0,1,7,37,127,0xffffffff};const auto buckets=counts[(trial/2)%6];
        const auto attributes=uint32_t(rng());const auto& name=defs.name(0xaf440);const auto before=arena;const auto beforeTypes=typeBytes();const auto beforeCurrent=current(),beforeRoot=root(),beforeTypesDir=typesDirectory();const auto beforeError=error();
        events.clear();objectIndex=allocationIndex=0;uint64_t expected=0;
        if(mode==0)expected=nativeNamespace(buckets);
        if(mode==1)expected=nativeDirectory(root(),trial%5?&name:nullptr,attributes,buckets,0);
        if(mode==2)nativeStartup(at(0x1400));
        const auto expectedArena=arena;const auto expectedTypes=typeBytes();const auto expectedEvents=events;
        const auto expectedCurrent=current(),expectedRoot=root(),expectedTypesDir=typesDirectory();const auto expectedError=error();
        arena=before;restoreTypes(beforeTypes);current()=beforeCurrent;root()=beforeRoot;typesDirectory()=beforeTypesDir;error()=beforeError;
        events.clear();objectIndex=allocationIndex=0;auto hs=InputDesktopState{{*reinterpret_cast<std::array<uint64_t,2>*>(imageBase+0xb7920),current(),error()},globalTable(),time()};
        auto state=InputDirectoryState{hs,root(),recursion(),base()+0xb37e0};auto startup=InputDirectoryStartupState{state,typesDirectory()};uint64_t actual=0;
        if(mode==0)actual=createInputNamespace(buckets,hs.objects,objects);
        if(mode==1)actual=createInputDirectory(root(),trial%5?&name:nullptr,attributes,buckets,0,state,creation);
        if(mode==2)initializeInputDirectories(at(0x1400),defs,startup,services);
        check(actual==expected);check(arena==expectedArena);check(typeBytes()==expectedTypes);check(events==expectedEvents);
        check(current()==expectedCurrent);check(root()==expectedRoot);check(typesDirectory()==expectedTypesDir);check(error()==expectedError);
        initialized+=mode==2;allocations+=allocationIndex;existing+=mode==1&&existingName;failed+=mode!=2&&actual==0;
        if(bad){std::fprintf(stderr,"directory startup mismatch trial%u mode%u result%llx/%llx events%zu/%zu\n",trial,mode,(unsigned long long)actual,(unsigned long long)expected,events.size(),expectedEvents.size());
            for(unsigned i=0;i<arena.size();++i)if(arena[i]!=expectedArena[i]){std::fprintf(stderr,"first arena +%x %02x/%02x\n",i,arena[i],expectedArena[i]);break;}return 1;}
    }
    for(unsigned i=0;i<bodies.size();++i)check(std::memcmp(image.memory+image.symbol(roots[i]),bodies[i].data(),bodies[i].size())==0);
    check(initialized==600);check(existing>100);check(failed>500);check(allocations>4000);
    auto hs=InputDesktopState{{*reinterpret_cast<std::array<uint64_t,2>*>(imageBase+0xb7920),current(),error()},globalTable(),time()};
    InputDirectoryStorage cold;auto directory=cold.state(hs,ownTypes.ops(InputObjectKind::Directory));
    auto startup=InputDirectoryStartupState{directory,cold.typesDirectory()};
    check(directory.rootDirectory==0&&cold.typesDirectory()==0&&directory.recursion==0);
    InputDirectoryCreationServices missing{objects,{}};InputDirectoryStartupServices incomplete{missing};bool stopped=false;
    try{initializeInputDirectories(at(0x1400),defs,startup,incomplete);}catch(const std::logic_error& e){stopped=std::string_view(e.what())=="input directory named-object producer required";}
    check(stopped);check(directory.rootDirectory==0&&cold.typesDirectory()==0);
    std::printf("input_directory_startup roots3600 checks%llu mismatches%llu full%llu namespaces%llu existing%llu failed%llu originals6\n",(unsigned long long)checks,(unsigned long long)bad,(unsigned long long)initialized,(unsigned long long)allocations,(unsigned long long)existing,(unsigned long long)failed);
    return bad?1:0;
}catch(const std::exception& e){std::fprintf(stderr,"input directory startup: %s\n",e.what());return 2;}
