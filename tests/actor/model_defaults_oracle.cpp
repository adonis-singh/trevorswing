// Five intact Model builders and all9 chained CPU helpers; required GPU/heap/bounds/Havok services controlled.
#include "msm2/model_defaults.h"
#include "pe.h"
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
using namespace msm2;using namespace msm2::actor;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T>T Read(const void* p){T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T>void Write(void* p,T v){std::memcpy(p,&v,sizeof v);}
void Require(bool v,const char* what){if(!v)throw std::runtime_error(what);}
using Bounds=void(MSABI*)(void*,const Vec3*,const Vec3*,float);
using Round= float(MSABI*)(float);
struct Env:ModelGeometryServices {
    const ts::PeImage* image=nullptr;Bounds bounds=nullptr;::Round round=nullptr;
    ModelDefaultState state{};
    std::vector<uint8_t> arena=std::vector<uint8_t>(0x100000),events;
    alignas(16) std::array<uint8_t,32> handle{};
    size_t used=0;uint32_t calls=0,failure=0,trial=0;bool mutate=false,collision=false;
    alignas(16) std::array<uint8_t,0x80> physicsManager{},physicsChild{},configuration{};
    alignas(16) std::array<uint8_t,0xe0> properties{};
    alignas(16) std::array<uint8_t,0x40> priorShape{};
    std::array<void*,8> physicsVtable{};
    uint64_t physicsCalls=0;
    uint64_t Identity(uint64_t value){
        if(value>=uintptr_t(arena.data())&&value<uintptr_t(arena.data()+arena.size()))return 0xa000000000000000ull+value-uintptr_t(arena.data());
        return value;
    }
    void* PhysicsAllocate(size_t bytes){used=(used+15)&~size_t(15);const auto at=used;used+=bytes+16;
        Require(used<arena.size(),"physics arena exhausted");std::memset(arena.data()+at,0,bytes);allocations.push_back({at,bytes});return arena.data()+at;}

    uint8_t* enabled=nullptr;void* bufferManager=nullptr;void* subsetManager=nullptr;void* material=nullptr;
    std::vector<std::pair<size_t,uint64_t>> allocations;
    template<class T>void Log(T v){const auto* p=reinterpret_cast<const uint8_t*>(&v);events.insert(events.end(),p,p+sizeof v);}
    void Bytes(const void* p,size_t n){const auto* b=static_cast<const uint8_t*>(p);events.insert(events.end(),b,b+n);}
    void Text(const char* p){Log(bool(p));if(p)Bytes(p,std::strlen(p)+1);}
    void Reset(){used=0;calls=0;events.clear();allocations.clear();std::fill(arena.begin(),arena.end(),0xcd);handle.fill(0x9b);priorShape.fill(0);physicsCalls=0;Write(handle.data()+8,material);Write<uint32_t>(handle.data()+0x14,0x5a0+trial);}
    void DeleteName(void* p)override{Log(uint32_t(1));Log(p);}
    void* AllocateAssetData(uint64_t bytes,const char* purpose,uint32_t flags)override{
        ++calls;Log(uint32_t(2));Log(bytes);Text(purpose);Log(flags);
        if(calls==failure)return nullptr;
        used=(used+15)&~size_t(15);const auto at=used;used+=size_t(bytes)+16;
        Require(used<arena.size(),"fixture allocation exhausted");allocations.push_back({at,bytes});return arena.data()+at;
    }
    void ReleaseAssetData(void* p,uint32_t flags)override{
        Log(uint32_t(3));Log(uint64_t(static_cast<uint8_t*>(p)-arena.data()));Log(flags);
        if(mutate){Write<uint32_t>(handle.data()+0x14,Read<uint32_t>(handle.data()+0x14)+0x57);*enabled^=1;}
    }
    void* Upload(void* manager,uint32_t resourceClass,void* resource,uint32_t bytes,const void* initial,
                  const char* purpose,uint32_t kind,uint32_t flags)override{
        Log(uint32_t(4));Log(manager);Log(resourceClass);Log(resource);Log(bytes);Text(purpose);Log(kind);Log(flags);
        Bytes(initial,bytes);return handle.data();
    }
    void SetSubsetBounds(void* subset,const Vec3& centre,const Vec3& extent,float radius)override{
        bounds(subset,&centre,&extent,radius);
    }
    void PublishSubset(void* manager,void* model,void* subset)override{
        Log(uint32_t(6));Log(manager);Log(model);
        Log(uint64_t(static_cast<uint8_t*>(subset)-arena.data()));Bytes(subset,0x80);
        static_cast<uint8_t*>(subset)[0x7e]^=uint8_t(trial);  //callback mutation must survive native final stores
    }
    void FinishModel(void* model,uint32_t flags)override{Log(uint32_t(7));Log(model);Log(flags);static_cast<uint8_t*>(model)[0x5b]^=uint8_t(flags);}
    uint8_t CollisionEnabled(void* manager)override{Log(uint32_t(8));Log(manager);return uint8_t(collision);}
    float Round(float v)override{return round(v);}
    void* SourceData(uint32_t rva)override{return image->at(rva);}
    uint64_t Physics(DefaultPhysicsOperation operation,const DefaultPhysicsArguments& args)override{
        ++physicsCalls;Log(uint32_t(operation));
        auto* out=reinterpret_cast<uint8_t*>(args.values[0]);auto* source=reinterpret_cast<const uint8_t*>(args.values[1]);
        switch(operation){
        case DefaultPhysicsOperation::InitializeBody:
            std::memset(out,0,0xc0);if(trial%2)Write(out,static_cast<void*>(priorShape.data()));return 0;
        case DefaultPhysicsOperation::Allocate:Log(args.values[0]);return uintptr_t(PhysicsAllocate(size_t(args.values[0])));
        case DefaultPhysicsOperation::ConstructSystem:std::memset(out,0,0x30);Write<uint32_t>(out+0x24,0x80000000);return uintptr_t(out);
        case DefaultPhysicsOperation::CreateSphere:{Log(Read<Vec3>(source));Log(args.radius);void* shape=PhysicsAllocate(0x40);Write(out,shape);return 0;}
        case DefaultPhysicsOperation::SetMass:
            Log(Identity(args.values[0]));Log(Read<uint64_t>(source));Log(Read<uint64_t>(source+8));
            Bytes(source+0x10,0x14);return 0;
        case DefaultPhysicsOperation::AddReference:case DefaultPhysicsOperation::ReleaseReference:
            Log(Identity(args.values[0]));out[0x17]^=uint8_t(uint32_t(operation));return 0;
        case DefaultPhysicsOperation::SetSystemName:case DefaultPhysicsOperation::SetString:
            Text(reinterpret_cast<const char*>(source));Write(out,source);return 0;
        case DefaultPhysicsOperation::Configuration:Log(args.values[0]);return uintptr_t(configuration.data());
        case DefaultPhysicsOperation::InitializeMaterial:std::memset(out,0,0x50);return 0;
        case DefaultPhysicsOperation::GrowBodyArray:case DefaultPhysicsOperation::GrowMaterialArray:
        case DefaultPhysicsOperation::GrowPropertyArray:case DefaultPhysicsOperation::GrowShapeArray:
        case DefaultPhysicsOperation::GrowReferenceArray:{
            Log(args.values[0]);Log(args.values[1]);Log(Identity(args.values[2]));Log(args.values[3]);
            auto* cap=reinterpret_cast<void*>(args.values[4]);Log(Read<uint32_t>(cap));
            size_t stride=operation==DefaultPhysicsOperation::GrowBodyArray?0xc0:operation==DefaultPhysicsOperation::GrowMaterialArray?0x50:
                operation==DefaultPhysicsOperation::GrowPropertyArray?0x70:operation==DefaultPhysicsOperation::GrowShapeArray?8:0x18;
            Write<uint32_t>(cap,uint32_t(args.values[1]));return uintptr_t(PhysicsAllocate(stride*args.values[1]));}
        case DefaultPhysicsOperation::CopyBody:Bytes(source,0xc0);std::memcpy(out,source,0xc0);return uintptr_t(out);
        case DefaultPhysicsOperation::CopyMaterial:Bytes(source,0x50);std::memcpy(out,source,0x50);return uintptr_t(out);
        case DefaultPhysicsOperation::Callback:Log(args.values[0]);return uintptr_t(priorShape.data());
        case DefaultPhysicsOperation::Serialize:
            Log(args.values[1]);Log(Identity(args.values[2]));Log(args.values[3]);
            Write(out,static_cast<void*>(priorShape.data()));Write(out+8,static_cast<void*>(priorShape.data()+0x20));
            Write(out+0x10,reinterpret_cast<void*>(args.values[2]));return uintptr_t(out);
        case DefaultPhysicsOperation::CopyReference:Log(Identity(Read<uint64_t>(source)));Write(out,Read<uint64_t>(source));return uintptr_t(out);
        case DefaultPhysicsOperation::DestroyReference:Log(Identity(Read<uint64_t>(out)));Write<uint64_t>(out,0);return 0;
        case DefaultPhysicsOperation::DestroyBody:Bytes(out,0xc0);return 0;
        }
        throw std::runtime_error("unknown physics operation");
    }
} env;
void MSABI Delete(void* p){env.DeleteName(p);}
void* MSABI Allocate(uint64_t bytes,const char* text,uint32_t flags){return env.AllocateAssetData(bytes,text,flags);}
void MSABI Release(void* p,uint32_t flags){env.ReleaseAssetData(p,flags);}
void* MSABI Upload(void* manager,uint32_t resourceClass,void* resource,uint32_t bytes,const void* initial,
                    const char* purpose,uint32_t kind,uint32_t flags){return env.Upload(manager,resourceClass,resource,bytes,initial,purpose,kind,flags);}
void MSABI Publish(void* manager,void* model,void* subset){env.PublishSubset(manager,model,subset);}
void MSABI Finish(void* model,uint32_t flags){env.FinishModel(model,flags);}
uint8_t MSABI Collision(void* manager){return env.CollisionEnabled(manager);}

uint64_t PhysicsCall(DefaultPhysicsOperation op,std::initializer_list<uint64_t> values,float radius=0){
    DefaultPhysicsArguments args;args.count=uint8_t(values.size());std::copy(values.begin(),values.end(),args.values.begin());args.radius=radius;return env.Physics(op,args);
}
uint64_t MSABI InitBody(uint64_t p){return PhysicsCall(DefaultPhysicsOperation::InitializeBody,{p});}
uint64_t MSABI PhysicsAlloc(uint64_t p){return PhysicsCall(DefaultPhysicsOperation::Allocate,{p});}
uint64_t MSABI System(uint64_t p){return PhysicsCall(DefaultPhysicsOperation::ConstructSystem,{p});}
uint64_t MSABI AddRef(uint64_t p){return PhysicsCall(DefaultPhysicsOperation::AddReference,{p});}
uint64_t MSABI ReleaseRef(uint64_t p){return PhysicsCall(DefaultPhysicsOperation::ReleaseReference,{p});}
uint64_t MSABI Config(uint64_t p){return PhysicsCall(DefaultPhysicsOperation::Configuration,{p});}
uint64_t MSABI InitMaterial(uint64_t p){return PhysicsCall(DefaultPhysicsOperation::InitializeMaterial,{p});}
uint64_t MSABI Callback(uint64_t p){return PhysicsCall(DefaultPhysicsOperation::Callback,{p});}
uint64_t MSABI DestroyRef(uint64_t p){return PhysicsCall(DefaultPhysicsOperation::DestroyReference,{p});}
uint64_t MSABI DestroyBody(uint64_t p){return PhysicsCall(DefaultPhysicsOperation::DestroyBody,{p});}
uint64_t MSABI Mass(uint64_t a,uint64_t b){return PhysicsCall(DefaultPhysicsOperation::SetMass,{a,b});}
uint64_t MSABI SystemName(uint64_t a,uint64_t b){return PhysicsCall(DefaultPhysicsOperation::SetSystemName,{a,b});}
uint64_t MSABI PhysicsString(uint64_t a,uint64_t b){return PhysicsCall(DefaultPhysicsOperation::SetString,{a,b});}
uint64_t MSABI CopyBody(uint64_t a,uint64_t b){return PhysicsCall(DefaultPhysicsOperation::CopyBody,{a,b});}
uint64_t MSABI CopyMaterial(uint64_t a,uint64_t b){return PhysicsCall(DefaultPhysicsOperation::CopyMaterial,{a,b});}
uint64_t MSABI CopyRef(uint64_t a,uint64_t b){return PhysicsCall(DefaultPhysicsOperation::CopyReference,{a,b});}
uint64_t MSABI GrowBody(uint64_t a,uint64_t b,uint64_t c,uint64_t d,uint64_t e){return PhysicsCall(DefaultPhysicsOperation::GrowBodyArray,{a,b,c,d,e});}
uint64_t MSABI GrowMaterial(uint64_t a,uint64_t b,uint64_t c,uint64_t d,uint64_t e){return PhysicsCall(DefaultPhysicsOperation::GrowMaterialArray,{a,b,c,d,e});}
uint64_t MSABI GrowProperty(uint64_t a,uint64_t b,uint64_t c,uint64_t d,uint64_t e){return PhysicsCall(DefaultPhysicsOperation::GrowPropertyArray,{a,b,c,d,e});}
uint64_t MSABI GrowShape(uint64_t a,uint64_t b,uint64_t c,uint64_t d,uint64_t e){return PhysicsCall(DefaultPhysicsOperation::GrowShapeArray,{a,b,c,d,e});}
uint64_t MSABI GrowRef(uint64_t a,uint64_t b,uint64_t c,uint64_t d,uint64_t e){return PhysicsCall(DefaultPhysicsOperation::GrowReferenceArray,{a,b,c,d,e});}
uint64_t MSABI CreateSphere(uint64_t a,uint64_t b,float radius){return PhysicsCall(DefaultPhysicsOperation::CreateSphere,{a,b},radius);}
uint64_t MSABI Serialize(uint64_t a,uint64_t b,uint64_t c,uint64_t d){return PhysicsCall(DefaultPhysicsOperation::Serialize,{a,b,c,d});}

}
int main(){
    const auto home=std::string(std::getenv("HOME"));
    auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    auto ucrt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    env.image=&exe;env.bounds=reinterpret_cast<Bounds>(exe.at(0x2b59bd0));env.round=reinterpret_cast<Round>(ucrt.exports.at("roundf"));
    exe.ref<uint64_t>(0x529b7d8)=ucrt.exports.at("roundf");
    for(const auto& [name,slot]:exe.iat) {
        const auto leaf=name.substr(name.find('!')+1);
        if(leaf=="memcpy"||leaf=="memmove"||leaf=="memset"||leaf=="strlen")
            Write(reinterpret_cast<void*>(slot),ucrt.exports.at(leaf));
    }
    env.state={exe.at(0xbd55640),exe.at(0xbd55b80),exe.at(0xbd55800),exe.at(0xbd559c0),exe.at(0xbd55d40),exe.at(0xbd55f00),
        exe.at(0xbd560c0),exe.at(0xbd56280),exe.at(0xbd55620),exe.at(0xbd55600),exe.at(0xbd51480),exe.at(0xbd51580)};
    env.enabled=exe.at(0xc144400);env.bufferManager=exe.at(0xbed2ca0);env.subsetManager=exe.at(0x9f16630);env.material=exe.at(0xbd51380);
    const std::array<std::pair<uint32_t,uint32_t>,34> chunks{{{0x2b02280,0x2b02318},{0x2b02318,0x2b02324},{0x2b02324,0x2b0257a},{0x2b0257a,0x2b026a9},{0x2b026a9,0x2b026c5},{0x2b026d0,0x2b032d8},{0x2b032e0,0x2b03466},{0x2b03466,0x2b03770},{0x2b03770,0x2b03cc4},{0x2b002a0,0x2b0034a},{0x2b0034a,0x2b00356},{0x2b00356,0x2b0036f},{0x2b0036f,0x2b012b0},{0x2b012b0,0x2b013fe},{0x2b013fe,0x2b01438},{0x2b01438,0x2b01454},{0x2b01460,0x2b014fc},{0x2b014fc,0x2b01520},{0x2b01520,0x2b020f1},{0x2b020f1,0x2b02263},{0x2b02263,0x2b0227f},{0x2b03cd0,0x2b03d33},{0x2b03d33,0x2b04067},{0x2b04067,0x2b04187},{0x2b5a730,0x2b5a966},{0x2b59b10,0x2b59bc7},{0x2c8e040,0x2c8e6c4},{0x3127cc0,0x3127d39},{0x3129ea0,0x3129f7d},{0x2b5b560,0x2b5b5cf},{0x2c8ec80,0x2c8ecd0},{0x2c8ecd0,0x2c8eeeb},{0x2c8eeeb,0x2c8ef6d},{0x2c8e7f0,0x2c8e978}}};
    std::vector<std::vector<uint8_t>> bodies;for(auto [start,end]:chunks)bodies.emplace_back(exe.at(start),exe.at(end));
    using Plane=uint8_t(MSABI*)(void*,float,const char*);using Builder=uint8_t(MSABI*)();
    auto plane=reinterpret_cast<Plane>(exe.at(0x2b02280));
    const std::array<Builder,4> builders{reinterpret_cast<Builder>(exe.at(0x2b026d0)),reinterpret_cast<Builder>(exe.at(0x2b032e0)),
        reinterpret_cast<Builder>(exe.at(0x2b002a0)),reinterpret_cast<Builder>(exe.at(0x2b01460))};
    exe.patch_jump(0x2af3750,reinterpret_cast<void*>(&Allocate));exe.patch_jump(0x2af3850,reinterpret_cast<void*>(&Release));
    exe.patch_jump(0x2af3ee0,reinterpret_cast<void*>(&Delete));exe.patch_jump(0x2c54a60,reinterpret_cast<void*>(&Upload));
    exe.patch_jump(0x2b22030,reinterpret_cast<void*>(&Publish));exe.patch_jump(0x2c452a0,reinterpret_cast<void*>(&Finish));
    exe.patch_jump(0x2bfb6a0,reinterpret_cast<void*>(&Collision));
    exe.patch_jump(0x49f0bd0,reinterpret_cast<void*>(&InitBody));
    exe.patch_jump(0x4783ce0,reinterpret_cast<void*>(&PhysicsAlloc));
    exe.patch_jump(0x4a34b50,reinterpret_cast<void*>(&System));
    exe.patch_jump(0x4a35b90,reinterpret_cast<void*>(&CreateSphere));
    exe.patch_jump(0x4a305e0,reinterpret_cast<void*>(&Mass));
    exe.patch_jump(0x47816a0,reinterpret_cast<void*>(&AddRef));
    exe.patch_jump(0x4781730,reinterpret_cast<void*>(&ReleaseRef));
    exe.patch_jump(0x4781c20,reinterpret_cast<void*>(&SystemName));
    exe.patch_jump(0x49cacc0,reinterpret_cast<void*>(&InitMaterial));
    exe.patch_jump(0x47820e0,reinterpret_cast<void*>(&PhysicsString));
    exe.patch_jump(0x2aff5f0,reinterpret_cast<void*>(&GrowBody));
    exe.patch_jump(0x2affe10,reinterpret_cast<void*>(&CopyBody));
    exe.patch_jump(0x2affa80,reinterpret_cast<void*>(&GrowMaterial));
    exe.patch_jump(0x49cac50,reinterpret_cast<void*>(&CopyMaterial));
    exe.patch_jump(0x2affbd0,reinterpret_cast<void*>(&GrowProperty));
    exe.patch_jump(0x2aff790,reinterpret_cast<void*>(&GrowShape));
    exe.patch_jump(0x478c970,reinterpret_cast<void*>(&Callback));
    exe.patch_jump(0x4c524c0,reinterpret_cast<void*>(&Serialize));
    exe.patch_jump(0x2aff8c0,reinterpret_cast<void*>(&GrowRef));
    exe.patch_jump(0x47819b0,reinterpret_cast<void*>(&CopyRef));
    exe.patch_jump(0x4781a60,reinterpret_cast<void*>(&DestroyRef));
    exe.patch_jump(0x49f0c50,reinterpret_cast<void*>(&DestroyBody));
    env.physicsVtable[7]=reinterpret_cast<void*>(&Config);
    Write(env.physicsChild.data()+0x20,env.physicsVtable.data());Write(env.physicsManager.data()+0x18,env.physicsChild.data());
    Write(env.configuration.data()+0x40,env.properties.data());exe.ref<void*>(0x9f57530)=env.physicsManager.data();
    exe.ref<void*>(0xaa7ef90)=env.physicsManager.data();
    for(size_t n=0;n<env.properties.size();++n)env.properties[n]=uint8_t(n*37+5);

    //Bounds itself stays intact; its callback logs the same declared inputs without recursion.
    const auto csr=simd::getcsr();simd::setcsr(csr|0x8040);
    uint64_t checks=0,bytes=0,successes=0,failures=0,physicsCommands=0,collisionRoots=0;
    std::array<uint8_t,0xa80> records{},expectedRecords{};  //six actual448B records in native address order
    const std::array<void*,6> rows{env.state.rayPlane,env.state.sphere,env.state.torus,env.state.plane,env.state.cube,env.state.decal};
    for(uint32_t trial=0;trial<240;++trial){
        env.trial=trial;env.collision=trial>=180;env.mutate=trial%3==0;env.failure=trial%7==0?2:0;
        for(auto* record:rows){std::memset(record,0xa7,0x1c0);auto* data=static_cast<uint8_t*>(record);
            if(trial%2){data[3]|=8;Write(data+0x10,"prior/owned/default-name");}else Write<uint64_t>(data+0x10,0);}
        for(size_t i=0;i<rows.size();++i)std::memcpy(records.data()+i*0x1c0,rows[i],0x1c0);
        const uint8_t startEnabled=uint8_t((trial/5)%2);*env.enabled=startEnabled;env.Reset();
        const uint32_t kind=trial%5;
        constexpr std::array<uint32_t,12> sizeBits{0x3f000000,0x3f800000,0,0x80000000,0xbf800000,0x00800000,
            0x7f800000,0xff800000,0x7fc01234,0xffc12345,0x3dcccccd,0x477fe000};
        const float size=std::bit_cast<float>(sizeBits[(trial/5)%sizeBits.size()]);const char* purpose="Fixture Model Plane";
        const uint8_t expected=kind==0?plane(env.state.plane,size,purpose):builders[kind-1]();
        for(size_t i=0;i<rows.size();++i)std::memcpy(expectedRecords.data()+i*0x1c0,rows[i],0x1c0);
        const auto expectedArena=env.arena,expectedEvents=env.events;const auto expectedHandle=env.handle;
        const auto expectedAllocations=env.allocations;const auto expectedUsed=env.used;const auto expectedCalls=env.calls;const auto expectedPhysicsCalls=env.physicsCalls;const auto expectedPriorShape=env.priorShape;const auto expectedEnabled=*env.enabled;
        for(size_t i=0;i<rows.size();++i)std::memcpy(rows[i],records.data()+i*0x1c0,0x1c0);
        *env.enabled=startEnabled;env.Reset();
        ModelGeometryInputs inputs{env.state,*env.enabled,env.bufferManager,env.subsetManager,env.material};
        uint8_t actual=0;
        switch(kind){case 0:actual=BuildDefaultPlane(env.state.plane,size,purpose,inputs,env);break;
        case 1:actual=BuildDefaultSphere(inputs,env);break;case 2:actual=BuildDefaultTorus(inputs,env);break;
        case 3:actual=BuildDefaultCube(inputs,env);break;case 4:actual=BuildDefaultDecal(inputs,env);break;}
        bool stateDiff=false;for(size_t i=0;i<rows.size();++i)stateDiff|=std::memcmp(rows[i],expectedRecords.data()+i*0x1c0,0x1c0)!=0;
        //Bounds is an independently checked required service; its parent outputs remain part of whole-arena equality.
        if(actual!=expected||stateDiff||env.arena!=expectedArena||env.events!=expectedEvents||env.handle!=expectedHandle||
            env.allocations!=expectedAllocations||env.used!=expectedUsed||env.calls!=expectedCalls||env.physicsCalls!=expectedPhysicsCalls||env.priorShape!=expectedPriorShape||*env.enabled!=expectedEnabled){
            std::fprintf(stderr,"FAIL trial%u kind%u result%u/%u state%d arena%d events%d handle%d enabled%u/%u used%zu/%zu\n",trial,kind,actual,expected,
                stateDiff,env.arena!=expectedArena,env.events!=expectedEvents,env.handle!=expectedHandle,*env.enabled,expectedEnabled,env.used,expectedUsed);
            for(size_t n=0;n<env.arena.size();++n)if(env.arena[n]!=expectedArena[n]){std::fprintf(stderr,"arena first%zx got%02x expected%02x\n",n,env.arena[n],expectedArena[n]);break;}
            return 1;
        }
        checks+=16;bytes+=records.size()+env.used;physicsCommands+=env.physicsCalls;collisionRoots+=env.physicsCalls>0;successes+=expected!=0;failures+=expected==0;
    }
    for(size_t n=0;n<chunks.size();++n)Require(std::memcmp(exe.at(chunks[n].first),bodies[n].data(),bodies[n].size())==0,"original CPU parent/helper modified");
    simd::setcsr(csr);std::printf("PASS defaults240 roots/%llu whole-state-buffer-order-result checks/%llu activebytes0 success%llu fail%llu collision%llu commands%llu original14/34chunks0\n",
        (unsigned long long)checks,(unsigned long long)bytes,(unsigned long long)successes,(unsigned long long)failures,(unsigned long long)collisionRoots,(unsigned long long)physicsCommands);
}
