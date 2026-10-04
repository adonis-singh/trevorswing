#include "msm2/settings.h"
#include <cstring>

namespace msm2::settings {
namespace {
template<class T>T Read(const void* p){T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T>void Write(void* p,T v){std::memcpy(p,&v,sizeof v);}
void* Context(EngineSettings& object,AssetSettingsEnv& env){
    auto* context=Read<void*>(object.b+0x110);return context?context:env.DefaultContext();
}
void Event(EngineSettings& object){
    const uint32_t values[]{0x1400,0x400,0x400,0x200,0x10000};
    for(unsigned i=0;i<std::size(values);++i)Write(object.b+0x20+i*4,values[i]);
}
void Base(EngineSettings& object){
    auto* b=object.b;
    b[0]=1;Write<uint32_t>(b+8,0x1010000);Write<uint16_t>(b+0xc,1);b[0xe]=0;
    for(auto offset:{0x10,0x14,0x18})Write<uint32_t>(b+offset,0x800);
    Write<uint32_t>(b+0x1c,5);Write<uint32_t>(b+0x34,0x200);
    Write<uint64_t>(b+0x38,0x800000);Write<uint64_t>(b+0x40,0xf00000);
    b[0x54]=0;Write<uint32_t>(b+4,0x3e99999a);Write<uint32_t>(b+0x50,0x42c80000);
}
// Native2fdc8e0 and2fdce20 share this exact suffix; callback mutation can change
// context and later strings, so every field rereads its actual context.
void StringsAndTail(EngineSettings& object,const EngineSettingsDefaults& defaults,AssetSettingsEnv& env){
    auto* b=object.b;
    SetString(b+0x58,defaults.archiveTocPath,3,0x887f313d,Context(object,env),true,env);
    SetString(b+0x68,defaults.archiveManifestTempDir,8,0xde34f821,Context(object,env),true,env);
    Write<uint16_t>(b+0x78,0x101);
    ClearScalarString(b+0x80,Context(object,env),env);
    Write<uint64_t>(b+0x80,0);Write<uint64_t>(b+0x88,0);Write<uint32_t>(b+0x90,0);
    b[0x94]=1;Write<uint32_t>(b+0x98,0x200);Write<uint32_t>(b+0x9c,1);
    Write<uint16_t>(b+0xa0,0x100);Write<uint32_t>(b+0xa4,4);Write<uint32_t>(b+0xa8,0x10100);
    b[0xb4]=1;Write<uint32_t>(b+0xac,0x42100000);Write<uint32_t>(b+0xb0,0x42100000);Write<uint32_t>(b+0xb8,0x42700000);
    ClearScalarString(b+0xc0,Context(object,env),env);
    Write<uint64_t>(b+0xc0,0);Write<uint64_t>(b+0xc8,0);
    Write<uint16_t>(b+0xd0,0);b[0xd2]=1;Write<uint64_t>(b+0xd8,0);
    Write<uint32_t>(b+0xe0,0);b[0xe4]=0;Write<uint32_t>(b+0xe8,1);
    ClearScalarString(b+0xf0,Context(object,env),env);
    Write<uint32_t>(b+0x10c,0x3f800000);Write<uint64_t>(b+0xf0,0);Write<uint64_t>(b+0xf8,0);
    b[0x100]=0;Write<uint32_t>(b+0x104,5);Write<uint32_t>(b+0x108,0x1000000);
}
}
EngineSettings* ConstructEngineSettings(EngineSettings& object){
    for(auto offset:{0x58,0x60,0x68,0x70,0x80,0x88,0xc0,0xc8,0xf0,0xf8,0x110})Write<uint64_t>(object.b+offset,0);
    Write<uint16_t>(object.b+0x90,0);object.b[0x92]=0;return &object;
}
void ClearEngineSettings(EngineSettings& object,AssetSettingsEnv& env){
    for(auto offset:{0x58,0x68,0x80,0xc0,0xf0})ClearScalarString(object.b+offset,Context(object,env),env);
}
void DefaultEngineSettings(EngineSettings& object,const EngineSettingsDefaults& defaults,AssetSettingsEnv& env){
    Event(object);Write<uint64_t>(object.b+0x48,0xc00000000);Base(object);StringsAndTail(object,defaults,env);
}
bool ResetEngineSettings(EngineSettings& object,const EngineSettingsDefaults& defaults,AssetSettingsEnv& env){
    if(!Read<void*>(object.b+0x110))Write(object.b+0x110,env.DefaultContext());
    for(auto offset:{0x58,0x60,0x68,0x70,0x80,0x88})Write<uint64_t>(object.b+offset,0);
    Write<uint16_t>(object.b+0x90,0);object.b[0x92]=0;object.b[0xe]=0;
    Write<uint64_t>(object.b+0x48,0xc00000000);
    for(auto offset:{0xc0,0xc8,0xf0,0xf8})Write<uint64_t>(object.b+offset,0);
    Event(object);Base(object);StringsAndTail(object,defaults,env);return true;
}
bool InitializeEngineSettings(EngineSettings& object,void* context,const EngineSettingsDefaults& defaults,AssetSettingsEnv& env){
    ClearEngineSettings(object,env);Write(object.b+0x110,context);return ResetEngineSettings(object,defaults,env);
}
}
