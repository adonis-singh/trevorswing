// Keep original36650 intact; compare required-service order and retained FD/error state.
#include "input_temporary_file.h"
#include "native_elf.h"
#include "tse/platform_file.h"
#include <array>
#include <bit>
#include <cstdio>
#include <filesystem>
#include <random>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
using namespace tse::boot;
uint8_t* imageBase;
uint64_t checks=0,roots=0,errors=0,directoryChecks=0,directoryChanges=0,fallbacks=0;
void require(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
int32_t& temporary(){return *reinterpret_cast<int32_t*>(imageBase+0xb7820);}
int32_t& server(){return *reinterpret_cast<int32_t*>(imageBase+0xb7adc);}
int32_t& configuration(){return *reinterpret_cast<int32_t*>(imageBase+0xb7ad8);}
struct State {
    int32_t temporary,server,configuration,directory;
    uint32_t error;
    bool operator==(const State&)const=default;
};
int32_t directory;
uint32_t error;
State state(){return {temporary(),server(),configuration(),directory,error};}
void restore(const State& s){temporary()=s.temporary;server()=s.server;configuration()=s.configuration;directory=s.directory;error=s.error;}
struct Call {
    unsigned kind;
    std::array<uint64_t,3> args;
    std::string name;
    State state;
    bool operator==(const Call&)const=default;
};
std::vector<Call> calls;
struct Plan {
    int32_t anonymous=73,created=97,executable[2]={1,1};
    int64_t written[2]={1,1};
    int32_t truncated=0,closed=0,changed=0,unlinked=0;
} plan;
unsigned writes,executableCalls;
bool physical=false;
tse::PlatformFile* actualFile=nullptr;
void event(unsigned kind,std::array<uint64_t,3> args={},const char* name=""){calls.push_back({kind,args,name,state()});}
uint64_t bits(int32_t value){return uint32_t(value);}
int32_t anonymous(const char* name,uint32_t flags){
    require(std::strcmp(name,"wine-mapping")==0&&flags==0x10,"native anonymous name/flags differ");
    event(0,{flags},name);return physical?actualFile->createAnonymous(name,flags).fd:plan.anonymous;
}
int64_t writeZero(int32_t fd,const void* zero,size_t count,int64_t offset){
    require(count==1&&*static_cast<const uint8_t*>(zero)==0,"native positioned zero write differs");
    event(1,{bits(fd),uint64_t(offset),count});
    if(physical)return actualFile->writeZero(fd,uint64_t(offset)).count;
    require(writes<2,"unexpected third parent write");return plan.written[writes++];
}
int32_t truncateFile(int32_t fd,int64_t bytes){
    event(2,{bits(fd),uint64_t(bytes)});
    return physical?(actualFile->truncate(fd,uint64_t(bytes))?-1:0):plan.truncated;
}
int32_t closeFile(int32_t fd){event(3,{bits(fd)});return physical?(actualFile->closeDescriptor(fd)?-1:0):plan.closed;}
int32_t changeDirectory(int32_t fd){
    require(!physical,"unexpected physical directory fallback");event(4,{bits(fd)});
    if(!plan.changed)directory=fd;return plan.changed;
}
int32_t makeTemporary(char* name){
    require(!physical,"actual native directory/name generator is required");
    // Controlled boundary supplies the whole name. No name policy lives in the parent port.
    static constexpr char suppliedName[]="native-temp1234";
    static_assert(sizeof(suppliedName)==16);
    std::memcpy(name,suppliedName,sizeof(suppliedName));event(5,{},name);return plan.created;
}
int32_t executable(){
    require(!physical,"actual directory execution check is required");event(6);
    require(executableCalls<2,"unexpected third directory check");return plan.executable[executableCalls++];
}
int32_t unlinkFile(const char* name){require(!physical,"unexpected physical unlink");event(7,{},name);return plan.unlinked;}
void fileError(){event(8);error=0xc0000100u+uint32_t(calls.size());}
InputTemporaryFileState inputs(){return {temporary(),server(),configuration()};}
InputTemporaryFileServices services(){return {
    anonymous,[](int32_t fd,uint64_t bytes){const uint8_t zero=0;return writeZero(fd,&zero,1,std::bit_cast<int64_t>(bytes));},
    [](int32_t fd,uint64_t bytes){return truncateFile(fd,std::bit_cast<int64_t>(bytes));},
    closeFile,changeDirectory,makeTemporary,executable,unlinkFile,fileError};}
void resetCalls(){calls.clear();writes=0;executableCalls=0;}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* p=image.memory+image.symbol(name);
    std::memcpy(p,jump,6);std::memcpy(p+6,&target,8);
}
using Original=int32_t(*)(uint64_t);
void compare(Original original,uint64_t bytes){
    const auto before=state();resetCalls();const auto expected=original(bytes);
    const auto after=state();const auto sequence=calls;const auto expectedWrites=writes,expectedExecutable=executableCalls;
    for(const auto& call:sequence){errors+=call.kind==8;directoryChecks+=call.kind==6;directoryChanges+=call.kind==4;fallbacks+=call.kind==5;}
    restore(before);resetCalls();auto input=inputs();auto env=services();
    const auto result=createInputTemporaryFile(bytes,input,env);
    require(result==expected,"temporary file return mismatch");
    require(state()==after,"temporary file retained FD/error state mismatch");
    if(calls!=sequence){
        std::fprintf(stderr,"first order mismatch root=%llu bytes=%llx before=%d/%d/%d/cwd%d/error%x native=%zu port=%zu\n",
                     static_cast<unsigned long long>(roots),static_cast<unsigned long long>(bytes),before.temporary,
                     before.server,before.configuration,before.directory,before.error,sequence.size(),calls.size());
        for(const auto* rows:std::array<const std::vector<Call>*,2>{&sequence,&calls})for(const auto& call:*rows)
            std::fprintf(stderr,"%s kind%u args%llx/%llx/%llx name=%s state=%d/%d/%d/cwd%d/error%x\n",
                         rows==&sequence?"native":"port",call.kind,static_cast<unsigned long long>(call.args[0]),
                         static_cast<unsigned long long>(call.args[1]),static_cast<unsigned long long>(call.args[2]),
                         call.name.c_str(),call.state.temporary,call.state.server,call.state.configuration,call.state.directory,call.state.error);
    }
    require(calls==sequence,"temporary file service order/arguments/state mismatch");
    require(writes==expectedWrites&&executableCalls==expectedExecutable,"temporary file retained call counts mismatch");
    ++roots;
}
void guard(unsigned field){
    plan={};plan.anonymous=-1;temporary()=server();
    auto env=services();
    switch(field){
    case 0:env.createAnonymous={};break;
    case 1:plan.anonymous=73;env.writeZero={};break;
    case 2:plan.anonymous=73;env.truncate={};break;
    case 3:plan.anonymous=73;plan.written[0]=-1;env.close={};break;
    case 4:temporary()=configuration();env.changeDirectory={};break;
    case 5:env.makeTemporaryFile={};break;
    case 6:temporary()=-1;env.currentDirectoryExecutable={};break;
    case 7:env.unlink={};break;
    case 8:plan.created=-1;env.fileError={};break;
    default:throw std::runtime_error("guard fixture index");
    }
    resetCalls();auto input=inputs();bool rejected=false;
    try{createInputTemporaryFile(4096,input,env);}catch(const std::logic_error&){rejected=true;}
    require(rejected,"missing reached temporary file service silently replaced");
}
void actualComposition(Original original,const char* scratch){
    std::filesystem::create_directories(scratch);
    const auto dir=open(scratch,O_RDONLY|O_DIRECTORY);require(dir>=0,"actual directory FD acquisition failed");
    tse::PlatformFile backing;actualFile=&backing;physical=true;
    auto input=inputs();auto env=services();const uint64_t page=backing.pageSize();
    for(bool native:{true,false})for(uint64_t bytes:{uint64_t(0),uint64_t(1),page+17,page*2}){
        restore({-1,dir,dir,dir,0x2345});resetCalls();
        const auto before=state();const int32_t fd=native?original(bytes):createInputTemporaryFile(bytes,input,env);
        require(fd>=0&&state()==before,"actual anonymous parent descriptor/state failed");
        require(calls.size()==3&&calls[0].kind==0&&calls[1].kind==1&&calls[2].kind==2,
                "actual anonymous parent call sequence differs");
        require(calls[1].args==std::array<uint64_t,3>{bits(fd),bytes,1}&&
                calls[2].args==std::array<uint64_t,3>{bits(fd),bytes,0},"actual descriptor/size lineage differs");
        struct stat metadata{};require(fstat(fd,&metadata)==0&&uint64_t(metadata.st_size)==bytes,"actual parent file extent differs");
        tse::FileMapping first,second;
        if(bytes){
            first=backing.mapShared(fd,0,bytes);second=backing.mapShared(fd,0,bytes);
            require(first.address&&second.address&&!first.error&&!second.error,"actual parent shared mapping failed");
            const auto* a=static_cast<const uint8_t*>(first.address);const auto* b=static_cast<const uint8_t*>(second.address);
            for(uint64_t k=0;k<bytes;++k)require(a[k]==0&&b[k]==0,"actual parent sparse/zero bytes differ");
            static_cast<uint8_t*>(first.address)[bytes-1]=0x93;
            uint8_t independent=0;require(pread(fd,&independent,1,off_t(bytes-1))==1&&independent==0x93&&b[bytes-1]==0x93,
                                       "actual parent descriptor/shared views disagree");
        }
        require(!backing.closeDescriptor(fd),"caller could not close actual returned FD");
        if(bytes){
            require(static_cast<const uint8_t*>(first.address)[bytes-1]==0x93&&
                    static_cast<const uint8_t*>(second.address)[bytes-1]==0x93,"closed parent FD invalidated live views");
            require(!backing.unmap(first.address)&&!backing.unmap(second.address),"actual parent view teardown failed");
        }
    }
    require(close(dir)==0,"actual directory FD release failed");physical=false;actualFile=nullptr;
}
}
int main(int argc,char** argv)try{
    if(argc!=3)return 2;NativeElf image(argv[1]);imageBase=image.memory;
    require(image.symbol("create_temp_file")==0x36650,"installed parent source identity changed");
    require(temporary()==-1,"installed cold temporary FD is not -1");
    const auto* entry=image.memory+image.symbol("create_temp_file");const std::vector<uint8_t> body(entry,entry+0x180);
    image.bind("memfd_create",&anonymous);image.bind("pwrite",&writeZero);image.bind("ftruncate",&truncateFile);
    image.bind("close",&closeFile);image.bind("fchdir",&changeDirectory);image.bind("unlink",&unlinkFile);
    bindLeaf(image,"make_temp_file",reinterpret_cast<uint64_t>(&makeTemporary));
    bindLeaf(image,"check_current_dir_for_exec",reinterpret_cast<uint64_t>(&executable));
    bindLeaf(image,"file_set_error",reinterpret_cast<uint64_t>(&fileError));
    auto original=reinterpret_cast<Original>(image.memory+image.symbol("create_temp_file"));
    restore({-1,41,62,41,0x7777});
    std::mt19937 random(0x36650);
    // Retain directory and error history across calls; refresh only explicit
    // trial inputs. Non--1 negative FDs and short writes follow native compares.
    const std::array<int32_t,4> descriptors{-1,73,-2,0};
    const std::array<int64_t,4> written{-1,1,0,2};
    const std::array<uint64_t,8> sizes{0,1,4096,4113,0x7fffffff,0x100000000,0x8000000000000000ull,UINT64_MAX};
    for(unsigned trial=0;trial<24000;++trial){
        if(trial%8==0)temporary()=-1;
        if(trial%8==3)temporary()=server();
        if(trial%8==5)temporary()=configuration();
        if(trial%8==7)temporary()=95;
        plan.anonymous=descriptors[random()%descriptors.size()];plan.created=descriptors[random()%descriptors.size()];
        for(unsigned k=0;k<2;++k){plan.written[k]=written[random()%written.size()];plan.executable[k]=int32_t(random()%3)-1;}
        plan.truncated=(random()&1)?-1:0;plan.closed=(random()&1)?-1:0;
        plan.changed=(random()&1)?-1:0;plan.unlinked=(random()&1)?-1:0;
        compare(original,sizes[trial%sizes.size()]);
    }
    for(unsigned field=0;field<9;++field)guard(field);
    // Providers are required only on reached paths: fast memfd does not touch
    // missing directory/name/error services or the native directory cache.
    plan={};resetCalls();auto input=inputs();auto env=services();
    env.changeDirectory={};env.makeTemporaryFile={};env.currentDirectoryExecutable={};env.unlink={};env.fileError={};
    const auto before=state();require(createInputTemporaryFile(17,input,env)==73&&state()==before,"unreached fallback service invoked");
    const auto differentialChecks=checks;
    actualComposition(original,argv[2]);
    require(std::memcmp(entry,body.data(),body.size())==0,"original temporary-file parent changed");
    std::printf("temporary-file roots %llu differential checks %llu errors %llu exec %llu chdir %llu fallback %llu; physical checks %llu; total %llu, 0 mismatches\n",
                static_cast<unsigned long long>(roots),static_cast<unsigned long long>(differentialChecks),
                static_cast<unsigned long long>(errors),static_cast<unsigned long long>(directoryChecks),
                static_cast<unsigned long long>(directoryChanges),static_cast<unsigned long long>(fallbacks),
                static_cast<unsigned long long>(checks-differentialChecks),static_cast<unsigned long long>(checks));
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"temporary-file: %s\n",e.what());return 1;}
