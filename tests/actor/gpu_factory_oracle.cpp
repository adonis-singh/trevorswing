//Original2cdb260 and buffer-description chain intact; external texture/reuse/device services explicit.
#include "msm2/gpu_factory.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
template<class T>T Read(const void* p){T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T>void Write(void* p,T v){std::memcpy(p,&v,sizeof v);}
void Require(bool v,const char* why){if(!v)throw std::runtime_error(why);}
uint64_t rng=0x477075466163746f;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Dirty(void* p,size_t n){auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
struct State {
    alignas(32) std::array<uint8_t,56> description,reused;
    std::array<uint8_t,44> texture;
    std::array<uint8_t,64> graphics,resource,device,alternate,logger,notifier;
    std::array<uint8_t,24> initial,clear;
    const char* profileName;const char* profilePurpose;void* output;
} state;
std::vector<uint8_t> events;
template<class T>void Log(T value){const auto* p=reinterpret_cast<const uint8_t*>(&value);events.insert(events.end(),p,p+sizeof value);}
void Bytes(const void* p,size_t n){const auto* b=static_cast<const uint8_t*>(p);events.insert(events.end(),b,b+n);}
struct Services final:msm2::gpu::ResourceFactoryServices {
    unsigned trial=0;int32_t result=0;bool mutate=false;const char*const* typeNames=nullptr;
    uint64_t references=0,buffers=0,textures=0,profiles=0,invalids=0,failures=0;
    void Record(uint32_t id){Log(id);Bytes(&state,sizeof state);}
    void Start(){events.clear();references=buffers=textures=profiles=invalids=failures=0;}
    const void* ReuseDescription(void* output,void* resource)override{
        Record(1);Log(resource);std::memcpy(output,state.reused.data(),56);
        if(mutate)state.description[0x24]^=1;
        return trial%3?output:state.reused.data();
    }
    uint32_t FormatGroup(uint32_t format)override{Record(2);Log(format);if(mutate)Write(state.graphics.data(),state.alternate.data());return format&~uint32_t(3);}
    void AddReference(void* resource)override{++references;Record(3);Log(resource);state.resource[0x18]^=0x64;}
    const char* ProfileName()override{Record(4);if(mutate)Write(state.graphics.data(),state.alternate.data());return state.profileName;}
    const char* ProfilePurpose()override{Record(5);if(mutate)state.description[0x34]^=0x88;return state.profilePurpose;}
    void SetProfile(const char* name,const char* purpose)override{
        ++profiles;Record(6);Log(name);Log(purpose?std::strlen(purpose):size_t(0));
        //Only the temporary purpose points into different native/portable empty strings.
        if(purpose&&*purpose)Log(purpose);
        state.profileName=name;state.profilePurpose=purpose&&*purpose?purpose:nullptr;
        if(mutate&&profiles==1){Write(state.description.data(),uint32_t((trial/13)%6));state.description[0x33]^=0x20;}
    }
    const void* TextureDescription(uint32_t dimension,void* output,const void* description)override{
        Record(7);Log(dimension);Log(description);
        for(unsigned i=0;i<44;++i)state.texture[i]=uint8_t(trial*7+dimension*13+i*19);
        std::memcpy(output,state.texture.data(),44);if(mutate)state.description[0x34]^=0x40;
        return trial%3?output:state.texture.data();
    }
    int32_t CreateTexture(uint32_t dimension,void* device,std::span<const uint8_t> description,const void* initial,void** output,void* reuse)override{
        ++textures;Record(8);Log(dimension);Log(device);Bytes(description.data(),description.size());Log(initial);Log(*output);Log(reuse);
        *output=trial%5?state.resource.data():nullptr;if(mutate)Write(state.description.data(),uint32_t(trial%6));return result;
    }
    int32_t CreateBuffer(void* device,std::span<const uint8_t,24> description,const void* initial,void** output,void* reuse)override{
        ++buffers;Record(9);Log(device);Bytes(description.data(),24);Log(initial);Log(*output);Log(reuse);
        *output=trial%5?state.resource.data():nullptr;if(mutate)Write(state.description.data(),uint32_t(trial%6));return result;
    }
    void InvalidDimension()override{++invalids;Record(10);state.graphics[0x18]^=0x20;}
    const char* ResourceTypeName(int32_t dimension)override{return typeNames[dimension];}
    void LogCreate(void* graphics,const char* operation,const char* type,int32_t value,void* resource)override{
        Record(11);Log(graphics);Require(std::strcmp(operation,"CreatePlacedResource")==0,"native factory operation");Log(type);Log(value);Log(resource);
        if(mutate)state.description[0x35]^=0x85;
    }
    void LogFailure(int32_t value)override{++failures;Record(12);Log(value);if(mutate)state.resource[0x33]^=0x57;}
    void NotifyDeviceFailure(int32_t value)override{Record(13);Log(value);if(mutate)state.graphics[0x1b]^=0x75;}
    auto Counts()const{return std::array<uint64_t,6>{references,buffers,textures,profiles,invalids,failures};}
} services;
std::array<void*,2> resourceTable{};
std::array<void*,10> loggerTable{};
std::array<void*,50> notifierTable{};
const void* MSABI ReuseDescription(void* output,void* resource){return services.ReuseDescription(output,resource);}
uint32_t MSABI Format(uint32_t format){return services.FormatGroup(format);}
uint32_t MSABI Add(void* resource){services.AddReference(resource);return 1;}
const char* MSABI Name(){return services.ProfileName();}
const char* MSABI Purpose(){return services.ProfilePurpose();}
void MSABI Profile(const char* name,const char* purpose){services.SetProfile(name,purpose);}
const void* MSABI Texture1(void* output,const void* input){return services.TextureDescription(2,output,input);}
const void* MSABI Texture2(void* output,const void* input){return services.TextureDescription(3,output,input);}
const void* MSABI Texture3(void* output,const void* input){return services.TextureDescription(4,output,input);}
int32_t MSABI Create1(void* device,const uint8_t* desc,const void* initial,void** output,void* reuse){return services.CreateTexture(2,device,std::span<const uint8_t>(desc,32),initial,output,reuse);}
int32_t MSABI Create2(void* device,const uint8_t* desc,const void* initial,void** output,void* reuse){return services.CreateTexture(3,device,std::span<const uint8_t>(desc,44),initial,output,reuse);}
int32_t MSABI Create3(void* device,const uint8_t* desc,const void* initial,void** output,void* reuse){return services.CreateTexture(4,device,std::span<const uint8_t>(desc,36),initial,output,reuse);}
int32_t MSABI Buffer(void* device,const uint8_t* desc,const void* initial,void** output,void* reuse){return services.CreateBuffer(device,std::span<const uint8_t,24>(desc,24),initial,output,reuse);}
void MSABI Invalid(const void*){services.InvalidDimension();}
void MSABI Created(void* graphics,const char* operation,const char* type,int32_t value,void* resource){services.LogCreate(graphics,operation,type,value,resource);}
void* MSABI Logger(){return state.logger.data();}
void MSABI Failure(void*,const char* domain,const char* format,const char* operation,uint32_t value,uint32_t same){
    Require(std::strcmp(domain,"D3D")==0&&std::strcmp(format,"%s failed with HRESULT %u (0x%08x)")==0&&std::strcmp(operation,"hr")==0&&value==same,"native resource logger args");services.LogFailure(int32_t(value));
}
void* MSABI Notifier(){return state.notifier.data();}
void MSABI Notify(void*,int32_t value){services.NotifyDeviceFailure(value);}
}
int main()try{
    auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
    std::vector<uint8_t> originalBody(exe.at(0x2cdb260),exe.at(0x2cdb57a));
    std::vector<uint8_t> descriptionBody(exe.at(0x2c52af0),exe.at(0x2c52c05));
    const auto original=reinterpret_cast<bool(MSABI*)(void*,const char*,void*,const void*,const void*,const void*,void**)>(exe.at(0x2cdb260));
    services.typeNames=reinterpret_cast<const char*const*>(exe.at(0x9f5af08));
    resourceTable[1]=reinterpret_cast<void*>(&Add);loggerTable[9]=reinterpret_cast<void*>(&Failure);notifierTable[49]=reinterpret_cast<void*>(&Notify);
    exe.patch_jump(0x2c54190,reinterpret_cast<void*>(&ReuseDescription));exe.patch_jump(0x2c57850,reinterpret_cast<void*>(&Format));
    exe.patch_jump(0x3134290,reinterpret_cast<void*>(&Name));exe.patch_jump(0x31342b0,reinterpret_cast<void*>(&Purpose));exe.patch_jump(0x31342d0,reinterpret_cast<void*>(&Profile));
    exe.patch_jump(0x2c53950,reinterpret_cast<void*>(&Texture1));exe.patch_jump(0x2c53aa0,reinterpret_cast<void*>(&Texture2));exe.patch_jump(0x2c53c00,reinterpret_cast<void*>(&Texture3));
    exe.patch_jump(0x2cd4a10,reinterpret_cast<void*>(&Create1));exe.patch_jump(0x2cd4aa0,reinterpret_cast<void*>(&Create2));exe.patch_jump(0x2cd4b30,reinterpret_cast<void*>(&Create3));exe.patch_jump(0x2cd17e0,reinterpret_cast<void*>(&Buffer));
    exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Invalid));exe.patch_jump(0x2c6bed0,reinterpret_cast<void*>(&Created));
    exe.patch_jump(0x3175fd0,reinterpret_cast<void*>(&Logger));exe.patch_jump(0x3175f20,reinterpret_cast<void*>(&Notifier));
    uint64_t checks=0,references=0,buffers=0,textures=0,invalids=0,failures=0,retained=0;
    for(unsigned trial=0;trial<24000;++trial){
        services.trial=trial;services.mutate=trial%3==0;services.result=trial%4==0?-int32_t(0x789):int32_t(trial%2);
        Dirty(&state,sizeof state);Write(state.graphics.data(),state.device.data());Write(state.resource.data(),resourceTable.data());
        Write(state.logger.data(),loggerTable.data());Write(state.notifier.data(),notifierTable.data());
        state.profileName="previous-name";state.profilePurpose="previous-purpose";state.output=state.alternate.data();
        Write<uint32_t>(state.description.data(),trial%6);Write<uint64_t>(state.description.data()+0x10,trial%65535);Write<uint32_t>(state.description.data()+0x18,1+trial%19);
        Write<uint32_t>(state.description.data()+0x1c,trial%13);Write<uint32_t>(state.description.data()+0x24,trial%256);Write<uint32_t>(state.description.data()+0x30,trial%3);
        std::memcpy(state.reused.data(),state.description.data(),56);
        if(trial%5==0)state.reused[0x10]^=8;
        if(trial%7==0)state.reused[0x18]^=4;
        if(trial%11==0)state.reused[0x24]^=0x80;
        void* const reuse=trial%2?state.resource.data():nullptr;const void* const initial=trial%3?state.initial.data():nullptr;const void* const clear=trial%4?state.clear.data():nullptr;
        const auto saved=state;services.Start();const bool expectedResult=original(state.graphics.data(),"factory-purpose",reuse,state.description.data(),initial,clear,&state.output);
        const auto expected=state;const auto expectedEvents=events;const auto counts=services.Counts();state=saved;services.Start();
        const bool result=msm2::gpu::CreateResource(state.graphics.data(),"factory-purpose",reuse,state.description.data(),initial,clear,&state.output,services);
        if(result!=expectedResult||std::memcmp(&state,&expected,sizeof state)||events!=expectedEvents||services.Counts()!=counts){
            std::fprintf(stderr,"gpu-factory trial%u result%d arena%d events%d counts%d\n",trial,result!=expectedResult,std::memcmp(&state,&expected,sizeof state)!=0,events!=expectedEvents,services.Counts()!=counts);return 1;
        }
        checks+=4;references+=services.references;buffers+=services.buffers;textures+=services.textures;invalids+=services.invalids;failures+=services.failures;retained+=services.profiles==0;
    }
    Require(std::memcmp(exe.at(0x2cdb260),originalBody.data(),originalBody.size())==0&&std::memcmp(exe.at(0x2c52af0),descriptionBody.data(),descriptionBody.size())==0,"original resource factory/description changed");
    Require(references&&buffers&&textures&&invalids&&failures&&retained,"resource factory coverage missing");
    std::printf("Gpu factory:24000 original roots/%llu whole-state-output-result-order checks0;reuse%llu/buffer%llu/texture%llu/invalid%llu/failure%llu/noProfile%llu;original parent+buffer description intact, required device/reuse/texture/log services controlled\n",
        (unsigned long long)checks,(unsigned long long)references,(unsigned long long)buffers,(unsigned long long)textures,(unsigned long long)invalids,(unsigned long long)failures,(unsigned long long)retained);
    return 0;
}catch(const std::exception& error){std::fprintf(stderr,"gpu_factory_oracle:%s\n",error.what());return 1;}
