// Intact original atom/object parents plus actual NLS producer; whole arena/order.
#include "input_atoms.h"
#include "native_elf.h"
#include <array>
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <random>
#include <unistd.h>

namespace {
using namespace tse::boot;
uint8_t* imageBase;
std::array<uint8_t,0x40000> arena;
uint64_t base(){return reinterpret_cast<uint64_t>(imageBase);}
uint64_t at(unsigned off){return reinterpret_cast<uint64_t>(arena.data())+off;}
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
auto& objectList(){return *reinterpret_cast<std::array<uint64_t,2>*>(imageBase+0xb7920);}
uint64_t& current(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8b18);}
uint32_t& error(){return *reinterpret_cast<uint32_t*>(imageBase+0xb8b10);}
uint64_t& user(){return *reinterpret_cast<uint64_t*>(imageBase+0xb7dd0);}
InputObjectState objectState(){return {objectList(),current(),error()};}
struct Globals {
    std::array<uint64_t,2> objects;
    uint64_t user,current,cursor;
    uint32_t error,typeCount,typeMax,allocationCall;
    bool operator==(const Globals&)const=default;
};
uint64_t cursor;uint32_t allocationCall,failAt;
Globals globals(){return {objectList(),user(),current(),cursor,error(),read<uint32_t>(base()+0xb79c0,0x28),read<uint32_t>(base()+0xb79c0,0x30),allocationCall};}
void restore(const Globals& g){
    objectList()=g.objects;user()=g.user;current()=g.current;cursor=g.cursor;error()=g.error;allocationCall=g.allocationCall;
    write(base()+0xb79c0,0x28,g.typeCount);write(base()+0xb79c0,0x30,g.typeMax);
}
struct Call {
    unsigned kind;uint64_t value;
    Globals state;
    decltype(arena) bytes;
    bool operator==(const Call&)const=default;
};
std::vector<Call> calls;
void event(unsigned kind,uint64_t value){calls.push_back({kind,value,globals(),arena});}
void* allocate(size_t bytes){
    event(0,bytes);++allocationCall;if(failAt&&allocationCall==failAt)return nullptr;
    if(cursor+bytes>arena.size())throw std::runtime_error("atom fixture capacity");
    const auto p=at(unsigned(cursor));cursor=(cursor+bytes+7)&~uint64_t(7);return reinterpret_cast<void*>(p);
}
void deallocate(void* p){event(1,reinterpret_cast<uint64_t>(p));}
int actualNlsFd;
const char* nlsPath;
uint64_t openNls(uint64_t root,const char* path,uint64_t,uint64_t,uint32_t flags,uint64_t mode,
                 uint32_t sharing,uint32_t disposition,uint32_t options){
    if(root||!path||flags||read<uint32_t>(mode)!=0x180||sharing!=1||disposition!=7||options!=0x60)
        throw std::runtime_error("native NLS open contract");
    nlsPath=path;return at(0x900);
}
int unixNlsFd(uint64_t p){if(p!=at(0x900))throw std::runtime_error("native NLS fd object");return actualNlsFd;}
struct NlsCall {
    uint32_t kind;int32_t fd;uint64_t bytes,offset;uint32_t published;
    bool operator==(const NlsCall&)const=default;
};
std::vector<NlsCall> nlsCalls;
uint64_t* nlsMap;void* nlsAllocation;size_t nlsBytes;uint32_t nlsReads,nlsMode;
bool nlsDiagnostic;std::jmp_buf nlsAbort;
uint32_t nlsPublication(){return *nlsMap==at(0x980)?0:!*nlsMap?1:*nlsMap==reinterpret_cast<uint64_t>(nlsAllocation)?2:3;}
ssize_t readNls(int fd,void* output,size_t bytes,off_t offset){
    nlsCalls.push_back({0,fd,bytes,uint64_t(offset),nlsPublication()});++nlsReads;
    const auto result=::pread(fd,output,bytes,offset);
    if(nlsMode>=1&&nlsMode<=4&&nlsReads==nlsMode)return -1;
    if(nlsMode>=5&&nlsMode<=7&&nlsReads==nlsMode-4)std::memset(output,0,2);
    if(nlsMode==9&&nlsReads==3)write(reinterpret_cast<uint64_t>(output),0,uint16_t(1));
    if(nlsMode==10&&nlsReads==4)write(reinterpret_cast<uint64_t>(output),0,uint16_t(0xffff));
    return result;
}
void* allocateNls(size_t bytes){
    if(nlsReads!=3)return std::malloc(bytes);
    nlsCalls.push_back({1,0,bytes,0,nlsPublication()});nlsBytes=bytes;
    return nlsAllocation=nlsMode==8?nullptr:std::malloc(bytes);
}
void fatalNls(const char* format,const char* path){
    nlsDiagnostic=format==reinterpret_cast<const char*>(base()+0x92c50)&&path==nlsPath;
    nlsCalls.push_back({2,0,0,0,nlsPublication()});std::longjmp(nlsAbort,1);
}
struct NlsFailure {};
void bindLeaf(NativeElf& image,const char* name,uint64_t target){
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* address=image.memory+image.symbol(name);
    std::memcpy(address,jump,6);std::memcpy(address+6,&target,8);
}
}
int main(int argc,char** argv)try{
    if(argc!=3)return 2;NativeElf image(argv[1]);imageBase=image.memory;
    const std::array<std::pair<const char*,size_t>,15> roots{{
        {"create_atom_table",0x51},{"set_user_atom_table",0x23a},{"get_user_atom_table",8},
        {"add_atom",0x20e},{"find_atom",0x107},{"grab_atom",0x63},{"release_atom",0xae},{"atom_table_destroy",0x41},
        {"add_atom_asciiz",0x70},{"get_int_atom_value.isra.0",0x55},{"hash_strW",0x72},{"memicmp_strW",0xa4},
        {"alloc_object",0xd1},{"mem_alloc",0x57},{"grab_object",0x16}}};
    std::vector<std::vector<uint8_t>> bodies;
    for(const auto& [name,size]:roots){auto* p=image.memory+image.symbol(name);bodies.emplace_back(p,p+size);}
    const auto nlsRoot=image.symbol("load_intl_file");
    const std::vector<uint8_t> nlsBody(image.memory+nlsRoot,image.memory+nlsRoot+0x42b);
    // The original NLS producer uses an actual readonly FD; the required open policy is controlled.
    actualNlsFd=::open(argv[2],O_RDONLY|O_CLOEXEC);if(actualNlsFd<0)throw std::runtime_error("actual NLS file required");
    image.bind("malloc",&std::malloc);image.bind("free",&std::free);image.bind("realpath",&::realpath);
    image.bind("strrchr",static_cast<char*(*)(char*,int)>(&std::strrchr));image.bind("strlen",&std::strlen);image.bind("strcmp",&std::strcmp);
    image.bind("memcpy",&std::memcpy);image.bind("strcpy",&std::strcpy);image.bind("asprintf",&::asprintf);image.bind("pread",&::pread);
    bindLeaf(image,"open_fd",reinterpret_cast<uint64_t>(&openNls));bindLeaf(image,"get_unix_fd",reinterpret_cast<uint64_t>(&unixNlsFd));
    using NoArgs=uint64_t(*)();
    const auto nlsObject=reinterpret_cast<NoArgs>(image.memory+nlsRoot)();
    if(nlsObject!=at(0x900))throw std::runtime_error("native NLS producer result");
    const auto originalMap=read<uint64_t>(base(),0xb8b78);
    const auto map=InputCaseMap::load(argv[2]);uint64_t checks=0,bad=0;
    auto check=[&](bool value){++checks;if(!value)++bad;};
    check(std::memcmp(reinterpret_cast<void*>(originalMap),map.words().data(),map.words().size_bytes())==0);
    check(std::memcmp(image.memory+nlsRoot,nlsBody.data(),nlsBody.size())==0);
    const auto decoded=InputCaseMap(map.words());check(decoded.words().size_bytes()==map.words().size_bytes());
    check(std::memcmp(decoded.words().data(),map.words().data(),map.words().size_bytes())==0);
    // Retain the original complete NLS root for read/allocation/global/fatal comparisons.
    const auto originalDir=read<uint64_t>(base(),0xb7cc0);
    image.bind("malloc",&allocateNls);image.bind("pread",&readNls);bindLeaf(image,"fatal_error",reinterpret_cast<uint64_t>(&fatalNls));
    uint64_t nlsChecks=0;
    auto nlsCheck=[&](bool value){++nlsChecks;check(value);};
    for(nlsMode=0;nlsMode<11;++nlsMode){
        nlsMap=reinterpret_cast<uint64_t*>(image.memory+0xb8b78);*nlsMap=at(0x980);
        nlsAllocation=nullptr;nlsBytes=0;nlsReads=0;nlsDiagnostic=true;nlsPath=nullptr;nlsCalls.clear();
        bool expectedFailure;
        if(setjmp(nlsAbort)==0){reinterpret_cast<NoArgs>(image.memory+nlsRoot)();expectedFailure=false;}
        else expectedFailure=true;
        const auto expectedCalls=nlsCalls;const auto expectedPublication=nlsPublication();const auto expectedBytes=nlsBytes;
        std::vector<uint8_t> expectedPayload(expectedBytes);
        if(nlsAllocation&&expectedBytes)std::memcpy(expectedPayload.data(),nlsAllocation,expectedBytes);
        nlsCheck(nlsDiagnostic);std::free(nlsAllocation);if(expectedFailure)std::free(const_cast<char*>(nlsPath));
        std::free(reinterpret_cast<void*>(read<uint64_t>(base(),0xb7cc0)));
        uint64_t portableMap=at(0x980);nlsMap=&portableMap;nlsAllocation=nullptr;nlsBytes=0;nlsReads=0;nlsCalls.clear();
        InputCaseMapReadServices parser{
            [](int32_t fd,uint64_t output,uint64_t bytes,uint64_t offset){return int64_t(readNls(fd,reinterpret_cast<void*>(output),size_t(bytes),off_t(offset)));},
            [](uint64_t bytes){return reinterpret_cast<uint64_t>(allocateNls(size_t(bytes)));},
            [&](const char* path){nlsCheck(path==argv[2]);nlsCalls.push_back({2,0,0,0,nlsPublication()});throw NlsFailure{};}
        };
        bool actualFailure=false;uint32_t tableBytes=0;
        try{tableBytes=readInputCaseMap(actualNlsFd,argv[2],portableMap,parser);}catch(const NlsFailure&){actualFailure=true;}
        nlsCheck(actualFailure==expectedFailure);nlsCheck(nlsCalls==expectedCalls);nlsCheck(nlsPublication()==expectedPublication);
        nlsCheck(nlsBytes==expectedBytes);
        nlsCheck(!nlsAllocation||!expectedBytes||std::memcmp(nlsAllocation,expectedPayload.data(),expectedBytes)==0);
        if(!actualFailure){
            nlsCheck(tableBytes==expectedBytes);bool valid=true;
            try{InputCaseMap fromRead(std::span<const uint16_t>(reinterpret_cast<const uint16_t*>(portableMap),tableBytes/2));}
            catch(const std::runtime_error&){valid=false;}
            nlsCheck(valid==(nlsMode==0));
        }
        std::free(nlsAllocation);
        if(bad){std::fprintf(stderr,"NLS parser mismatch mode%u\n",nlsMode);return 1;}
    }
    write(base(),0xb8b78,originalMap);write(base(),0xb7cc0,originalDir);::close(actualNlsFd);
    image.bind("malloc",&allocate);image.bind("free",&deallocate);image.bind("memset",&std::memset);
    write(base()+0xb2340,8,base()+0xb79c0); // relocate the native type pointer, never its metadata
    using One=uint64_t(*)(uint64_t);using Atom=uint32_t(*)(uint64_t,InputUnicodeString*);
    using Grab=uint32_t(*)(uint64_t,uint32_t);using Drop=void(*)(uint64_t,uint32_t);
    const auto nativeCreate=reinterpret_cast<NoArgs>(image.memory+image.symbol("create_atom_table"));
    const auto nativeSet=reinterpret_cast<void(*)(uint64_t)>(image.memory+image.symbol("set_user_atom_table"));
    const auto nativeAdd=reinterpret_cast<Atom>(image.memory+image.symbol("add_atom"));
    const auto nativeFind=reinterpret_cast<Atom>(image.memory+image.symbol("find_atom"));
    const auto nativeGrab=reinterpret_cast<Grab>(image.memory+image.symbol("grab_atom"));
    const auto nativeDrop=reinterpret_cast<Drop>(image.memory+image.symbol("release_atom"));
    const auto nativeDestroy=reinterpret_cast<void(*)(uint64_t)>(image.memory+image.symbol("atom_table_destroy"));
    const auto nativeHash=reinterpret_cast<uint32_t(*)(uint64_t,uint32_t,uint32_t)>(image.memory+image.symbol("hash_strW"));
    const auto nativeCompare=reinterpret_cast<int32_t(*)(uint64_t,uint64_t,uint32_t)>(image.memory+image.symbol("memicmp_strW"));
    const auto nativeInteger=reinterpret_cast<uint32_t(*)(uint64_t,uint32_t)>(image.memory+image.symbol("get_int_atom_value.isra.0"));
    InputObjectServices objects{[](auto bytes){return reinterpret_cast<uint64_t>(allocate(bytes));},[](auto p){deallocate(reinterpret_cast<void*>(p));},{},{},{}};
    InputAtomServices services{[&](auto ops){auto state=objectState();return allocateInputObject(ops,state,objects);},
        [&](auto bytes){auto state=objectState();return allocateInputMemory(bytes,state,objects);},grabInputObject,[](auto p){deallocate(reinterpret_cast<void*>(p));}};
    std::mt19937_64 rng(0x1b3d07de00);uint64_t created=0,registered=0,removed=0,reused=0,failed=0;
    std::array<uint16_t,257> left,right;
    for(unsigned i=0;i<65536;++i){
        left[0]=uint16_t(i);left[1]=uint16_t(rng());right[0]=uint16_t(i);right[1]=uint16_t(rng());
        const auto l=reinterpret_cast<uint64_t>(left.data()),r=reinterpret_cast<uint64_t>(right.data());
        const auto bytes=uint32_t(i%5),buckets=uint32_t(i%67+1);
        check(nativeHash(l,bytes,buckets)==hashInputUnicode({l,bytes},buckets,map));
        check(nativeCompare(l,r,bytes)==compareInputUnicode(l,r,bytes,map));
    }
    for(unsigned trial=0;trial<600;++trial){
        for(unsigned i=0;i<arena.size();i+=8)write(at(i),0,rng());
        objectList()={base()+0xb7920,base()+0xb7920};current()=trial%11?at(0):0;error()=uint32_t(rng());user()=0;
        write(base()+0xb79c0,0x28,uint32_t(rng()));write(base()+0xb79c0,0x30,uint32_t(rng()));
        cursor=0x1000;allocationCall=0;failAt=trial%13?0:trial%31+1;
        const auto before=arena;const auto beforeGlobals=globals();calls.clear();
        const auto expected=nativeCreate();if(expected&&trial%3)nativeSet(expected);
        const auto expectedArena=arena;const auto expectedGlobals=globals();const auto expectedCalls=calls;
        arena=before;restore(beforeGlobals);calls.clear();auto state=objectState();
        const auto actual=createInputAtomTable(base()+0xb2340,services);
        if(actual&&trial%3)setInputUserAtomTable(actual,base()+0xb2340,user(),state,map,services);
        check(actual==expected);check(arena==expectedArena);check(globals()==expectedGlobals);check(calls==expectedCalls);
        if(actual)++created;if(user())++registered;if(failAt)++failed;
        if(bad){std::fprintf(stderr,"atom cold mismatch trial%u calls%zu/%zu\n",trial,calls.size(),expectedCalls.size());return 1;}
    }
    // Retain a genuinely created table across add/find/reference/remove operations.
    arena.fill(0x93);objectList()={base()+0xb7920,base()+0xb7920};current()=at(0);error()=0;user()=0;
    write(base()+0xb79c0,0x28,uint32_t(0));write(base()+0xb79c0,0x30,uint32_t(0));
    cursor=0x1000;allocationCall=0;failAt=0;calls.clear();const auto table=nativeCreate();nativeSet(table);calls.clear();
    const char16_t* names[]={u"Message",u"message",u"CustomClass",u"CUSTOMCLASS",u"\u00e4\u03c2",u"\u00c4\u03a3",u"#0",u"#49151",u"#49152",u"#123",u"",u"#",u"#x"};
    for(unsigned trial=0;trial<5000;++trial){
        const auto selected=trial%std::size(names);const auto* text=names[selected];const auto count=std::char_traits<char16_t>::length(text);
        InputUnicodeString name{reinterpret_cast<uint64_t>(text),uint32_t(count*2)};
        if(trial%79==0){left.fill(uint16_t(rng()));name={reinterpret_cast<uint64_t>(left.data()),512};}
        current()=trial%11?at(0):0;error()=uint32_t(rng());failAt=trial%23?0:allocationCall+1;
        const auto mode=trial%5;uint32_t atom=0xc000u+uint32_t(rng()%(read<uint32_t>(table,0x48)+2));
        if(trial%7==0)atom=uint32_t(rng()%0xc000u);
        const auto target=trial%37?table:uint64_t(0);
        const auto before=arena;const auto beforeGlobals=globals();calls.clear();uint32_t expected=0;
        if(mode==0)expected=nativeAdd(table,&name);else if(mode==1)expected=nativeFind(table,&name);
        else if(mode==2)expected=nativeGrab(target,atom);else if(mode==3)nativeDrop(target,atom);
        else expected=nativeInteger(name.data,name.bytes);
        const auto expectedArena=arena;const auto expectedGlobals=globals();const auto expectedCalls=calls;
        arena=before;restore(beforeGlobals);calls.clear();auto state=objectState();uint32_t actual=0;
        if(mode==0)actual=addInputAtom(table,name,state,map,services);else if(mode==1)actual=findInputAtom(table,name,state,map);
        else if(mode==2)actual=grabInputAtom(target,atom,state);else if(mode==3)releaseInputAtom(target,atom,state,services);
        else actual=integerInputAtom(name);
        check(actual==expected);check(arena==expectedArena);check(globals()==expectedGlobals);check(calls==expectedCalls);
        if(mode==3&&!calls.empty())++removed;if(mode==0&&actual&&calls.empty())++reused;
        if(bad){std::fprintf(stderr,"atom retained mismatch trial%u mode%u\n",trial,mode);return 1;}
    }
    const auto before=arena;const auto beforeGlobals=globals();calls.clear();nativeDestroy(table);
    const auto expectedArena=arena;const auto expectedGlobals=globals();const auto expectedCalls=calls;
    arena=before;restore(beforeGlobals);calls.clear();destroyInputAtomTable(table,base()+0xb2340,services);
    check(arena==expectedArena);check(globals()==expectedGlobals);check(calls==expectedCalls);
    for(unsigned i=0;i<roots.size();++i)check(std::memcmp(image.memory+image.symbol(roots[i].first),bodies[i].data(),bodies[i].size())==0);
    check(std::memcmp(image.memory+nlsRoot,nlsBody.data(),nlsBody.size())==0);
    InputAtomStorage storage;check(storage.userTable()==0);
    std::free(reinterpret_cast<void*>(originalMap));std::free(reinterpret_cast<void*>(read<uint64_t>(base(),0xb7cc0)));
    std::printf("input_atoms cold600 retained5000 unicode65536 checks%llu mismatches%llu created%llu registered%llu removed%llu reused%llu failed%llu NLS%zu parser11/%llu\n",
        (unsigned long long)checks,(unsigned long long)bad,(unsigned long long)created,(unsigned long long)registered,
        (unsigned long long)removed,(unsigned long long)reused,(unsigned long long)failed,map.words().size_bytes(),(unsigned long long)nlsChecks);return bad?1:0;
}catch(const std::exception& e){std::fprintf(stderr,"input atoms: %s\n",e.what());return 2;}
