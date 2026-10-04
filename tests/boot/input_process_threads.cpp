// Intact add_process_thread3fe50 and grab_object3d670, including first-user cancellation.
#include "input_kernel.h"
#include "input_objects.h"
#include "native_elf.h"
#include <cstdio>
#include <random>

namespace {
using namespace tse::boot;
uint8_t* imageBase;
std::array<uint8_t,0x3000> arena;
unsigned trial;
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,(void*)(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy((void*)(p+off),&v,sizeof v);}
template<class T>T& global(unsigned off){return *reinterpret_cast<T*>(imageBase+off);}
uint64_t pointer(unsigned off){return reinterpret_cast<uint64_t>(arena.data())+off;}
void head(uint64_t p){write(p,0,std::array<uint64_t,2>{p,p});}
void append(uint64_t head,uint64_t link){const auto tail=read<uint64_t>(head,8);
    write(link,0,std::array<uint64_t,2>{head,tail});write(tail,0,link);write(head,8,link);}
InputProcessThreadState state(){return {global<std::array<uint64_t,2>>(0xb7a80),
    global<uint32_t>(0xb8434),global<uint32_t>(0xb8430),global<uint64_t>(0xb8420)};}
struct Globals {std::array<uint64_t,2> list;uint32_t running,users;uint64_t timeout;bool operator==(const Globals&)const=default;};
Globals globals(){auto s=state();return {s.processes,s.runningProcesses,s.userProcesses,s.shutdownTimeout};}
void globals(Globals g){auto s=state();s.processes=g.list;s.runningProcesses=g.running;s.userProcesses=g.users;s.shutdownTimeout=g.timeout;}
struct Event {uint64_t timeout;decltype(arena) memory;Globals globals;bool operator==(const Event&)const=default;};
std::vector<Event> events;
void removeTimeout(uint64_t timeout){events.push_back({timeout,arena,globals()});
    if(trial%3==0)state().shutdownTimeout=pointer(0x2800);
    if(trial%5==0)state().userProcesses^=0x7392u;
    if(trial%7==0)write(pointer(0x800),0x184,uint32_t(trial));
}
}
int main(int argc,char** argv)try{
    if(argc!=2)throw std::runtime_error("installed wineserver required");NativeElf image(argv[1]);imageBase=image.memory;
    if(image.symbol("add_process_thread")!=0x3fe50||image.symbol("grab_object")!=0x3d670||
       image.symbol("process_list")!=0xb7a80||image.symbol("user_processes")!=0xb8430||
       image.symbol("running_processes")!=0xb8434||image.symbol("shutdown_timeout")!=0xb8420)
        throw std::runtime_error("installed process association source changed");
    const std::array<std::pair<uint64_t,unsigned>,2> sources{{{0x3fe50,0xb8},{0x3d670,0x16}}};
    std::array<std::vector<uint8_t>,2> bodies;
    for(unsigned i=0;i<sources.size();++i)bodies[i]={image.memory+sources[i].first,image.memory+sources[i].first+sources[i].second};
    const uint8_t jump[]{0xff,0x25,0,0,0,0};const auto callback=reinterpret_cast<uint64_t>(&removeTimeout);
    auto* leaf=image.memory+image.symbol("remove_timeout_user");std::memcpy(leaf,jump,6);std::memcpy(leaf+6,&callback,8);
    InputKernelStorage cold;auto coldState=cold.processThreads();const auto coldHead=reinterpret_cast<uint64_t>(coldState.processes.data());
    if(coldState.processes!=std::array<uint64_t,2>{coldHead,coldHead}||coldState.runningProcesses||coldState.userProcesses||coldState.shutdownTimeout)
        throw std::runtime_error("native cold process storage differs");
    InputProcessThreadServices services{grabInputObject,removeTimeout};
    const auto original=reinterpret_cast<uint64_t(*)(uint64_t,uint64_t)>(image.memory+0x3fe50);
    std::mt19937_64 rng(0x3fe503d670);uint64_t checks=1,cancellations=0,first=0,retained=0;
    for(trial=0;trial<12000;++trial){
        for(auto& b:arena)b=uint8_t(rng());const auto process=pointer(0),thread=pointer(0x800);
        const auto processHead=reinterpret_cast<uint64_t>(image.memory+0xb7a80);
        const auto count=trial%4==0?UINT32_MAX:trial%3?uint32_t(0):uint32_t(2);
        globals({{processHead,processHead},trial%13?uint32_t(rng()):UINT32_MAX,
            trial%3?uint32_t(0):trial%5?uint32_t(rng()):UINT32_MAX,trial%2?pointer(0x2400):uint64_t(0)});
        head(process+0x68);
        if(count){head(pointer(0x1800));append(process+0x68,pointer(0x1800));}
        if(trial%2){head(pointer(0x2000));append(processHead,pointer(0x2000));}
        write(process,0xc4,count);write(process,0xf0,uint8_t(trial%5?0:1));
        write(thread,0,uint32_t(rng()%0x7fffffff));write(pointer(0xc00),0,uint32_t(rng()%0x7fffffff));
        const auto before=arena;const auto beforeGlobals=globals();events.clear();
        const auto expected=original(process,thread);
        const auto expectedSecond=trial%2?original(process,pointer(0xc00)):uint64_t(0);
        const auto expectedMemory=arena;const auto expectedGlobals=globals();const auto expectedEvents=events;
        cancellations+=events.size();first+=!count;retained+=trial%2;
        arena=before;globals(beforeGlobals);events.clear();auto s=state();
        const auto actual=addInputProcessThread(process,thread,s,services);
        const auto second=trial%2?addInputProcessThread(process,pointer(0xc00),s,services):uint64_t(0);
        auto check=[&](bool value,const char* label){++checks;if(!value){std::fprintf(stderr,"trial%u %s\n",trial,label);
            throw std::runtime_error("process association differential mismatch");}};
        check(actual==expected&&second==expectedSecond,"return");check(arena==expectedMemory,"whole memory");
        check(globals()==expectedGlobals,"all globals");check(events==expectedEvents,"callback state/order");
    }
    for(unsigned i=0;i<sources.size();++i){++checks;if(std::memcmp(image.memory+sources[i].first,bodies[i].data(),bodies[i].size()))
        throw std::runtime_error("original process/grab body modified");}
    std::printf("input_process_threads:12000 roots/%llu whole-memory-globals-order-return checks/0;%llu first/%llu retained/%llu cancellations;2 original parents intact, timer provider controlled\n",
        (unsigned long long)checks,(unsigned long long)first,(unsigned long long)retained,(unsigned long long)cancellations);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"input_process_threads:%s\n",e.what());return 2;}
