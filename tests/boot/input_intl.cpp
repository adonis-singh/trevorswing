// Installed full1067B load_intl_file; only actual external services controlled.
#include "input_intl.h"
#include "native_elf.h"
#include <csetjmp>
#include <cstdio>
#include <random>
#include <set>

namespace {
using namespace tse::boot;
alignas(16) std::array<uint8_t,0x20000> heap;
std::vector<uint8_t> fileBytes;
uint64_t nextByte;
std::set<uint64_t> owned;
std::jmp_buf jump;
unsigned trial,attempt,reads;
std::array<uint64_t,4> directories;uint64_t caseMap;
struct Event {std::string name,text;std::vector<uint64_t> values;bool operator==(const Event&)const=default;};
std::vector<Event> events;
void event(const char* name,std::vector<uint64_t> values={},std::string text={}){events.push_back({name,std::move(text),std::move(values)});}
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
uint64_t allocate(uint64_t bytes){
    event("allocate",{bytes});
    if(bytes>4000&&trial%11==0)return 0;
    if(nextByte+bytes>heap.size())throw std::runtime_error("intl fixture heap range");
    const auto p=reinterpret_cast<uint64_t>(heap.data())+nextByte;nextByte=(nextByte+bytes+15)&~uint64_t(15);
    if(!owned.insert(p).second)throw std::runtime_error("intl fixture allocation alias");return p;
}
void freeMemory(uint64_t p){event("free",{p});if(p&&!owned.erase(p))throw std::runtime_error("intl fixture free ownership");}
uint64_t realPath(const char* path,char* output){
    if(std::strcmp(path,"/proc/self/exe")||output)throw std::runtime_error("intl realpath source changed");event("realPath");
    const std::array<const char*,8> values{"/prefix/server/wineserver","/server/wineserver","/x/bin/wineserver","/p/bin/wineserver","short","/a","/","/a/b/c/server/wineserver"};
    if(trial%9==0)return 0;const auto value=values[trial%values.size()];
    const auto p=allocate(std::strlen(value)+1);std::strcpy(reinterpret_cast<char*>(p),value);return p;
}
int32_t formatPath(uint64_t* output,const char* format,const char* directory){
    if(std::strcmp(format,"%s/l_intl.nls"))throw std::runtime_error("intl format source changed");event("format",{},directory);
    if(trial%13==0&&attempt==0){++attempt;*output=0;return -1;}
    const auto size=std::strlen(directory)+11;*output=allocate(size+1);
    return std::sprintf(reinterpret_cast<char*>(*output),format,directory);
}
uint64_t openFile(uint64_t root,const char* path,uint64_t name,uint64_t bytes,uint32_t flags,uint64_t mode,uint32_t access,uint32_t sharing,uint32_t options){
    if(bytes!=62)throw std::runtime_error("intl NT name bytes changed");
    std::string text(path);text+='|';for(unsigned i=0;i<bytes/2;++i){const auto c=read<uint16_t>(name,i*2);text.push_back(c?char(c):'#');}
    event("open",{root,bytes,flags,read<uint32_t>(mode),access,sharing,options},text);
    write(mode,0,read<uint32_t>(mode)+uint32_t(trial%3));
    const auto thisAttempt=attempt++;
    return trial%17==0||thisAttempt<trial%4?0:0x1234u;
}
int32_t unixFd(uint64_t object){event("unixFd",{object});return 73;}
int64_t readAt(int32_t fd,uint64_t output,uint64_t bytes,uint64_t offset){
    event("read",{uint32_t(fd),bytes,offset});++reads;
    if(offset>fileBytes.size()||bytes>fileBytes.size()-offset)throw std::runtime_error("intl fixture input range");
    std::memcpy(reinterpret_cast<void*>(output),fileBytes.data()+offset,bytes);
    if(trial%7==0&&reads==trial%4+1)return bytes?int64_t(bytes)-1:-1;
    if(bytes==2&&trial%19==0&&reads==trial%3+1)write(output,0,uint16_t(0));
    return int64_t(bytes);
}
void fatal(const char* format,const char* path){
    if(!std::strcmp(format,"failed to load l_intl.nls\n"))event("missing");
    else if(!std::strcmp(format,"invalid format for casemap table %s\n"))event("invalid",{},path);
    else throw std::runtime_error("intl fatal source changed");
    std::longjmp(jump,1);
}
}
int main(int argc,char** argv)try{
    if(argc!=3)throw std::runtime_error("installed wineserver/l_intl data required");
    NativeElf image(argv[1]);std::ifstream input(argv[2],std::ios::binary);if(!input)throw std::runtime_error("installed intl file required");
    fileBytes={std::istreambuf_iterator<char>(input),{}};
    if(image.symbol("load_intl_file")!=0x7e700||image.symbol("nls_dirs.2")!=0xb7cc0||image.symbol("casemap")!=0xb8b78)
        throw std::runtime_error("intl source changed");
    const std::vector<uint8_t> original(image.memory+0x7e700,image.memory+0x7e700+1067);
    const auto base=reinterpret_cast<uint64_t>(image.memory);
    auto patch=[&](const char* name,auto function){const uint8_t code[]{0xff,0x25,0,0,0,0};const auto address=reinterpret_cast<uint64_t>(function);auto* p=image.memory+image.symbol(name);std::memcpy(p,code,6);std::memcpy(p+6,&address,8);};
    patch("open_fd",&openFile);patch("get_unix_fd",&unixFd);patch("fatal_error",&fatal);
    image.bind("realpath",&realPath);image.bind("malloc",&allocate);image.bind("free",&freeMemory);image.bind("asprintf",&formatPath);
    image.bind("pread",&readAt);image.bind("strlen",&std::strlen);image.bind("strrchr",static_cast<char*(*)(char*,int)>(&std::strrchr));
    image.bind("strcmp",&std::strcmp);image.bind("memcpy",&std::memcpy);image.bind("strcpy",&std::strcpy);
    const auto name=image.memory+0x96c80;write(base+0xb20e0,0,reinterpret_cast<uint64_t>(name));
    InputIntlDefinitions defs{reinterpret_cast<const char*>(image.memory+0x92bb8),reinterpret_cast<const char*>(image.memory+0x92c08),{reinterpret_cast<uint64_t>(name),62}};
    InputIntlServices services;services.realPath=[](const char* p){return realPath(p,nullptr);};services.allocate=allocate;services.free=freeMemory;
    services.formatPath=[](uint64_t& p,const char* d){return formatPath(&p,"%s/l_intl.nls",d);};
    services.openFd=[](const InputIntlOpenRequest& r){return openFile(r.root,r.path,r.ntName.data,r.ntName.bytes,r.flags,reinterpret_cast<uint64_t>(&r.mode),r.access,r.sharing,r.options);};
    services.unixFd=unixFd;services.missing=[]{fatal("failed to load l_intl.nls\n",nullptr);};
    services.caseMap={readAt,allocate,[](const char* p){fatal("invalid format for casemap table %s\n",p);}};
    auto native=reinterpret_cast<uint64_t(*)()>(image.memory+0x7e700);
    std::mt19937_64 rng(0x7e70027f80ULL);uint64_t checks=0,success=0,invalid=0,missing=0,totalReads=0,derived=0;
    for(trial=0;trial<2400;++trial){
        for(auto& b:heap)b=uint8_t(rng());const auto before=heap;
        directories={0,base+0x92bb8,base+0x904d8,base+0x904f2};
        if(trial%5==0)directories[1]=0;if(trial%6==0)directories[2]=0;
        const auto beforeDirectories=directories;caseMap=uint64_t(rng());const auto beforeCaseMap=caseMap;
        std::memcpy(image.memory+0xb7cc0,directories.data(),32);write(base+0xb8b78,0,caseMap);
        nextByte=0;owned.clear();events.clear();attempt=reads=0;uint64_t expectedResult=0;bool expectedFault=false;
        if(setjmp(jump)==0)expectedResult=native();else expectedFault=true;
        directories=read<std::array<uint64_t,4>>(base+0xb7cc0);caseMap=read<uint64_t>(base+0xb8b78);
        const auto expectedHeap=heap;const auto expectedEvents=events;const auto expectedOwned=owned;const auto expectedMap=caseMap;const auto expectedDirs=directories;const auto expectedNext=nextByte;
        success+=!expectedFault;derived+=directories[0]!=0;totalReads+=reads;
        for(const auto& e:events){invalid+=e.name=="invalid";missing+=e.name=="missing";}
        heap=before;directories=beforeDirectories;caseMap=beforeCaseMap;nextByte=0;owned.clear();events.clear();attempt=reads=0;
        uint64_t result=0;bool fault=false;InputIntlState state{directories,caseMap};
        if(setjmp(jump)==0)result=loadInputIntlFile(defs,state,services);else fault=true;
        auto check=[&](bool value,const char* label){++checks;if(!value){std::fprintf(stderr,"trial%u %s\n",trial,label);for(const auto& e:events)std::fprintf(stderr,"port %s %s\n",e.name.c_str(),e.text.c_str());for(const auto& e:expectedEvents)std::fprintf(stderr,"exe %s %s\n",e.name.c_str(),e.text.c_str());throw std::runtime_error("intl whole-parent mismatch");}};
        check(result==expectedResult&&fault==expectedFault,"return/fatal");check(events==expectedEvents,"paths/read/allocate/free order");
        check(heap==expectedHeap&&caseMap==expectedMap&&directories==expectedDirs,"whole heap/globals");check(owned==expectedOwned&&nextByte==expectedNext,"ownership");
    }
    ++checks;if(std::memcmp(image.memory+0x7e700,original.data(),original.size()))throw std::runtime_error("intl original parent modified");
    if(!success||!invalid||!missing||!derived)throw std::runtime_error("intl source paths absent");
    // Retain the actual installed table decoder/65536-character validation API.
    const InputCaseMap parsed(fileBytes);++checks;if(parsed.words().empty())throw std::runtime_error("actual parsed case map absent");
    std::printf("input_intl:2400 original1067B roots/%llu state-path-order-ownership checks0;success%llu/invalid%llu/missing%llu/reads%llu/derived%llu; actual FD/physical services controlled, original intact\n",(unsigned long long)checks,(unsigned long long)success,(unsigned long long)invalid,(unsigned long long)missing,(unsigned long long)totalReads,(unsigned long long)derived);return 0;
}catch(const std::exception& e){std::fprintf(stderr,"input_intl:%s\n",e.what());return 2;}
