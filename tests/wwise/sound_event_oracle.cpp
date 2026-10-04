// Original event policy and binary search, complete retained output/metadata bytes, no patched functions.
#include "msm2/sound_event.h"
#include "oracle.h"
#include "tse/simd.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>

#define MSABI __attribute__((ms_abi))
using namespace msm2::audio;
namespace {
template<class T> void Put(void* p, size_t at, T v) { std::memcpy(static_cast<std::byte*>(p) + at, &v, sizeof v); }
template<class T> T Get(const void* p,size_t at) { T v;std::memcpy(&v,static_cast<const std::byte*>(p)+at,sizeof v);return v; }
}
int main() {
  auto& o = ts::Oracle::get();
  const auto policy = o.fn<MSABI bool (*)(void*, EventPlayPolicy*, uint32_t)>(0x2d331e0);
  std::mt19937 rng(0x2d331e0);
  std::array<std::byte, 0x40000> resources{};
  size_t checks = 0, bad = 0, found = 0, enabled = 0;
  const auto check = [&](bool good, unsigned n, unsigned step, const char* what) {
    ++checks;
    if (!good && bad++ < 12) std::printf("case%u step%u %s differs\n", n, step, what);
  };
  const auto oldCsr = simd::getcsr();
  for (unsigned mode = 0; mode < 2; ++mode) {
    simd::setcsr(mode ? 0x9fc0 : 0x1f80);
    for (unsigned n = 0; n < 25000; ++n) {
      std::array<std::byte, 0x68> metadata;
      for (auto& b : metadata) b = std::byte(rng());
      std::array<EventPolicyRow, 129> rows;
      for (auto& row : rows) row = {uint32_t(rng() % 256), uint16_t(rng()), uint16_t(rng()),
                                    std::bit_cast<float>(uint32_t(rng())), uint32_t(rng())};
      std::stable_sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.event < b.event; });
      const uint16_t count = rng() % 130;
      const bool hasRows = rng() % 5, hasResources = rng() % 3;
      Put(metadata.data(),0x3a,count);
      Put(metadata.data(),0x48,hasResources ? resources.data() : nullptr);
      Put(metadata.data(),0x50,hasRows ? rows.data() : nullptr);
      const auto beforeMetadata = metadata;
      alignas(8) std::array<std::byte, sizeof(EventPlayPolicy) + 16> expected;
      for (auto& b : expected) b = std::byte(rng());
      alignas(8) auto actual = expected;
      for (unsigned step = 0; step < 8; ++step) {
        const uint32_t event = step % 2 && count ? rows[rng() % count].event : rng() % 300;
        if (count && step < 4) {
          // Exercise enabled/disabled, NaN/zero/subnormal and absent resources with retained output.
          const uint16_t index = rng() % count;
          rows[index].flags = step == 0 ? 0 : uint16_t((rng() & 0x7fff) | 0x80);
          rows[index].resourceOffset = step == 1 ? 0 : uint16_t(rng());
          rows[index].maxDistance = step == 2 ? std::bit_cast<float>(0x7fc12345u)
                                           : std::bit_cast<float>(uint32_t(rng()) & 0x807fffffu);
        }
        const auto beforeCallRows = rows;
        bool a = policy(metadata.data(),reinterpret_cast<EventPlayPolicy*>(expected.data()+8),event);
        bool b = ReadEventPlayPolicy(hasRows ? std::span<const EventPolicyRow>(rows).first(count) : std::span<const EventPolicyRow>{},
                                    hasResources ? resources.data() : nullptr,event,*reinterpret_cast<EventPlayPolicy*>(actual.data()+8));
        enabled += a;
        found += hasRows && std::any_of(rows.begin(),rows.begin()+count,[&](const auto& row) { return row.event == event; });
        check(a == b && expected == actual,n,step,"return/retained output/guards");
        check(metadata == beforeMetadata && std::memcmp(rows.data(),beforeCallRows.data(),sizeof rows)==0,n,step,"metadata/row immutability");
      }
    }
  }
  //Full original Footstep defaults and prequeue hook, actual borrowed chain and aliased live IDs.
  const auto defaults=o.fn<MSABI void (*)(void*)>(0x2f5f3d0);
  const auto prepare=o.fn<MSABI void (*)(void*)>(0xc40a20);
  const auto oldType=o.exe.ref<uint64_t>(0xc13e3d8);
  const auto oldHero=o.exe.ref<uint32_t>(0x99c92c0);
  alignas(8) std::array<std::byte,0x1d8+16> storage;
  alignas(8) std::array<std::array<std::byte,32>,8> types;
  std::array<size_t,5> heroOffsets={0x2c,0x144,0x1c0,0x1c4,8};
  size_t matchedTypes=0,localSenders=0,left=0,right=0,idAliases=0,retained=0;
  for(unsigned n=0;n<100000;++n) {
    for(auto& b:storage)b=std::byte(rng());
    for(auto& type:types)for(auto& b:type)b=std::byte(rng());
    auto* event=storage.data()+8;
    uint16_t typeId=uint16_t(rng());
    const uint32_t actor=uint32_t(rng());
    uint32_t hero=(n%3==0)?actor:uint32_t(rng());
    const unsigned count=rng()%9;
    for(unsigned i=0;i<count;++i) {
      Put<uint16_t>(types[i].data(),0,uint16_t(typeId+1+i));
      Put<const std::byte*>(types[i].data(),0x18,i+1<count?types[i+1].data():nullptr);
    }
    const bool matching=count&&n%4!=0;
    if(matching)Put<uint16_t>(types[rng()%count].data(),0,typeId);
    Put<const std::byte*>(event,0x130,count?types[0].data():nullptr);
    Put<uint32_t>(event,0x2c,actor);
    const uint32_t foot=n%5<2?n%5:uint32_t(rng());
    Put<uint32_t>(event,0x1c0,foot);
    uint16_t* actualType=&typeId;
    if(n%7==0) {
      actualType=reinterpret_cast<uint16_t*>(event+0x1c4);
      Put<uint16_t>(event,0x1c4,typeId);++idAliases;
    }
    uint32_t* actualHero=&hero;
    if(n%5==0) { actualHero=reinterpret_cast<uint32_t*>(event+heroOffsets[(n/5)%heroOffsets.size()]);++idAliases; }
    const auto before=storage;
    const auto beforeTypes=types;
    o.exe.ref<uint64_t>(0xc13e3d8)=uint64_t(actualType);
    o.exe.ref<uint32_t>(0x99c92c0)=*actualHero;
    prepare(event);
    const auto expected=storage;
    matchedTypes+=matching;left+=matching&&foot==0;right+=matching&&foot==1;
    localSenders+=Get<uint8_t>(event,0x160)==1&&matching;
    retained+=expected==before;
    storage=before;
    PrepareFootstepAudioEvent(FootstepEventRecord(event,0x1d8),*actualType,o.exe.ref<uint32_t>(0x99c92c0));
    check(storage==expected,n,0,"Footstep prequeue whole record/guards");
    check(types==beforeTypes,n,0,"Footstep type chain unchanged");
    //Retain the prequeue's output for the subtype defaults call, including nonzero masks/reserved words.
    const auto defaultsBefore=storage;
    defaults(event);const auto expectedDefaults=storage;
    storage=defaultsBefore;
    InitializeFootstepAudioFields(FootstepEventRecord(event,0x1d8));
    check(storage==expectedDefaults,n,1,"Footstep defaults/retained fields/guards");
  }
  //Actual global hero cell can overlap the event's written locator/masks: compare read ordering.
  const std::array<size_t,5> writtenOffsets={0x144,0x148,0x160,8,0x18};
  for(unsigned n=0;n<20000;++n) {
    const size_t offset=writtenOffsets[n%writtenOffsets.size()];
    auto* event=reinterpret_cast<std::byte*>(&o.exe.ref<uint32_t>(0x99c92c0))-offset;
    auto* region=event-8;
    std::array<std::byte,0x1d8+16> saved,before,expected;
    std::memcpy(saved.data(),region,saved.size());
    for(auto& b:before)b=std::byte(rng());
    std::memcpy(region,before.data(),before.size());
    uint16_t typeId=uint16_t(rng());
    Put<uint16_t>(types[0].data(),0,typeId);
    Put<const std::byte*>(types[0].data(),0x18,nullptr);
    Put<const std::byte*>(event,0x130,types[0].data());
    const uint32_t foot=n%3;
    Put<uint32_t>(event,0x1c0,foot);
    const uint32_t locator=foot==0?0x6c8e2082:foot==1?0x96811de1:uint32_t(rng());
    Put<uint32_t>(event,0x2c,n%2?locator:uint32_t(rng()));
    o.exe.ref<uint64_t>(0xc13e3d8)=uint64_t(&typeId);
    std::memcpy(before.data(),region,before.size());
    prepare(event);
    std::memcpy(expected.data(),region,expected.size());
    std::memcpy(region,before.data(),before.size());
    PrepareFootstepAudioEvent(FootstepEventRecord(event,0x1d8),typeId,o.exe.ref<uint32_t>(0x99c92c0));
    check(std::memcmp(region,expected.data(),expected.size())==0,n,2,"Footstep live hero alias/order/guards");
    std::memcpy(region,saved.data(),saved.size());
  }
  o.exe.ref<uint64_t>(0xc13e3d8)=oldType;
  o.exe.ref<uint32_t>(0x99c92c0)=oldHero;
  std::printf("footstep-prequeue:100000 retained records/%zu matching types/%zu left/%zu right/%zu local sender results/%zu ID aliases/%zu no-write records/300000 checks\n",matchedTypes,left,right,localSenders,idAliases,retained);
  simd::setcsr(oldCsr);
  std::printf("sound-event-policy+footstep:400000 policy queries/120000 footstep records/%zu matching policies/%zu enabled policies/%zu combined checks/%zu mismatches\n",found,enabled,checks,bad);
  return bad ? 1 : 0;
}
