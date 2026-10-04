// Original19f20/2a160 retained; compare complete ownership state and lower-call order.
#include "input_kernel.h"
#include "native_elf.h"
#include <algorithm>
#include <bit>
#include <cstdio>
#include <random>

namespace {
using namespace tse::boot;
uint8_t* imageBase;
alignas(16) std::array<uint8_t,0x6000> arena;
unsigned trial;
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,(void*)(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy((void*)(p+off),&v,sizeof v);}
template<class T>T& global(unsigned off){return *reinterpret_cast<T*>(imageBase+off);}
uint64_t pointer(unsigned off){return reinterpret_cast<uint64_t>(arena.data())+off;}
InputFdState fdState(){return {global<uint64_t>(0xb82f0),global<uint32_t>(0xb82f8),global<uint32_t>(0xb82fc),
    global<uint32_t>(0xb8300),global<uint64_t>(0xb8308),global<uint64_t>(0xb8310),global<int32_t>(0xb7704)};}
struct Globals {
    uint64_t free,descriptors,users;uint32_t capacity,active,used;int32_t poll;
    bool operator==(const Globals&)const=default;
};
Globals globals(){auto s=fdState();return {s.freeList,s.pollDescriptors,s.pollUsers,s.capacity,s.active,s.used,s.pollFd};}
void globals(Globals g){auto s=fdState();s.freeList=g.free;s.pollDescriptors=g.descriptors;s.pollUsers=g.users;
    s.capacity=g.capacity;s.active=g.active;s.used=g.used;s.pollFd=g.poll;}
struct Event {unsigned kind;std::array<uint64_t,3> args;decltype(arena) memory;Globals state;bool operator==(const Event&)const=default;};
std::vector<Event> events;
void event(unsigned kind,std::array<uint64_t,3> args={}){events.push_back({kind,args,arena,globals()});}
void unlink(uint64_t link){const auto next=read<uint64_t>(link),prev=read<uint64_t>(link,8);
    write(next,8,prev);write(prev,0,read<uint64_t>(link));}
void append(uint64_t head,uint64_t link){const auto prev=read<uint64_t>(head,8);
    write(link,0,std::array<uint64_t,2>{head,prev});write(prev,0,link);write(head,8,link);}
void head(uint64_t p){write(p,0,std::array<uint64_t,2>{p,p});}
uint64_t completion(uint64_t fd,uint64_t key){event(0,{fd,key});write(key,0,pointer(0x2600)+trial);return pointer(0x2700);}
void terminate(uint64_t async,uint32_t status){event(1,{async,status});write(async,0xc0,status);}
void release(uint64_t object){event(2,{object});
    if(object>=pointer(0x400)&&object<pointer(0xd00))unlink(object+0x50);
    write(object,0,read<uint32_t>(object)-1u);}
void freeMap(uint64_t mapping,uint64_t address){event(3,{mapping,address});
    if(trial%17==0)write(pointer(0),0x108,pointer(0x2900));}
void removeLock(uint64_t lock,int32_t unixLock){event(4,{lock,uint32_t(unixLock)});unlink(lock+0x58);}
void removeUnixLocks(uint64_t fd,uint64_t start,uint64_t end){event(5,{fd,start,end});}
int32_t pollControl(int32_t poll,int32_t operation,int32_t raw,const void*){
    if(operation!=2)throw std::runtime_error("FD lifetime expects native DEL");event(6,{uint32_t(poll),uint32_t(raw)});
    // Parent saves both slots across epoll_ctl, unlike set_fd_events' reload.
    if(trial%13==0)fdState().pollDescriptors=pointer(0x3800);
    if(trial%19==0)fdState().pollUsers=pointer(0x3c00);
    return trial%7?-1:0;
}
void unlinkClosed(uint64_t inode,uint64_t record){event(7,{inode,record});}
void freeMemory(void* p){event(8,{reinterpret_cast<uint64_t>(p)});}
int32_t closeFd(int32_t fd){event(9,{uint32_t(fd)});return trial%5?-1:0;}
int32_t compareNames(const char* a,const char* b){event(10,{reinterpret_cast<uint64_t>(a),reinterpret_cast<uint64_t>(b)});return std::strcmp(a,b);}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){const auto site=image.symbol(name);
    const uint8_t prefix[]{0xff,0x25,0,0,0,0};std::memcpy(image.memory+site,prefix,6);std::memcpy(image.memory+site+6,&target,8);}
