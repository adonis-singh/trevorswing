#include "tse/platform_heap.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
namespace {
void require(bool value,const char* text){if(!value)throw std::runtime_error(text);}
struct Event {
    std::string name;uint64_t value;uint32_t error;
    bool operator==(const Event&)const=default;
};
constexpr uint32_t marker=0xdeadbeef;
uint64_t digest(const void* p,uint64_t bytes){
    uint64_t result=1469598103934665603ULL;
    const auto* data=static_cast<const uint8_t*>(p);
    for(uint64_t k=0;k<bytes;++k){result^=data[k];result*=1099511628211ULL;}
    return result;
}
#if defined(_WIN32)
struct NativeHeap {
    void* create(uint32_t flags,uint64_t initial,uint64_t maximum){return HeapCreate(flags,size_t(initial),size_t(maximum));}
    bool destroy(void* h){return HeapDestroy(h)!=0;}
    void* allocate(void* h,uint32_t flags,uint64_t bytes){return HeapAlloc(h,flags,size_t(bytes));}
    bool free(void* h,uint32_t flags,void* p){return HeapFree(h,flags,p)!=0;}
    uint64_t size(void* h,uint32_t flags,const void* p){return HeapSize(h,flags,p);}
    uint32_t error()const{return GetLastError();}
    void setError(uint32_t value){SetLastError(value);}
};
#endif
template<class Heap>std::vector<Event> contract(Heap& api) {
    std::vector<Event> result;
    auto event=[&](const char* name,uint64_t value){result.push_back({name,value,api.error()});};
    constexpr uint64_t extents[]={0,1,15,16,17,31,32,33,4095,4096,4097,65535,65536,65537,1048576,4194304};
    constexpr uint64_t initial[]={0,1,1048576};std::array<void*,3> heaps;
    for(unsigned k=0;k<heaps.size();++k){
        api.setError(marker);heaps[k]=api.create(0,initial[k],0);event("create",heaps[k]!=nullptr);
        require(heaps[k],"real private heap creation failed");
    }
    for(unsigned k=0;k<heaps.size();++k){
        std::array<void*,std::size(extents)> allocations;
        for(unsigned j=0;j<std::size(extents);++j){
            api.setError(marker);allocations[j]=api.allocate(heaps[k],j%2?0:8,extents[j]);event("allocate",allocations[j]!=nullptr);
            require(allocations[j],"valid private heap allocation failed");
            event("alignment",reinterpret_cast<uintptr_t>(allocations[j])%16);
            api.setError(marker);event("size",api.size(heaps[k],0,allocations[j]));
            auto* p=static_cast<uint8_t*>(allocations[j]);
            if(j%2==0){uint64_t nonzero=0;for(uint64_t n=0;n<extents[j];++n)nonzero+=p[n]!=0;event("zero",nonzero);}
            for(uint64_t n=0;n<extents[j];++n)p[n]=uint8_t(n*17+j*31+k*7);
        }
        // Every live pointer keeps its full contents while the same heap grows.
        for(unsigned j=0;j<allocations.size();++j){api.setError(marker);event("payload",digest(allocations[j],extents[j]));}
        for(unsigned j=0;j<allocations.size();j+=2){
            api.setError(marker);event("free",api.free(heaps[k],0,allocations[j]));
            api.setError(marker);allocations[j]=api.allocate(heaps[k],8,extents[j]);event("reuse",allocations[j]!=nullptr);
            require(allocations[j],"freed span reallocation failed");
            uint64_t nonzero=0;for(uint64_t n=0;n<extents[j];++n)nonzero+=static_cast<uint8_t*>(allocations[j])[n]!=0;event("rezero",nonzero);
        }
        for(auto p:allocations){api.setError(marker);event("free",api.free(heaps[k],0,p));}
        for(const auto huge:{UINT64_MAX,uint64_t(1)<<63})for(const auto flags:{0u,8u}){
            api.setError(marker);auto* p=api.allocate(heaps[k],flags,huge);event("oversized",p!=nullptr);require(!p,"oversized allocation unexpectedly succeeded");
        }
        api.setError(marker);event("free-null",api.free(heaps[k],0,nullptr));
        // Destroy must also release allocations the caller deliberately leaves live.
        for(const auto n:{uint64_t(1),uint64_t(4194304)}){api.setError(marker);event("leave-live",api.allocate(heaps[k],8,n)!=nullptr);}
    }
    for(auto h:heaps){api.setError(marker);event("destroy-live",api.destroy(h));}
    api.setError(marker);event("destroy-null",api.destroy(nullptr));
    return result;
}
[[maybe_unused]] void write(const std::vector<Event>& events,const char* file){
    std::ofstream output(file);require(bool(output),"native contract output unavailable");
    output<<"private-heap-contract 1\n";
    for(const auto& e:events)output<<e.name<<' '<<e.value<<' '<<e.error<<'\n';
    output<<"COMPLETE "<<events.size()<<'\n';require(bool(output),"native contract output incomplete");
}
std::vector<Event> read(const char* file){
    std::ifstream input(file);std::string kind;unsigned version;input>>kind>>version;
    require(kind=="private-heap-contract"&&version==1,"native heap contract schema");
    std::vector<Event> events;
    while(input>>kind){
        if(kind=="COMPLETE"){size_t count;input>>count;require(count==events.size(),"native contract count");return events;}
        Event e{kind,0,0};input>>e.value>>e.error;require(bool(input),"native contract truncated");events.push_back(e);
    }
    throw std::runtime_error("native heap contract not complete");
}
bool accessible(const void* p){
#if defined(_WIN32)
    MEMORY_BASIC_INFORMATION info{};require(VirtualQuery(p,&info,sizeof info)==sizeof info,"real heap storage query");
    return info.State==MEM_COMMIT&&!(info.Protect&(PAGE_NOACCESS|PAGE_GUARD));
#else
    auto child=fork();require(child>=0,"heap storage access child");
    if(!child){rlimit limit{0,0};setrlimit(RLIMIT_CORE,&limit);volatile const auto* bytes=static_cast<const uint8_t*>(p);(void)*bytes;_exit(0);}
    int status;require(waitpid(child,&status,0)==child,"heap access child wait");return WIFEXITED(status)&&WEXITSTATUS(status)==0;
#endif
}
void lifetime() {
    tse::PlatformHeap api;auto h=api.create(0,1048576,0);require(h,"lifetime heap");
    auto p=api.allocate(h,8,4194304);require(p&&accessible(p),"allocation does not have actual accessible storage");
    require(api.destroy(h)&&!accessible(p),"heap destroy retained live physical allocation");
    // Invalid ownership is an explicit boundary, not an invented HeapSize result.
    bool rejected=false;try{api.size(h,0,p);}catch(const std::logic_error&){rejected=true;}require(rejected,"destroyed heap accepted");
    std::array<std::thread,8> threads;std::array<uint64_t,8> checked{};
    auto shared=api.create(0,1,0);require(shared,"serialized heap");
    for(unsigned k=0;k<threads.size();++k)threads[k]=std::thread([&,k]{
        for(unsigned n=0;n<500;++n){
            const auto bytes=uint64_t((n*47+k*131)%8193);api.setError(marker+k);
            auto* block=static_cast<uint8_t*>(api.allocate(shared,8,bytes));require(block,"concurrent allocation");
            require(api.error()==marker+k&&api.size(shared,0,block)==bytes,"request-thread error or size differs");
            for(uint64_t j=0;j<bytes;++j){require(block[j]==0,"concurrent zeroing");block[j]=uint8_t(j+k);}
            require(api.free(shared,0,block)&&api.error()==marker+k,"concurrent release/error");++checked[k];
        }
    });
    for(auto& thread:threads)thread.join();
    for(auto n:checked)require(n==500,"concurrent cases incomplete");
    require(api.destroy(shared),"serialized heap destroy");
    void* owned;
    {tse::PlatformHeap owner;auto heap=owner.create(0,0,0);owned=owner.allocate(heap,8,4194304);require(owned&&accessible(owned),"owner live allocation");}
    require(!accessible(owned),"owner destruction kept heap allocations mapped");
    std::printf("actual storage/destroy/owner lifetime and 8x500 serialized thread cases PASS\n");
}
}
int main(int argc,char** argv)try{
#if defined(_WIN32)
    if(argc==3&&std::string(argv[1])=="--reference"){NativeHeap native;auto events=contract(native);write(events,argv[2]);return 0;}
#endif
    require(argc==2,"actual installed Wine contract file required");
    tse::PlatformHeap api;const auto actual=contract(api),expected=read(argv[1]);
    require(actual.size()==expected.size(),"native/backend event count differs");
    for(size_t k=0;k<actual.size();++k)if(!(actual[k]==expected[k])){
        std::fprintf(stderr,"event%zu %s native%llu/error%u backend%llu/error%u\n",k,actual[k].name.c_str(),
          (unsigned long long)expected[k].value,expected[k].error,(unsigned long long)actual[k].value,actual[k].error);
        return 1;
    }
    lifetime();std::printf("private heap %zu actual Wine contract events/%zu independent comparisons/0 mismatches\n",actual.size(),actual.size()*3);return 0;
}catch(const std::exception& e){std::fprintf(stderr,"private heap: %s\n",e.what());return 1;}
