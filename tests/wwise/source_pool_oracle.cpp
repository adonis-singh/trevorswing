// Original2d4ea40/2d4c130 versus retained typed pool; property/registry/command services are controlled.
#include "msm2/source_pool.h"
#include "oracle.h"
#include "tse/simd.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#define MSABI __attribute__((ms_abi))
using namespace msm2::audio;
namespace {
template<class T> void Put(void* p,size_t at,T v) { std::memcpy(static_cast<uint8_t*>(p)+at,&v,sizeof v); }
template<class T> T Get(const void* p,size_t at) { T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+at,sizeof v);return v; }
constexpr size_t Count=8;
struct Property { void** vtable; uint8_t* data; uint64_t stride; bool reset; uint8_t reserved[7]; };
struct Heap {
  alignas(16) std::array<uint8_t,0x3a0> manager;
  std::array<SourceRecord,Count> records;
  std::array<SourceSlot,Count> slots;
  std::array<uint8_t,Count> status;
  std::array<Property,64> properties;
  std::array<Property*,64> propertyPointers;
  std::array<std::array<std::array<uint8_t,16>,Count>,64> data;
  alignas(16) std::array<float,16> root;
  std::array<uint32_t,4> out;
} heap;
struct Call {
  uint32_t kind,index,value,active;
  uint64_t free;
  std::array<uint8_t,0x78> record;
  std::array<uint32_t,4> info;
  bool operator==(const Call&) const = default;
};
struct Env : SourcePoolEnv {
  SourcePool* pool=nullptr;
  SourceRecord* current=nullptr;
  float* root=nullptr;
  uint32_t* out=nullptr;
  const char* name=nullptr;
  int32_t registration=1;
  uint32_t mutations=0;
  size_t badBoundary=0;
  std::vector<Call> calls;
  void Sync() {
    if(pool) { Put(heap.manager.data(),0x48,pool->free);Put(heap.manager.data(),0x50,pool->active); }
  }
  void Log(uint32_t kind,uint32_t index,uint32_t value,const std::array<float,4>& info={}) {
    Sync();
    const auto* free=Get<SourceSlot*>(heap.manager.data(),0x48);
    const auto offset=free ? uint64_t(free-heap.slots.data())+1 : 0;
    Call c{kind,index,value,Get<uint32_t>(heap.manager.data(),0x50),offset,current->bytes,{}};
    std::memcpy(c.info.data(),info.data(),16);calls.push_back(c);
  }
  void ResetProperty(uint32_t property,uint16_t slot) override {
    Log(0,property,slot);heap.data[property][slot].fill(0);
  }
  void InitializeProperty(uint32_t property,uint16_t slot,uint32_t handle) override {
    Log(1,property,handle);Put(heap.data[property][slot].data(),0,handle);
    if(mutations&1) Put(current->bytes.data(),0x60,float(int32_t(property)-30)/8);
    if(mutations&2) *out^=uint32_t(property+1)*0x10571;
  }
  int32_t RegisterSource(SourceRecord& record,const char* n) override {
    badBoundary+=&record!=current || n!=name;Log(2,0,uint32_t(registration));
    if(mutations&4) { Put(record.bytes.data(),0,1.25f);Put(record.bytes.data(),4,-2.5f);Put(record.bytes.data(),8,3.75f); }
    return registration;
  }
  void QueueSource(SourceRecord& record,uint32_t kind,const std::array<float,4>& info) override {
    badBoundary+=&record!=current || kind!=0;Log(3,0,kind,info);
    if(mutations&8) { root[12]=4.25f;root[13]=-5.5f;root[14]=6.75f; }
  }
  void QueuePosition(uint32_t key,const std::array<float,4>& info) override {
    Log(4,0,key,info);
    if(mutations&16) { root[12]=-7.25f;root[13]=8.5f;root[14]=-9.75f; }
  }
  void RegistrationFailed(const char* n,int32_t status) override {
    badBoundary+=n!=name || status!=registration;Log(5,0,uint32_t(status));
  }
  void SetDefaultListener(SourceRecord& record,uint32_t enabled) override {
    badBoundary+=&record!=current || enabled!=1;Log(6,0,enabled);
    Put(record.bytes.data(),0x48,uint64_t(0x1762364e));
  }
} env;
uint32_t PropertyIndex(void* p) {
  const auto* prop=static_cast<Property*>(p);
  if(prop<heap.properties.data() || prop>=heap.properties.data()+64) { ++env.badBoundary;return 0; }
  return uint32_t(prop-heap.properties.data());
}
MSABI void Reset(void* p,uint32_t slot) { env.ResetProperty(PropertyIndex(p),uint16_t(slot)); }
MSABI void Init(void* p,uint32_t handle,void* data) {
  const auto index=PropertyIndex(p);
  const auto offset=static_cast<uint8_t*>(data)-heap.data[index][0].data();
  env.badBoundary+=offset<0 || offset>=int64_t(Count*16) || offset%16!=0;
  env.InitializeProperty(index,uint16_t(offset/16),handle);
}
MSABI int32_t Register(SourceRecord* record,const char* name) { return env.RegisterSource(*record,name); }
MSABI void Queue(void* manager,SourceRecord* record,uint32_t kind,const std::array<float,4>* info) {
  env.badBoundary+=manager!=heap.manager.data()+0x58;env.QueueSource(*record,kind,*info);
}
MSABI void Position(void* manager,uint32_t key,const std::array<float,4>* info) {
  env.badBoundary+=manager!=heap.manager.data()+0x58;env.QueuePosition(key,*info);
}
MSABI void Warning(const char*,uint32_t line,const char*,const char* name,int32_t status) {
  env.badBoundary+=line!=0x26b;env.RegistrationFailed(name,status);
}
MSABI void Listener(SourceRecord* record,uint32_t enabled) { env.SetDefaultListener(*record,enabled); }
}
int main() {
  auto& o=ts::Oracle::get();
  o.exe.patch_jump(0x4d60390,(const void*)&Register);o.exe.patch_jump(0x31548c0,(const void*)&Queue);
  o.exe.patch_jump(0x3158560,(const void*)&Position);o.exe.patch_jump(0x2d2d430,(const void*)&Warning);
  o.exe.patch_jump(0x4d58980,(const void*)&Listener);
  const auto create=o.fn<MSABI bool (*)(void*,uint32_t*,float*,const char*,uint32_t,uint32_t)>(0x2d4ea40);
  const auto init=o.fn<MSABI void (*)(SourceRecord*,float*,const char*)>(0x2d4c130);
  std::array<void*,8> vtable{};vtable[2]=reinterpret_cast<void*>(&Init);vtable[7]=reinterpret_cast<void*>(&Reset);
  std::mt19937 rng(0x2d4ea40);
  const char* names[]={"Peter","Miles","",nullptr};
  size_t checks=0,bad=0,calls=0,allocated=0,failures=0;
  const auto check=[&](bool ok,unsigned scene,unsigned step,const char* label) {
    ++checks;if(!ok && bad++<16)std::printf("scene%u step%u %s differs\n",scene,step,label);
  };
  const auto randomHeap=[&] { auto* p=reinterpret_cast<uint8_t*>(&heap);for(size_t i=0;i<sizeof heap;++i)p[i]=uint8_t(rng()); };
  const auto oldCsr=simd::getcsr();
  for(unsigned mode=0;mode<2;++mode) {
    simd::setcsr(mode?0x9fc0:0x1f80);
    for(unsigned n=0;n<10000;++n) {
      randomHeap();
      const uint32_t propertyCount=n%5 ? 1+rng()%64 : 0;
      const uint64_t mask=n%3 ? (uint64_t(rng())<<32)|rng() : (uint64_t(1)<<(rng()%64));
      std::array<bool,64> reset;
      for(size_t i=0;i<64;++i) {
        reset[i]=bool(rng()%2);heap.properties[i]={vtable.data(),heap.data[i][0].data(),16,reset[i],{}};
        heap.propertyPointers[i]=&heap.properties[i];
      }
      std::array<unsigned,Count> order;for(size_t i=0;i<Count;++i)order[i]=unsigned(i);
      std::shuffle(order.begin(),order.end(),rng);
      for(size_t i=0;i<Count;++i) heap.slots[order[i]].next=i+1<Count ? &heap.slots[order[i+1]] : nullptr;
      Put(heap.manager.data(),0x38,heap.records.data());Put(heap.manager.data(),0x40,heap.slots.data());
      Put(heap.manager.data(),0x48,&heap.slots[order[0]]);Put(heap.manager.data(),0x50,uint32_t(rng()));
      Put(heap.manager.data(),0x338,heap.status.data());Put(heap.manager.data(),0x380,mask);
      Put(heap.manager.data(),0x388,heap.propertyPointers.data());Put(heap.manager.data(),0x390,propertyCount);
      SourcePool pool{heap.records,heap.slots,&heap.slots[order[0]],Get<uint32_t>(heap.manager.data(),0x50),
                      heap.status,propertyCount,mask,reset};
      for(unsigned step=0;step<10;++step) {
        for(auto& f:heap.root) f=float(int32_t(rng()%1025)-512)/64;
        const unsigned pattern=(n+step)%20;
        if(pattern<5) {
          constexpr uint32_t bits[]={0,0x80000000,0x7fc13629,1,0x7f800000};
          heap.root[4]=heap.root[8]=std::bit_cast<float>(bits[pattern]);
          heap.root[5]=heap.root[9]=0;heap.root[6]=heap.root[10]=1;
        } else if(pattern==5) heap.root[4]=heap.root[5]=heap.root[6]=heap.root[8]=heap.root[9]=heap.root[10]=0;
        else if(pattern==6) for(size_t i:{4,5,6,8,9,10})heap.root[i]=std::bit_cast<float>(uint32_t(1+rng()%100));
        auto* slot=Get<SourceSlot*>(heap.manager.data(),0x48);
        const size_t index=slot ? size_t(slot-heap.slots.data()) : 0;
        auto& row=heap.records[index];
        float* root=pattern>=15 && slot ? reinterpret_cast<float*>(row.bytes.data()+((n+step)%5)*4) : heap.root.data();
        uint32_t* out=n%4 || !slot ? &heap.out[1] : reinterpret_cast<uint32_t*>(row.bytes.data()+0x60);
        const char* name=names[rng()%4];const uint32_t flags=rng(),owner=rng();
        const int32_t registration=int32_t(rng()%5)-2;
        env.pool=nullptr;env.current=&row;env.root=root;env.out=out;env.name=name;
        env.registration=registration;env.mutations=pattern<10 ? rng()%32 : 0;env.badBoundary=0;env.calls.clear();
        const auto before=heap;
        const bool expected=create(heap.manager.data(),out,root,name,flags,owner);
        const auto after=heap;const auto expectedCalls=env.calls;const auto nativeBad=env.badBoundary;
        heap=before;env.pool=&pool;env.badBoundary=0;env.calls.clear();
        const bool actual=CreatePoolSource(pool,*out,std::span<const float,16>(root,16),name,flags,owner,env);
        env.Sync();
        allocated+=slot!=nullptr;failures+=slot && registration!=1;calls+=expectedCalls.size();
        if(bad<4 && std::memcmp(&heap,&after,sizeof heap)) {
          const auto* a=reinterpret_cast<const uint8_t*>(&heap),*b=reinterpret_cast<const uint8_t*>(&after);
          unsigned shown=0;
          for(size_t i=0;i<sizeof heap && shown<8;++i) if(a[i]!=b[i]) {
            std::printf("  heap+%zx native%02x port%02x\n",i,b[i],a[i]);++shown;
          }
          std::printf("  propertyCount%u mutations%x pattern%u calls%zu/%zu\n",propertyCount,env.mutations,pattern,expectedCalls.size(),env.calls.size());
          for(size_t i=0;i<std::min(expectedCalls.size(),env.calls.size());++i) if(!(expectedCalls[i]==env.calls[i])) {
            std::printf("  first call%zu kind%u/%u index%u/%u value%x/%x\n",i,expectedCalls[i].kind,env.calls[i].kind,
                        expectedCalls[i].index,env.calls[i].index,expectedCalls[i].value,env.calls[i].value);break;
          }
        }
        check(actual==expected,n,step,"return");
        check(std::memcmp(&heap,&after,sizeof heap)==0,n,step,"whole manager/slots/records/properties/root/output/guards");
        check(env.calls==expectedCalls,n,step,"ordered properties/registration/commands/listener");
        check(nativeBad==0 && env.badBoundary==0,n,step,"boundary arguments");
      }
      // Independent initialization includes root/output overlap and every byte left untouched by native.
      randomHeap();auto& row=heap.records[0];
      float* root=n%2 ? heap.root.data() : reinterpret_cast<float*>(row.bytes.data()+((n/2)%5)*4);
      const char* name=names[n%4];const auto before=heap;
      init(&row,root,name);const auto after=heap;heap=before;
      InitializeSourceRecord(row,std::span<const float,16>(root,16),name);
      check(std::memcmp(&heap,&after,sizeof heap)==0,n,10,"standalone initialization aliases/untouched bytes");
    }
  }
  simd::setcsr(oldCsr);
  std::printf("source-pool:200000 retained creates/20000 aliased initializations/%zu allocations/%zu failed registrations/%zu service calls/%zu checks/%zu mismatches\n",
              allocated,failures,calls,checks,bad);
  return bad?1:0;
}
