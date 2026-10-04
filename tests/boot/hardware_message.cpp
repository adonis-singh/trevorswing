// Original server allocation parent/memset, controlled required heap only.
#include "hardware_message.h"
#include "native_elf.h"
#include <array>
#include <cstdio>
#include <random>
#include <vector>
namespace {
std::array<uint8_t,4096> arena{};
struct Event {
    unsigned operation;
    uint64_t argument;
    std::array<uint8_t,4096> arena;
    bool operator==(const Event&)const=default;
};
std::vector<Event> events;
unsigned allocationIndex,failureIndex,firstOffset,secondOffset,mutationOffset;
uint8_t mutationValue;
bool mutate;
uint64_t allocate(uint64_t bytes){
    events.push_back({0,bytes,arena});++allocationIndex;
    if(mutate)arena[mutationOffset]=mutationValue;
    if(allocationIndex==failureIndex||bytes>2048)return 0;
    return (uint64_t)arena.data()+(allocationIndex==1?firstOffset:secondOffset);
}
void release(uint64_t memory){events.push_back({1,memory-(uint64_t)arena.data(),arena});
    if(mutate)arena[mutationOffset]=mutationValue;
}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){const uint8_t jump[6]={0xff,0x25,0,0,0,0};
    auto* address=image.memory+image.symbol(name);std::memcpy(address,jump,6);std::memcpy(address+6,&target,8);}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);
    if(image.symbol("alloc_hardware_message")!=0x444f0)throw std::runtime_error("native hardware allocation source changed");
    bindLeaf(image,"mem_alloc",(uint64_t)&allocate);image.bind("free",&release);
    image.bind("memset",static_cast<void*(*)(void*,int,size_t)>(&std::memset));
    const std::vector<uint8_t> savedImage(image.memory,image.memory+image.extent);
    using Native=uint64_t(*)(uint64_t,uint64_t,uint32_t,uint32_t);
    const auto native=reinterpret_cast<Native>(image.memory+image.symbol("alloc_hardware_message"));
    tse::boot::HardwareMessageHeap heap{allocate,release};std::mt19937_64 rng(0x444f0);
    uint64_t checks=0,bad=0,success=0,firstFail=0,secondFail=0,aliases=0,huge=0;
    auto check=[&](bool ok){++checks;if(!ok)++bad;};
    constexpr unsigned cases=100000;const uint32_t sizes[]={0,1,15,16,48,256,512,1024,UINT32_MAX,UINT32_MAX-47};
    for(unsigned trial=0;trial<cases;++trial){
        if(trial%7==0)for(auto& b:arena)b=rng();
        failureIndex=trial%3?trial%3:4;firstOffset=128+rng()%16;secondOffset=1024+rng()%16;
        if(trial%11==0){secondOffset=firstOffset+(trial%3)*8;++aliases;}
        mutationOffset=rng()%arena.size();mutationValue=rng();mutate=trial%2;
        const auto info=rng(),flags=rng();const uint32_t time=rng(),extra=sizes[trial%std::size(sizes)];
        huge+=extra>2048;const auto before=arena;
        allocationIndex=0;events.clear();const auto expected=native(info,flags,time,extra);
        const auto expectedArena=arena;const auto expectedEvents=events;const auto expectedCalls=allocationIndex;
        arena=before;allocationIndex=0;events.clear();
        const auto actual=tse::boot::allocateHardwareMessage(info,flags,time,extra,heap);
        check(expected==actual);check(arena==expectedArena);check(events==expectedEvents);check(allocationIndex==expectedCalls);
        if(expected)++success;else if(expectedCalls==1)++firstFail;else ++secondFail;
        if(bad){std::fprintf(stderr,"hardware_message first difference trial%u ptr%d arena%d events%d\n",trial,actual==expected,arena==expectedArena,events==expectedEvents);return 1;}
    }
    check(std::memcmp(savedImage.data(),image.memory,image.extent)==0);
    auto missing=heap;missing.allocate={};bool rejected=false;const auto before=arena;events.clear();
    try{tse::boot::allocateHardwareMessage(1,2,3,4,missing);}catch(const std::logic_error&){rejected=true;}
    check(rejected);check(arena==before&&events.empty());
    missing=heap;missing.release={};failureIndex=2;allocationIndex=0;rejected=false;
    try{tse::boot::allocateHardwareMessage(1,2,3,4,missing);}catch(const std::logic_error&){rejected=true;}check(rejected);
    std::printf("hardware_message: %u intact retained parents/%llu success/%llu first-fail/%llu rollback/%llu storage-alias/%llu wide lengths/%llu whole-arena+call-order+guard checks/%llu differences; actual heap controlled\n",
        cases,(unsigned long long)success,(unsigned long long)firstFail,(unsigned long long)secondFail,(unsigned long long)aliases,
        (unsigned long long)huge,(unsigned long long)checks,(unsigned long long)bad);
    return bad?1:0;
}catch(const std::exception& error){std::fprintf(stderr,"hardware_message: %s\n",error.what());return 2;}
