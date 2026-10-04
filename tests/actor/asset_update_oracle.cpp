// Intact295e1e0→intact2961410; only actual scratch, identity and loader boundaries are controlled.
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
template<class T>T Read(const void* p,size_t n=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+n,sizeof v);return v;}
template<class T>void Write(void* p,size_t n,T v){std::memcpy(static_cast<uint8_t*>(p)+n,&v,sizeof v);}
uint64_t rng=0x5570646174655265,checks=0,gatherCalls=0,submissions=0,zeroBatches=0,registryChanges=0;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
template<size_t N>void Dirty(std::array<uint8_t,N>& a){static_assert(N%8==0);for(size_t i=0;i<N;i+=8)Write(a.data(),i,Random());}
uint64_t Hash(const uint8_t* p,size_t n){uint64_t h=0xcbf29ce484222325;while(n--)h=(h^*p++)*0x100000001b3;return h;}
void Require(bool value,const char* reason){++checks;if(!value)throw std::runtime_error(reason);}
struct State {
    std::array<std::array<uint8_t,0x140>,25> owners;
    std::array<std::array<uint8_t,0x300>,25> records;
    std::array<std::array<uint8_t,0x200>,25> tables;
    std::array<uint8_t,0x3000> transient;
    std::array<void*,25> registered;
    uint64_t eventId,localizationId;
    uint32_t sequence,front;
    uint8_t enabled;
    bool operator==(const State&)const=default;
}state;
struct Observation {
    unsigned kind;uint64_t bytes;uint32_t alignment,flags;
    State memory;
    bool operator==(const Observation&)const=default;
};
struct Services final:AssetUpdateServices {
    void** registered;uint8_t* enabled;uint32_t* sequence;
    unsigned trial,allocations;std::vector<Observation> observations;
    void Sync(){std::memcpy(state.registered.data(),registered,sizeof(state.registered));state.enabled=*enabled;state.sequence=*sequence;}
    void Observe(unsigned kind,uint64_t bytes=0,uint32_t alignment=0,uint32_t flags=0){
        Sync();observations.push_back({kind,bytes,alignment,flags,state});
    }
    void Start(unsigned n){trial=n;allocations=0;observations.clear();std::memcpy(registered,state.registered.data(),sizeof(state.registered));*enabled=state.enabled;*sequence=state.sequence;}
    void BeginScratch(msm2::scratch::Scope& scope)override{
        Observe(1);Write(scope.b,0,state.transient.data());Write(scope.b,8,uint64_t(state.front));
        if(trial%7==0){std::swap(registered[2],registered[17]);++registryChanges;}
    }
    void* AllocateScratch(uint64_t bytes,uint32_t alignment,uint32_t flags)override{
        Observe(2,bytes,alignment,flags);++allocations;
        if(bytes>state.transient.size()-state.front)throw std::runtime_error("controlled transient extent");
        void* out=state.transient.data()+state.front;state.front+=uint32_t(bytes);
        if(allocations==2&&trial%11==0){std::swap(registered[0],registered[24]);++registryChanges;}
        return out;
    }
    void EndScratch(msm2::scratch::Scope& scope)override{
        Observe(5);Require(Read<void*>(scope.b)==state.transient.data(),"actual saved scratch identity");
        state.front=uint32_t(Read<uint64_t>(scope.b,8));
    }
    void* Identity(unsigned kind,void* out){
        Observe(kind);++gatherCalls;Write(out,0,kind==6?state.eventId:state.localizationId);
        if(trial%13==0)*sequence+=uint32_t(0x80000003);
        if(trial%17==0)*enabled^=1;
        return out;
    }
    void* EventBankIdentity(void* out)override{return Identity(6,out);}
    void* LocalizationIdentity(void* out)override{return Identity(7,out);}
    void SubmitLoads(const void* request)override{
        //Native never initializes the two padding bytes2e..2f or35..37;
        //actual2a42210 reads only the typed fields below, not those bytes.
        const uint16_t count=Read<uint16_t>(request,0x28),consumerCount=Read<uint16_t>(request,0x2a);
        const auto* ids=Read<const uint8_t*>(request);
        const auto* requests=Read<const uint8_t*>(request,8);
        const auto* indices=Read<const uint8_t*>(request,0x10);
        const auto* consumers=Read<const uint8_t*>(request,0x18);
        Require(Read<uint64_t>(request,0x20)==0&&Read<uint16_t>(request,0x2c)==0&&
                Read<uint32_t>(request,0x30)==0&&Read<uint8_t>(request,0x34)==0,"native default request fields");
        auto offset=[](const void* p){return uint64_t(static_cast<const uint8_t*>(p)-state.transient.data());};
        Observe(3,uint64_t(count)|(uint64_t(consumerCount)<<16));
        Observe(4,offset(ids)|(offset(requests)<<16)|(offset(indices)<<32)|(offset(consumers)<<48));
        //Loader consumes actual emitted arrays before the surrounding scope ends.
        for(unsigned i=0;i<count;++i){
            Require(requests[i*8+2]==0,"native request discriminator");
            Require(Read<uint64_t>(ids,i*8)!=0,"controlled nonzero AssetId");
        }
        for(unsigned i=0;i<consumerCount;++i){
            Require(Read<uint16_t>(indices,i*2)<count,"consumer points to emitted request");
            Require(Read<uint64_t>(consumers,i*8)>>63,"negative native consumer identity");
        }
        ++submissions;zeroBatches+=count==0;
        if(trial%19==0)Write<uint32_t>(state.tables[0].data(),0x1fc,Read<uint32_t>(state.tables[0].data(),0x1fc)+1);
        //The real parent ignores the loader's return value; the native bridge
        //returns alternating rawAL while the port has no fabricated success.
    }
}services;
void* MSABI Begin(msm2::scratch::Scope* scope){services.BeginScratch(*scope);return scope;}
void MSABI End(msm2::scratch::Scope* scope){services.EndScratch(*scope);}
void* MSABI Allocate(uint64_t bytes,uint32_t alignment,uint32_t flags){return services.AllocateScratch(bytes,alignment,flags);}
void* MSABI EventBank(void* output){return services.EventBankIdentity(output);}
void* MSABI Localization(void* output){return services.LocalizationIdentity(output);}
uint8_t MSABI Submit(const void* request){services.SubmitLoads(request);return uint8_t(services.trial&1);}
}
int main(){
    try{
        const char* home=std::getenv("HOME");Require(home,"installed image HOME");
        auto image=ts::PeImage::load(std::string(home)+"/Games/MSM2/Spider-Man2.exe");
        constexpr uint64_t parentHash=0x76a6cac3ef55d186,queueHash=0xba4668da5eb693a5;
        Require(Hash(image.at(0x295e1e0),0x356)==parentHash,"original update changed");
        Require(Hash(image.at(0x2961410),0x2be)==queueHash,"original gather changed");
        services.registered=reinterpret_cast<void**>(image.at(0xbaa0dd0));
        services.enabled=image.at(0xbaa0ee4);services.sequence=&image.ref<uint32_t>(0xbaa0ed0);
        image.patch_jump(0x2af35f0,reinterpret_cast<void*>(&Begin));
        image.patch_jump(0x2af3660,reinterpret_cast<void*>(&End));
        image.patch_jump(0x2af4500,reinterpret_cast<void*>(&Allocate));
        image.patch_jump(0x2d54730,reinterpret_cast<void*>(&EventBank));
        image.patch_jump(0x2adc1e0,reinterpret_cast<void*>(&Localization));
        image.patch_jump(0x2a42210,reinterpret_cast<void*>(&Submit));
        const auto original=reinterpret_cast<void(MSABI*)()>(image.at(0x295e1e0));
        for(unsigned trial=0;trial<5000;++trial){
            state.front=uint32_t(trial%8)*8;state.eventId=Random()|1;state.localizationId=Random()|1;
            state.sequence=uint32_t(Random());state.enabled=uint8_t(trial%3==0);Dirty(state.transient);
            for(unsigned m=0;m<25;++m){
                Dirty(state.owners[m]);Dirty(state.records[m]);Dirty(state.tables[m]);
                auto* owner=state.owners[m].data();auto* table=state.tables[m].data();
                Write(owner,0x40,state.records[m].data());Write<uint64_t>(owner,0x48,0x90);
                Write(owner,0x98,table+0x100);Write(owner,0xa0,table+0x120);Write(owner,0xb8,table);
                Write<uint16_t>(owner,0xc0,trial%31==0?0:uint16_t((trial+m)%5));
                Write<uint16_t>(owner,0xa8,uint16_t(Random()));Write<uint8_t>(owner,0x7a,uint8_t(m));
                state.registered[m]=trial%31==0?nullptr:((trial+m)%4?owner:nullptr);
                for(unsigned i=0;i<4;++i){
                    Write<uint16_t>(table,i*2,uint16_t(i));
                    uint64_t consumer=Random();if(i%3)consumer|=0x8000000000000000;else consumer&=0x7fffffffffffffff;
                    Write(table,0x120+i*8,consumer);
                    auto* record=state.records[m].data()+i*0x90;
                    Write<uint8_t>(record,0,uint8_t((trial+i+m)%6));
                    //EventBank at the last pending record cannot underflow c0
                    //during this valid caller-owned4-slot queue fixture.
                    const uint16_t count=Read<uint16_t>(owner,0xc0);
                    Write(record,8,i+1<count&&i%3==0?state.eventId:i%3==1?state.localizationId:(Random()|1));
                }
            }
            const State saved=state;
            services.Start(trial);original();services.Sync();
            const State expected=state;const auto expectedObservations=services.observations;
            state=saved;services.Start(trial);
            UpdateAssetManagers(std::span<void* const,25>(services.registered,25),{*services.enabled,*services.sequence},services);
            services.Sync();checks+=6;
            if(state!=expected||services.observations!=expectedObservations){
                std::printf("FAIL update trial%u owners%d records%d tables%d transient%d registry%d front%u/%u observations%zu/%zu\n",trial,
                    state.owners!=expected.owners,state.records!=expected.records,state.tables!=expected.tables,
                    state.transient!=expected.transient,state.registered!=expected.registered,state.front,expected.front,
                    services.observations.size(),expectedObservations.size());return 1;
            }
        }
        Require(Hash(image.at(0x295e1e0),0x356)==parentHash&&Hash(image.at(0x2961410),0x2be)==queueHash,"native parents patched");
        Require(gatherCalls&&submissions==10000&&zeroBatches&&registryChanges,"actual update branch coverage");
        std::printf("AssetManager update:5000 original parents/%llu whole-state/order/typed-request checks0, intact25-manager gather, %llu submissions/%llu empty/%llu registry mutations/%llu identity calls; real loader/time/worker services remain required\n",
                    (unsigned long long)checks,(unsigned long long)submissions,(unsigned long long)zeroBatches,
                    (unsigned long long)registryChanges,(unsigned long long)gatherCalls);
    }catch(const std::exception& e){std::fprintf(stderr,"asset update: %s\n",e.what());return 1;}
}
