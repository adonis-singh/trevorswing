#include "msm2/model_defaults.h"
#include "msm2/strings.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>
#include <string>
#include "../../engine/src/core/lifted/crt.h"
#include "tse/simd.h"

namespace msm2::actor {
namespace geometry {
#include "../../engine/src/core/lifted/runtime.h"
struct Context {const ModelGeometryInputs& inputs;ModelGeometryServices& services;};
thread_local Context* active=nullptr;
uint64_t G(uint64_t rva) {
    if(rva<0x52f0000)return 0x140000000ull+rva;  //literal return/code identities, never executed
    const auto& input=active->inputs;
    const std::array<std::pair<uint32_t,void*>,6> records{{
        {0xbd55640,input.models.rayPlane},{0xbd55b80,input.models.plane},
        {0xbd55800,input.models.sphere},{0xbd559c0,input.models.torus},
        {0xbd55d40,input.models.cube},{0xbd55f00,input.models.decal}}};
    for(auto [start,pointer]:records)if(rva>=start&&rva<start+0x1c0)
        return reinterpret_cast<uint64_t>(pointer)+rva-start;
    if(rva==0xc144400)return reinterpret_cast<uint64_t>(&input.renderEnabled);
    if(rva==0xbed2ca0)return reinterpret_cast<uint64_t>(input.bufferManager);
    if(rva==0x9f16630)return reinterpret_cast<uint64_t>(input.subsetManager);
    if(rva==0xbd51380)return reinterpret_cast<uint64_t>(input.defaultMaterial);
    return reinterpret_cast<uint64_t>(active->services.SourceData(uint32_t(rva)));
}
uint64_t allocateGeometry(uint64_t bytes,uint64_t purpose,uint32_t flags) {
    return reinterpret_cast<uint64_t>(active->services.AllocateAssetData(bytes,reinterpret_cast<const char*>(purpose),flags));
}
void releaseGeometry(uint64_t allocation,uint32_t flags) {active->services.ReleaseAssetData(reinterpret_cast<void*>(allocation),flags);}
void setGeometryName(uint64_t record,uint64_t name) {SetBorrowedAssetName(reinterpret_cast<void*>(record),reinterpret_cast<const char*>(name),active->services);}
uint64_t copyGeometryName(uint64_t out,uint64_t capacity,uint64_t text) {return CopyBounded(reinterpret_cast<char*>(out),capacity,reinterpret_cast<const char*>(text));}
void geometrySinCos(LiftCpu& c) {SinCos(reinterpret_cast<float*>(c.g[1]),reinterpret_cast<float*>(c.g[2]),lane0(c.x[2]));}
void geometryAxisMatrix(LiftCpu& c) {const auto value=AxisAngleToMat(rd<Vec3>(c.g[2]),lane0(c.x[2]));wr(c.g[1],value);c.g[0]=c.g[1];}
void geometryBasis(LiftCpu& c) {const auto value=BasisFromDirPos(rd<Vec3>(c.g[2]),rd<Vec3>(c.g[8]),rd<Vec3>(c.g[9]));wr(c.g[1],value);c.g[0]=c.g[1];}
void geometryNormalize(LiftCpu& c) {const auto value=Norm(rd<Vec3>(c.g[2]));wr(c.g[1],value);c.g[0]=c.g[1];}
uint64_t uploadGeometry(LiftCpu& c) {
    return reinterpret_cast<uint64_t>(active->services.Upload(reinterpret_cast<void*>(c.g[1]),uint32_t(c.g[2]),
        reinterpret_cast<void*>(c.g[8]),uint32_t(c.g[9]),reinterpret_cast<const void*>(rd<uint64_t>(c.g[4]+0x20)),
        reinterpret_cast<const char*>(rd<uint64_t>(c.g[4]+0x28)),rd<uint32_t>(c.g[4]+0x30),rd<uint32_t>(c.g[4]+0x38)));
}
void geometryBounds(LiftCpu& c) {active->services.SetSubsetBounds(reinterpret_cast<void*>(c.g[1]),rd<Vec3>(c.g[2]),rd<Vec3>(c.g[8]),lane0(c.x[3]));}
void publishGeometry(uint64_t manager,uint64_t model,uint64_t subset) {active->services.PublishSubset(reinterpret_cast<void*>(manager),reinterpret_cast<void*>(model),reinterpret_cast<void*>(subset));}
void finishGeometry(uint64_t model,uint32_t flags) {active->services.FinishModel(reinterpret_cast<void*>(model),flags);}
uint8_t collisionEnabled(uint64_t manager) {return active->services.CollisionEnabled(reinterpret_cast<void*>(manager));}
float roundGeometry(float value) {return active->services.Round(value);}
void geometryPhysics(LiftCpu& c,uint32_t rva) {
    DefaultPhysicsArguments args;
    switch(DefaultPhysicsOperation(rva)) {
    case DefaultPhysicsOperation::CreateSphere:args.count=2;args.radius=lane0(c.x[2]);break;
    case DefaultPhysicsOperation::SetMass:case DefaultPhysicsOperation::SetSystemName:case DefaultPhysicsOperation::SetString:
    case DefaultPhysicsOperation::CopyBody:case DefaultPhysicsOperation::CopyMaterial:case DefaultPhysicsOperation::CopyReference:args.count=2;break;
    case DefaultPhysicsOperation::Serialize:args.count=4;break;
    case DefaultPhysicsOperation::GrowBodyArray:case DefaultPhysicsOperation::GrowMaterialArray:
    case DefaultPhysicsOperation::GrowPropertyArray:case DefaultPhysicsOperation::GrowShapeArray:
    case DefaultPhysicsOperation::GrowReferenceArray:args.count=5;break;
    default:args.count=1;break;
    }
    const std::array<uint64_t,5> values{c.g[1],c.g[2],c.g[8],c.g[9],args.count==5?rd<uint64_t>(c.g[4]+0x20):0};
    std::copy_n(values.begin(),args.count,args.values.begin());
    c.g[0]=active->services.Physics(DefaultPhysicsOperation(rva),args);
}
#include "model_defaults.inc"
struct Scope {
    Context* prior;
    explicit Scope(Context& context):prior(active){active=&context;}
    ~Scope(){active=prior;}
};
}  //namespace geometry
uint8_t BuildDefaultPlane(void* record,float size,const char* purpose,const ModelGeometryInputs& inputs,ModelGeometryServices& services) {
    geometry::Context context{inputs,services};geometry::Scope scope(context);
    return geometry::f2b02280::defaultPlane(record,size,purpose);
}
uint8_t BuildDefaultSphere(const ModelGeometryInputs& inputs,ModelGeometryServices& services) {
    geometry::Context context{inputs,services};geometry::Scope scope(context);return geometry::f2b02280::defaultSphere();
}
uint8_t BuildDefaultTorus(const ModelGeometryInputs& inputs,ModelGeometryServices& services) {
    geometry::Context context{inputs,services};geometry::Scope scope(context);return geometry::f2b02280::defaultTorus();
}
uint8_t BuildDefaultCube(const ModelGeometryInputs& inputs,ModelGeometryServices& services) {
    geometry::Context context{inputs,services};geometry::Scope scope(context);return geometry::f2b02280::defaultCube();
}
uint8_t BuildDefaultDecal(const ModelGeometryInputs& inputs,ModelGeometryServices& services) {
    geometry::Context context{inputs,services};geometry::Scope scope(context);return geometry::f2b02280::defaultDecal();
}
}  //namespace msm2::actor
