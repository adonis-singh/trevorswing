// Intact2c8a6e0 and2b04250; required actual GPU/geometry/allocator/profile services controlled.
#include "msm2/model_resources.h"
#include "pe.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
using namespace msm2::actor;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> void Write(void* p,T value) {std::memcpy(p,&value,sizeof value);}
void Require(bool v,const char* what){if(!v)throw std::runtime_error(what);}
uint64_t rng=0x4750554d6f64656c;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Dirty(void* p,size_t n){auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
std::vector<uint8_t> events;
template<class T> void Log(T value){const auto* b=reinterpret_cast<const uint8_t*>(&value);events.insert(events.end(),b,b+sizeof value);}
void Text(const char* text){Log(bool(text));if(text)do{events.push_back(uint8_t(*text));}while(*text++);}
void MSABI Release(void*);
struct GpuEnv : ModelGpuRegistryServices {
    alignas(16) std::array<uint8_t,0x40> registry;
    std::array<void*,3> vtable{nullptr,nullptr,reinterpret_cast<void*>(&::Release)};
    std::array<std::array<uint8_t,16>,3> objects;
    const char* profileName=nullptr;const char* profilePurpose=nullptr;
    unsigned failure=0;bool mutate=false;uint32_t trial=0;
    uint64_t creates=0,shader=0,unordered=0,releases=0,clears=0;
    bool CreateResource(void* graphics,const char* purpose,void* reuse,
                        std::span<const uint8_t,0x38> description,void* const* initial,
                        const void* clear,void* output) override {
        ++creates;Log(uint32_t(1));Log(graphics);Text(purpose);Log(reuse);Log(description.size());
        for(uint8_t byte:description)events.push_back(byte);
        Log(bool(initial));if(initial)Log(*initial);Log(clear);Log(output);Log(registry);
        Write(output,objects[0].data());
        if(mutate&&initial)Write(const_cast<void**>(initial),static_cast<void*>(nullptr)); //Only the passed stack slot; retained input governs clear.
        return failure!=1;
    }
    const char* ProfileName() override {Log(uint32_t(2));Text(profileName);registry[0x28]^=0x35;return profileName;}
    const char* ProfilePurpose() override {Log(uint32_t(3));Text(profilePurpose);registry[0x29]^=0x67;return profilePurpose;}
    void SetProfile(const char* name,const char* purpose) override {
        Log(uint32_t(4));Text(name);Text(purpose);profileName=name;profilePurpose=purpose;
    }
    bool CreateShaderView(void* graphics,void* resource,const void* description,void* output) override {
        ++shader;Log(uint32_t(5));Log(graphics);Log(resource);Log(description);Log(output);Log(registry);
        Write(output,objects[1].data());return failure!=2;
    }
    bool CreateUnorderedView(void* graphics,void* resource,const void* description,void* output) override {
        ++unordered;Log(uint32_t(6));Log(graphics);Log(resource);Log(description);Log(output);Log(registry);
        Write(output,objects[2].data());return failure!=3;
    }
    void Release(void* callback,void* object) override {
        ++releases;Log(uint32_t(7));Log(callback);Log(object);Log(registry);
        auto* bytes=static_cast<uint8_t*>(object);Write<uint64_t>(bytes+8,Read<uint64_t>(bytes+8)-1);
        //UAV failure must reread the resource after releasing the shader view.
        if(mutate&&object==objects[1].data())Write(registry.data(),objects[2].data());
    }
    void ClearUnorderedView(void* graphics,void* view,std::span<const uint32_t,4> values) override {
        ++clears;Log(uint32_t(8));Log(graphics);Log(view);for(uint32_t value:values)Log(value);Log(registry);
        registry[0x2a]^=0x93;
    }
} gpu;
void MSABI Release(void* object){gpu.Release(reinterpret_cast<void*>(&Release),object);}
bool MSABI CreateResource(void* graphics,const char* purpose,void* reuse,const uint8_t* desc,
                          void* const* initial,const void* clear,void* output){
    return gpu.CreateResource(graphics,purpose,reuse,std::span<const uint8_t,0x38>(desc,0x38),initial,clear,output);
}
const char* MSABI Name(){return gpu.ProfileName();}
const char* MSABI Purpose(){return gpu.ProfilePurpose();}
void MSABI Profile(const char* name,const char* purpose){gpu.SetProfile(name,purpose);}
bool MSABI Shader(void* graphics,void* resource,const void* desc,void* output){return gpu.CreateShaderView(graphics,resource,desc,output);}
bool MSABI Unordered(void* graphics,void* resource,const void* desc,void* output){return gpu.CreateUnorderedView(graphics,resource,desc,output);}
void MSABI Clear(void* graphics,void* view){const std::array<uint32_t,4> zero{};gpu.ClearUnorderedView(graphics,view,zero);}

struct Defaults : ModelDefaultServices {
    ModelDefaultState state;
    alignas(16) std::array<uint8_t,256> memory;
    std::array<uint8_t,6> results;
    uint32_t trial=0,calls=0,allocations=0,failure=0;bool mutate=false;
    uint64_t deletes=0;
    uint8_t Build(void* record,float size,const char* purpose){
        const uint32_t index=calls++;Log(uint32_t(10));Log(index);Log(record);Log(std::bit_cast<uint32_t>(size));Text(purpose);
        for(size_t p=0;p<0x1c0;p+=8)Write<uint64_t>(static_cast<uint8_t*>(record)+p,uint64_t(trial)*0x1837+0xabcdef*p+index);
        if(mutate)static_cast<uint8_t*>(state.cube)[3]|=8;
        return results[index];
    }
    uint8_t BuildPlane(void* record,float size,const char* purpose)override{return Build(record,size,purpose);}
    uint8_t BuildSphere()override{return Build(state.sphere,0,nullptr);}
    uint8_t BuildTorus()override{return Build(state.torus,0,nullptr);}
    uint8_t BuildCube()override{return Build(state.cube,0,nullptr);}
    uint8_t BuildDecal()override{return Build(state.decal,0,nullptr);}
    void DeleteName(void* pointer)override{
        ++deletes;Log(uint32_t(11));Log(pointer);
        if(mutate)static_cast<uint8_t*>(state.cube)[0x1b0]^=0xe7;
    }
    void* AllocateAssetData(uint64_t bytes,const char* purpose,uint32_t flags)override{
        ++allocations;Log(uint32_t(12));Log(bytes);Text(purpose);Log(flags);
        if(mutate&&allocations==2)Write<uint32_t>(static_cast<uint8_t*>(state.missing)+0x174,0xface1234);
        return failure==allocations?nullptr:memory.data()+(allocations-1)*64;
    }
} defaults;
uint8_t MSABI Plane(void* record,float size,const char* purpose){return defaults.BuildPlane(record,size,purpose);}
uint8_t MSABI Sphere(){return defaults.BuildSphere();}
uint8_t MSABI Torus(){return defaults.BuildTorus();}
uint8_t MSABI Cube(){return defaults.BuildCube();}
uint8_t MSABI Decal(){return defaults.BuildDecal();}
void MSABI DeleteName(void* pointer){defaults.DeleteName(pointer);}
void* MSABI Allocate(uint64_t bytes,const char* purpose,uint32_t flags){return defaults.AllocateAssetData(bytes,purpose,flags);}
//Relocate only authored string addresses, independently verifying their content first.
void NormalizeName(void* record,const char* name){
    const char* actual=Read<const char*>(static_cast<uint8_t*>(record)+0x10);
    Require(actual&&std::strcmp(actual,name)==0,"default record name bytes differ");
    Write<uint64_t>(static_cast<uint8_t*>(record)+0x10,0);
}
void NormalizeNode(void* memory,const char* name){
    for(size_t offset:{size_t(0x10),size_t(0x18)}){
        const char* actual=Read<const char*>(static_cast<uint8_t*>(memory)+offset);
        Require(actual&&std::strcmp(actual,name)==0,"default material name bytes differ");
        Write<uint64_t>(static_cast<uint8_t*>(memory)+offset,0);
    }
}
}
int main(){
    auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
    const auto originalGpu=reinterpret_cast<bool(MSABI*)(void*,int32_t,int32_t,const char*,void*,void*)>(exe.at(0x2c8a6e0));
    const std::vector<uint8_t> gpuBody(exe.at(0x2c8a6e0),exe.at(0x2c8a87b));
    const std::vector<uint8_t> defaultBody(exe.at(0x2b04250),exe.at(0x2b044ab));
    exe.patch_jump(0x2cdb260,reinterpret_cast<void*>(&CreateResource));
    exe.patch_jump(0x3134290,reinterpret_cast<void*>(&Name));exe.patch_jump(0x31342b0,reinterpret_cast<void*>(&Purpose));
    exe.patch_jump(0x31342d0,reinterpret_cast<void*>(&Profile));exe.patch_jump(0x2c6b3e0,reinterpret_cast<void*>(&Shader));
    exe.patch_jump(0x2c6b5d0,reinterpret_cast<void*>(&Unordered));exe.patch_jump(0x2c6af70,reinterpret_cast<void*>(&Clear));
    uint64_t checks=0,successes=0,failed=0,cleared=0,released=0;
    const std::array<int32_t,9> sizes{0,1,-1,64,127,262144,INT32_MIN,INT32_MAX,65535};
    for(uint32_t trial=0;trial<30000;++trial){
        gpu.trial=trial;Dirty(gpu.registry.data(),gpu.registry.size());
        for(auto& object:gpu.objects){Write(object.data(),gpu.vtable.data());Write<uint64_t>(object.data()+8,3+trial);}
        Write(gpu.registry.data()+8,gpu.objects[1].data());
        const int32_t stride=trial<sizes.size()?sizes[trial]:std::bit_cast<int32_t>(uint32_t(Random()));
        const int32_t count=trial<sizes.size()?sizes[sizes.size()-1-trial]:std::bit_cast<int32_t>(uint32_t(Random()));
        void* initial=trial%2?gpu.objects[0].data():nullptr;
        void* resource=trial%3?nullptr:gpu.registry.data()+8;
        gpu.failure=trial%4;gpu.mutate=trial%5==0;gpu.profileName=trial%7?"priorName":nullptr;gpu.profilePurpose=trial%11?"priorPurpose":nullptr;
        const auto saved=gpu.registry;const auto objects=gpu.objects;
        const char* priorName=gpu.profileName;const char* priorPurpose=gpu.profilePurpose;
        gpu.creates=gpu.shader=gpu.unordered=gpu.releases=gpu.clears=0;events.clear();
        const bool expected=originalGpu(gpu.registry.data(),stride,count,"Model Registry",initial,resource);
        const auto expectedRegistry=gpu.registry;const auto expectedObjects=gpu.objects;const auto expectedEvents=events;
        const auto counts=std::array<uint64_t,5>{gpu.creates,gpu.shader,gpu.unordered,gpu.releases,gpu.clears};
        const char* expectedName=gpu.profileName;const char* expectedPurpose=gpu.profilePurpose;
        gpu.registry=saved;gpu.objects=objects;gpu.profileName=priorName;gpu.profilePurpose=priorPurpose;
        gpu.creates=gpu.shader=gpu.unordered=gpu.releases=gpu.clears=0;events.clear();
        const bool actual=InitializeModelGpuRegistry(gpu.registry.data(),stride,count,"Model Registry",initial,resource,exe.at(0xc0afad0),gpu);
        if(actual!=expected||gpu.registry!=expectedRegistry||gpu.objects!=expectedObjects||events!=expectedEvents||
           std::array<uint64_t,5>{gpu.creates,gpu.shader,gpu.unordered,gpu.releases,gpu.clears}!=counts||
           gpu.profileName!=expectedName||gpu.profilePurpose!=expectedPurpose){
            std::fprintf(stderr,"FAIL GPU registry trial%u result%d/%d state%d objects%d events%d\n",trial,actual,expected,
                gpu.registry!=expectedRegistry,gpu.objects!=expectedObjects,events!=expectedEvents);return 1;
        }
        checks+=7;successes+=actual;failed+=!actual;cleared+=gpu.clears;released+=gpu.releases;
    }
    Require(successes&&failed&&cleared&&released,"GPU edge coverage absent");
    Require(std::memcmp(exe.at(0x2c8a6e0),gpuBody.data(),gpuBody.size())==0,"original GPU parent patched");
    std::printf("Model GPU registry:30000 original roots/%llu whole-state/description/order/profile checks0;success%llu fail%llu clear%llu release%llu; actualdevice/resource/profile providers controlled\n",
        (unsigned long long)checks,(unsigned long long)successes,(unsigned long long)failed,(unsigned long long)cleared,(unsigned long long)released);

    defaults.state={exe.at(0xbd55640),exe.at(0xbd55b80),exe.at(0xbd55800),exe.at(0xbd559c0),exe.at(0xbd55d40),exe.at(0xbd55f00),
        exe.at(0xbd560c0),exe.at(0xbd56280),exe.at(0xbd55620),exe.at(0xbd55600),exe.at(0xbd51480),exe.at(0xbd51580)};
    const auto originalDefaults=reinterpret_cast<bool(MSABI*)()>(exe.at(0x2b04250));
    exe.patch_jump(0x2b02280,reinterpret_cast<void*>(&Plane));exe.patch_jump(0x2b026d0,reinterpret_cast<void*>(&Sphere));
    exe.patch_jump(0x2b032e0,reinterpret_cast<void*>(&Torus));exe.patch_jump(0x2b002a0,reinterpret_cast<void*>(&Cube));
    exe.patch_jump(0x2b01460,reinterpret_cast<void*>(&Decal));exe.patch_jump(0x2af3ee0,reinterpret_cast<void*>(&DeleteName));
    exe.patch_jump(0x2af3750,reinterpret_cast<void*>(&Allocate));
    std::array<uint8_t,0xe40> saved,expected;
    uint64_t defaultChecks=0,defaultSuccess=0,defaultFailure=0,rawBytes=0;
    for(uint32_t trial=0;trial<20000;++trial){
        defaults.trial=trial;defaults.mutate=trial%3==0;defaults.failure=trial%3;
        defaults.results.fill(1);
        if(trial%4==0){defaults.results[trial%6]=uint8_t(Random());++rawBytes;}
        Dirty(saved.data(),saved.size());Dirty(defaults.memory.data(),defaults.memory.size());
        const auto savedMemory=defaults.memory;std::memcpy(exe.at(0xbd55600),saved.data(),saved.size());
        defaults.calls=defaults.allocations=0;defaults.deletes=0;events.clear();
        const bool expectedResult=originalDefaults();
        NormalizeName(defaults.state.missing,"Asset Missing Model Cube");NormalizeName(defaults.state.error,"Asset Error Model Cube");
        if(defaults.failure!=1)NormalizeNode(defaults.memory.data(),"Model Asset Missing Material");
        if(defaults.failure==0)NormalizeNode(defaults.memory.data()+64,"Model Asset Error Material");
        std::memcpy(expected.data(),exe.at(0xbd55600),expected.size());const auto expectedMemory=defaults.memory;const auto expectedEvents=events;
        const auto calls=defaults.calls,allocations=defaults.allocations;const auto deletes=defaults.deletes;
        std::memcpy(exe.at(0xbd55600),saved.data(),saved.size());defaults.memory=savedMemory;
        defaults.calls=defaults.allocations=0;defaults.deletes=0;events.clear();
        const bool actualResult=BuildDefaultModels(defaults.state,defaults);
        NormalizeName(defaults.state.missing,"Asset Missing Model Cube");NormalizeName(defaults.state.error,"Asset Error Model Cube");
        if(defaults.failure!=1)NormalizeNode(defaults.memory.data(),"Model Asset Missing Material");
        if(defaults.failure==0)NormalizeNode(defaults.memory.data()+64,"Model Asset Error Material");
        if(actualResult!=expectedResult||std::memcmp(exe.at(0xbd55600),expected.data(),expected.size())||
           defaults.memory!=expectedMemory||events!=expectedEvents||defaults.calls!=calls||defaults.allocations!=allocations||defaults.deletes!=deletes){
            std::fprintf(stderr,"FAIL defaults trial%u result%d/%d arena%d heap%d events%d\n",trial,actualResult,expectedResult,
                std::memcmp(exe.at(0xbd55600),expected.data(),expected.size()),defaults.memory!=expectedMemory,events!=expectedEvents);return 1;
        }
        defaultChecks+=7;defaultSuccess+=actualResult;defaultFailure+=!actualResult;
    }
    Require(defaultSuccess&&defaultFailure&&rawBytes,"default-model edge coverage absent");
    Require(std::memcmp(exe.at(0x2b04250),defaultBody.data(),defaultBody.size())==0,"original default parent patched");
    std::printf("Model defaults:20000 original roots/%llu whole-arena/heap/order checks0;success%llu fail%llu rawAL%llu;actualgeometry/GPU children controlled, authoredstring bytes checked beforeaddress relocation; no liveActor/GPU claim\n",
        (unsigned long long)defaultChecks,(unsigned long long)defaultSuccess,(unsigned long long)defaultFailure,(unsigned long long)rawBytes);
}
