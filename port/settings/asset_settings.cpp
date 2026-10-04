#include "msm2/settings.h"
#include <cstring>

namespace msm2::settings {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
void* Context(AssetManagerSettings& settings,AssetSettingsEnv& env) {
    void* context=Read<void*>(settings.b+0x168);
    return context?context:env.DefaultContext();
}
}
AssetTypeSettings* ConstructAssetTypeSettings(AssetTypeSettings& settings) {
    Write<uint64_t>(settings.b,0);return &settings;
}
bool ResetAssetTypeSettings(AssetTypeSettings& settings) {
    Write<uint32_t>(settings.b,8);settings.b[4]=0;return true;
}
void DefaultAssetTypeField(AssetTypeSettings& settings,int32_t index) {
    if(!index)Write<uint32_t>(settings.b,8);
    else if(index==1)settings.b[4]=0;
}
AssetManagerSettings* ConstructAssetManagerSettings(AssetManagerSettings& settings) {
    for(unsigned offset=0x148;offset<=0x168;offset+=8)Write<uint64_t>(settings.b+offset,0);
    return &settings;
}
// Complete2fe0880: default values are native immediates; padding and callbacks retain original order.
bool ResetAssetManagerSettings(AssetManagerSettings& settings,AssetSettingsEnv& env) {
    auto* out=settings.b;
    if(!Read<void*>(out+0x168))Write(out+0x168,env.DefaultContext());
    Write<uint32_t>(out,8);
    for(unsigned offset=0x148;offset<=0x160;offset+=8)Write<uint64_t>(out+offset,0);
    for(unsigned offset=4;offset<=0xe4;offset+=8)out[offset]=0;
    for(unsigned offset=8;offset<=0xe0;offset+=8)Write<uint32_t>(out+offset,8);
    Write<uint16_t>(out+0xe8,0x100);
    constexpr uint32_t defaults[]{0x3c0000,0x1000000,0x3c00000,0x20,4,0x20,0x40,0x40,0x3e80,0x200,
        0xbffd30,0x400,0x200,0x200,0x1400,1,1};
    for(unsigned i=0;i<std::size(defaults);++i)Write(out+0xec+i*4,defaults[i]);
    Write<uint64_t>(out+0x130,0x1000100);Write<uint32_t>(out+0x138,0);
    Write<uint32_t>(out+0x13c,1000);Write<uint32_t>(out+0x140,1000);Write<uint16_t>(out+0x144,0);
    ClearScalarString(out+0x148,Context(settings,env),env);
    Write<uint64_t>(out+0x148,0);Write<uint64_t>(out+0x150,0);
    ClearScalarString(out+0x158,Context(settings,env),env);
    Write<uint64_t>(out+0x158,0);Write<uint64_t>(out+0x160,0);
    return true;
}
bool InitializeAssetManagerSettings(AssetManagerSettings& settings,void* context,AssetSettingsEnv& env) {
    ClearScalarString(settings.b+0x148,Context(settings,env),env);
    ClearScalarString(settings.b+0x158,Context(settings,env),env);
    Write(settings.b+0x168,context);
    return ResetAssetManagerSettings(settings,env);
}
}  //namespace msm2::settings