uint64_t setup(std::mt19937_64& rng,bool asyncOnly){
    for(auto& value:arena)value=uint8_t(rng());
    globals({trial%2?pointer(0x3060):0,pointer(0x3400),pointer(0x3000),16,trial%31+1,trial%16,
        trial%4?int32_t(79):int32_t(-1)});
    const auto fd=pointer(0);
    for(unsigned off:{0x60,0x80,0xd8,0xe8,0xf8})head(fd+off);
    unsigned node=0;
    for(unsigned queue=0;queue<3;++queue){
        const auto list=fd+0xd8+queue*16;
        const unsigned count=asyncOnly?((trial+queue)%4):(trial%7==0?(trial+queue)%3:0);
        for(unsigned i=0;i<count;++i){const auto p=pointer(0x400+node++*0x100);
            write(p,0,uint32_t(2));write(p,0xd8,trial%2?pointer(0x2700):uint64_t(0));
            write(p,0x78,fd);write(p,0x70,list);append(list,p+0x50);}
    }
    write(fd,0x90,trial%3?pointer(0x2800):uint64_t(0));write(fd,0x98,pointer(0x2a00));
    write(fd,0x108,trial%2?pointer(0x2900):uint64_t(0));
    for(unsigned i=0;i<trial%3;++i){const auto p=pointer(0xe00+i*0x100);
        const uint64_t start=trial%29==0?UINT64_MAX:rng()%100,end=trial%31==0?0:start+rng()%100;
        write(p,0x80,start);write(p,0x88,end);append(fd+0x80,p+0x58);}
    const int32_t index=trial%11?int32_t(trial%8):int32_t(-1);write(fd,0xd0,index);
    if(index>=0){write(pointer(0x3000),index*8,fd);
        write(pointer(0x3400),index*8,uint64_t(trial%5?uint32_t(97):UINT32_MAX));}
    write(fd,0xc4,trial%6?int32_t(97):int32_t(-1));write(fd,0xb8,trial%3?pointer(0x2500):uint64_t(0));
    write(fd,0x50,trial%4?pointer(0x2400):uint64_t(0));
    write(fd,0xb0,trial%2?pointer(0x2200):uint64_t(0));
    const auto inode=pointer(0x1800),record=pointer(0x1a00);write(fd,0x58,trial%2?inode:uint64_t(0));
    write(fd,0x70,record);head(inode+0x78);head(inode+0x88);
    if(trial%2){append(inode+0x78,fd+0x60);if(trial%5==0){head(pointer(0x2100));append(inode+0x78,pointer(0x2100));}}
    write(record,0x10,trial%7?int32_t(101):int32_t(-1));write(record,0x14,uint32_t((trial/2)%4));
    write(record,0x18,pointer(0x1b00));std::strcpy((char*)pointer(0x1b00),"real-native-name");
    const auto closed=pointer(0x1c00);write(closed,0x18,pointer(0x1e00));
    std::strcpy((char*)pointer(0x1e00),trial%3?"another-name":"real-native-name");
    if(trial%4)append(inode+0x88,closed);
    return asyncOnly?fd+0xd8:fd;
}
}
int main(int argc,char** argv)try{
    if(argc!=2)throw std::runtime_error("installed wineserver required");NativeElf image(argv[1]);imageBase=image.memory;
    const std::array<std::pair<const char*,unsigned>,3> roots{{{"fd_destroy",0x34c},{"free_async_queue",0xa9},{"fd_destroy.cold",0x3e}}};
    std::array<std::vector<uint8_t>,3> bodies;for(unsigned i=0;i<roots.size();++i){const auto p=image.memory+image.symbol(roots[i].first);
        bodies[i]={p,p+roots[i].second};}
    bindLeaf(image,"fd_get_completion",reinterpret_cast<uint64_t>(&completion));
    bindLeaf(image,"async_terminate",reinterpret_cast<uint64_t>(&terminate));
    bindLeaf(image,"release_object",reinterpret_cast<uint64_t>(&release));
    bindLeaf(image,"free_map_addr",reinterpret_cast<uint64_t>(&freeMap));
    bindLeaf(image,"remove_lock",reinterpret_cast<uint64_t>(&removeLock));
    bindLeaf(image,"remove_unix_locks",reinterpret_cast<uint64_t>(&removeUnixLocks));
    bindLeaf(image,"unlink_closed_fd",reinterpret_cast<uint64_t>(&unlinkClosed));
    image.bind("epoll_ctl",&pollControl);image.bind("free",&freeMemory);image.bind("close",&closeFd);image.bind("strcmp",&compareNames);
    InputFdLifetimeServices services{completion,terminate,freeMap,removeLock,removeUnixLocks,
        [](int32_t poll,int32_t fd){pollControl(poll,2,fd,nullptr);},unlinkClosed,release,
        [](uint64_t p){freeMemory(reinterpret_cast<void*>(p));},[](int32_t fd){closeFd(fd);}};
    auto nativeFd=reinterpret_cast<void(*)(uint64_t)>(image.memory+image.symbol("fd_destroy"));
    auto nativeAsync=reinterpret_cast<void(*)(uint64_t)>(image.memory+image.symbol("free_async_queue"));
    std::mt19937_64 rng(0xfd2a16019f20ULL);uint64_t checks=0,callbacks=0,positivePoll=0,inodeCases=0;
    for(trial=0;trial<12000;++trial){const bool asyncOnly=trial>=10000;const auto p=setup(rng,asyncOnly);
        const auto before=arena;const auto state=globals();events.clear();
        if(asyncOnly)nativeAsync(p);else nativeFd(p);
        const auto expected=arena;const auto expectedState=globals();const auto expectedEvents=events;
        arena=before;globals(state);events.clear();auto borrowed=fdState();
        if(asyncOnly)freeInputAsyncQueue(p,services);else destroyInputFd(p,borrowed,services);
        auto check=[&](bool value,const char* label){++checks;if(!value){std::fprintf(stderr,"trial%u %s\n",trial,label);
            throw std::runtime_error("FD lifetime differential mismatch");}};
        check(arena==expected,"whole arena");check(globals()==expectedState,"whole poll globals");
        // strcmp is an unchanged standard-C leaf; compare its actual call order
        // separately since the portable parent invokes it directly.
        std::vector<Event> nativeOrder;for(const auto& e:expectedEvents)if(e.kind!=10)nativeOrder.push_back(e);
        check(events==nativeOrder,"whole lower callback state/order");callbacks+=events.size();
        if(!asyncOnly){positivePoll+=state.poll!=-1&&read<int32_t>(pointer(0),0xd0)>=0;inodeCases+=read<uint64_t>(pointer(0),0x58)!=0;}
    }
    for(unsigned i=0;i<roots.size();++i){const auto p=image.memory+image.symbol(roots[i].first);
        ++checks;if(std::memcmp(p,bodies[i].data(),bodies[i].size()))throw std::runtime_error("original root changed");}
    std::printf("input_fd_lifetime:12000 roots/%llu whole-state-order checks/0 mismatches;%llu callbacks,%llu poll,%llu inode;3 originals intact\n",
        (unsigned long long)checks,(unsigned long long)callbacks,(unsigned long long)positivePoll,(unsigned long long)inodeCases);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"input_fd_lifetime:%s\n",e.what());return 1;}
