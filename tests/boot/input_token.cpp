// Intact native token parents and object/memory helpers; compare whole ownership and service order.
#include "input_token.h"
#include "native_elf.h"
#include <csetjmp>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <random>
#include <unistd.h>

namespace {
using namespace tse::boot;
uint8_t* imageBase;
std::vector<uint8_t> arena;
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
uint64_t base(){return reinterpret_cast<uint64_t>(imageBase);}
uint64_t at(unsigned off){return reinterpret_cast<uint64_t>(arena.data())+off;}
uint64_t& current(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8b18);}
uint32_t& error(){return *reinterpret_cast<uint32_t*>(imageBase+0xb8b10);}
uint64_t& luid(){return *reinterpret_cast<uint64_t*>(imageBase+0xb7c58);}
auto& localSid(){return *reinterpret_cast<std::array<uint8_t,28>*>(imageBase+0xb7c60);}
auto& objects(){return *reinterpret_cast<std::array<uint64_t,2>*>(imageBase+0xb7920);}
auto& type(){return *reinterpret_cast<std::array<uint8_t,56>*>(imageBase+0xb7c20);}
struct Globals {
    uint64_t current,luid;
    uint32_t error;
    std::array<uint8_t,28> sid;
    std::array<uint64_t,2> objects;
    std::array<uint8_t,56> type;
    bool operator==(const Globals&)const=default;
};
Globals globals(){return {current(),luid(),error(),localSid(),objects(),type()};}
void restore(const Globals& g){current()=g.current;luid()=g.luid;error()=g.error;localSid()=g.sid;objects()=g.objects;type()=g.type;}
struct Event {
    unsigned kind;
    std::array<uint64_t,4> args;
    std::string text;
    decltype(arena) memory;
    Globals globals;
    bool operator==(const Event&)const=default;
};
std::vector<Event> events;
unsigned trial,mode,allocations,failAllocation,next,uidCalls;
bool mutate,valid,openMissing,realFile;
bool security;
uint32_t uid1,uid2,readCount;
int32_t serviceError,setResult;
FILE* actualFile;
sigjmp_buf escape;
int escaped;
uint64_t (*parseNative)(const char*,char**,int);
void event(unsigned kind,std::array<uint64_t,4> args={},std::string text={}){events.push_back({kind,args,std::move(text),arena,globals()});}
void* allocate(size_t bytes){
    event(0,{bytes});++allocations;
    if(mutate){
        luid()^=uint64_t(allocations)*0x100000005ULL;
        write(at(0x680),8,read<uint32_t>(at(0x680),8)^allocations);
        write(at(0xa00),0,read<uint32_t>(at(0xa00))^allocations);
        write(at(0xa00),8,read<uint32_t>(at(0xa00),8)^2u);
        write(at(0x400),0xc,read<uint32_t>(at(0x400),0xc)^allocations);
        if(security&&mode==1){
            write(at(0xd000),0,read<uint32_t>(at(0xd000))^4u);
            write(at(0x1000),0x28,at(0x6000));
        }
    }
    if(allocations==failAllocation)return nullptr;
    const auto slot=security?0x800u:0x180u;
    if(security&&bytes>slot)return nullptr;
    if(bytes>slot||next+slot>arena.size())throw std::runtime_error("token fixture allocation range");
    auto* p=reinterpret_cast<void*>(at(next));next+=slot;return p;
}
void deallocate(void* p){event(1,{reinterpret_cast<uint64_t>(p)});}
void freeKernel(uint64_t p){event(2,{p});}
void unlinkName(uint64_t p){event(3,{p});}
uint32_t userId(){event(4);return realFile?getuid():(uidCalls++?uid2:uid1);}
int32_t validDescriptor(uint64_t p,uint32_t bytes){event(5,{p,bytes});return valid;}
int32_t setDescriptor(uint64_t p,uint64_t sd,uint32_t info,uint64_t token){
    event(6,{p,sd,info,token});if(p)write(p,0xb4,read<uint32_t>(p,0xb4)^0x56321u);return setResult;
}
void* openFile(const char* path,const char* access){
    event(7,{},std::string(path)+"|"+access);
    if(realFile){actualFile=std::fopen(path,access);return actualFile;}
    serviceError=EACCES;return openMissing?nullptr:reinterpret_cast<void*>(at(0x1200));
}
size_t readFile(void* p,size_t size,size_t count,FILE* file){
    // The actual FILE allocation is owned by libc; only its identity is normalized in the observer.
    if(realFile&&file!=actualFile)throw std::runtime_error("token original FILE owner");
    event(8,{size,count,realFile?uint64_t(1):reinterpret_cast<uint64_t>(file)});
    if(realFile)return std::fread(p,size,count,file);
    if(size!=1||count!=16||file!=reinterpret_cast<FILE*>(at(0x1200)))throw std::runtime_error("token original read ABI");
    std::memcpy(p,reinterpret_cast<void*>(at(0x1300)),readCount);serviceError=EIO;return readCount;
}
int closeFile(FILE* file){
    event(9,{realFile?uint64_t(1):reinterpret_cast<uint64_t>(file)});
    if(realFile)return std::fclose(file);serviceError=EBADF;return -1;
}
uint64_t parse(const char* p,char** end,int radix){
    event(10,{uint64_t(radix),reinterpret_cast<uint64_t>(end)},std::string(p));
    return parseNative(p,end,radix);
}
int* errorNumber(){event(11);if(realFile)serviceError=errno;return &serviceError;}
char* errorString(int number){event(12,{uint32_t(number)});return std::strerror(number);}
int print(FILE* stream,const char* format,const char* message){
    if(stream!=stderr)throw std::runtime_error("token original error stream");
    event(13,{},std::string(format)+"|"+message);return 0;
}
void assertion(const char* expression,const char*,unsigned line,const char*){
    event(14,{line},expression);escaped=int(line);siglongjmp(escape,1);
}
void fault(int){escaped=-1;siglongjmp(escape,1);}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* p=image.memory+image.symbol(name);
    std::memcpy(p,jump,6);std::memcpy(p+6,&target,8);
}
InputTokenState state(){return {luid(),localSid(),base()+0xb6ae0,{objects(),current(),error()}};}
}
int main(int argc,char** argv)try{
    if(argc!=2&&!(argc==3&&std::string(argv[2])=="--security"))return 2;
    security=argc==3;arena.resize(security?0x30000:0x7000);NativeElf image(argv[1]);imageBase=image.memory;
    std::vector<std::pair<const char*,size_t>> roots{
        {"token_create_admin",0x3e4},{"create_default_dacl.constprop.0",0x6b},{"create_token",0x2ac},
        {"token_assign_label",0xe6},{"init_user_sid",0xfd},{"alloc_object",0xd1},{"mem_alloc",0x57},
        {"memdup",0x58},{"grab_object",0x16},{"release_object",0x8e},{"token_destroy",0xa5}};
    if(security)for(auto root:{std::pair{"sd_is_valid",size_t(0x11a)},std::pair{"acl_is_valid",size_t(0x7b)},
        std::pair{"set_sd_defaults_from_token",size_t(0x4a)},std::pair{"set_sd_from_token_internal",size_t(0x5cf)},
        std::pair{"replace_security_labels",size_t(0x308)},std::pair{"token_get_default_dacl",size_t(8)},
        std::pair{"token_get_owner",size_t(8)},std::pair{"token_get_primary_group",size_t(8)},
        std::pair{"token_get_kernel_obj_list",size_t(5)},std::pair{"free_kernel_objects",size_t(0x12e)},
        std::pair{"unlink_named_object",size_t(0x4e)},std::pair{"token_get_session_id",size_t(7)}})roots.push_back(root);
    std::vector<std::vector<uint8_t>> bodies;
    for(const auto& [name,size]:roots){auto* p=image.memory+image.symbol(name);bodies.emplace_back(p,p+size);}
    parseNative=reinterpret_cast<decltype(parseNative)>(dlsym(RTLD_DEFAULT,"__isoc23_strtoull"));
    if(!parseNative)throw std::runtime_error("installed native unsigned parser required");
    image.bind("malloc",&allocate);image.bind("free",&deallocate);image.bind("memset",&std::memset);image.bind("memcpy",&std::memcpy);
    image.bind("getuid",&userId);image.bind("fopen",&openFile);image.bind("fread",&readFile);image.bind("fclose",&closeFile);
    image.bind("__isoc23_strtoull",&parse);image.bind("__errno_location",&errorNumber);image.bind("strerror",&errorString);
    image.bind("fprintf",&print);image.bind("__assert_fail",&assertion);
    if(!security){bindLeaf(image,"free_kernel_objects",reinterpret_cast<uint64_t>(&freeKernel));bindLeaf(image,"unlink_named_object",reinterpret_cast<uint64_t>(&unlinkName));}
    if(!security){bindLeaf(image,"sd_is_valid",reinterpret_cast<uint64_t>(&validDescriptor));bindLeaf(image,"set_sd_defaults_from_token",reinterpret_cast<uint64_t>(&setDescriptor));}
    // Only actual native metadata pointers are relocated; token parents and destructor remain intact.
    write(base(),0xb6ae8,base()+0xb7c20);write(base(),0xb6b80,base()+0x68370);write(base(),0xb7dc0,reinterpret_cast<uint64_t>(stderr));
    if(security)write(base(),0xb6b70,base()+0x68290);
    const auto coldSid=localSid();const auto coldLuid=luid();
    InputObjectStorage objectStorage;uint64_t coldCurrent=0;uint32_t coldError=0;InputTokenStorage tokenStorage;
    auto cold=tokenStorage.state(base()+0xb6ae0,objectStorage.objects(coldCurrent,coldError));
    if(cold.localUserSid!=coldSid||cold.previousLuid!=coldLuid)throw std::runtime_error("token installed cold globals");
    using Admin=uint64_t(*)(uint32_t,uint32_t,uint32_t,uint32_t);
    using Token=uint64_t(*)(uint32_t,uint32_t,uint64_t,uint64_t,uint32_t,uint64_t,uint32_t,uint64_t,uint64_t,uint32_t,uint32_t,uint32_t);
    using One=uint64_t(*)();using Label=int32_t(*)(uint64_t,uint64_t);using Drop=void(*)(uint64_t);
    const auto admin=reinterpret_cast<Admin>(image.memory+image.symbol("token_create_admin"));
    const auto token=reinterpret_cast<Token>(image.memory+image.symbol("create_token"));
    const auto dacl=reinterpret_cast<One>(image.memory+image.symbol("create_default_dacl.constprop.0"));
    const auto label=reinterpret_cast<Label>(image.memory+image.symbol("token_assign_label"));
    const auto init=reinterpret_cast<void(*)()>(image.memory+image.symbol("init_user_sid"));
    const auto destroy=reinterpret_cast<Drop>(image.memory+image.symbol("token_destroy"));
    const auto release=reinterpret_cast<Drop>(image.memory+image.symbol("release_object"));
    InputTokenServices services;
    services.objects={[](auto bytes){return reinterpret_cast<uint64_t>(allocate(bytes));},
        [](auto p){deallocate(reinterpret_cast<void*>(p));},freeKernel,unlinkName,
        [&](auto code,auto p){if(code!=base()+0x68370)throw std::runtime_error("token actual destructor ID");destroy(p);}};
    services.userId=userId;services.validDescriptor=validDescriptor;services.setDescriptor=setDescriptor;
    services.openFile=[](auto p,auto m){return reinterpret_cast<uint64_t>(openFile(p,m));};
    services.readFile=[](auto p,auto s,auto n,auto f){return readFile(p,s,n,reinterpret_cast<FILE*>(f));};
    services.closeFile=[](auto f){return closeFile(reinterpret_cast<FILE*>(f));};services.parseUnsigned=parse;
    services.errorNumber=[](){return *errorNumber();};services.errorString=errorString;
    services.logError=[](auto fmt,auto msg){print(stderr,fmt,msg);};
    InputObjectCleanupServices cleanup;
    if(security){
        cleanup.kernelList=[](auto code,auto object){
            if(code!=base()+0x68290)throw std::runtime_error("token actual kernel-list identity");return inputTokenKernelObjectList(object);
        };
        services.objects.freeKernelObjects=[&](auto p){freeInputKernelObjects(p,cleanup);};
        services.objects.unlinkNamedObject=[&](auto p){unlinkInputNamedObject(p,cleanup);};
        services.objects.destroy=[&](auto code,auto p){
            if(code!=base()+0x68370)throw std::runtime_error("token actual destroy identity");destroyInputToken(p,base()+0xb6ae0,services.objects);
        };
        services.validDescriptor=validInputSecurityDescriptor;
        services.setDescriptor=[&](auto object,auto descriptor,auto info,auto token){
            auto s=state();return setInputSecurityDefaults(object,descriptor,info,token,s.objects,services.objects);
        };
        const auto nativeValid=reinterpret_cast<int32_t(*)(uint64_t,uint32_t)>(image.memory+image.symbol("sd_is_valid"));
        const auto nativeSet=reinterpret_cast<int32_t(*)(uint64_t,uint64_t,uint32_t,uint64_t)>(image.memory+image.symbol("set_sd_defaults_from_token"));
        const auto nativeMerge=reinterpret_cast<uint64_t(*)(uint64_t,uint64_t,uint32_t,uint64_t)>(image.memory+image.symbol("set_sd_from_token_internal"));
        const auto nativeKernelList=reinterpret_cast<uint64_t(*)(uint64_t)>(image.memory+image.symbol("token_get_kernel_obj_list"));
        const auto nativeSession=reinterpret_cast<uint32_t(*)(uint64_t)>(image.memory+image.symbol("token_get_session_id"));
        std::signal(SIGSEGV,fault);std::mt19937_64 rng(0x688f03e530);uint64_t checks=0,bad=0,positives=0,zero=0,invalid=0,overflow=0,files=0,direct=0;
        bool mergeOnly=false;
        auto check=[&](bool value,const char* what){++checks;if(!value){++bad;if(bad<8)std::fprintf(stderr,"security trial%u mode%u %s\n",trial,mode,what);}};
        auto acl=[&](uint64_t p,uint32_t seed){
            const auto count=seed%5;write(p,0,uint8_t(2+seed%4));write(p,4,uint16_t(count));uint32_t bytes=8;auto entry=p+8;
            for(unsigned i=0;i<count;++i){
                const auto size=uint16_t(20+4*((seed+i)%4));write(entry,0,uint8_t((seed+i)%5==4?17:(seed+i)%4));
                write(entry,2,size);write(entry,8,uint16_t(1|uint16_t((size-16)/4)<<8));entry+=size;bytes+=size;
            }
            write(p,2,uint16_t(bytes));return bytes;
        };
        auto descriptor=[&](uint64_t p,uint32_t seed){
            const uint32_t owner=seed%3?12+4*(seed%4):0,group=seed%4?12+4*((seed+1)%4):0;
            write(p,0,uint32_t(rng()));write(p,4,owner);write(p,8,group);
            if(owner)write(p+20,0,uint16_t(1|uint16_t((owner-8)/4)<<8));
            if(group)write(p+20+owner,0,uint16_t(1|uint16_t((group-8)/4)<<8));
            const auto sacl=seed%5?acl(p+20+owner+group,seed):0;
            const auto dacl=seed%6?acl(p+20+owner+group+sacl,seed+2):0;
            write(p,0xc,sacl);write(p,0x10,dacl);return 20u+owner+group+sacl+dacl;
        };
        for(trial=0;trial<6000;++trial){
            for(auto& byte:arena)byte=uint8_t(rng());mode=trial%4;
            current()=trial%3?at(0):0;error()=uint32_t(rng());luid()=rng();localSid()=coldSid;
            objects()={base()+0xb7920,base()+0xb7920};write(base()+0xb7c20,0x28,uint32_t(7));write(base()+0xb7c20,0x30,uint32_t(12));
            for(auto p:{at(0x400),at(0x480)}){write(p,0,uint16_t(0x501));write(p,6,uint16_t(0x500));}
            write(at(0x1000),0x28,trial%3?at(0x2000):0);write(at(0x1000),0x90,at(0x400));write(at(0x1000),0x98,at(0x480));
            write(at(0x1000),0xa8,at(0x6000));acl(at(0x6000),uint32_t(rng()));
            descriptor(at(0x2000),trial/4+3);auto bytes=descriptor(at(0xd000),trial/4);
            if(trial%17==1)write(at(0x1000),0x28,at(0xd000)); // old/input owner alias
            uint32_t information=trial/4%32;uint64_t token=trial%11?at(0x1000):0;
            if(mode==0){
                switch(trial/4%14){
                case 0:bytes=19;break;case 1:write(at(0xd000),4,uint32_t(0x404));break;
                case 2:write(at(0xd000),8,uint32_t(0x404));break;case 3:write(at(0xd000),0xc,uint32_t(0xffff));break;
                case 4:write(at(0xd000),0x10,uint32_t(0xffff));break;case 5:write(at(0xd000),4,uint32_t(7));break;
                case 6:write(at(0xd000),8,uint32_t(7));break;case 7:write(at(0xd000)+20,1,uint8_t(0xff));break;
                case 8:if(bytes)bytes-=1;break;default:break;
                }
            }
            if(mode==1&&trial%257==1){
                // Valid source-sized entries exceed the native merged ACL's65535-byte cap.
                auto large=[&](uint64_t p,uint16_t length,uint8_t kind){
                    write(p,0,std::array<uint32_t,5>{16,0,0,uint32_t(length)+8,0});
                    write(p,20,uint8_t(2));write(p,24,uint16_t(1));write(p,28,kind);write(p,30,length);
                };
                large(at(0x2000),40000,0);large(at(0xd000),30000,17);write(at(0x1000),0x28,at(0x2000));information=16;
            }
            std::memcpy(reinterpret_cast<void*>(at(0x1300)),"0123456789abcdef",16);
            uid1=uint32_t(rng());uid2=trial%7?uid1:uint32_t(rng());mutate=trial%3==0;valid=true;
            openMissing=false;readCount=16;realFile=mode==3&&trial%97==0;files+=realFile;
            failAllocation=trial%7==0?trial%39+1:0;
            const auto initial=arena;const auto g=globals();
            auto run=[&](bool original){
                events.clear();allocations=uidCalls=0;next=0x18000;escaped=0;serviceError=EAGAIN;uint64_t result=0;
                if(sigsetjmp(escape,1)==0){
                    try{
                        auto s=state();
                        if(mode==0){
                            if(trial%211==0){if(original)destroy(at(0x1000));else destroyInputToken(at(0x1000),base()+0xb6ae0,services.objects);}
                            else result=original?nativeValid(at(0xd000),bytes):validInputSecurityDescriptor(at(0xd000),bytes);
                        }
                        else if(mode==1){
                            if(mergeOnly)result=original?nativeMerge(at(0xd000),read<uint64_t>(at(0x1000),0x28),information,token):
                                mergeInputSecurityDescriptor(at(0xd000),read<uint64_t>(at(0x1000),0x28),information,token,s.objects,services.objects);
                            else result=original?nativeSet(at(0x1000),at(0xd000),information,token):
                                setInputSecurityDefaults(at(0x1000),at(0xd000),information,token,s.objects,services.objects);
                        }
                        else if(mode==2)result=original?label(at(0x1000),at(0x400)):assignInputTokenLabel(at(0x1000),at(0x400),s,services);
                        else{
                            if(original)init();else initializeInputUserSid(s,services);
                            result=original?admin(trial%2,trial,trial%4,trial%3):createInputAdminToken(trial%2,trial,trial%4,trial%3,s,services);
                            if(result){if(original)release(result);else releaseInputObject(result,services.objects);}
                        }
                    }catch(const std::logic_error& e){
                        if(std::string(e.what()).find("sd_is_valid")!=std::string::npos){event(14,{0x2fb},"sd_is_valid( sd, sd_size )");escaped=0x2fb;}
                        else if(std::string(e.what()).find("obj->ops")!=std::string::npos){event(14,{0x1e2},"obj->ops == &token_ops");escaped=0x1e2;}
                        else throw;
                    }
                }
                return result;
            };
            const auto result=run(true);const auto expectedMemory=arena;const auto expectedGlobals=globals();const auto expectedEvents=events;const auto expectedEscape=escaped;
            arena=initial;restore(g);const auto ported=run(false);
            check(result==ported,"return");check(escaped==expectedEscape,"fault");check(arena==expectedMemory,"whole arena");
            check(globals()==expectedGlobals,"globals");check(events==expectedEvents,"service state/order");
            const auto query=trial%2?at(0x1000):uint64_t(-1);
            check(nativeKernelList(query)==inputTokenKernelObjectList(query),"kernel getter");
            check(nativeSession(at(0x1000))==inputTokenSessionId(at(0x1000)),"session getter");
            positives+=result!=0;zero+=result==0;invalid+=mode==0&&result==0;overflow+=expectedGlobals.error==0xc0000077;
            if(mode==1&&!bad){
                mergeOnly=true;arena=initial;restore(g);
                const auto native=run(true);const auto nativeMemory=arena;const auto nativeGlobals=globals();const auto nativeEvents=events;const auto nativeEscape=escaped;
                arena=initial;restore(g);const auto actual=run(false);
                check(native==actual,"direct descriptor ownership return");check(nativeEscape==escaped,"direct descriptor fault");
                check(arena==nativeMemory,"direct descriptor whole arena");check(globals()==nativeGlobals,"direct descriptor globals");
                check(events==nativeEvents,"direct descriptor service state/order");++direct;mergeOnly=false;
            }
            if(bad){
                for(size_t k=0;k<std::min(events.size(),expectedEvents.size());++k)if(!(events[k]==expectedEvents[k])){
                    std::fprintf(stderr,"first event%zu native%u port%u\n",k,expectedEvents[k].kind,events[k].kind);break;}
                for(size_t k=0;k<arena.size();++k)if(arena[k]!=expectedMemory[k]){std::fprintf(stderr,"first byte%zx native%02x port%02x\n",k,expectedMemory[k],arena[k]);break;}
                break;
            }
        }
        for(unsigned k=0;k<roots.size();++k)check(std::memcmp(image.memory+image.symbol(roots[k].first),bodies[k].data(),bodies[k].size())==0,"original body");
        check(positives>3000&&zero>500&&invalid>500&&overflow>0&&files>5,"coverage");
        check(direct==1500,"direct descriptor merge coverage");
        std::printf("descriptor direct %llu roots retain prior6000 inputs; return/ownership/whole-state/order compared\n",(unsigned long long)direct);
        std::printf("security %u cases/%llu whole-state/order checks/%llu mismatches; %llu positive/%llu zero/%llu invalid/%llu overflow/%llu actual files; %zu original bodies intact\n",
            trial,(unsigned long long)checks,(unsigned long long)bad,(unsigned long long)positives,(unsigned long long)zero,
            (unsigned long long)invalid,(unsigned long long)overflow,(unsigned long long)files,roots.size());return bad?1:0;
    }
    std::signal(SIGSEGV,fault);std::mt19937_64 rng(0x6938068490);uint64_t checks=1,bad=0;
    uint64_t created=0,released=0,labels=0,guards=0,failures=0,realFiles=0;
    auto check=[&](bool value,const char* what){++checks;if(!value){++bad;if(bad<12)std::fprintf(stderr,"token trial%u mode%u %s\n",trial,mode,what);}};
    for(trial=0;trial<24000;++trial){
        for(auto& byte:arena)byte=uint8_t(rng());mode=trial%8;
        current()=trial%3?at(0):0;error()=uint32_t(rng());luid()=trial%13?rng():uint64_t(UINT32_MAX-1)|(rng()<<32);
        localSid()=coldSid;write(base()+0xb7c60,0xc,rng());write(base()+0xb7c60,0x14,uint32_t(rng()));
        objects()={base()+0xb7920,base()+0xb7920};write(base()+0xb7c20,0x28,uint32_t(10));write(base()+0xb7c20,0x30,uint32_t(17));
        for(unsigned i=0;i<9;++i){const auto p=at(0x400+i*0x40);write(p,0,uint16_t(0x101|((trial+i)%7)<<8));write(p,6,uint16_t(0x500));}
        for(unsigned i=0;i<8;++i){write(at(0x680+i*16),0,at(0x400+i*0x40));write(at(0x680+i*16),8,uint32_t(rng()));}
        for(unsigned i=0;i<12;++i)write(at(0xa00+i*12),0,std::array<uint32_t,3>{uint32_t(rng()),uint32_t(rng()),uint32_t(rng())});
        write(at(0xc00),2,uint16_t(trial%65));write(at(0xf00),0,rng());
        const char* values[]={"0123456789abcdef","ffffffffffffffff","0000000000000000","  -12345qrstuvxyz","invalid1234abcde","0x1234abcdef5678"};
        std::memcpy(reinterpret_cast<void*>(at(0x1300)),values[trial%6],16);
        InputTokenRequest a{uint32_t(rng()),uint32_t(rng()),at(0x400),at(0x680),uint32_t(trial%9),at(0xa00),uint32_t(trial%13),
            trial%4?at(0xc00):0,trial%3?at(0xf00):0,uint32_t(trial%11),uint32_t(rng()),uint32_t(rng())};
        if(trial%3==0)a.primary=0;
        uid1=uint32_t(rng());uid2=trial%7?uid1:uint32_t(rng());mutate=trial%4==0;valid=trial%23!=0;setResult=trial%11?int32_t(rng()|1):0;
        openMissing=trial%7==0;readCount=trial%5?16:trial%16;realFile=(mode>=6&&trial%101==0);realFiles+=realFile;
        failAllocation=mode==0?(trial%37==0?2:trial%19==0?34:trial%17==0?1:0):trial%5==0?(trial%24)+1:0;
        if(mode==0)valid=true;
        const auto initial=arena;const auto g=globals();
        auto run=[&](bool original){
            events.clear();allocations=uidCalls=0;next=0x1800;serviceError=EAGAIN;escaped=0;uint64_t result=0;
            if(sigsetjmp(escape,1)==0){
                try{
                    auto s=state();
                    if(mode==0){
                        result=original?admin(a.primary,a.impersonation,a.elevation,a.session):createInputAdminToken(a.primary,a.impersonation,a.elevation,a.session,s,services);
                    }else if(mode<=2){
                        result=original?token(a.primary,a.session,a.userSid,a.groups,a.groupCount,a.privileges,a.privilegeCount,
                            a.defaultDacl,a.modifiedId,a.primaryGroup,a.impersonation,a.elevation):createInputToken(a,s,services);
                    }else if(mode<=4){result=uint32_t(original?label(at(0x1000),at(0x400)):assignInputTokenLabel(at(0x1000),at(0x400),s,services));}
                    else if(mode==5)result=original?dacl():createInputDefaultDacl(s,services);
                    else{
                        if(original)init();else initializeInputUserSid(s,services);
                        if(mode==7)result=original?admin(a.primary,a.impersonation,a.elevation,a.session):
                            createInputAdminToken(a.primary,a.impersonation,a.elevation,a.session,s,services);
                    }
                    if(result&&(mode<=2||mode==7)&&trial%2){if(original)release(result);else releaseInputObject(result,services.objects);}
                }catch(const std::logic_error& e){
                    if(std::string(e.what()).find("sd_is_valid")!=std::string::npos){event(14,{0x2fb},"sd_is_valid( sd, sd_size )");escaped=0x2fb;}
                    else if(std::string(e.what()).find("primary_group")!=std::string::npos){event(14,{0x345},"token->primary_group");escaped=0x345;}
                    else throw;
                }
            }
            return result;
        };
        const auto result=run(true);const auto expectedMemory=arena;const auto expectedGlobals=globals();const auto expectedEvents=events;const auto expectedEscape=escaped;
        arena=initial;restore(g);const auto ported=run(false);
        check(result==ported,"return");check(escaped==expectedEscape,"fault");check(arena==expectedMemory,"whole arena");
        check(globals()==expectedGlobals,"whole globals");check(events==expectedEvents,"whole callback state/order");
        if(result&&(mode<=2||mode==7)){++created;if(trial%2)++released;}if(mode<=4&&mode>=3&&result)++labels;
        guards+=expectedEscape>0;failures+=expectedEscape<0||(!result&&mode<=5);
        if(bad){
            for(size_t k=0;k<std::min(events.size(),expectedEvents.size());++k)if(!(events[k]==expectedEvents[k])){
                std::fprintf(stderr,"first event%zu nativekind%u portkind%u\n",k,expectedEvents[k].kind,events[k].kind);break;}
            break;
        }
    }
    for(unsigned k=0;k<roots.size();++k)check(std::memcmp(image.memory+image.symbol(roots[k].first),bodies[k].data(),bodies[k].size())==0,"original body");
    check(created>1000&&released>500&&labels>1000&&guards>100&&failures>500&&realFiles>20,"coverage");
    std::printf("token %u roots/%llu whole-state/order checks/%llu mismatches; %llu created/%llu released/%llu labels/%llu guards/%llu failures/%llu actual files; %zu original bodies intact\n",
        trial,(unsigned long long)checks,(unsigned long long)bad,(unsigned long long)created,(unsigned long long)released,(unsigned long long)labels,
        (unsigned long long)guards,(unsigned long long)failures,(unsigned long long)realFiles,roots.size());return bad?1:0;
}catch(const std::exception& e){std::fprintf(stderr,"token: %s\n",e.what());return 2;}
