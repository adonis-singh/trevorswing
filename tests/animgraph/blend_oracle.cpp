// Original28d5050: retained slot/instance blend state and selected current handles.
// Registry lookup/destruction and actor lookup are ownership boundaries; blend arithmetic is native.
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <map>
#include <cstdlib>
#include "msm2/animgraph.h"
#include "oracle.h"
#define MSABI __attribute__((ms_abi))
namespace {
using namespace msm2; using namespace msm2::animgraph;
template<class T> void put(void* p,size_t off,T v) { std::memcpy(static_cast<uint8_t*>(p)+off,&v,sizeof v); }
template<class T> T get(const void* p,size_t off) { T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+off,sizeof v);return v; }
std::map<uint32_t,std::array<uint8_t,0x470>> entries;
MSABI void* lookup(void*,uint32_t h) { auto i=entries.find(h);return i==entries.end()?nullptr:i->second.data(); }
MSABI void release(void*,uint32_t) {}
MSABI void* actor(void*) { return nullptr; }
MSABI void* (*emptyCommand)(void*,uint16_t,uint8_t);
// Prepared empty child output; the original slot mixer/weight/command logic remains native.
MSABI void* child(void* instance,void* command,void*,float,const void*,uint8_t) {
  if(command) { emptyCommand(command,1,get<uint8_t>(instance,0x1e)); put(instance,4,get<uint32_t>(instance,4)|kPushed); }
  return static_cast<uint8_t*>(instance)+0x3d0;
}
uint64_t rng=0x189122bbe;
uint32_t draw() { rng^=rng>>12;rng^=rng<<25;rng^=rng>>27;return uint32_t(rng*2685821657736338717ull>>32); }
float real() { return float(draw()%10001)*.0001f; }
}
int main() {
  auto& o=ts::Oracle::get(); ts::Checker k{"graph_blend_oracle"};
  o.exe.patch_jump(0x28b6720,(const void*)&lookup);o.exe.patch_jump(0x28d1f80,(const void*)&release);
  o.exe.patch_jump(0x28a8970,(const void*)&actor);
  emptyCommand=o.fn<MSABI void* (*)(void*,uint16_t,uint8_t)>(0x291fac0);
  o.exe.patch_jump(0x28db140,(const void*)&child);
  const auto mix=o.fn<MSABI void (*)(void*,void*,void*,uint32_t,float,uint16_t)>(0x28d4b80);
  const assets::Archives archives(std::string(std::getenv("HOME"))+"/Games/MSM2");
  const pose::Rig rig(archives.Extract(HeroModel("peter")));
  const Clips clips(archives,{},rig);
  const auto update=o.fn<MSABI uint32_t (*)(void*,void*,uint32_t,float)>(0x28d5050);
  auto data=std::make_shared<Data>();
  for (uint32_t layer=0;layer!=24;++layer) {
    ClassDef c{};c.w[0]=layer+1;c.w[12]=layer;
    for (int j=14;j!=18;++j)c.w[j]=std::bit_cast<uint32_t>(1.f);
    data->classes.emplace(c.hash(),c);
  }
  for (uint64_t n=0;n!=50000;++n) {
    Graph graph(data, std::make_shared<VariantHistory>());
    for (uint32_t layer : {0u,1u,23u}) {
      if(n%7==0 && layer!=0)continue;
      const auto count=1+draw()%6;
      for (uint32_t j=0;j!=count;++j) {
        graph.Request(layer+1,1.f);
        for (auto* in:graph.Layer(layer)) {
          in->flags=kActive;in->blendElapsed=.5f;in->blendSecs=1;in->blendInv=1;in->weight=1;
        }
      }
      for (auto* in:graph.Layer(layer)) {
        in->flags=kActive|(draw()&(kBlendIn|kBlendOut|kAdditive|kWeightHeld|kAutoOut|kAllEvents|0x4000));
        in->blendRate=real()*2;in->blendSecs=.01f+real();in->blendInv=1.f/in->blendSecs;
        in->blendElapsed=real()*in->blendSecs;in->weight=real();in->duration=.1f+real()*5;
        in->phase=real();in->words[2]=real()*.4f;
      }
    }
    alignas(16) std::array<uint8_t,0x470> runtime{};
    std::array<std::array<uint8_t,0x40>,24> slots{};
    std::array<uint32_t,24> current{};
    std::array<uint8_t,0x300> output{};
    put(runtime.data(),0x48,slots.data());put(runtime.data(),0xe0,current.data());
    std::memset(runtime.data()+0x60,0xff,24);
    entries.clear();uint8_t* previous=nullptr;uint64_t presence=0;
    for (uint32_t layer : {0u,1u,23u}) {
      const auto& list=graph.Layer(layer);if(list.empty())continue;
      auto* slot=slots[layer].data();slot[0]=uint8_t(layer);slot[1]=uint8_t(list.size());
      put(slot,0x1c,-1.f);runtime[0x60+layer]=uint8_t(layer);presence|=uint64_t(1)<<layer;
      if(previous)put(previous,0x38,slot);else put(runtime.data(),0x50,slot);previous=slot;
      for(size_t j=0;j!=list.size();++j) {
        const auto& in=*list[j];auto& e=entries[in.handle];
        put(e.data(),4,in.flags);e[0x1e]=uint8_t(layer);put(e.data(),0x3f4,in.phase);
        put(e.data(),0x400,in.duration);put(e.data(),0x408,in.blendRate);put(e.data(),0x40c,in.blendElapsed);
        put(e.data(),0x410,in.weight);put(e.data(),0x414,in.blendSecs);put(e.data(),0x418,in.blendInv);
        put(e.data(),0x424,in.words[2]);put(e.data(),0x42c,in.handle);put(slot,4+j*4,in.handle);
      }
    }
    put(runtime.data(),0x30,presence);
    const float dt=n%17 ? real()*.1f : -.05f;
    pose::Commands portCommands(0x4000,0x32,0), nativeCommands(0x4000,0x32,0);
    const auto count=update(runtime.data(),output.data(),48,dt);
    mix(runtime.data(),const_cast<uint8_t*>(nativeCommands.Data()),output.data(),count,dt,0);
    const Graph::Emit emit{portCommands,clips};graph.Advance(dt,&emit);
    // Command header retains its stack/base/write pointers; compare their buffer offsets.
    std::array<uint8_t,0x4000> portBytes{}, nativeBytes{};
    std::memcpy(portBytes.data(),portCommands.Data(),portBytes.size());
    std::memcpy(nativeBytes.data(),nativeCommands.Data(),nativeBytes.size());
    for(size_t off : {8u,0x10u,0x40u,0x48u}) {
      put(portBytes.data(),off,get<uint64_t>(portBytes.data(),off) ? get<uint64_t>(portBytes.data(),off)-reinterpret_cast<uint64_t>(portCommands.Data()) : 0ull);
      put(nativeBytes.data(),off,get<uint64_t>(nativeBytes.data(),off) ? get<uint64_t>(nativeBytes.data(),off)-reinterpret_cast<uint64_t>(nativeCommands.Data()) : 0ull);
    }
    k.eq_bytes(portBytes,nativeBytes,"command tree",n);
    uint64_t portPresence=0;
    for (uint32_t layer : {0u,1u,23u}) {
      const auto& list=graph.Layer(layer);if(!list.empty())portPresence|=uint64_t(1)<<layer;
      const auto* cur=graph.Current(layer);
      if(!list.empty())k.eq_u32(cur?cur->handle:0,current[layer],"current",n);
    }
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&portPresence),8},{runtime.data()+0x30,8},"presence",n);
    for (const auto& [h,e]:entries) {
      const Instance* in=nullptr;
      for(const auto* candidate:graph.Layer(e[0x1e]))if(candidate->handle==h)in=candidate;
      const auto flags=get<uint32_t>(e.data(),4);
      k.eq_u32(in!=nullptr,(flags&kActive)!=0,"retained",n);
      if(!in)continue;
      k.eq_u32(in->flags,flags,"flags",n);
      k.eq_u32(in->commandOffset,get<uint16_t>(e.data(),0x3cc),"subtree offset",n);
      const float blend[]={in->blendElapsed,in->weight,in->blendSecs,in->blendInv};
      k.eq_bytes({reinterpret_cast<const uint8_t*>(blend),sizeof blend},{e.data()+0x40c,sizeof blend},"blend state",n);
    }
  }
  return k.report();
}
