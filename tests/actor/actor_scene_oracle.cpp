//Original28a8c00/28a8cf0/2cf4380/3116f10 and installed UCRT memcpy stay intact; only required scene allocator is controlled.
#include "msm2/actor.h"
#include "pe.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace msm2::actor;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
uint64_t randomState=0x4163746f7253636e;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n--) *b++=uint8_t(Random());}
struct State {
    Creation creation;
    alignas(16) uint8_t records[2][0x50];
    alignas(16) uint8_t data[4096];
    msm2::Mat4 matrix;
} live,saved,expected;
struct Call {
    uint32_t bytes,alignment;std::string purpose;Creation creation;
    bool operator==(const Call& other) const {
        return bytes==other.bytes && alignment==other.alignment && purpose==other.purpose &&
            !std::memcmp(&creation,&other.creation,sizeof creation);
    }
};
std::vector<Call> calls;
void* allocationResult;
unsigned mutation;
uint64_t allocations,failures,aliases,retained,typeClears;
struct Env final : SceneServices {
    void* AllocateScene(uint32_t bytes,const char* purpose,uint32_t alignment) override {
        calls.push_back({bytes,alignment,purpose,live.creation});
        if(mutation==1)Write(live.records[0]+0x40,live.data+0x500);
        if(mutation==2)Write<uint32_t>(live.data+0x100+0x7c,0x80000300);
        if(mutation==3)Write<uint32_t>(live.data+0x100+0x20,Read<uint32_t>(live.data+0x100+0x20)^0x41800000);
        return allocationResult;
    }
} services;
void* MSABI Allocate(uint32_t bytes,const char* purpose,uint32_t alignment) {return services.AllocateScene(bytes,purpose,alignment);}
size_t Difference(const void* p,const void* q,size_t n) {
    const auto* a=static_cast<const uint8_t*>(p);const auto* b=static_cast<const uint8_t*>(q);
    size_t i=0;while(i<n && a[i]==b[i])++i;return i;
}
}
int main() {
    const std::string home=std::getenv("HOME");
    const auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    exe.set_import("vcruntime140.dll!memcpy",reinterpret_cast<void*>(crt.export_va("memcpy")));
    exe.patch_jump(0x2af3e10,reinterpret_cast<void*>(&Allocate));
    const auto copy=reinterpret_cast<void(MSABI*)(void*,const void*,uint32_t)>(exe.at(0x2cf4380));
    const auto place=reinterpret_cast<void(MSABI*)(void*,const msm2::Mat4*)>(exe.at(0x28a8cf0));
    const auto creation=reinterpret_cast<void(MSABI*)(Creation*,const msm2::Mat4*)>(exe.at(0x28a8c00));
    const uint32_t savedControl=tse::simd::getcsr();
    uint64_t checks=0,roots[3]{};
    for(unsigned c=0;c<180000;++c) {
        Dirty(&live,sizeof live);
        for(auto& row:live.matrix.r) {
            row={float(int32_t(Random()%2001)-1000)/32,float(int32_t(Random()%2001)-1000)/32,
                float(int32_t(Random()%2001)-1000)/32,float(int32_t(Random()%2001)-1000)/32};
        }
        if(c%11==0)live.matrix={{{1,0,0,0},{0,1,0,0},{0,0,1,0},{1,2,3,1}}};
        if(c%13==0)live.matrix.r[0].x=std::bit_cast<float>(uint32_t(Random()));
        const unsigned root=c%3,alias=(c/3)%8;
        mutation=(c/9)%4;
        auto* destination=live.data+0x900;
        const uint32_t bytes=uint32_t((c/7)%0x300);
        const uint8_t* source=live.data+0x100;
        if(alias==1)source=destination;
        if(alias==2)source=destination-4;
        if(alias==3)source=destination+4;
        if(alias==4)source=destination-32;
        if(alias==5)source=destination+32;
        const auto* matrix=&live.matrix;
        if(alias>=1 && alias<=5)matrix=reinterpret_cast<const msm2::Mat4*>(destination+(alias-1)*16);
        Write(live.records[0]+0x40,c%17?live.data+0x100:nullptr);
        Write(live.records[1]+0x40,live.data+0x500);
        Write<uint32_t>(live.data+0x100+0x7c,0x80000100);
        Write(live.creation.b,c%19?live.records[0]:nullptr);
        Write(live.creation.b+8,root==2 && c%5==0?destination:nullptr);
        destination[0x5f]=c%2?2:0;live.data[0x100+0x5f]=c%2?2:1;
        allocationResult=c%7==0?nullptr:alias==6?live.data+0x100:destination;
        if(alias==7)matrix=reinterpret_cast<const msm2::Mat4*>(live.data+0x100+0x10);
        saved=live;calls.clear();tse::simd::setcsr(0x1f80|((c/11)%2?0x40:0)|((c/17)%2?0x8000:0));
        if(root==0)copy(destination,source,bytes);
        else if(root==1)place(destination,matrix);
        else creation(&live.creation,matrix);
        expected=live;const auto expectedCalls=calls;
        live=saved;calls.clear();
        if(root==0)CopyScene(destination,source,bytes);
        else if(root==1)PlaceScene(destination,*matrix);
        else SetCreationTransform(live.creation,*matrix,services);
        checks+=2;++roots[root];
        if(std::memcmp(&live,&expected,sizeof live) || calls!=expectedCalls) {
            std::printf("FAIL actor scene%u root%u alias%u mutation%u bytes%u state+%zx calls%zu/%zu\n",c,root,alias,mutation,bytes,
                Difference(&live,&expected,sizeof live),calls.size(),expectedCalls.size());return 1;
        }
        aliases+=alias!=0;allocations+=calls.size();failures+=!allocationResult && !calls.empty();
        retained+=root==2 && Read<void*>(saved.creation.b+8)!=nullptr;
        auto* result=Read<const uint8_t*>(live.creation.b+8);
        typeClears+=root==2 && result && result[0x5f]==2;
    }
    tse::simd::setcsr(savedControl);
    if(!allocations || !failures || !retained || !typeClears) {std::puts("FAIL scene branch coverage");return 1;}
    std::printf("actor Scene original: %llu copy/%llu place/%llu creation roots;whole storage+allocation order %llu checks0;aliases%llu allocs%llu failures%llu retained%llu type2%llu\n",
        (unsigned long long)roots[0],(unsigned long long)roots[1],(unsigned long long)roots[2],(unsigned long long)checks,
        (unsigned long long)aliases,(unsigned long long)allocations,(unsigned long long)failures,(unsigned long long)retained,(unsigned long long)typeClears);
}
