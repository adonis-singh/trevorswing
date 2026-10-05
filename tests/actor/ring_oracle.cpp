// Intact RingAllocator 3134a60/3134810/3134510/3134b80/31345f0/3134b20/31347b0/3134cc0/31344b0 against msm2::ring on random headers.
// Sections, conditions and the counter are controlled; a sleep is where another thread would commit, release or
// tear the ring down, so the controlled sleep does one of those (identically on both sides).
#include "msm2/ring.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p,size_t n=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+n,sizeof v);return v;}
template<class T> void Write(void* p,size_t n,T v){std::memcpy(static_cast<uint8_t*>(p)+n,&v,sizeof v);}
uint64_t checks=0,rng=0x52696e6741636372ull;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Require(bool value,const char* reason){++checks;if(!value)throw std::runtime_error(reason);}
alignas(16) std::array<uint8_t,0x80> ring;
alignas(16) std::array<uint8_t,1024> memory;
std::vector<std::string> events;
uint64_t sleeps=0,teardowns=0,counter=0,streak=0;
std::string Where(const void* p){return std::to_string(uintptr_t(p)-uintptr_t(ring.data()));}
// Another thread's step while this one sleeps, chosen from the ring's own state.
void Other(const void* condition){
    ++sleeps;
    if(++streak>40){streak=0;Write<uint32_t>(ring.data(),0x18,0);++teardowns;return;}
    const uint64_t pick=Read<uint32_t>(ring.data(),0xc)*7+Read<uint32_t>(ring.data(),8)*3+uintptr_t(condition)-uintptr_t(ring.data())+sleeps;
    switch(pick%5){
    case 0:Write<uint32_t>(ring.data(),0x18,0);++teardowns;streak=0;break;
    case 1:Write<uint32_t>(ring.data(),0xc,Read<uint32_t>(ring.data(),0xc)+uint32_t(pick%64));break;
    case 2:Write<uint64_t>(ring.data(),0,Read<uint64_t>(ring.data(),0)+pick%48);Write<uint32_t>(ring.data(),0xc,Read<uint32_t>(ring.data(),0xc)+uint32_t(pick%48));break;
    case 3:Write<uint32_t>(ring.data(),8,Read<uint32_t>(ring.data(),8)+uint32_t(pick%32));break;
    default:Write<uint32_t>(ring.data(),8,0);break;
    }
}
MSABI uint8_t NSection(void* s,uint32_t spin){events.push_back("cs "+Where(s)+" "+std::to_string(spin));return 1;}
MSABI uint8_t NCondition(void* c){events.push_back("cv "+Where(c));return 1;}
MSABI void NLock(void* s){events.push_back("lock "+Where(s));}
MSABI void NUnlock(void* s){events.push_back("unlock "+Where(s));}
MSABI void NWake(void* c){events.push_back("wake "+Where(c));}
// Patched at 3083390's entry: the INFINITE it loads into r8d is not yet there.
MSABI uint32_t NSleep(void* c,void* s){events.push_back("sleep "+Where(c)+" "+Where(s));Other(c);return 1;}
MSABI int32_t NCounter(int64_t* out){*out=int64_t(counter+=17);events.push_back("qpc");return 1;}
MSABI int NRingName(char* out,const char*,const char*){out[0]=0;return 0;}
struct Port final : msm2::ring::Services {
    bool InitializeSection(void* s,uint32_t spin) override {return NSection(s,spin);}
    void InitializeCondition(void* c) override {NCondition(c);}
    void Lock(void* s) override {NLock(s);}
    void Unlock(void* s) override {NUnlock(s);}
    void Wake(void* c) override {NWake(c);}
    void WakeAll(void*) override {throw std::runtime_error("unused");}
    void Sleep(void* c,void* s) override {NSleep(c,s);}
    int64_t Counter() override {int64_t v;NCounter(&v);return v;}
};
void RandomRing(){
    const uint32_t size=uint32_t(64+Random()%(memory.size()-63));
    for(auto& b:ring)b=uint8_t(Random());
    Write<uint32_t>(ring.data(),0x18,size);
    Write(ring.data(),0x10,memory.data());
    // Mostly consistent cursors, sometimes arbitrary ones: the functions are total over their header.
    const uint32_t write=uint32_t(Random()%(size+1)),read=uint32_t(Random()%(size+1));
    const uint32_t wrapEnd=Random()%4?uint32_t(Random()%(size+1)):uint32_t(Random());
    Write<uint64_t>(ring.data(),0,(uint64_t(wrapEnd)<<32)|write);
    Write<uint32_t>(ring.data(),8,read);
    Write<uint32_t>(ring.data(),0xc,Random()%3?uint32_t(Random()%(size+1)):uint32_t(Random()));
    for(auto& b:memory)b=uint8_t(Random());
}
}  // namespace
int main(){
    try{
        const std::string dir=std::string(std::getenv("HOME"))+"/Games/MSM2";
        auto exe=ts::PeImage::load(dir+"/Spider-Man2.exe");
        auto crt=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        for(const char* name:{"memcpy","memmove","memset"})
            if(exe.iat.contains(std::string("vcruntime140.dll!")+name))exe.set_import(std::string("vcruntime140.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
        exe.patch_jump(0x3083310,reinterpret_cast<void*>(NSection));
        exe.patch_jump(0x30832f0,reinterpret_cast<void*>(NCondition));
        exe.patch_jump(0x3083150,reinterpret_cast<void*>(NLock));
        exe.patch_jump(0x3083340,reinterpret_cast<void*>(NUnlock));
        exe.patch_jump(0x3083360,reinterpret_cast<void*>(NWake));
        exe.patch_jump(0x3083390,reinterpret_cast<void*>(NSleep));
        exe.patch_jump(0x3aa410,reinterpret_cast<void*>(NRingName));
        exe.set_import("kernel32.dll!QueryPerformanceCounter",reinterpret_cast<void*>(NCounter));
        const auto init=reinterpret_cast<void(MSABI*)(void*,void*,uint32_t,const char*)>(exe.at(0x3134a60));
        const auto reserve=reinterpret_cast<void*(MSABI*)(void*,uint32_t,int64_t*,uint8_t)>(exe.at(0x3134810));
        const auto commit=reinterpret_cast<void(MSABI*)(void*,uint32_t)>(exe.at(0x3134510));
        const auto read=reinterpret_cast<uint8_t(MSABI*)(void*,void*,uint32_t)>(exe.at(0x3134b80));
        const auto peek=reinterpret_cast<void*(MSABI*)(void*,uint32_t,uint8_t)>(exe.at(0x31345f0));
        const auto release=reinterpret_cast<void(MSABI*)(void*,uint32_t)>(exe.at(0x3134b20));
        const auto readable=reinterpret_cast<uint64_t(MSABI*)(const void*)>(exe.at(0x31347b0));
        const auto allocate=reinterpret_cast<void*(MSABI*)(void*,uint32_t,uint8_t)>(exe.at(0x3134cc0));
        const auto publish=reinterpret_cast<void(MSABI*)(void*,uint32_t)>(exe.at(0x31344b0));
        Port port;
        std::array<uint64_t,9> calls{};
        for(unsigned trial=0;trial<1000000;++trial){
            RandomRing();
            const unsigned op=trial%9;
            const uint32_t size=Read<uint32_t>(ring.data(),0x18);
            const uint32_t bytes=uint32_t(Random()%(trial%11?size/2+2:size+8));
            const uint8_t wait=uint8_t(Random()%3?1:0);
            std::array<uint8_t,1024> out1,out2;for(auto& b:out1)b=uint8_t(Random());out2=out1;
            const auto ringBefore=ring;const auto memoryBefore=memory;const uint64_t sleepBefore=sleeps,counterBefore=counter;
            int64_t waited1=int64_t(Random()%1000),waited2=waited1;int64_t* w1=trial%4?&waited1:nullptr;int64_t* w2=trial%4?&waited2:nullptr;
            uint64_t r1=0,r2=0;
            events.clear();streak=0;
            switch(op){
            case 0:init(ring.data(),memory.data()+(Random()%64),bytes,"m");r1=0;break;
            case 1:r1=uintptr_t(reserve(ring.data(),bytes,w1,wait));break;
            case 2:commit(ring.data(),bytes);break;
            case 3:r1=read(ring.data(),out1.data(),bytes);break;
            case 4:r1=uintptr_t(peek(ring.data(),bytes,wait));break;
            case 5:release(ring.data(),bytes);break;
            case 7:r1=uintptr_t(allocate(ring.data(),bytes,wait));break;
            case 8:publish(ring.data(),bytes);break;
            default:r1=readable(ring.data());break;
            }
            const auto nativeEvents=events;const auto nativeRing=ring;const auto nativeMemory=memory;
            const uint64_t nativeSleeps=sleeps-sleepBefore;
            ring=ringBefore;memory=memoryBefore;sleeps=sleepBefore;counter=counterBefore;events.clear();streak=0;
            Random();  // keep both sides' init offsets aligned below
            switch(op){
            case 0:{
                // Same memory offset as the native call: recover it from the native header.
                void* base=Read<void*>(nativeRing.data(),0x10);
                msm2::ring::Initialize(ring.data(),base,bytes,port);break;}
            case 1:r2=uintptr_t(msm2::ring::Reserve(ring.data(),bytes,w2,wait,port));break;
            case 2:msm2::ring::Commit(ring.data(),bytes,port);break;
            case 3:r2=msm2::ring::Read(ring.data(),out2.data(),bytes,port);break;
            case 4:r2=uintptr_t(msm2::ring::Peek(ring.data(),bytes,wait,port));break;
            case 5:msm2::ring::Release(ring.data(),bytes,port);break;
            case 7:r2=uintptr_t(msm2::ring::Allocate(ring.data(),bytes,wait,port));break;
            case 8:msm2::ring::Publish(ring.data(),bytes,port);break;
            default:r2=msm2::ring::Readable(ring.data());break;
            }
            Require(r1==r2,"result");
            Require(events==nativeEvents&&sleeps-sleepBefore==nativeSleeps,"section/condition/counter calls and sleeps");
            Require(ring==nativeRing,"ring header");
            Require(memory==nativeMemory&&out1==out2,"ring memory and destination");
            Require(waited1==waited2,"waited ticks");
            ++calls[op];
        }
        std::printf("RingAllocator: 1000000 roots (init %llu reserve %llu commit %llu read %llu peek %llu release %llu readable %llu allocate %llu publish %llu), %llu sleeps, %llu teardowns, %llu checks0\n",
            (unsigned long long)calls[0],(unsigned long long)calls[1],(unsigned long long)calls[2],(unsigned long long)calls[3],(unsigned long long)calls[4],
            (unsigned long long)calls[5],(unsigned long long)calls[6],(unsigned long long)calls[7],(unsigned long long)calls[8],
            (unsigned long long)sleeps,(unsigned long long)teardowns,(unsigned long long)checks);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"ring: %s\n",e.what());return 1;}
}
