// Intact native mode4 wrappers with explicit controlled OS responses; runtime provider is separate.
#include "msm2_heap.h"
#include "msm2_settings_host.h"
#include "msm2/installed_image.h"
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
uint64_t checks=0;
void Require(bool value,const char* message) {++checks;if(!value)throw std::runtime_error(message);}
uint64_t randomState=0x19af03d765b81024;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;return randomState^=randomState<<17;}
struct Event {std::array<uint64_t,4> arguments;bool operator==(const Event&) const=default;};
struct Provider final : tse::Msm2PrivateHeapServices {
    std::vector<Event> events;
    alignas(16) std::array<uint8_t,256> handles{},allocations{};
    void* created=nullptr;void* allocated=nullptr;
    bool destroyed=false,freed=false;
    uint64_t bytes=0;uint32_t pageBytes=0;
    void* CreatePrivateHeap(uint32_t flags,uint64_t initial,uint64_t maximum) override {
        events.push_back({{0,flags,initial,maximum}});return created;
    }
    bool DestroyPrivateHeap(void* p) override {events.push_back({{1,uintptr_t(p),0,0}});return destroyed;}
    void* AllocatePrivateHeap(void* p,uint32_t flags,uint64_t count) override {
        events.push_back({{2,uintptr_t(p),flags,count}});return allocated;
    }
    bool FreePrivateHeap(void* p,uint32_t flags,void* allocation) override {
        events.push_back({{3,uintptr_t(p),flags,uintptr_t(allocation)}});return freed;
    }
    uint64_t PrivateHeapSize(void* p,uint32_t flags,void* allocation) override {
        events.push_back({{4,uintptr_t(p),flags,uintptr_t(allocation)}});return bytes;
    }
} provider;
void* MSABI Create(uint32_t flags,uint64_t initial,uint64_t maximum) {return provider.CreatePrivateHeap(flags,initial,maximum);}
int32_t MSABI Destroy(void* p) {return provider.DestroyPrivateHeap(p);}
void* MSABI Allocate(void* p,uint32_t flags,uint64_t bytes) {return provider.AllocatePrivateHeap(p,flags,bytes);}
int32_t MSABI Free(void* p,uint32_t flags,void* allocation) {return provider.FreePrivateHeap(p,flags,allocation);}
uint64_t MSABI Size(void* p,uint32_t flags,void* allocation) {return provider.PrivateHeapSize(p,flags,allocation);}
void MSABI SystemInfo(void* out) {Write(static_cast<uint8_t*>(out)+4,provider.pageBytes);}
}
int main() {
    try {
        const std::string game=std::string(std::getenv("HOME"))+"/Games/MSM2";
        tse::Msm2SettingsHost host(game);auto& runtime=host.heap();
        provider.pageBytes=uint32_t(host.memory().hostPageSize());
        auto exe=ts::PeImage::load(game+"/Spider-Man2.exe");
        for(const auto& [name,address]:std::array<std::pair<const char*,const void*>,6>{{
            {"HeapCreate",reinterpret_cast<void*>(&Create)},{"HeapDestroy",reinterpret_cast<void*>(&Destroy)},
            {"HeapAlloc",reinterpret_cast<void*>(&Allocate)},{"HeapFree",reinterpret_cast<void*>(&Free)},
            {"HeapSize",reinterpret_cast<void*>(&Size)},{"GetSystemInfo",reinterpret_cast<void*>(&SystemInfo)}}})
            exe.set_import(std::string("kernel32.dll!")+name,address);
        const auto init=reinterpret_cast<bool(MSABI*)(msm2::settings::Heap*,void*,uint64_t)>(exe.at(0x3131440));
        const auto destroy=reinterpret_cast<void(MSABI*)(msm2::settings::Heap*)>(exe.at(0x3131480));
        const auto allocate=reinterpret_cast<void*(MSABI*)(msm2::settings::Heap*,uint64_t,const char*,uint64_t)>(exe.at(0x31314c0));
        const auto free=reinterpret_cast<void(MSABI*)(msm2::settings::Heap*,void*)>(exe.at(0x31314e0));
        const auto size=reinterpret_cast<uint64_t(MSABI*)(msm2::settings::Heap*,void*)>(exe.at(0x3131510));
        const auto snapshot=reinterpret_cast<void(MSABI*)(msm2::settings::Heap*,void*)>(exe.at(0x3131540));
        const auto contains=reinterpret_cast<bool(MSABI*)(msm2::settings::Heap*,void*)>(exe.at(0x3131500));
        const auto reserve=reinterpret_cast<uint64_t(MSABI*)(void*)>(exe.at(0x3131530));
        constexpr std::array<std::pair<uint32_t,uint32_t>,8> bodies{{
            {0x3131440,0x33},{0x3131480,0x27},{0x31314c0,0x1a},{0x31314e0,0x13},
            {0x3131510,0x13},{0x3131540,0x6a},{0x3131500,3},{0x3131530,3}}};
        std::vector<std::vector<uint8_t>> originalBodies;
        for(const auto [rva,length]:bodies)originalBodies.emplace_back(exe.at(rva),exe.at(rva)+length);
        // The host's module image is relocated (its own base); the exe runs at its preferred base. Identities and
        // installed pointers compare after mapping exe-image addresses to the host's.
        auto callback=[&](uint32_t rva){return reinterpret_cast<void*>(host.image().imageBase()+rva);};
        auto rebase=[&](msm2::settings::Heap value) {
            for(size_t i=0;i+8<=sizeof value.b;i+=8) {
                uint64_t v;std::memcpy(&v,value.b+i,8);
                if(v>=exe.base&&v-exe.base<host.image().imageBytes()) {v=v-exe.base+host.image().imageBase();std::memcpy(value.b+i,&v,8);}
            }
            return value;
        };
        msm2::settings::Heap heap;
        bool missing=false;
        try {runtime.Initialize(callback(0x3131440),heap,nullptr,1,0,0,0);}catch(const std::logic_error&) {missing=true;}
        Require(missing,"missing actual private-heap provider must fail explicitly");
        runtime.bindPrivateHeaps(provider);
        uint64_t nullCreates=0,nullAllocations=0,rawSizeErrors=0;
        for(uint32_t trial=0;trial<20000;++trial) {
            for(auto& byte:heap.b)byte=uint8_t(Random());
            provider.created=trial%4?provider.handles.data()+(trial%8)*16:nullptr;
            provider.allocated=trial%3?provider.allocations.data()+(trial%8)*16:nullptr;
            provider.destroyed=trial%2;provider.freed=trial%5;
            provider.bytes=trial%8?Random():UINT64_MAX;
            const uint64_t bytes=trial%5?Random():std::array<uint64_t,5>{0,1,0xffff,0x100000,0x100001}[(trial/5)%5];
            void* memory=provider.allocations.data()+(trial%8)*16;
            auto check=[&](const msm2::settings::Heap& expected,const std::vector<Event>& events) {
                const auto relocated=rebase(expected);
                Require(!std::memcmp(&heap,&relocated,sizeof heap),"whole mode4 heap state differs");
                Require(provider.events==events,"raw private-heap service arguments/order differ");
            };
            auto old=heap;provider.events.clear();const bool originalInit=init(&heap,memory,bytes);
            auto expected=heap;auto events=provider.events;heap=old;provider.events.clear();
            Require(runtime.Initialize(callback(0x3131440),heap,memory,bytes,trial,Random(),Random())==originalInit,"mode4 raw Create result");
            check(expected,events);if(!originalInit)++nullCreates;
            heap=old;provider.events.clear();
            Require(runtime.InitializeBookkeeping(callback(0x3131440),heap,memory,bytes,memory,Random(),Random())==originalInit,"mode4 bookkeeping initialization delegates identical root");
            check(expected,events);

            heap=old;Write(heap.b,exe.at(0xa019d90));provider.events.clear();destroy(&heap);
            expected=heap;events=provider.events;heap=old;Write(heap.b,host.moduleData(0xa019d90,0x80));provider.events.clear();
            runtime.destroyBackend(heap);check(expected,events);

            heap=old;provider.events.clear();void* originalAllocation=allocate(&heap,bytes,nullptr,Random());
            expected=heap;events=provider.events;heap=old;provider.events.clear();
            Require(runtime.BackendAllocate(callback(0x31314c0),heap,bytes,nullptr,Random())==originalAllocation,"mode4 raw Alloc result");
            check(expected,events);if(!originalAllocation)++nullAllocations;

            heap=old;provider.events.clear();free(&heap,memory);expected=heap;events=provider.events;heap=old;provider.events.clear();
            runtime.BackendFree(callback(0x31314e0),heap,memory);check(expected,events);

            heap=old;provider.events.clear();const uint64_t originalSize=size(&heap,memory);
            expected=heap;events=provider.events;heap=old;provider.events.clear();
            Require(runtime.BackendSize(callback(0x3131510),heap,memory)==originalSize,"mode4 raw Size/error bits");
            check(expected,events);if(originalSize==UINT64_MAX)++rawSizeErrors;

            std::array<uint8_t,72> output;for(auto& byte:output)byte=uint8_t(Random());auto originalOutput=output;
            heap=old;snapshot(&heap,originalOutput.data());expected=heap;heap=old;
            runtime.Snapshot(callback(0x3131540),heap,output);
            Require(!std::memcmp(output.data(),originalOutput.data(),output.size()),"whole mode4 Snapshot incl untouched padding");
            {const auto relocated=rebase(expected);Require(!std::memcmp(&heap,&relocated,sizeof heap),"Snapshot heap writes");}
            Require(runtime.BackendContains(callback(0x3131500),heap,memory)==contains(&heap,memory),"native mode4 Contains false root");
            Require(runtime.Reserve(callback(0x3131530),memory)==reserve(memory),"native mode4 zero Reserve root");
        }
        for(size_t i=0;i<bodies.size();++i)Require(!std::memcmp(exe.at(bodies[i].first),originalBodies[i].data(),originalBodies[i].size()),"whole original mode4 body intact");
        runtime.unbindPrivateHeaps(provider);
        std::printf("Mode4 eight original wrappers20k retained inputs/%llu whole-state/order/result/padding checks0; nullCreate%llu/nullAlloc%llu/rawSizeError%llu, actual OS page%u. Private-heap responses controlled; actual platform/Asset startup proof remains required\n",
            (unsigned long long)checks,(unsigned long long)nullCreates,(unsigned long long)nullAllocations,(unsigned long long)rawSizeErrors,provider.pageBytes);
    } catch(const std::exception& e) {std::fprintf(stderr,"Mode4 wrapper proof failure: %s\n",e.what());return 1;}
}
