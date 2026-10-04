// Full Model default builders2b002a0/1460/2280/26d0/32e0; source identities and physical children stay borrowed.
#pragma once
#include "msm2/model_resources.h"
#include "msm2/math.h"
#include <array>

namespace msm2::actor {
struct ModelGeometryInputs {
    const ModelDefaultState& models;
    const uint8_t& renderEnabled;  //c144400, reread after upload/release callbacks
    void* bufferManager;void* subsetManager;void* defaultMaterial;  //bed2ca0/9f16630/bd51380, actual objects
};
enum class DefaultPhysicsOperation : uint32_t {
    InitializeBody=0x49f0bd0,Allocate=0x4783ce0,ConstructSystem=0x4a34b50,
    CreateSphere=0x4a35b90,SetMass=0x4a305e0,AddReference=0x47816a0,ReleaseReference=0x4781730,
    SetSystemName=0x4781c20,Configuration=0x2b02eea,InitializeMaterial=0x49cacc0,SetString=0x47820e0,
    GrowBodyArray=0x2aff5f0,CopyBody=0x2affe10,GrowMaterialArray=0x2affa80,CopyMaterial=0x49cac50,
    GrowPropertyArray=0x2affbd0,GrowShapeArray=0x2aff790,Callback=0x478c970,Serialize=0x4c524c0,
    GrowReferenceArray=0x2aff8c0,CopyReference=0x47819b0,DestroyReference=0x4781a60,DestroyBody=0x49f0c50
};
struct DefaultPhysicsArguments {
    std::array<uint64_t,5> values{};uint8_t count=0;
    float radius=0;  //CreateSphere only: native XMM2; no other vector/register input
};
struct ModelGeometryServices : AssetNameServices {
    virtual void* AllocateAssetData(uint64_t bytes,const char* purpose,uint32_t flags)=0;  //2af3750
    virtual void ReleaseAssetData(void* allocation,uint32_t flags)=0;  //2af3850
    virtual void* Upload(void* manager,uint32_t resourceClass,void* resource,uint32_t bytes,
                         const void* initial,const char* purpose,uint32_t kind,uint32_t flags)=0;  //2c54a60
    virtual void SetSubsetBounds(void* subset,const Vec3& centre,const Vec3& extent,float radius)=0;  //2b59bd0, canonical renderer packed-bounds implementation
    virtual void PublishSubset(void* manager,void* model,void* subset)=0;  //2b22030
    virtual void FinishModel(void* model,uint32_t flags)=0;  //2c452a0
    virtual uint8_t CollisionEnabled(void* actualManager)=0;  //2bfb6a0, actual source policy
    virtual float Round(float value)=0;  //529b7d8, native CRT roundf
    virtual void* SourceData(uint32_t rva)=0;  //installed readonly operands and actual physics globals; never an executable service
    virtual uint64_t Physics(DefaultPhysicsOperation,const DefaultPhysicsArguments&)=0;  //required Sphere children; only declared arguments
};
uint8_t BuildDefaultPlane(void* record,float size,const char* purpose,const ModelGeometryInputs&,ModelGeometryServices&);
uint8_t BuildDefaultSphere(const ModelGeometryInputs&,ModelGeometryServices&);
uint8_t BuildDefaultTorus(const ModelGeometryInputs&,ModelGeometryServices&);
uint8_t BuildDefaultCube(const ModelGeometryInputs&,ModelGeometryServices&);
uint8_t BuildDefaultDecal(const ModelGeometryInputs&,ModelGeometryServices&);
}  //namespace msm2::actor
