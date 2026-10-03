// Original shared-slot allocation2d55fb0, byte retain2d56160 and release2d55f20; complete retained buffers/aliases.
#include "msm2/source_pool.h"
#include "oracle.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>

#define MSABI __attribute__((ms_abi))
using namespace msm2::audio;
namespace {
template<class T> void Put(void* p,size_t at,T v) { std::memcpy(static_cast<uint8_t*>(p)+at,&v,sizeof v); }
struct Heap {
  alignas(16) std::array<uint8_t,0x230> manager;
  std::array<uint64_t,4> occupied;
  std::array<uint8_t,256> references;
  std::array<SourceSharedRecord,256> records;
  std::array<uint8_t,16> guards;
} heap;
}
int main() {
  auto& o=ts::Oracle::get();
  const auto allocate=o.fn<MSABI uint32_t (*)(void*)>(0x2d55fb0);
  const auto retain=o.fn<MSABI void (*)(void*,int32_t)>(0x2d56160);
  const auto release=o.fn<MSABI void (*)(void*,int32_t)>(0x2d55f20);
  std::mt19937 rng(0x2d55fb0);size_t checks=0,bad=0,allocations=0,full=0,retains=0,releases=0;
  const auto check=[&](bool good,unsigned n,unsigned step,const char* label) {
    ++checks;if(!good&&bad++<8)std::printf("scene%u step%u %s differs\n",n,step,label);
  };
  for(unsigned n=0;n<10000;++n) {
    auto* bytes=reinterpret_cast<uint8_t*>(&heap);for(size_t at=0;at<sizeof heap;++at)bytes[at]=uint8_t(rng());
    const size_t words=n%5,count=words*64;
    auto* occupied=n%7==0?reinterpret_cast<uint64_t*>(heap.records.data()):heap.occupied.data();
    auto* refs=n%11==0?reinterpret_cast<uint8_t*>(heap.records.data())+8*48:heap.references.data();
    if(n%4==0)for(size_t at=0;at<words;++at)occupied[at]=UINT64_MAX;
    else if(n%4==1)for(size_t at=0;at<words;++at)occupied[at]=0;
    else if(n%4==2&&words) {
      for(size_t at=0;at<words;++at)occupied[at]=UINT64_MAX;
      occupied[(n/5)%words]^=uint64_t(1)<<(rng()%64);
    }
    Put(heap.manager.data(),0x200,occupied);Put(heap.manager.data(),0x208,refs);
    Put(heap.manager.data(),0x210,uint32_t(words));Put(heap.manager.data(),0x218,heap.records.data());
    SourceSharedSlots state{{occupied,words},{refs,count},{heap.records.data(),count}};
    for(unsigned step=0;step<80;++step) {
      unsigned action=rng()%3;if(!count)action=0;
      const int32_t index=action==2&&rng()%5==0?-1:count?int32_t(rng()%count):-1;
      if(count&&step%13==0)refs[uint32_t(index==-1?0:index)]=step%26==0?255:0;
      if(count&&step%17==0)refs[uint32_t(index==-1?0:index)]=1;
      const auto before=heap;uint32_t expected=0x76543891;
      if(!action)expected=allocate(heap.manager.data());
      else if(action==1)retain(heap.manager.data(),index);
      else release(heap.manager.data(),index);
      const auto after=heap;heap=before;uint32_t actual=0x76543891;
      if(!action)actual=AllocateSharedSourceSlot(state);
      else if(action==1)RetainSharedSourceSlot(state,index);
      else ReleaseSharedSourceSlot(state,index);
      check(actual==expected,n,step,"native allocation return/full sentinel");
      check(std::memcmp(&heap,&after,sizeof heap)==0,n,step,"whole manager/occupied/references/48-byte records/guards/aliases");
      if(!action){++allocations;full+=expected==UINT32_MAX;}else if(action==1)++retains;else ++releases;
    }
  }
  std::printf("shared-source800000 retained ops/%zu allocations/%zu full/%zu retains/%zu releases/%zu checks/%zu differences\n",
              allocations,full,retains,releases,checks,bad);
  return bad?1:0;
}
