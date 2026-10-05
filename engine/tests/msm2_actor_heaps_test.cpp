// Actual installed startup policy and DynamicHeap used by Actor resource acquisition.
#include "msm2_actor_heaps.h"
#include "msm2_heap.h"
#include "msm2_settings.h"
#include "msm2_settings_host.h"
#include "msm2/pool.h"
#include "msm2/strings.h"
#include "msm2/installed_image.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> void Write(void* p,T value) {std::memcpy(p,&value,sizeof value);}
void Require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
#define MSABI __attribute__((ms_abi))
tse::Msm2SettingsHost* runtime;
uint64_t nativeAllocations,nativeFrees,nativeThreadQueries;
void* MSABI AllocateVirtual(void* address,uint64_t bytes,uint32_t type,uint32_t protection) {
    ++nativeAllocations;return runtime->memory().AllocateVirtual(address,bytes,type,protection);
}
int32_t MSABI FreeVirtual(void* address,uint64_t bytes,uint32_t type) {
    ++nativeFrees;return runtime->memory().FreeVirtual(address,bytes,type);
}
uint32_t MSABI LastError() {return runtime->memory().LastError();}
uint32_t MSABI ThreadId() {++nativeThreadQueries;return runtime->heap().ThreadId();}
struct Comparison {
    uint64_t checks=0,bytes=0;
    struct Range {uintptr_t native,actual;uint64_t bytes;};
    std::array<Range,5> ranges;  // the last: the exe image (preferred base) -> the host's relocated module image
    uintptr_t Normalize(uintptr_t value) const {
        for(const auto& r:ranges)if(value>=r.native && value-r.native<r.bytes)
            return r.actual+(value-r.native);
        return value;
    }
    void Same(const char* name,const void* expected,const void* actual,size_t count) {
        const auto* a=static_cast<const uint8_t*>(expected);
        const auto* b=static_cast<const uint8_t*>(actual);
        for(size_t i=0;i<count;i+=8) {
            const auto av=Read<uint64_t>(a+i),bv=Read<uint64_t>(b+i);
            if(av!=bv && Normalize(av)!=bv)
                throw std::runtime_error(std::string(name)+" differs at byte "+std::to_string(i)+
                    " original="+std::to_string(av)+" runtime="+std::to_string(bv));
        }
        ++checks;bytes+=count;
    }
    void Heaps(const msm2::settings::Heap& native,const msm2::settings::Heap& actual) {
        auto copy=native;
        const auto* originalType=Read<const void*>(copy.b);
        const auto* actualType=Read<const void*>(actual.b);
        Require(originalType&&actualType&&uintptr_t(actualType)==Normalize(uintptr_t(originalType)),"installed backend metadata address differs");
        Same("installed backend metadata",originalType,actualType,0x80);
        Write(copy.b,actualType);
        Require(std::strcmp(Read<const char*>(copy.b+0x38),Read<const char*>(actual.b+0x38))==0,"installed DynamicHeap name differs");++checks;
        Write(copy.b+0x38,Read<const char*>(actual.b+0x38));
        Same("DynamicHeap",copy.b,actual.b,sizeof copy.b);
    }
};
}
int main() {
    try {
        const std::string gameDir=std::string(std::getenv("HOME"))+"/Games/MSM2";
        tse::Msm2SettingsHost host(gameDir);
        runtime=&host;
        Require(host.initializeSettings(),host.settings().parseFailure().c_str());
        auto exe=ts::PeImage::load(gameDir+"/Spider-Man2.exe");
        auto crt=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        for(const char* name:{"memset","memcpy"})
            exe.set_import(std::string("vcruntime140.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
        unsigned imports=0;
        for(const auto& [name,slot]:exe.iat) {
            if(slot==exe.base+0x529a4b0) {exe.set_import(name,reinterpret_cast<void*>(&AllocateVirtual));++imports;}
            if(slot==exe.base+0x529a4a0) {exe.set_import(name,reinterpret_cast<void*>(&FreeVirtual));++imports;}
            if(slot==exe.base+0x529a7b8) {exe.set_import(name,reinterpret_cast<void*>(&LastError));++imports;}
        }
        Require(imports==3,"original OS backing imports missing");
        exe.patch_jump(0x30836f0,reinterpret_cast<void*>(&ThreadId));
        // The independently proved actual settings are inputs to this startup stage.
        auto* nativeMemory=exe.at(0xc1c4858);
        std::memcpy(nativeMemory,&host.settings().memory(),sizeof(msm2::settings::SystemMemorySettings));
        Write(nativeMemory,msm2::RelativeData(host.settings().memory().b)); //Live arrays use positive absolute references.
        std::memcpy(exe.at(0xc142c60),host.settings().allocator().b,0x60);
        exe.ref<uint32_t>(0xa019448)=host.heap().limitedMode();
        auto& nativeHeap=exe.ref<msm2::settings::Heap>(0xbd523b0);
        auto& nativePool=exe.ref<msm2::pool::Header>(0xbd52d90);
        reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x312bc80))(&nativeHeap);
        Require(reinterpret_cast<bool(MSABI*)(const char*)>(exe.at(0x30f7d30))(reinterpret_cast<const char*>(exe.at(0x5d44960))),"original actual DynamicHeap limit is missing");
        // End only this selected stage at the original epilogue; every parent/callee
        // before 2af40d4, including both mode/limit branches, remains intact.
        constexpr std::array<uint8_t,7> boundary{0x83,0x3d,0x6d,0x53,0x52,0x07,0x00};
        Require(std::memcmp(exe.at(0x2af40d4),boundary.data(),boundary.size())==0,"original stage return boundary changed");
        constexpr uint8_t result[]{0x40,0x0f,0xb6,0xc6,0xe9}; //movzx eax,sil;jmp original epilogue.
        std::memcpy(exe.at(0x2af40d4),result,sizeof result);
        Write(exe.at(0x2af40d9),int32_t(0x2af4436-0x2af40dd));
        Require(reinterpret_cast<bool(MSABI*)()>(exe.at(0x2af3fa0))(),"original Actor startup stage failed");
        tse::Msm2ActorHeaps heaps(host);
        Require(heaps.initialize(),"actual Actor DynamicHeap initialization failed");
        auto& heap=heaps.dynamic();auto& pool=heaps.pool();
        const auto nativeArena=Read<uint8_t*>(nativeHeap.b+0xe0),actualArena=Read<uint8_t*>(heap.b+0xe0);
        const auto nativePoolData=Read<uint8_t*>(nativePool.b),actualPoolData=Read<uint8_t*>(pool.b);
        const uint64_t arenaBytes=Read<uint64_t>(heap.b+0xf0),poolBytes=Read<uint32_t>(pool.b+8);
        Require(nativeArena&&actualArena&&nativeArena!=actualArena&&nativePoolData&&actualPoolData&&nativePoolData!=actualPoolData,"startup did not own independent actual OS arenas");
        Require(arenaBytes==Read<uint64_t>(nativeHeap.b+0xf0)&&poolBytes==Read<uint32_t>(nativePool.b+8),"actual startup backing sizes differ");
        Comparison comparison{.ranges={Comparison::Range{uintptr_t(nativeArena),uintptr_t(actualArena),arenaBytes},
            {uintptr_t(nativePoolData),uintptr_t(actualPoolData),poolBytes},
            {uintptr_t(&nativeHeap),uintptr_t(&heap),sizeof heap},
            {uintptr_t(&nativePool),uintptr_t(&pool),sizeof pool},
            {uintptr_t(exe.base),uintptr_t(host.image().imageBase()),host.image().imageBytes()}}};
        auto compare=[&] {
            comparison.Heaps(nativeHeap,heap);
            comparison.Same("pool header",nativePool.b,pool.b,sizeof pool);
            comparison.Same("whole TLSF backing",nativeArena,actualArena,arenaBytes);
            comparison.Same("whole small-pool backing",nativePoolData,actualPoolData,poolBytes);
        };
        compare();
        const auto nativeAllocate=reinterpret_cast<void*(MSABI*)(uint64_t,const char*,uint32_t)>(exe.at(0x2af3e10));
        const auto nativeFree=reinterpret_cast<void(MSABI*)(msm2::settings::Heap*,void*)>(exe.at(0x312c2f0));
        const auto nativeSize=reinterpret_cast<uint64_t(MSABI*)(msm2::settings::Heap*,void*)>(exe.at(0x312c640));
        std::vector<std::pair<void*,void*>> live;
        uint64_t poolAllocations=0,tlsfAllocations=0,payloads=0;
        constexpr std::array<uint64_t,16> requests{512,1,32,64,128,256,1024,2048,4096,8192,17,81,511,16384,32768,65536};
        for(size_t i=0;i<requests.size();++i) {
            const auto bytes=requests[i];const uint32_t alignment=uint32_t(1)<<(3+i%4);
            void* a=nativeAllocate(bytes,"Actor resource manager",alignment);
            void* b=heaps.allocate(bytes,"Actor resource manager",alignment);
            Require(a&&b&&comparison.Normalize(uintptr_t(a))==uintptr_t(b),"original Actor allocation offset differs");++comparison.checks;
            compare();
            const auto size=nativeSize(&nativeHeap,a);
            Require(size>=bytes&&size==msm2::settings::HeapAllocationSize(heap,b,host.heap()),"original Actor allocation size differs");++comparison.checks;
            if(uintptr_t(a)-uintptr_t(nativePoolData)<poolBytes)++poolAllocations;else ++tlsfAllocations;
            std::memset(a,int(0x20+i),bytes);std::memset(b,int(0x20+i),bytes);payloads+=bytes;
            live.emplace_back(a,b);
        }
        while(!live.empty()) {
            const auto [a,b]=live.back();live.pop_back();
            nativeFree(&nativeHeap,a);heaps.release(b);compare();
        }
        Require(poolAllocations&&tlsfAllocations,"actual Actor startup did not exercise both native backends");
        const auto originalDestroy=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x312c1b0));
        originalDestroy(&nativeHeap);
        reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x31322b0))(&nativePool);
        reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x3131960))(exe.at(0x9f162e0));
        Require(nativeAllocations>=5&&nativeFrees==3&&nativeThreadQueries,"original startup/lifetime OS boundaries not reached");
        std::printf("Actual DynamicHeap startup mode%d/flags%x/budget%llu/backing%llu/pool%u; intact original startup prefix/Actor allocation/native pool+TLSF parents, independent real OS backing; %llu whole-state/offset/size checks/%llu compared bytes0, %llu pool/%llu TLSF/%llu payload bytes; no Game/Actor claim\n",
            Read<int32_t>(heap.b+0x60),Read<uint32_t>(heap.b+0x64),
            (unsigned long long)host.settings().budget("DynamicHeap"),
            (unsigned long long)Read<uint64_t>(heap.b+0xf0),Read<uint32_t>(pool.b+8),
            (unsigned long long)comparison.checks,(unsigned long long)comparison.bytes,
            (unsigned long long)poolAllocations,(unsigned long long)tlsfAllocations,(unsigned long long)payloads);
    } catch(const std::exception& error) {
        std::fprintf(stderr,"Actor heap startup failure: %s\n",error.what());return 1;
    }
}
