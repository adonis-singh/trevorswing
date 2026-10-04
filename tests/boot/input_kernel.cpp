// Intact native server thread and ptid parents; required external services only.
#include "input_kernel.h"
#include "native_elf.h"
#include <cstdio>
#include <random>
#include <tuple>

namespace {
using namespace tse::boot;
uint8_t* imageBase;
std::array<uint8_t,0x1400> arena{};
std::array<std::array<uint64_t,2>,512> idTable{};
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,(void*)(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy((void*)(p+off),&v,sizeof v);}
uint64_t pointer(unsigned off){return reinterpret_cast<uint64_t>(arena.data())+off;}
template<class T>T& global(unsigned off){return *reinterpret_cast<T*>(imageBase+off);}
InputKernelState state(){return {global<uint64_t>(0xb8b18),global<uint32_t>(0xb8b10),
    global<std::array<uint64_t,2>>(0xb7b80),global<int64_t>(0xb8328),
    {global<uint32_t>(0xb83f8),global<uint32_t>(0xb83fc),global<uint32_t>(0xb8400),
     global<uint32_t>(0xb8404),global<uint32_t>(0xb8408),global<uint64_t>(0xb8410)}};}
struct Globals {
    uint64_t current,entries;
    uint32_t error,freeCount,lastFree,nextFree,capacity,used;
    std::array<uint64_t,2> list;
    int64_t time;
    uint16_t machine;
    uint32_t running;
    int64_t timeout;
    bool operator==(const Globals&)const=default;
};
Globals globals(){auto s=state();return {s.currentThread,s.ids.entries,s.error,s.ids.freeCount,s.ids.lastFree,
    s.ids.nextFree,s.ids.capacity,s.ids.used,s.threadList,s.currentTime,
    global<uint16_t>(0xb8a70),global<uint32_t>(0xb8434),global<int64_t>(0xb8390)};}
void globals(Globals v){auto s=state();s.currentThread=v.current;s.ids.entries=v.entries;s.error=v.error;
    s.ids.freeCount=v.freeCount;s.ids.lastFree=v.lastFree;s.ids.nextFree=v.nextFree;s.ids.capacity=v.capacity;
    s.ids.used=v.used;s.threadList=v.list;s.currentTime=v.time;
    global<uint16_t>(0xb8a70)=v.machine;global<uint32_t>(0xb8434)=v.running;global<int64_t>(0xb8390)=v.timeout;}
struct Event {
    unsigned kind;
    std::array<uint64_t,4> args;
    decltype(arena) memory;
    Globals state;
    bool operator==(const Event&)const=default;
};
std::vector<Event> order;
unsigned trial;
bool processTrials=false;
void event(unsigned kind,std::array<uint64_t,4> args={}){order.push_back({kind,args,arena,globals()});}
uint64_t reallocIds(uint64_t old,uint64_t bytes){
    event(0,{old,bytes});if(bytes>sizeof idTable)throw std::runtime_error("fixture ID capacity");
    return trial%17?reinterpret_cast<uint64_t>(idTable.data()):0;
}
int32_t pipeFds(int32_t* output){event(1);if(trial%19==0)return -1;output[0]=53;output[1]=59;return 0;}
int32_t sendFd(uint64_t process,int32_t fd,uint32_t tag){event(2,{process,uint32_t(fd),tag});return trial%23?0:-1;}
void closeFd(int32_t fd){event(3,{uint32_t(fd)});}
void fileError(){event(4);auto s=state();s.error=0xc0000001;if(s.currentThread)write(s.currentThread,0x170,s.error);}
uint64_t allocateThread(uint64_t ops){
    if(ops==reinterpret_cast<uint64_t>(imageBase)+0xb5340){
        event(17);if(trial%29==0)return 0;std::memset(arena.data(),0x55,0x2c8);return pointer(0);
    }
    if(ops!=reinterpret_cast<uint64_t>(imageBase)+0xb67e0)throw std::runtime_error("fixture thread type");
    event(5);if(trial%29==0)return 0;const auto out=pointer(processTrials?0x1000:0);
    std::memset(reinterpret_cast<void*>(out),0x55,0x298);return out;
}
uint64_t grabObject(uint64_t object){event(6,{object});write(object,0,read<uint64_t>(object)+1u);return object;}
void releaseObject(uint64_t object){event(7,{object});write(object,0,read<uint64_t>(object)-1u);}
uint32_t security(uint64_t object,uint64_t sd,uint32_t access,uint64_t token){
    event(8,{object,sd,access,token});write(object,0x268,sd);return trial%31?1:0;
}
uint64_t threadFd(uint64_t ops,int32_t fd,uint64_t owner,uint32_t flags){
    if(ops!=reinterpret_cast<uint64_t>(imageBase)+0xaf700)throw std::runtime_error("fixture fd type");
    event(9,{uint32_t(fd),owner,flags});return trial%37?pointer(0x900):0;
}
uint64_t sync(uint32_t type,uint32_t signaled){event(10,{type,signaled});return trial%41?pointer(0x940):0;}
int32_t inProcess(){event(11);return trial%2?67:-1;}
uint64_t inProcessSync(uint32_t type,uint32_t signaled){event(12,{type,signaled});return trial%43?pointer(0x980):0;}
void fdEvents(uint64_t fd,uint32_t events){event(13,{fd,events});}
void addThread(uint64_t process,uint64_t thread){event(14,{process,thread});write(process,0x68,thread+0x68);}
uint64_t desktopObject(uint64_t process,uint32_t handle,uint32_t access){event(15,{process,handle,access});return trial%47?pointer(0xa00):0;}
void defaultDesktop(uint64_t thread,uint64_t desktop,uint32_t handle){event(16,{thread,desktop,handle});write(thread,0x240,handle);}
uint32_t processSecurity(uint64_t object,uint64_t sd,uint32_t access){event(18,{object,sd,access});return trial%31?1:0;}
uint64_t processFd(uint64_t ops,int32_t fd,uint64_t owner,uint32_t flags){
    if(ops!=(uint64_t)imageBase+0xaf460)return threadFd(ops,fd,owner,flags);
    event(19,{uint32_t(fd),owner,flags});return trial%37?pointer(0x900):0;
}
uint64_t handleTable(uint64_t process,int32_t initialSize){event(20,{process,uint32_t(initialSize)});return trial%53?pointer(0x940):0;}
uint64_t copyTable(uint64_t process,uint64_t parent,uint64_t handles,uint32_t count,const void* standard){
    event(21,{process,parent,handles,count});std::memcpy(reinterpret_cast<void*>(process+0x1e0),standard,12);
    return trial%53?pointer(0x940):0;
}
uint64_t duplicateToken(uint64_t token,uint32_t a2,uint32_t a3,uint64_t a4,uint64_t a5,uint64_t a6,uint64_t a7,uint64_t a8){
    if(a2!=1||a3||a4||a5||a6||a7||a8)throw std::runtime_error("fixture token duplicate arguments");
    event(22,{token,a2,a3,a4});return trial%59?pointer(0x980):0;
}
uint64_t adminToken(uint32_t a1,uint32_t a2,uint32_t a3,uint32_t a4){event(23,{a1,a2,a3,a4});return trial%61?pointer(0x980):0;}
uint32_t tokenSession(uint64_t token){event(24,{token});return trial^0x3792537u;}
void addJob(uint64_t job,uint64_t process){event(25,{job,process});auto s=state();s.error=0;if(s.currentThread)write(s.currentThread,0x170,uint32_t(0));}
void closeMaster(uint32_t arg){event(26,{arg});}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* address=image.memory+image.symbol(name);
    std::memcpy(address,jump,6);std::memcpy(address+6,&target,8);
}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);imageBase=image.memory;
    const InputClientFdOps clientOps;
    if(std::memcmp(image.memory+image.symbol("process_fd_ops"),clientOps.process.data(),sizeof clientOps.process)||
       std::memcmp(image.memory+image.symbol("thread_fd_ops"),clientOps.thread.data(),sizeof clientOps.thread))
        throw std::runtime_error("installed client FD callback schemas changed");
    if(image.symbol("create_thread")!=0x63ad0||image.symbol("alloc_ptid")!=0x3f450||
       image.symbol("thread_ops")!=0xb67e0||read<uint64_t>(reinterpret_cast<uint64_t>(imageBase),0xb67e0)!=0x298)
        throw std::runtime_error("installed thread source changed");
    const std::array<std::pair<uint64_t,size_t>,4> sources{{{0x63ad0,0x465},{0x3f450,0x114},{0x3f850,0x4a8},{0x17725,0x1f}}};
    std::array<std::vector<uint8_t>,4> bodies;
    for(unsigned k=0;k<sources.size();++k)bodies[k]={image.memory+sources[k].first,image.memory+sources[k].first+sources[k].second};
    if(image.symbol("create_process")!=0x3f850||image.symbol("process_ops")!=0xb5340||
       read<uint64_t>((uint64_t)imageBase,0xb5340)!=0x2c8||
       read<uint64_t>((uint64_t)imageBase,0x941e8)!=0x103ffffffff||
       read<std::array<uint32_t,4>>((uint64_t)imageBase,0x94630)!=std::array<uint32_t,4>{2,8,0,0})
        throw std::runtime_error("installed process source/defaults changed");
    const std::pair<const char*,uint64_t> leaves[]={
        {"send_client_fd",(uint64_t)&sendFd},{"file_set_error",(uint64_t)&fileError},{"alloc_object",(uint64_t)&allocateThread},
        {"grab_object",(uint64_t)&grabObject},{"release_object",(uint64_t)&releaseObject},
        {"set_sd_defaults_from_token",(uint64_t)&security},{"create_anonymous_fd",(uint64_t)&processFd},
        {"create_internal_sync",(uint64_t)&sync},{"get_inproc_device_fd",(uint64_t)&inProcess},
        {"create_inproc_internal_sync",(uint64_t)&inProcessSync},{"set_fd_events",(uint64_t)&fdEvents},
        {"add_process_thread",(uint64_t)&addThread},{"get_desktop_obj",(uint64_t)&desktopObject},
        {"set_thread_default_desktop",(uint64_t)&defaultDesktop},{"default_set_sd",(uint64_t)&processSecurity},
        {"alloc_handle_table",(uint64_t)&handleTable},{"copy_handle_table",(uint64_t)&copyTable},
        {"token_duplicate",(uint64_t)&duplicateToken},{"token_create_admin",(uint64_t)&adminToken},
        {"token_get_session_id",(uint64_t)&tokenSession},{"add_job_process",(uint64_t)&addJob},
        {"close_master_socket",(uint64_t)&closeMaster}};
    for(const auto& [name,target]:leaves)bindLeaf(image,name,target);
    image.bind("realloc",&reallocIds);image.bind("pipe",&pipeFds);image.bind("close",&closeFd);
    InputThreadServices services{reallocIds,[](auto& fds){return pipeFds(fds.data());},sendFd,closeFd,fileError,
        [&]{return allocateThread((uint64_t)imageBase+0xb67e0);},grabObject,releaseObject,security,
        [](auto fd,auto owner,auto flags){return threadFd((uint64_t)imageBase+0xaf700,fd,owner,flags);},
        sync,inProcessSync,inProcess,fdEvents,addThread,desktopObject,defaultDesktop};
    auto nativeThread=reinterpret_cast<uint64_t(*)(int32_t,uint64_t,uint64_t)>(image.memory+0x63ad0);
    auto nativeId=reinterpret_cast<uint32_t(*)(uint64_t)>(image.memory+0x3f450);
    std::mt19937_64 rng(0x63ad03f450);
    uint64_t checks=0,threads=0,failed=0,pipeCount=0,desktopCount=0,reused=0,grown=0;
    constexpr unsigned trials=8000;
    for(trial=0;trial<trials;++trial){
        // Preserve the previous8000 inputs/RNG; the new process/thread storage
        // is independent and unused by those retained thread/ID trials.
        for(unsigned k=0;k<0x1000;++k)arena[k]=uint8_t(rng());for(auto& row:idTable)for(auto& q:row)q=rng();
        const auto head=reinterpret_cast<uint64_t>(image.memory+0xb7b80);
        const auto mode=trial%5;
        const uint32_t capacity=mode?16:0,used=mode==1?8:capacity;
        globals({trial%3?pointer(0xc00):0,capacity?reinterpret_cast<uint64_t>(idTable.data()):0,
            uint32_t(rng()),mode==3?512u:mode==4?255u:0u,mode>=3?uint32_t(8+trial%16):0,
            mode>=3?uint32_t(8+trial%16):0,capacity,used,{head,head},int64_t(rng()),0,0,0});
        if(mode>=3)idTable[trial%16][1]=trial%2?0:uint32_t(8+(trial+1)%16);
        write(pointer(0x400),0xf0,uint8_t(trial%13?2:6));
        write(pointer(0x400),0x16c,trial%2?uint32_t(rng()):0);
        const auto beforeArena=arena;const auto beforeIds=idTable;const auto beforeGlobals=globals();
        const int32_t fd=trial%3?71:-1;const auto descriptor=trial%2?pointer(0xb00):0;
        order.clear();const bool isThread=trial<6000;
        const auto expected=isThread?nativeThread(fd,pointer(0x400),descriptor):nativeId(pointer(0));
        const auto expectedArena=arena;const auto expectedIds=idTable;const auto expectedGlobals=globals();const auto expectedOrder=order;
        threads+=isThread&&expected!=0;failed+=isThread&&expected==0;
        reused+=expected!=0&&beforeGlobals.used==beforeGlobals.capacity&&beforeGlobals.nextFree&&beforeGlobals.freeCount>255;
        for(const auto& e:order){pipeCount+=e.kind==1;desktopCount+=e.kind==16;grown+=e.kind==0;}
        arena=beforeArena;idTable=beforeIds;globals(beforeGlobals);order.clear();auto s=state();
        const auto actual=isThread?createInputThread(fd,pointer(0x400),descriptor,s,services):allocateInputProcessId(pointer(0),s,services);
        const bool result=actual==expected,memory=arena==expectedArena,ids=idTable==expectedIds,global=globals()==expectedGlobals,ordered=order==expectedOrder;
        checks+=5;
        if(!(result&&memory&&ids&&global&&ordered)){
            std::fprintf(stderr,"input_kernel trial%u thread%d result%d memory%d IDs%d globals%d order%d\n",trial,isThread,result,memory,ids,global,ordered);
            if(!memory)for(unsigned off=0;off<arena.size();++off)if(arena[off]!=expectedArena[off]){
                std::fprintf(stderr," byte%x expected%02x actual%02x\n",off,expectedArena[off],arena[off]);break;}
            if(!ordered){
                std::fprintf(stderr," events expected%zu actual%zu\n",expectedOrder.size(),order.size());
                for(unsigned k=0;k<std::min(expectedOrder.size(),order.size());++k)if(order[k]!=expectedOrder[k]){
                    const auto& a=order[k];const auto& e=expectedOrder[k];
                    std::fprintf(stderr," event%u kind%u/%u args%d globals%d memory%d\n",k,e.kind,a.kind,e.args==a.args,e.state==a.state,e.memory==a.memory);
                    for(unsigned off=0;off<arena.size();++off)if(a.memory[off]!=e.memory[off]){
                        std::fprintf(stderr," event byte%x expected%02x actual%02x\n",off,e.memory[off],a.memory[off]);break;}
                    for(unsigned j=0;j<4;++j)if(e.args[j]!=a.args[j])std::fprintf(stderr," arg%u expected%llx actual%llx\n",j,(unsigned long long)e.args[j],(unsigned long long)a.args[j]);
                    break;
                }
            }
            return 1;
        }
    }
    InputProcessServices processServices{[&]{return allocateThread((uint64_t)imageBase+0xb5340);},processSecurity,
        [](auto fd,auto process,auto flags){return processFd((uint64_t)imageBase+0xaf460,fd,process,flags);},handleTable,
        [](auto process,auto parent,auto handles,auto count,const auto& standard){return copyTable(process,parent,handles,count,standard.data());},
        duplicateToken,adminToken,tokenSession,addJob,closeMaster};
    InputProcessState processState{global<uint16_t>(0xb8a70),global<uint32_t>(0xb8434),global<int64_t>(0xb8390)};
    using NativeProcess=uint64_t(*)(int32_t,uint64_t,uint32_t,uint64_t,uint64_t,uint64_t,uint32_t,uint64_t);
    auto nativeProcess=reinterpret_cast<NativeProcess>(image.memory+0x3f850);
    uint64_t processes=0,composed=0;
    processTrials=true;
    constexpr unsigned processCount=4000;
    for(unsigned n=0;n<processCount;++n){
        trial=n+1;for(auto& b:arena)b=uint8_t(rng());for(auto& row:idTable)for(auto& q:row)q=rng();
        const auto head=(uint64_t)imageBase+0xb7b80;
        globals({trial%3?pointer(0xc00):0,0,uint32_t(rng()),0,0,0,0,0,{head,head},int64_t(rng()),
            uint16_t(trial%2?0x8664:0xaa64),trial%7?uint32_t(2):0,trial%5?int64_t(rng()):INT64_MAX});
        // No parent table snapshot supplies the created process/thread. Only
        // mandatory external provider inputs inhabit this independent parent.
        write(pointer(0x400),0x100,trial%2?pointer(0x700):0);
        write(pointer(0x700),0x68,trial%3?uint32_t(0x1000):0);
        write(pointer(0x700),0x80,pointer(0x800));
        write(pointer(0x800),0x68,trial%4?uint32_t(0x800):0);write(pointer(0x800),0x80,uint64_t(0));
        const auto parent=trial%3?pointer(0x400):0,sd=trial%2?pointer(0xb00):0,token=trial%5?pointer(0xa00):0;
        const auto flags=uint32_t(trial%8),count=uint32_t(rng());
        const auto beforeArena=arena;const auto beforeIds=idTable;const auto beforeGlobals=globals();
        order.clear();const auto expected=nativeProcess(79,parent,flags,pointer(0xb40),sd,pointer(0xb80),count,token);
        const auto expectedThread=expected&&trial%2?nativeThread(83,expected,0):0;
        const auto expectedArena=arena;const auto expectedIds=idTable;const auto expectedGlobals=globals();const auto expectedOrder=order;
        processes+=expected!=0;composed+=expectedThread!=0;
        arena=beforeArena;idTable=beforeIds;globals(beforeGlobals);order.clear();auto s=state();
        const auto actual=createInputProcess(79,parent,flags,pointer(0xb40),sd,pointer(0xb80),count,token,s,processState,services,processServices);
        const auto actualThread=actual&&trial%2?createInputThread(83,actual,0,s,services):0;
        checks+=6;
        if(actual!=expected||actualThread!=expectedThread||arena!=expectedArena||idTable!=expectedIds||globals()!=expectedGlobals||order!=expectedOrder){
            std::fprintf(stderr,"input process trial%u result%d thread%d arena%d IDs%d globals%d order%d\n",trial,actual==expected,actualThread==expectedThread,
                arena==expectedArena,idTable==expectedIds,globals()==expectedGlobals,order==expectedOrder);
            if(arena!=expectedArena)for(unsigned k=0;k<arena.size();++k)if(arena[k]!=expectedArena[k]){
                std::fprintf(stderr," byte%x expected%02x actual%02x\n",k,expectedArena[k],arena[k]);break;}
            if(order!=expectedOrder)for(unsigned k=0;k<std::min(order.size(),expectedOrder.size());++k)if(order[k]!=expectedOrder[k]){
                std::fprintf(stderr," event%u kind%u/%u args%d globals%d arena%d\n",k,expectedOrder[k].kind,order[k].kind,
                    expectedOrder[k].args==order[k].args,expectedOrder[k].state==order[k].state,expectedOrder[k].memory==order[k].memory);break;}
            return 1;
        }
    }
    for(unsigned k=0;k<sources.size();++k){++checks;if(std::memcmp(bodies[k].data(),image.memory+sources[k].first,sources[k].second))throw std::runtime_error("native parent modified");}
    std::printf("input_kernel:%u intact original thread/ID roots,%llu created/%llu rollback/%llu pipe/%llu Desktop/%llu reused/%llu grow calls;%llu whole-thread+process+arena+ID-bank+globals+order checks/0; fd/object/sync/Desktop providers controlled\n",trials,
        (unsigned long long)threads,(unsigned long long)failed,(unsigned long long)pipeCount,(unsigned long long)desktopCount,
        (unsigned long long)reused,(unsigned long long)grown,(unsigned long long)checks);
    std::printf("input_process:%u native process roots/%llu created/%llu intact process-to-thread chains; old8000 thread/ID inputs retained; token/fd/handle/object providers controlled,job assertion edge uncovered,no runtime seed\n",
        processCount,(unsigned long long)processes,(unsigned long long)composed);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"input_kernel:%s\n",e.what());return 2;}
