// Intact2961410 pending queue parent; only its two AssetId getter services are controlled.
#include "msm2/asset_queue.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#define MSABI __attribute__((ms_abi))
using namespace msm2::actor;
namespace {
template<class T>T Read(const void* p,size_t offset=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T>void Write(void* p,size_t offset,T v){std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
uint64_t rng=0x4761746865724163,checks=0,emitted=0,retained=0,empty=0,eventsCalled=0,aliases=0;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
template<size_t N>void Dirty(std::array<uint8_t,N>& p){static_assert(N%8==0);for(size_t i=0;i<N;i+=8)Write(p.data(),i,Random());}
void Require(bool v,const char* why){if(!v)throw std::runtime_error(why);++checks;}
uint64_t Hash(const uint8_t* p,size_t n){uint64_t h=0xcbf29ce484222325;while(n--)h=(h^*p++)*0x100000001b3;return h;}
struct State {
 alignas(16)std::array<uint8_t,0x140> owner;
 alignas(16)std::array<uint8_t,0x400> records;
 alignas(16)std::array<uint8_t,0x400> tables;
 alignas(16)std::array<uint8_t,0x800> output;
 uint64_t eventId,localizationId;
 uint32_t sequence;uint8_t enabled;
 bool operator==(const State&)const=default;
}state;
struct Event {unsigned kind;State observed;bool operator==(const Event&)const=default;};
struct Services final:AssetQueueServices {
 uint8_t* enabled;uint32_t* sequence;unsigned trial,calls;std::vector<Event> events;
 void Sync(){state.enabled=*enabled;state.sequence=*sequence;}
 void Start(unsigned n){trial=n;calls=0;events.clear();*enabled=state.enabled;*sequence=state.sequence;}
 void* Identity(unsigned kind,void* out){
  Sync();events.push_back({kind,state});++calls;
  Write(out,0,kind==1?state.eventId:state.localizationId);
  if(trial%7==0){*sequence+=uint32_t(0x80000003);*enabled^=1;}
  if(trial%11==0)Write<uint64_t>(state.records.data(),8,Read<uint64_t>(state.records.data(),8)^0x100000002);
  if(trial%13==0)Write(state.owner.data(),0xb8,state.tables.data()+0x20);
  if(trial%17==0)Write(state.owner.data(),0x98,state.tables.data()+0x2c0);
  if(trial%19==0)Write<uint16_t>(state.owner.data(),0xc0,uint16_t(Read<uint16_t>(state.owner.data(),0xc0)>1?Read<uint16_t>(state.owner.data(),0xc0)/2:1));
  if(trial%23==0)Write<uint8_t>(state.owner.data(),0x7a,uint8_t(trial+calls));
  Sync();
  if(trial%5==0)return kind==1?static_cast<void*>(&state.eventId):static_cast<void*>(&state.localizationId);
  return out;
 }
 void* EventBankIdentity(void* out)override{return Identity(1,out);}
 void* LocalizationIdentity(void* out)override{return Identity(2,out);}
}services;
void* MSABI EventBank(void* output){return services.EventBankIdentity(output);}
void* MSABI Localization(void* output){return services.LocalizationIdentity(output);}
}
int main(){
 try{
  const char* home=std::getenv("HOME");Require(home,"installed image HOME");
  auto exe=ts::PeImage::load(std::string(home)+"/Games/MSM2/Spider-Man2.exe");
  Require(Hash(exe.at(0x2961410),0x2be)==0xba4668da5eb693a5,"original queue parent source changed");
  services.enabled=exe.at(0xbaa0ee4);services.sequence=&exe.ref<uint32_t>(0xbaa0ed0);
  exe.patch_jump(0x2d54730,reinterpret_cast<void*>(&EventBank));
  exe.patch_jump(0x2adc1e0,reinterpret_cast<void*>(&Localization));
  using Native=void(MSABI*)(void*,uint16_t*,void*,void*,uint16_t*,void*,void*);
  const auto original=reinterpret_cast<Native>(exe.at(0x2961410));
  for(unsigned trial=0;trial<40000;++trial){
   Dirty(state.owner);Dirty(state.records);Dirty(state.tables);Dirty(state.output);
   state.eventId=Random();state.localizationId=Random();state.sequence=uint32_t(Random());state.enabled=uint8_t(trial%3==0);
   auto* owner=state.owner.data();auto* table=state.tables.data();
   const uint32_t stride=trial%3==0?0x60:0x40;const uint16_t count=trial%9;
   Write(owner,0x40,state.records.data());Write<uint64_t>(owner,0x48,stride);
   Write(owner,0x98,table+0x280);Write(owner,0xa0,table+0x100);Write(owner,0xb8,table);
   Write(owner,0xc0,count);Write<uint16_t>(owner,0xa8,uint16_t(Random()));Write<uint8_t>(owner,0x7a,uint8_t(Random()));
   for(unsigned i=0;i<8;++i){
    Write<uint16_t>(table,i*2,uint16_t(i));Write<uint16_t>(table,0x20+i*2,uint16_t(7-i));
    uint64_t consumer=Random();if(i%3==0)consumer&=0x7fffffffffffffff;else consumer|=0x8000000000000000;
    Write(table,0x100+i*8,consumer);
    auto* record=state.records.data()+uint64_t(i)*stride;
    Write<uint8_t>(record,0,uint8_t((trial+i)%6));
    Write(record,8,i%3==0?state.eventId:i%3==1?state.localizationId:Random());
   }
   auto* output=state.output.data();
   uint16_t* outputCount=reinterpret_cast<uint16_t*>(output+0x600);
   uint16_t* consumerCount=reinterpret_cast<uint16_t*>(output+0x602);
   void* ids=output;void* requests=output+0x200;void* indices=output+0x400;void* consumers=output+0x480;
   if(trial%29==0){outputCount=reinterpret_cast<uint16_t*>(owner+0xc0);++aliases;}
   if(trial%31==0){consumerCount=reinterpret_cast<uint16_t*>(owner+0xa8);++aliases;}
   Write<uint16_t>(outputCount,0,count==0?0:uint16_t(trial%4));
   //Count aliases are constrained to readable queue extents, not masked outputs.
   if(outputCount==reinterpret_cast<uint16_t*>(owner+0xc0))Write<uint16_t>(outputCount,0,count);
   Write<uint16_t>(consumerCount,0,uint16_t(trial%4));
   if(trial%37==0){requests=ids;++aliases;}
   if(trial%41==0){consumers=ids;++aliases;}
   if(trial%43==0){ids=table+0x280;++aliases;}
   const State saved=state;
   services.Start(trial);original(owner,outputCount,ids,requests,consumerCount,indices,consumers);services.Sync();
   const State expected=state;const auto expectedEvents=services.events;
   state=saved;services.Start(trial);
   GatherAssetLoads(owner,outputCount,ids,requests,consumerCount,indices,consumers,{*services.enabled,*services.sequence},services);services.Sync();
   checks+=6;eventsCalled+=services.events.size();emitted+=Read<uint16_t>(outputCount)!=Read<uint16_t>(saved.output.data()+0x600);
   retained+=Read<uint16_t>(owner,0xc0)!=0;empty+=count==0;
   if(state!=expected||services.events!=expectedEvents){
    std::printf("FAIL queue trial%u owner%d records%d tables%d outputs%d flags%d/%d events%zu/%zu\n",trial,state.owner!=expected.owner,state.records!=expected.records,state.tables!=expected.tables,state.output!=expected.output,state.sequence!=expected.sequence,state.enabled!=expected.enabled,services.events.size(),expectedEvents.size());
    for(unsigned i=0;i<state.owner.size();++i)if(state.owner[i]!=expected.owner[i])std::printf(" owner+%x=%02x/%02x",i,state.owner[i],expected.owner[i]);std::puts("");return 1;
   }
  }
  Require(Hash(exe.at(0x2961410),0x2be)==0xba4668da5eb693a5,"original queue parent patched");
  Require(eventsCalled&&emitted&&retained&&empty&&aliases,"queue branch coverage missing");
  std::printf("Pending asset queue:40000 original roots/%llu whole-state/order checks0, emitted%llu retained%llu empty%llu aliases%llu gettercalls%llu; native admission flag/sequence and required identity getter mutation retained; no load-job/status/Actor claim\n",(unsigned long long)checks,(unsigned long long)emitted,(unsigned long long)retained,(unsigned long long)empty,(unsigned long long)aliases,(unsigned long long)eventsCalled);
 }catch(const std::exception& e){std::fprintf(stderr,"asset queue: %s\n",e.what());return 1;}
}
