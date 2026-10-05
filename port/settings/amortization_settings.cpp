// EngineAmortization (type 9ffb8b0, object c142958) and EngineDebug (type 9ffbf10, object c142f40) settings.
#include "msm2/settings.h"
#include "msm2/asset_queue_identity.h"
#include <cstring>

namespace msm2::settings {
namespace {
template<class T>T Read(const void* p){T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T>void Write(void* p,T v){std::memcpy(p,&v,sizeof v);}
void* Context(EngineDebugSettings& object,AssetSettingsEnv& env){
    auto* context=Read<void*>(object.b+0x58);return context?context:env.DefaultContext();
}
// 30c85d0: the scalar file-set value {text+0, length+8, hash+c} without releasing its text.
void ZeroFileSet(uint8_t* field){Write<uint64_t>(field,0);Write<uint64_t>(field+8,0);Write<uint32_t>(field+0x10,0);}
// 30986a0: release a positive text pointer through the context heap.
void ReleaseFileSet(uint8_t* field,void* context,AssetSettingsEnv& env){
    const int64_t text=Read<int64_t>(field);
    if(text>0)env.Free(context,reinterpret_cast<void*>(text));
    Write<uint64_t>(field,0);
}
}
EngineAmortizationSettings* ConstructEngineAmortizationSettings(EngineAmortizationSettings& object){
    std::memset(object.b,0,0x24);return &object;
}
bool ResetEngineAmortizationSettings(EngineAmortizationSettings& object){
    auto* b=object.b;
    Write<uint32_t>(b,0x3b449ba6);Write<uint32_t>(b+4,0x3c75c28f);b[8]=0;
    Write<uint32_t>(b+0xc,0x3b83126f);Write<uint32_t>(b+0x10,0x3c75c28f);b[0x14]=0;
    Write<uint32_t>(b+0x18,0x3b03126f);Write<uint32_t>(b+0x1c,0x3c75c28f);Write<uint16_t>(b+0x20,1);
    return true;
}
EngineDebugSettings* ConstructEngineDebugSettings(EngineDebugSettings& object){
    Write<uint64_t>(object.b+0x58,0);ZeroFileSet(object.b+0x18);Write<uint64_t>(object.b+0x58,0);return &object;
}
void SetFileSet(void* field,const char* text,uint32_t length,uint64_t hash,void* context,AssetSettingsEnv& env){
    auto* f=static_cast<uint8_t*>(field);
    ReleaseFileSet(f,context,env);
    auto* copy=static_cast<char*>(env.Allocate(context,uint64_t(int64_t(int32_t(length+1))),"Scalar File Set Length Hash",1));
    Write(f,copy);Write<uint32_t>(f+8,length);Write<uint64_t>(f+0xc,hash);
    std::memcpy(copy,text,size_t(length)+1);
}
bool InitializeEngineDebugSettings(EngineDebugSettings& object,void* heap,AssetSettingsEnv& env){
    auto* b=object.b;
    ReleaseFileSet(b+0x18,Context(object,env),env);ZeroFileSet(b+0x18);
    Write(b+0x58,heap);
    // 2fdc7f0 defaults.
    if(!Read<void*>(b+0x58))Write(b+0x58,env.DefaultContext());
    ZeroFileSet(b+0x18);
    Write<uint64_t>(b,0x10101);Write<uint32_t>(b+8,1);b[0xc]=0;Write<uint16_t>(b+0xe,0x4bb);
    Write<uint32_t>(b+0x10,0x400);Write<uint32_t>(b+0x14,0x1000000);
    // 2fdda10: the clearinghouse config path; its hash is a function-local static (c142fa0) of the same value.
    static constexpr char path[]="configs\\system\\system_error_clearinghouse.config";
    static_assert(sizeof path==0x31);
    uint64_t hash;msm2::assets::PathIdentity(&hash,path);
    SetFileSet(b+0x18,path,0x30,hash,Context(object,env),env);
    Write<uint32_t>(b+0x3c,0x40800000);Write<uint32_t>(b+0x40,0);Write<uint32_t>(b+0x44,0xc0000000);
    Write<uint32_t>(b+0x48,0x41000000);Write<uint32_t>(b+0x50,0x44960000);Write<uint32_t>(b+0x4c,0);
    Write<uint32_t>(b+0x30,0x14);Write<uint32_t>(b+0x34,0x14);Write<uint16_t>(b+0x38,0);b[0x3a]=1;
    Write<uint32_t>(b+0x54,0xa0002);
    return true;
}
}
