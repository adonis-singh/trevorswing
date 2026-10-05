// Selected actual InitAllocator/Dynamic→Asset stage versus independent real OS backing.
#include "msm2_actor_heaps.h"
#include "msm2_settings_host.h"
#include "msm2/installed_image.h"
#include "msm2_settings.h"
#include "msm2_heap.h"
#include "msm2/pool.h"
#include "msm2/strings.h"
#include "tse/platform_sync.h"
#include "tse/platform_heap.h"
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
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
uint64_t checks=0,bytesCompared=0,reserves=0,releases=0,sections=0,locks=0,unlocks=0;
uint64_t privateCreates=0,privateDestroys=0;
tse::PlatformHeap privateHeaps;
void Require(bool value,const char* message) {++checks;if(!value)throw std::runtime_error(message);}
tse::Msm2SettingsHost* runtime;
tse::PlatformSync* synchronization;
void* MSABI AllocateVirtual(void* p,uint64_t bytes,uint32_t type,uint32_t protection) {
    if(type==0x2000)++reserves;return runtime->memory().AllocateVirtual(p,bytes,type,protection);
}
int32_t MSABI FreeVirtual(void* p,uint64_t bytes,uint32_t type) {
    if(type==0x8000)++releases;return runtime->memory().FreeVirtual(p,bytes,type);
}
uint32_t MSABI LastError() {return runtime->memory().LastError();}
uint32_t MSABI ThreadId() {return tse::PlatformSync::threadId();}
int32_t MSABI InitializeSection(void* p,uint32_t spin) {++sections;return !synchronization->initialize(p,spin);}
void MSABI DeleteSection(void* p) {synchronization->destroy(p);}
void MSABI Lock(void* p) {++locks;synchronization->lock(p);}
void MSABI Unlock(void* p) {++unlocks;synchronization->unlock(p);}
void* MSABI CreatePrivate(uint32_t flags,uint64_t initial,uint64_t maximum) {++privateCreates;return privateHeaps.create(flags,initial,maximum);}
int32_t MSABI DestroyPrivate(void* handle) {++privateDestroys;return privateHeaps.destroy(handle);}
void* MSABI AllocatePrivate(void* handle,uint32_t flags,uint64_t bytes) {return privateHeaps.allocate(handle,flags,bytes);}
int32_t MSABI FreePrivate(void* handle,uint32_t flags,void* allocation) {return privateHeaps.free(handle,flags,allocation);}
uint64_t MSABI SizePrivate(void* handle,uint32_t flags,void* allocation) {return privateHeaps.size(handle,flags,allocation);}
void MSABI SystemInfo(void* out) {Write(static_cast<uint8_t*>(out)+4,uint32_t(runtime->memory().hostPageSize()));}
struct Comparison {
    struct Range {uintptr_t original,actual;uint64_t bytes;};
    std::vector<Range> ranges;
    uintptr_t Normalize(uintptr_t value) const {
        for(const auto& r:ranges)if(value>=r.original&&value-r.original<r.bytes)
            return r.actual+(value-r.original);
        return value;
    }
    void Same(const char* name,const void* original,const void* actual,size_t bytes) {
        const auto* a=static_cast<const uint8_t*>(original),*b=static_cast<const uint8_t*>(actual);
        Require(!(bytes%8),"whole-state comparison alignment");
        for(size_t i=0;i<bytes;i+=8) {
            const auto av=Read<uint64_t>(a+i),bv=Read<uint64_t>(b+i);
            if(av!=bv&&Normalize(av)!=bv)throw std::runtime_error(std::string(name)+" differs at byte "+std::to_string(i));
        }
        ++checks;bytesCompared+=bytes;
    }
    void Heap(const char* name,const msm2::settings::Heap& original,const msm2::settings::Heap& actual) {
        auto copy=original;
        const auto* a=Read<const uint8_t*>(copy.b),*b=Read<const uint8_t*>(actual.b);
        Require(a&&b&&uintptr_t(b)==Normalize(uintptr_t(a)),"actual backend metadata identity");
        Same("backend metadata",a,b,0x80);Write(copy.b,b);
        const auto* an=Read<const char*>(copy.b+0x38),*bn=Read<const char*>(actual.b+0x38);
        Require(an&&bn&&!std::strcmp(an,bn),"actual installed heap name");Write(copy.b+0x38,bn);
        Same(name,copy.b,actual.b,sizeof copy.b);
    }
};
}
int main() {
    try {
        const std::string home=std::getenv("HOME"),game=home+"/Games/MSM2";
        tse::Msm2SettingsHost host(game);runtime=&host;
        Require(host.initializeSettings(),host.settings().parseFailure().c_str());
        const auto* assetConfig=host.settings().allocator().b+0xc0;
        std::printf("Actual AssetHeap template mode%d/flags%x/budget%llu\n",Read<int32_t>(assetConfig+0x10),
            Read<uint32_t>(assetConfig+0x14),(unsigned long long)host.settings().budget("AssetHeap"));std::fflush(stdout);
        auto exe=ts::PeImage::load(game+"/Spider-Man2.exe");
        auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        tse::PlatformSync sync;synchronization=&sync;
        for(const char* name:{"memset","memcpy"})
            exe.set_import(std::string("vcruntime140.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
        for(const auto& [name,callback]:std::array<std::pair<const char*,const void*>,5>{{
            {"InitializeCriticalSectionAndSpinCount",reinterpret_cast<void*>(&InitializeSection)},
            {"EnterCriticalSection",reinterpret_cast<void*>(&Lock)},
            {"LeaveCriticalSection",reinterpret_cast<void*>(&Unlock)},
            {"DeleteCriticalSection",reinterpret_cast<void*>(&DeleteSection)},
            {"GetCurrentThreadId",reinterpret_cast<void*>(&ThreadId)}}})
            exe.set_import(std::string("kernel32.dll!")+name,callback);
        for(const auto& [name,callback]:std::array<std::pair<const char*,const void*>,6>{{
            {"HeapCreate",reinterpret_cast<void*>(&CreatePrivate)},{"HeapDestroy",reinterpret_cast<void*>(&DestroyPrivate)},
            {"HeapAlloc",reinterpret_cast<void*>(&AllocatePrivate)},{"HeapFree",reinterpret_cast<void*>(&FreePrivate)},
            {"HeapSize",reinterpret_cast<void*>(&SizePrivate)},{"GetSystemInfo",reinterpret_cast<void*>(&SystemInfo)}}})
            exe.set_import(std::string("kernel32.dll!")+name,callback);
        unsigned imports=0;
        for(const auto& [name,slot]:exe.iat) {
            if(slot==exe.base+0x529a4b0){exe.set_import(name,reinterpret_cast<void*>(&AllocateVirtual));++imports;}
            if(slot==exe.base+0x529a4a0){exe.set_import(name,reinterpret_cast<void*>(&FreeVirtual));++imports;}
            if(slot==exe.base+0x529a7b8){exe.set_import(name,reinterpret_cast<void*>(&LastError));++imports;}
        }
        Require(imports==3,"original backing OS imports");
        exe.patch_jump(0x30836f0,reinterpret_cast<void*>(&ThreadId));
        auto* memory=exe.at(0xc1c4858);
        std::memcpy(memory,&host.settings().memory(),sizeof(msm2::settings::SystemMemorySettings));
        Write(memory,msm2::RelativeData(host.settings().memory().b));
        std::memcpy(exe.at(0xc142c60),&host.settings().allocator(),sizeof(msm2::settings::EngineAllocatorSettings));
        exe.ref<uint32_t>(0xa019448)=host.heap().limitedMode();
        for(uint32_t rva:{0xbd523b0,0xbd519d0,0xbd51ec0})
            reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x312bc80))(exe.at(rva));
        // The original Dynamic prefix and entire Asset stage execute. Separate
        // Component/DDL/Scratch stages are skipped at explicit boundaries; their
        // runtime producer/proofs stay lead-owned. No Asset instruction changes.
        constexpr std::array<uint8_t,7> boundary{0x83,0x3d,0x6d,0x53,0x52,0x07,0x00};
        Require(!std::memcmp(exe.at(0x2af40d4),boundary.data(),boundary.size()),"original selected-stage boundary");
        Require(Read<uint8_t>(exe.at(0x2af441b))==0xb9,"original Asset registration boundary");
        const auto stage=std::vector<uint8_t>(exe.at(0x2af4356),exe.at(0x2af441b));
        constexpr std::array<std::pair<uint32_t,uint32_t>,17> bodies{{
            {0x2af3750,0xcf},{0x2af3820,0x2b},{0x2af3890,0x2b},{0x312c540,5},{0x312d5b0,5},
            {0x312c7b0,0x35f},{0x312bd60,0x2e},{0x312c2f0,0x19},{0x312c640,0x22},
            {0x3131440,0x33},{0x3131480,0x27},{0x31314c0,0x1a},{0x31314e0,0x13},
            {0x3131510,0x13},{0x3131540,0x6a},{0x3131500,3},{0x3131530,3}}};
        std::vector<std::vector<uint8_t>> originalBodies;
        for(const auto [rva,length]:bodies)originalBodies.emplace_back(exe.at(rva),exe.at(rva)+length);
        *exe.at(0x2af40d4)=0xe9;Write(exe.at(0x2af40d5),int32_t(0x2af4356-0x2af40d9));
        constexpr uint8_t result[]{0x40,0x0f,0xb6,0xc7,0xe9}; //Actual bool from DIL, then the original epilogue.
        std::memcpy(exe.at(0x2af441b),result,sizeof result);
        Write(exe.at(0x2af4420),int32_t(0x2af4436-0x2af4424));
        Require(reinterpret_cast<bool(MSABI*)()>(exe.at(0x2af3fa0))(),"original selected AssetHeap startup");
        tse::Msm2ActorHeaps heaps(host);Require(heaps.initialize(),"runtime actual DynamicHeap");
        Require(heaps.initializeAssets(),"runtime actual AssetHeap startup");
        auto& small=heaps.smallAssets();auto& large=heaps.largeAssets();
        auto& originalSmall=exe.ref<msm2::settings::Heap>(0xbd519d0);
        auto& originalLarge=exe.ref<msm2::settings::Heap>(0xbd51ec0);
        Comparison comparison;
        comparison.ranges.push_back({uintptr_t(exe.at(0xbd523b0)),uintptr_t(&heaps.dynamic()),sizeof(msm2::settings::Heap)});
        struct HeapPair {const char* name;msm2::settings::Heap* original;msm2::settings::Heap* actual;};
        const std::array<HeapPair,2> pairs{{{"Small",&originalSmall,&small},{"Large",&originalLarge,&large}}};
        for(const auto& pair:pairs) {
            const auto a=Read<uintptr_t>(pair.original->b+0xd8),b=Read<uintptr_t>(pair.actual->b+0xd8);
            Require(a&&b&&a!=b,"independent actual platform private heaps");
            comparison.ranges.push_back({a,b,1}); //Only opaque OS handle identity changes.
            comparison.ranges.push_back({uintptr_t(pair.original),uintptr_t(pair.actual),sizeof(msm2::settings::Heap)});
        }
        // Last: the rest of the exe image (preferred base) is the host's relocated module image.
        comparison.ranges.push_back({uintptr_t(exe.base),uintptr_t(host.image().imageBase()),host.image().imageBytes()});
        Require(exe.ref<uint64_t>(0xbd52898)==heaps.assetRangeBegin(),"actual native Small range begin");
        Require(exe.ref<uint64_t>(0xbd52d88)==heaps.assetRangeEnd(),"actual native Small range end");
        auto compare=[&] {
            for(const auto& p:pairs) {
                comparison.Heap(p.name,*p.original,*p.actual);
            }
        };
        compare();
        const auto nativeAsset=reinterpret_cast<void*(MSABI*)(uint64_t,const char*,uint64_t)>(exe.at(0x2af3750));
        const auto nativeAllocate=reinterpret_cast<void*(MSABI*)(msm2::settings::Heap*,uint64_t,const char*,uint64_t)>(exe.at(0x312bd60));
        const auto nativeFree=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x2af3820));
        const auto nativeHeapFree=reinterpret_cast<void(MSABI*)(msm2::settings::Heap*,void*)>(exe.at(0x312c2f0));
        const auto nativeHeapSize=reinterpret_cast<uint64_t(MSABI*)(msm2::settings::Heap*,void*)>(exe.at(0x312c640));
        const auto nativeSize=reinterpret_cast<uint64_t(MSABI*)(void*)>(exe.at(0x2af3890));
        struct Allocation {void* original;void* actual;bool directSmall;uint64_t bytes;};
        std::vector<Allocation> live;
        uint64_t smallCount=0,largeCount=0;
        constexpr std::array<uint64_t,12> requests{1,17,32,81,128,512,1024,2048,4096,8192,65536,1048576};
        Require(!nativeAsset(0,nullptr,0)&&!heaps.allocateAsset(0,nullptr,0),"actual Asset zero allocation");
        nativeFree(nullptr);heaps.releaseAsset(nullptr);compare();
        for(size_t i=0;i<requests.size();++i) {
            const uint64_t bytes=requests[i],alignment=uint64_t(1)<<(3+i%6);
            const bool directSmall=i<6;
            void* a=directSmall?nativeAllocate(&originalSmall,bytes,"Actor asset backing",alignment):nativeAsset(bytes,"Actor asset backing",alignment);
            auto state=host.heap().allocationState();
            void* b=directSmall?msm2::settings::AllocateHeap(small,bytes,"Actor asset backing",alignment,state,host.heap()):heaps.allocateAsset(bytes,"Actor asset backing",alignment);
            Require(a&&b&&a!=b,"independent actual asset allocations");
            const uint64_t originalSize=directSmall?nativeHeapSize(&originalSmall,a):nativeSize(a);
            const uint64_t actualSize=directSmall?msm2::settings::HeapAllocationSize(small,b,host.heap()):heaps.assetAllocationSize(b);
            Require(originalSize==actualSize&&actualSize==bytes,"actual private-heap requested allocation size");
            Require(!(uintptr_t(a)%16)&&!(uintptr_t(b)%16),"actual private-heap alignment");
            if(directSmall)++smallCount;else ++largeCount;
            std::memset(a,int(0x20+i),bytes);std::memset(b,int(0x20+i),bytes);
            live.push_back({a,b,directSmall,bytes});compare();
        }
        while(!live.empty()) {
            const auto allocation=live.back();live.pop_back();
            Require(!std::memcmp(allocation.original,allocation.actual,allocation.bytes),"whole live private-heap payload");
            bytesCompared+=allocation.bytes;
            if(allocation.directSmall) {
                nativeHeapFree(&originalSmall,allocation.original);msm2::settings::FreeHeap(small,allocation.actual,host.heap());
            } else {nativeFree(allocation.original);heaps.releaseAsset(allocation.actual);}
            compare();
        }
        Require(smallCount&&largeCount&&sections==2&&locks&&locks==unlocks,"actual Small/Large release and OS locks");
        Require(!std::memcmp(exe.at(0x2af4356),stage.data(),stage.size()),"whole original Asset stage intact");
        for(size_t i=0;i<bodies.size();++i)Require(!std::memcmp(exe.at(bodies[i].first),originalBodies[i].data(),originalBodies[i].size()),"whole original Asset/helper body intact");
        for(const auto& pair:pairs)reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x312c1b0))(pair.original);
        reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x312c1b0))(exe.at(0xbd523b0));
        reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x31322b0))(exe.at(0xbd52d90));
        reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x3131960))(exe.at(0x9f162e0));
        Require(reserves>=3&&releases==3&&privateCreates==2&&privateDestroys==2,"actual original Asset backing shutdown");
        std::printf("Actual AssetHeap original selected stage/callees intact; %llu whole-state/range/size/payload checks/%llu compared bytes0, %llu direct Small/%llu selected Large allocations+frees; actual budget%llu/modes%d,%d, OS sections%llu/locks%llu. No loaded Actor/Place claim\n",
            (unsigned long long)checks,(unsigned long long)bytesCompared,(unsigned long long)smallCount,(unsigned long long)largeCount,
            (unsigned long long)host.settings().budget("AssetHeap"),Read<int32_t>(small.b+0x60),Read<int32_t>(large.b+0x60),
            (unsigned long long)sections,(unsigned long long)locks);
    } catch(const std::exception& e) {std::fprintf(stderr,"Actual AssetHeap proof failure: %s\n",e.what());return 1;}
}
