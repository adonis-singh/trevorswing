// Original Attitude initialization, state decision, both phases and graph writes.
// Component queries/virtuals are controlled external inputs; all Attitude code runs from the exe.
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <vector>
#include "msm2/hero_attitude.h"
#include "msm2/math.h"
#include "oracle.h"
#define MSABI __attribute__((ms_abi))
namespace {
using namespace msm2;
using namespace msm2::hero;
template<class T> void put(void* p, size_t off, T v) { std::memcpy(static_cast<uint8_t*>(p)+off, &v, sizeof v); }
template<class T> T get(const void* p, size_t off) { T v; std::memcpy(&v, static_cast<const uint8_t*>(p)+off, sizeof v); return v; }
alignas(16) std::array<uint8_t,0x90> component{}, actor{};
std::array<uint8_t,0x330> cache{};
std::array<uint8_t,0x900> tmMemory{};
std::array<uint64_t,259> tmVtable{};
std::array<uint8_t,0x140> control{};
std::array<uint8_t,0xa0> other220{};
std::array<uint8_t,0x70> other120{};
std::array<uint8_t,0x190> other2c8{};
std::array<uint8_t,0x50> other148{};
std::array<uint8_t,0x720> mover{};
std::array<uint8_t,0x560> profile{};
std::array<uint8_t,8> combat{}, action{}, graph{};
std::array<uint64_t,121> actionVtable{};
const AttitudeInputs* input;
std::optional<uint32_t> currentTag;
std::vector<uint32_t> tagWrites;
MSABI void Boundary() {}
MSABI void* Cache(void*) { return cache.data(); }
MSABI void* State(void*) { return actor.data(); }
MSABI uint8_t IsA(void*, void*) { return input->tmStateResets68; }
MSABI void* CombatAction(void*, uint32_t) { return action.data(); }
MSABI uint8_t Timer(void*, float* value) { *value = input->combatTimer; return input->combatTimerPresent; }
MSABI void* Profile(void*) { return input->profileMode ? profile.data() : nullptr; }
MSABI uint32_t GraphTag(void*, uint32_t hash) { if (hash != 0x5398d53b) std::abort(); return *currentTag; }
MSABI void SetTag(void*, uint32_t hash, uint32_t tag) { if (hash != 0x5398d53b) std::abort(); tagWrites.push_back(tag); }
MSABI uint8_t Combat770(void*) { return input->combat770; }
MSABI uint8_t Combat720(void*) { return input->combat720; }
MSABI uint8_t Tm258(void*, uint32_t, uint32_t, uint32_t) { return input->tmVf258; }
MSABI uint8_t Tm801(void*) { return input->tmMode801; }
MSABI uint8_t Tm802(void*) { return input->tmMode802; }
MSABI void* Actor(void*) { return input->moverActorComponent ? actor.data() : nullptr; }
MSABI void* Find(void*, void*) { return actor.data(); }
uint64_t rng=0x332977813u;
uint32_t draw() { rng ^= rng>>12; rng ^= rng<<25; rng ^= rng>>27; return uint32_t((rng*2685821657736338717ull)>>32); }
float number() {
  constexpr uint32_t special[]={0,0x80000000,1,0x007fffff,0x00800000,0x3f800000,0xbf800000,
                               0x7f800000,0xff800000,0x7fc00123,0xffc00456,0x7f800789};
  const auto d=draw();
  return d%3==0 ? std::bit_cast<float>(special[draw()%std::size(special)]) :
         d%3==1 ? std::bit_cast<float>(draw()) : float(int32_t(draw()))*0x1p-28f;
}
Attitude randomState() {
  Attitude s;
  s.mode=int32_t(draw()%5); s.baseMode=int32_t(draw()%5); s.modeTime=number();
  s.count5c=int32_t(draw()%3)-1; s.count60=int32_t(draw()%3)-1; s.count64=int32_t(draw()%3)-1;
  s.time68=number(); s.time6c=number(); s.time70=number(); s.time74=number(); s.time78=number();
  s.time7c=number(); s.time80=number(); s.time84=number();
  s.flags88=uint8_t(draw()); s.flags89=uint8_t(draw()); s.pad[0]=uint8_t(draw()); s.pad[1]=uint8_t(draw());
  return s;
}
AttitudeInputs randomInput() {
  AttitudeInputs i{};
  i.controlActive=draw()&1; i.tmPresent=draw()&1; i.tmStateResets68=draw()&1; i.tmFlags7d0=draw();
  i.component220Bit0=draw()&1; i.component120Active=draw()&1; i.combatTimerPresent=draw()&1;
  i.combatTimer=number(); if (draw()&1) i.profileMode=int32_t(draw()%5);
  i.component2c8Count=int32_t(draw()%3)-1; if (draw()&1) i.mode148=int8_t(draw());
  i.combat770=draw()&1; i.combat720=draw()&1; i.tmVf258=draw()&1;
  i.tmMode801=draw()&1; i.tmMode802=draw()&1; i.moverActorComponent=draw()&1;
  i.frameTime=number();
  return i;
}
void prepare(ts::Oracle& o, const AttitudeInputs& i) {
  input=&i;
  put(component.data(),0x10,actor.data()); put(component.data(),0x48,cache.data());
  put(cache.data(),0x50,currentTag ? graph.data() : nullptr);
  put(cache.data(),0x80,profile.data()); put(cache.data(),0xa0,i.controlActive ? control.data() : nullptr);
  put(cache.data(),0xb8,i.tmPresent ? tmMemory.data() : nullptr); put(cache.data(),0xd0,combat.data());
  put(cache.data(),0xf8,mover.data()); put(cache.data(),0x120,other120.data());
  put(cache.data(),0x148,i.mode148 ? other148.data() : nullptr); put(cache.data(),0x220,other220.data());
  put(cache.data(),0x2c8,other2c8.data());
  put(tmMemory.data(),0x7d0,i.tmFlags7d0); control[0x134]=0;
  other220[0x90]=uint8_t(i.component220Bit0); put(other120.data(),0x68,uint32_t(i.component120Active));
  put(other2c8.data(),0x184,i.component2c8Count); other148[0x48]=uint8_t(i.mode148.value_or(0));
  put(profile.data(),0x550,i.profileMode.value_or(0)); put(o.exe.at(0xc10e6e8),0,i.frameTime);
  tagWrites.clear();
}
void store(const Attitude& s) { std::memcpy(component.data()+0x50,&s,sizeof s); }
void compare(ts::Checker& k, const Attitude& s, const char* what, uint64_t n) {
  k.eq_bytes({reinterpret_cast<const uint8_t*>(&s),sizeof s},{component.data()+0x50,sizeof s},what,n);
}
}
int main() {
  auto& o=ts::Oracle::get(); ts::Checker k{"hero_attitude_oracle"};
  o.exe.patch_jump(0x29b9e00,(const void*)&Boundary); o.exe.patch_jump(0x29b9ef0,(const void*)&Boundary);
  o.exe.patch_jump(0xf230a0,(const void*)&Cache); o.exe.patch_jump(0x11377b0,(const void*)&State);
  o.exe.patch_jump(0x29ba530,(const void*)&IsA); o.exe.patch_jump(0x115bac0,(const void*)&CombatAction);
  o.exe.patch_jump(0x107e0a0,(const void*)&Profile); o.exe.patch_jump(0x28cc260,(const void*)&GraphTag);
  o.exe.patch_jump(0x28ce990,(const void*)&SetTag); o.exe.patch_jump(0x115c770,(const void*)&Combat770);
  o.exe.patch_jump(0x115c720,(const void*)&Combat720); o.exe.patch_jump(0x11387c0,(const void*)&Tm801);
  o.exe.patch_jump(0x11387f0,(const void*)&Tm802); o.exe.patch_jump(0x28a8970,(const void*)&Actor);
  o.exe.patch_jump(0x29bd860,(const void*)&Find); o.exe.patch_jump(0x29bea20,(const void*)&Find);
  tmVtable[258]=uint64_t(&Tm258); put(tmMemory.data(),0,tmVtable.data());
  actionVtable[120]=uint64_t(&Timer); put(action.data(),0,actionVtable.data());
  const auto init=o.fn<MSABI void (*)(void*)>(0xf09960);
  const auto select=o.fn<MSABI int32_t (*)(void*)>(0xf09cf0);
  const auto pre=o.fn<MSABI void (*)(void*,float)>(0xf0a0e0);
  const auto post=o.fn<MSABI void (*)(void*,float)>(0xf0a370);
  const auto phaseA=o.fn<MSABI void (*)(void*,int32_t,float)>(0xf09bb0);
  uint64_t calls=0,writes=0;
  for (const uint32_t csr : {0x1f80u,0x9fc0u}) {
    simd::setcsr(csr);
    for (uint64_t n=0;n!=200000;++n) {
      const Attitude saved=randomState(); const auto in=randomInput(); const float dt=number();
      currentTag=draw()%3 ? std::optional<uint32_t>(draw()%2 ? 0xf467ab84 : 0xb5f3b93b) : std::nullopt;
      prepare(o,in);
      Attitude s=saved; store(s); init(component.data()); AttitudeInit(s); compare(k,s,"init",n);
      k.eq_u32(get<void*>(cache.data(),0x2a8)==component.data(),1,"cache registration",n);
      s=saved;store(s);const auto want=select(component.data()),got=AttitudeSelect(s,in);
      k.eq_u32(uint32_t(got),uint32_t(want),"mode",n);compare(k,s,"select writes",n);
      s=saved;store(s);pre(component.data(),dt);AttitudePrepare(s,dt,in);compare(k,s,"prepare",n);
      s=saved;store(s);post(component.data(),dt);const auto tag=AttitudeGraphTag(s,currentTag);AttitudePhaseB(s,dt,in);
      compare(k,s,"phase B",n);k.eq_u32(tagWrites.size(),tag.has_value(),"graph writes",n);
      if (tag && !tagWrites.empty()) k.eq_u32(*tag,tagWrites[0],"graph tag",n);
      writes+=tagWrites.size(); calls+=4;
      // Original array phase includes component scaled dt; use finite dt so this boundary is exact.
      const float finiteDt=float(draw()%20)*.001f;
      s=saved;store(s);put(component.data(),0x18,1.f);component[0x25]=1;
      void* list[]={component.data(),component.data()};
      phaseA(list,1,finiteDt);AttitudePhaseA(s,finiteDt,in);compare(k,s,"phase A",n);++calls;
    }
    for (uint64_t chain=0;chain!=2000;++chain) {
      Attitude s=randomState();store(s);init(component.data());AttitudeInit(s);
      currentTag=0;
      for (uint64_t frame=0;frame!=32;++frame) {
        auto in=chain%2 ? randomInput() : AttitudeInputs{};
        const float dt=1.f/60.f;in.frameTime=double(dt);
        prepare(o,in);put(component.data(),0x18,1.f);component[0x25]=1;
        void* list[]={component.data(),component.data()};
        phaseA(list,1,dt);AttitudePhaseA(s,dt,in);
        compare(k,s,"retained phase A",chain*32+frame);
        const auto tag=AttitudeGraphTag(s,currentTag);
        post(component.data(),dt);AttitudePhaseB(s,dt,in);
        compare(k,s,"retained phase B",chain*32+frame);
        k.eq_u32(tagWrites.size(),tag.has_value(),"retained graph write",chain*32+frame);
        if (tag && !tagWrites.empty()) k.eq_u32(*tag,tagWrites[0],"retained graph tag",chain*32+frame);
        if (!tagWrites.empty()) currentTag=tagWrites.back();
        calls+=2;writes+=tagWrites.size();
      }
    }
  }
  std::printf("native Attitude %llu calls, %llu graph writes\n",(unsigned long long)calls,(unsigned long long)writes);
  return k.report();
}
