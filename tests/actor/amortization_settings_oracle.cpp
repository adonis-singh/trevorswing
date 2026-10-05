// EngineAmortization 2fda7a0/2fda660 and EngineDebug 2fdac90/2fdafb0 (2fdc7f0, 2fdda10, 30c8730, 30986a0) against
// msm2::settings, and Physics 2fea4e0/2fea5e0 (2feae10), over random prior object bytes; heap allocation/free and the default context are recorded.
#include "msm2/settings.h"
#include "msm2/asset_queue_identity.h"
#include "pe.h"
#include <array>
#include <asm/prctl.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p,size_t n=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+n,sizeof v);return v;}
template<class T> void Write(void* p,size_t n,T v){std::memcpy(static_cast<uint8_t*>(p)+n,&v,sizeof v);}
uint64_t checks=0,rng=0x416d6f7274697a65ull;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Require(bool v,const char* r){++checks;if(!v)throw std::runtime_error(r);}
std::vector<std::string> events;
alignas(16) std::array<uint8_t,1<<20> arena;uint64_t front=0;
uint8_t defaultContext[8],heapContext[8];
std::string Name(const void* p){return p==defaultContext?"default":p==heapContext?"heap":p?"other":"null";}
MSABI void* NDefault(){events.push_back("default");return defaultContext;}
MSABI void* NAllocate(void* heap,uint64_t bytes,const char* name,uint32_t alignment){
    events.push_back("alloc "+Name(heap)+" "+std::to_string(bytes)+" "+name+" "+std::to_string(alignment));
    void* p=arena.data()+front;front+=(bytes+15)&~uint64_t(15);return p;}
MSABI void NFree(void* heap,void* p){events.push_back("free "+Name(heap)+" "+std::to_string(uintptr_t(p)));}
struct Env final : msm2::settings::AssetSettingsEnv {
    void* DefaultContext() override {return NDefault();}
    void* Allocate(void* h,uint64_t b,const char* n,uint32_t a) override {return NAllocate(h,b,n,a);}
    void Free(void* h,void* p) override {NFree(h,p);}
    [[noreturn]] void Fatal(msm2::settings::Reader&,const char*) override {throw std::runtime_error("fatal");}
    [[noreturn]] void DivisionFault(msm2::settings::Reader&) override {throw std::runtime_error("division");}
} env;
alignas(16) std::array<uint8_t,0x200> tlsBlock;alignas(16) std::array<uint64_t,8> tlsArray;alignas(16) std::array<uint8_t,0x100> teb;
}
int main(){
    try{
        auto image=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
        auto crt=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        for(const char* n:{"memcpy","memmove","memset"})if(image.iat.contains(std::string("vcruntime140.dll!")+n))
            image.set_import(std::string("vcruntime140.dll!")+n,reinterpret_cast<void*>(crt.export_va(n)));
        image.patch_jump(0x30a47d0,reinterpret_cast<void*>(NDefault));
        image.patch_jump(0x312bd60,reinterpret_cast<void*>(NAllocate));
        image.patch_jump(0x312c2f0,reinterpret_cast<void*>(NFree));
        // 2fdda10's function-local static: thread epoch past the guard, so the computed hash c142fa0 is read.
        tlsArray[Read<uint32_t>(image.at(0xc349cf0))]=uintptr_t(tlsBlock.data());
        Write<int32_t>(tlsBlock.data(),0x160,0x7fffffff);
        Write(teb.data(),0x58,tlsArray.data());
        if(syscall(SYS_arch_prctl,ARCH_SET_GS,teb.data()))throw std::runtime_error("arch_prctl gs");
        uint64_t hash;msm2::assets::PathIdentity(&hash,"configs\\system\\system_error_clearinghouse.config");
        image.ref<uint64_t>(0xc142fa0)=hash;image.ref<int32_t>(0xc142fa8)=1;
        using Fn=uint64_t(MSABI*)(void*);using Fn2=uint64_t(MSABI*)(void*,void*);
        for(int trial=0;trial<20000;++trial){
            alignas(16) uint8_t a[0xc0],b[0xc0];
            for(auto& x:a)x=uint8_t(Random());
            const int op=trial%6;
            if(op==3){const int k=int(Random()%4);Write<uint64_t>(a,0x18,k==0?0:k==1?uint64_t(-8):Random()>>1);Write<uint64_t>(a,0x58,k==3?0:uintptr_t(heapContext));}
            std::memcpy(b,a,sizeof a);
            void* heap=Random()%2?heapContext:defaultContext;
            events.clear();front=0;uint64_t r1=0;
            switch(op){
            case 0:Fn(image.at(0x2fda7a0))(a);break;
            case 1:r1=Fn(image.at(0x2fda660))(a)&0xff;break;
            case 2:Fn(image.at(0x2fdac90))(a);break;
            case 3:r1=Fn2(image.at(0x2fdafb0))(a,heap)&0xff;break;
            case 4:Fn(image.at(0x2fea4e0))(a);break;
            case 5:r1=Fn(image.at(0x2fea5e0))(a)&0xff;break;}
            const auto e1=events;const std::vector<uint8_t> m1(arena.begin(),arena.begin()+front);
            events.clear();front=0;uint64_t r2=0;
            auto& amort=*reinterpret_cast<msm2::settings::EngineAmortizationSettings*>(b);
            auto& debug=*reinterpret_cast<msm2::settings::EngineDebugSettings*>(b);
            switch(op){
            case 0:msm2::settings::ConstructEngineAmortizationSettings(amort);break;
            case 1:r2=msm2::settings::ResetEngineAmortizationSettings(amort);break;
            case 2:msm2::settings::ConstructEngineDebugSettings(debug);break;
            case 3:r2=msm2::settings::InitializeEngineDebugSettings(debug,heap,env);break;
            case 4:msm2::settings::ConstructPhysicsSettings(*reinterpret_cast<msm2::settings::PhysicsSettings*>(b));break;
            case 5:r2=msm2::settings::ResetPhysicsSettings(*reinterpret_cast<msm2::settings::PhysicsSettings*>(b));break;}
            const std::vector<uint8_t> m2(arena.begin(),arena.begin()+front);
            // The copied text pointer is the arena address in both runs.
            Require(e1==events,"call log");Require(r1==r2,"result");Require(m1==m2,"allocated text");
            Require(!std::memcmp(a,b,sizeof a),"object bytes");
        }
        std::printf("amortization/debug/physics settings: 20000 roots, %llu checks, 0 differences\n",(unsigned long long)checks);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"amortization settings: %s\n",e.what());return 1;}
}
