#include "tse/platform_memory.h"
#include "msm2/settings.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <stdexcept>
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
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
bool accessible(void* address,bool write) {
#if defined(_WIN32)
    MEMORY_BASIC_INFORMATION info{};
    require(VirtualQuery(address,&info,sizeof info)==sizeof info,"independent VirtualQuery failed");
    if(info.State!=MEM_COMMIT||info.Protect&(PAGE_GUARD|PAGE_NOACCESS))return false;
    return !write||bool(info.Protect&(PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY));
#else
    const auto child=fork();require(child>=0,"independent access probe fork failed");
    if(!child) {
        rlimit noCore{0,0};setrlimit(RLIMIT_CORE,&noCore);
        auto* p=static_cast<volatile uint8_t*>(address);const auto value=*p;if(write)*p=value;
        _exit(0);
    }
    int status=0;require(waitpid(child,&status,0)==child,"independent access probe wait failed");
    return WIFEXITED(status)&&WEXITSTATUS(status)==0;
#endif
}
struct HeapBacking : msm2::settings::LinearHeapBackingEnv {
    tse::PlatformMemory memory;
    uint64_t commits=0,reserves=0,decommits=0,releases=0;
    [[noreturn]] void DivisionFault() override{throw std::runtime_error("native zero page division");}
    void* Reserve(uint64_t page,uint64_t pages,uint32_t flags,const char*) override {
        require(!flags,"fixture expected actual flags0");++reserves;
        const auto result=memory.reserve(page*pages);return result.address;
    }
    bool Commit(void* address,uint64_t page,uint64_t pages,uint32_t flags,const char*) override {
        require(!flags,"fixture expected actual flags0");++commits;return !memory.commit(address,page*pages);
    }
    bool Decommit(void* address,uint64_t page,uint64_t pages,const char*) override {
        ++decommits;return !memory.decommit(address,page*pages);
    }
    void Release(void* address,uint64_t,const char*) override {
        ++releases;require(!memory.release(address),"native heap release failed");
    }
    void AllocationFailure(void*,msm2::settings::LinearHeap&,const char*,uint64_t) override {
        throw std::runtime_error("unexpected native heap callback");
    }
    void LogExhausted(const char*) override{throw std::runtime_error("unexpected native log exhaustion");}
};
}
int main() {
    using namespace tse;
    PlatformMemory memory;const auto page=memory.pageSize();uint64_t checks=0;
#if defined(_WIN32)
    SYSTEM_INFO info;GetSystemInfo(&info);require(page==info.dwPageSize,"host page query differs");
#else
    require(page==uint64_t(sysconf(_SC_PAGESIZE)),"host page query differs");
#endif
    require(memory.reserve(0).error&&memory.reserve(UINT64_MAX).error,"invalid extent reserved");checks+=3;
    const auto reservation=memory.reserve(page*4-1);require(reservation.address&&!reservation.error&&reservation.bytes==page*4,"real reservation/rounding failed");
    auto* p=static_cast<uint8_t*>(reservation.address);
    require(memory.reservationBytes(p)==reservation.bytes&&!memory.reservationBytes(p+1)&&
            !memory.reservationBytes(p+page)&&!memory.reservationBytes(nullptr),"owned whole-reservation query differs");checks+=4;
    require(!accessible(p,false)&&!accessible(p+page*3,false),"reserved pages accessible");checks+=3;
    require(!memory.commit(p,page*2),"first commit failed");
    for(uint64_t i=0;i<page*2;++i){require(p[i]==0,"fresh committed page not zero");p[i]=uint8_t(i*17+3);++checks;}
    require(!memory.commit(p+page,page),"already-committed page rejected");
    for(uint64_t i=0;i<page*2;++i){require(p[i]==uint8_t(i*17+3),"repeated commit erased live data");++checks;}
    require(!accessible(p+page*2,false)&&accessible(p,true),"commit did not preserve inaccessible tail");checks+=2;
    require(!memory.commit(p+page*2,page,MemoryAccess::ReadOnly),"readonly commit failed");
    require(accessible(p+page*2,false)&&!accessible(p+page*2,true),"readonly permission differs");checks+=2;
    require(!memory.commit(p+page*2,page),"readonly-to-write commit failed");p[page*2]=0x73;
    require(!memory.decommit(p+page,page),"decommit failed");
    require(!accessible(p+page,false)&&p[0]==3&&p[page*2]==0x73,"decommit affected adjacent pages/address");checks+=3;
    require(!memory.commit(p+page,page),"recommit failed");
    for(uint64_t i=0;i<page;++i){require(p[page+i]==0,"recommitted page did not return zero");++checks;}
    require(memory.decommit(p+1,page)&&memory.commit(p+page*4,1)&&memory.release(p+page),"invalid owner/range accepted");checks+=3;
    PlatformMemory other;require(other.commit(p,page)&&other.release(p),"foreign owner accepted");checks+=2;
    require(!other.reservationBytes(p)&&memory.reservationBytes(p)==reservation.bytes,"foreign query or retained extent differs");checks+=2;
#if !defined(_WIN32)
    require(memory.reserve(page,MemoryAccess::WriteCombine).error==std::errc::operation_not_supported&&
            memory.commit(p,page,MemoryAccess::WriteCombine)==std::errc::operation_not_supported&&p[0]==3,
            "write-combine silently replaced");++checks;
#endif
    require(!memory.release(p)&&!accessible(p,false)&&memory.release(p)&&!memory.release(nullptr),"release/lifetime gates differ");checks+=4;
    require(!memory.reservationBytes(p),"released reservation query still present");++checks;
    void* ended;
    {PlatformMemory scoped;auto block=scoped.reserve(page);ended=block.address;require(ended&&!block.error&&!scoped.commit(ended,page),"scoped backing failed");}
    require(!accessible(ended,false),"owned backing outlived owner");++checks;
    HeapBacking backing;const uint64_t livePage=backing.memory.pageSize();
    const msm2::settings::LinearHeapState state{livePage,livePage,"required fixture name"};
    std::mt19937 random(0x3131ab0);uint64_t allocations=0,failures=0;
    for(unsigned trial=0;trial<64;++trial) {
        msm2::settings::LinearHeap heap{};
        require(msm2::settings::InitializeLinearHeap(heap,64*livePage,2*livePage,3*livePage,16,
                "real backing composition",nullptr,0,0,state,backing),"native heap initialization with real OS backing failed");
        void* base;std::memcpy(&base,heap.b+8,sizeof base);uint64_t expected=0;
        for(unsigned n=0;n<128;++n) {
            const uint64_t bytes=1+random()%(livePage*2),alignment=uint64_t(16)<<(random()%4);
            const uint64_t aligned=(expected+alignment-1)&~(alignment-1);
            void* allocation=msm2::settings::AllocateLinearHeap(heap,bytes,alignment,"actual committed allocation",state,backing);
            if(aligned+bytes>64*livePage){require(!allocation,"native heap exceeded actual reservation");++failures;}
            else {
                require(allocation==static_cast<uint8_t*>(base)+aligned,"native allocation moved or offset changed");
                auto* data=static_cast<uint8_t*>(allocation);
                for(uint64_t i=0;i<bytes;++i)require(data[i]==0,"fresh native allocation not zero");
                std::memset(data,uint8_t(n+1),size_t(bytes));expected=aligned+bytes;++allocations;
            }
            ++checks;
        }
        msm2::settings::DestroyLinearHeap(heap,state,backing);
        require(!accessible(base,false),"native Destroy retained accessible OS backing");++checks;
    }
    require(backing.reserves==64&&backing.decommits==64&&backing.releases==64,"native backing lifecycle missing");checks+=3;
    std::printf("platform memory:actual host page%llu/%llu checks0; reserved/readonly/repeated commit/decommit-zero/release/owner gates PASS\n",
        (unsigned long long)page,(unsigned long long)checks);
    std::printf("native LinearHeap +real OS backing:64 chains/%llu allocations/%llu capacity failures/%llu commits;stable addresses/teardown PASS\n",
        (unsigned long long)allocations,(unsigned long long)failures,(unsigned long long)backing.commits);
}
