#include "msm2/settings.h"
#include <cstring>
namespace msm2::settings {
namespace {
template<class T>T Read(const void* p){T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T>void Write(void* p,T v){std::memcpy(p,&v,sizeof v);}
void* Context(RenderSettings& object,AssetSettingsEnv& env){
    auto* context=Read<void*>(object.b+0x2d0);return context?context:env.DefaultContext();
}
//2ff2370/2ff3760: identical numeric stores in native order; Reset clears title ownership.
void Prefix(RenderSettings& object,bool reset){
    auto* b=object.b;
    Write<uint32_t>(b+0x24,0x428c0000);
    Write<uint32_t>(b+0x28,0x42820000);
    Write<uint32_t>(b+0x2c,0x3e800000);
    Write<uint32_t>(b+0x30,0x44160000);
    Write<uint32_t>(b+0x38,0x3dcccccd);
    Write<uint32_t>(b+0x3c,0x45a00000);
    Write<uint32_t>(b+0x40,0x44c00000);
    Write<uint32_t>(b+0x44,0x43c00000);
    Write<uint32_t>(b+0x48,0x44000000);
    Write<uint32_t>(b+0x4c,0x44000000);
    Write<uint32_t>(b+0x50,0x43160000);
    Write<uint32_t>(b+0x58,0x42c80000);
    Write<uint32_t>(b+0x5c,0x41000000);
    Write<uint32_t>(b+0x54,0x430c0000);
    Write<uint32_t>(b+0x68,0x3ecccccd);
    Write<uint32_t>(b+0x6c,0x42700000);
    Write<uint32_t>(b+0x60,0xbf800000);
    Write<uint32_t>(b+0x74,0x3faccccd);
    Write<uint32_t>(b+0x7c,0x41200000);
    Write<uint32_t>(b+0x70,0x43480000);
    if(reset) Write<uint64_t>(b+0x158,0x0);
    if(reset) Write<uint64_t>(b+0x160,0x0);
    Write<uint32_t>(b+0x0,0x1);
    Write<uint8_t>(b+0x4,0x0);
    Write<uint64_t>(b+0x8,0x1);
    Write<uint32_t>(b+0x10,0x10101);
    Write<uint16_t>(b+0x14,0x1);
    Write<uint8_t>(b+0x16,0x1);
    Write<uint32_t>(b+0x18,0x80);
    Write<uint32_t>(b+0x1c,0x10);
    Write<uint32_t>(b+0x20,0x14000);
    Write<uint32_t>(b+0x34,0x24000000);
    Write<uint32_t>(b+0x64,0xbb8);
    Write<uint8_t>(b+0x78,0x1);
    Write<uint32_t>(b+0x80,0x4);
    Write<uint32_t>(b+0x84,0x19);
    Write<uint32_t>(b+0x88,0x1);
    Write<uint32_t>(b+0x8c,0x600);
    Write<uint32_t>(b+0x90,0xc);
    Write<uint32_t>(b+0x94,0x42980000);
    Write<uint32_t>(b+0x98,0x42b40000);
    Write<uint32_t>(b+0x9c,0x42c80000);
    Write<uint32_t>(b+0xa0,0x41a00000);
    Write<uint32_t>(b+0xa4,0x42480000);
    Write<uint32_t>(b+0xa8,0x42f00000);
    Write<uint32_t>(b+0xac,0x40c00000);
    Write<uint32_t>(b+0xb0,0x41700000);
    Write<uint32_t>(b+0xb4,0x42200000);
    Write<uint32_t>(b+0xb8,0x41400000);
    Write<uint32_t>(b+0xbc,0x42480000);
    Write<uint32_t>(b+0xc0,0x42c80000);
    Write<uint32_t>(b+0xc8,0x43960000);
    Write<uint32_t>(b+0xcc,0x3d4ccccd);
    Write<uint32_t>(b+0xd0,0x3fc00000);
    Write<uint32_t>(b+0xd4,0x44800000);
    Write<uint32_t>(b+0xd8,0x3f800000);
    Write<uint32_t>(b+0xfc,0x40400000);
    Write<uint32_t>(b+0xdc,0x3f800000);
    Write<uint32_t>(b+0x10c,0x3c23d70a);
    Write<uint32_t>(b+0x100,0x3fc00000);
    Write<uint32_t>(b+0x114,0x3dcccccd);
    Write<uint32_t>(b+0x118,0x3f000000);
    Write<uint32_t>(b+0x110,0x3e99999a);
    Write<uint8_t>(b+0xc4,0x0);
    Write<uint32_t>(b+0xe0,0x800);
    Write<uint32_t>(b+0xe4,0x80);
    Write<uint32_t>(b+0xe8,0x10000);
    Write<uint32_t>(b+0xec,0x300);
    Write<uint32_t>(b+0xf0,0x400);
    Write<uint32_t>(b+0xf4,0x400);
    Write<uint32_t>(b+0xf8,0x8000);
    Write<uint32_t>(b+0x104,0x10);
    Write<uint32_t>(b+0x108,0x100);
    Write<uint32_t>(b+0x11c,0x20);
    Write<uint32_t>(b+0x120,0x80);
    Write<uint32_t>(b+0x124,0x100);
    Write<uint32_t>(b+0x128,0x5);
    Write<uint32_t>(b+0x130,0x32);
    Write<uint8_t>(b+0x134,0x0);
    Write<uint8_t>(b+0x154,0x1);
    Write<uint32_t>(b+0x12c,0x3f333333);
    Write<uint32_t>(b+0x138,0x41000000);
    Write<uint32_t>(b+0x13c,0x41000000);
    Write<uint32_t>(b+0x140,0x3e000000);
    Write<uint32_t>(b+0x144,0x3f000000);
    Write<uint32_t>(b+0x148,0x3fc00000);
    Write<uint32_t>(b+0x150,0x0);
    Write<uint32_t>(b+0x14c,0x3f800000);
}
//3046fb0/3047930 vector masks and subsequent stores, shared by both original parents.
void Suffix(RenderSettings& object){
    auto* b=object.b;
    Write<uint32_t>(b+0x168,0x0);
    Write<uint8_t>(b+0x16c,0x1);
    Write<uint32_t>(b+0x170,0x0);
    Write<uint32_t>(b+0x174,0x1000100);
    Write<uint32_t>(b+0x178,0x1000000);
    Write<uint8_t>(b+0x17c,0x1);
    Write<uint32_t>(b+0x1a0,0);
    Write<uint32_t>(b+0x1a4,0);
    Write<uint64_t>(b+0x180,0);
    Write<uint64_t>(b+0x188,0);
    Write<uint64_t>(b+0x190,0);
    Write<uint64_t>(b+0x198,0);
    Write<uint32_t>(b+0x1a0,0x497423f0);
    Write<uint64_t>(b+0x180,Read<uint64_t>(b+0x180)|0x1);
    Write<uint64_t>(b+0x190,Read<uint64_t>(b+0x190)|0x1);
    Write<uint32_t>(b+0x1a4,0x497423f0);
    Write<uint64_t>(b+0x180,Read<uint64_t>(b+0x180)|0x2);
    Write<uint64_t>(b+0x190,Read<uint64_t>(b+0x190)|0x2);
    Write<uint32_t>(b+0x1a8,0x3f800000);
    Write<uint32_t>(b+0x1ac,0x1010000);
    Write<uint32_t>(b+0x1b0,0x10100);
    Write<uint32_t>(b+0x1b4,0x1000001);
    Write<uint32_t>(b+0x1b8,0x42000000);
    Write<uint32_t>(b+0x1bc,0x41800000);
    Write<uint32_t>(b+0x1c0,0x800);
    Write<uint32_t>(b+0x1c4,0x43000000);
    Write<uint32_t>(b+0x1c8,0x43000000);
    Write<uint32_t>(b+0x1cc,0x42000000);
    Write<uint32_t>(b+0x1d0,0x43000000);
    Write<uint32_t>(b+0x1d4,0x3f800000);
    Write<uint32_t>(b+0x1d8,0x3a83126f);
    Write<uint32_t>(b+0x1dc,0x0);
    Write<uint32_t>(b+0x1e0,0x40000000);
    Write<uint32_t>(b+0x1e4,0x3d4ccccd);
    Write<uint32_t>(b+0x1e8,0x3e000000);
    Write<uint32_t>(b+0x1ec,0x3f000000);
    Write<uint32_t>(b+0x1f0,0x200);
    Write<uint32_t>(b+0x1f4,0x43000000);
    Write<uint32_t>(b+0x1f8,0x400);
    Write<uint32_t>(b+0x1fc,0x43800000);
    Write<uint32_t>(b+0x200,0x3f800000);
    Write<uint32_t>(b+0x204,0x41800000);
    Write<uint32_t>(b+0x208,0x3f000000);
    Write<uint32_t>(b+0x20c,0x400);
    Write<uint32_t>(b+0x210,0x43000000);
    Write<uint32_t>(b+0x214,0x43000000);
    Write<uint32_t>(b+0x218,0x40400000);
    Write<uint32_t>(b+0x21c,0x3dcccccd);
    Write<uint32_t>(b+0x220,0x45000000);
    Write<uint32_t>(b+0x224,0x45000000);
    Write<uint32_t>(b+0x228,0x3dcccccd);
    Write<uint32_t>(b+0x22c,0x2);
    Write<uint32_t>(b+0x230,0x3aa3d70a);
    Write<uint32_t>(b+0x234,0x3ac49ba6);
    Write<uint32_t>(b+0x238,0x42800000);
    Write<uint32_t>(b+0x260,0);
    Write<uint32_t>(b+0x264,0);
    Write<uint32_t>(b+0x268,0);
    Write<uint64_t>(b+0x240,0);
    Write<uint64_t>(b+0x248,0);
    Write<uint64_t>(b+0x250,0);
    Write<uint64_t>(b+0x258,0);
    Write<uint32_t>(b+0x260,0x43400000);
    Write<uint64_t>(b+0x240,Read<uint64_t>(b+0x240)|0x1);
    Write<uint64_t>(b+0x250,Read<uint64_t>(b+0x250)|0x1);
    Write<uint32_t>(b+0x264,0x42d80000);
    Write<uint64_t>(b+0x240,Read<uint64_t>(b+0x240)|0x2);
    Write<uint64_t>(b+0x250,Read<uint64_t>(b+0x250)|0x2);
    Write<uint32_t>(b+0x268,0x42800000);
    Write<uint64_t>(b+0x240,Read<uint64_t>(b+0x240)|0x4);
    Write<uint64_t>(b+0x250,Read<uint64_t>(b+0x250)|0x4);
    Write<uint32_t>(b+0x270,0x100);
    Write<uint64_t>(b+0x274,0x40);
    Write<uint32_t>(b+0x27c,0x7);
    Write<uint32_t>(b+0x280,0x9);
    Write<uint64_t>(b+0x288,0x500000);
    Write<uint32_t>(b+0x290,0x9);
    Write<uint64_t>(b+0x298,0x800000);
    Write<uint32_t>(b+0x2a0,0x0);
    Write<uint32_t>(b+0x2a4,0x0);
    Write<uint32_t>(b+0x2a8,0x3f000000);
    Write<uint32_t>(b+0x2ac,0x3bd4fdf4);
    Write<uint32_t>(b+0x2b0,0x42c80000);
    Write<uint32_t>(b+0x2b4,0x42700000);
    Write<uint32_t>(b+0x2b8,0x41700000);
    Write<uint32_t>(b+0x2bc,0x40400000);
    Write<uint32_t>(b+0x2c0,0x41200000);
    Write<uint16_t>(b+0x2c4,0x1);
    Write<uint32_t>(b+0x2c8,0x3f800000);
}
void Values(RenderSettings& object,bool reset,const RenderSettingsDefaults& defaults,AssetSettingsEnv& env){
    Prefix(object,reset);
    SetString(object.b+0x158,defaults.windowTitle,28,0x072a3e85,Context(object,env),true,env);
    Suffix(object);
}
}
RenderSettings* ConstructRenderSettings(RenderSettings& object){
    for(auto offset:{0x180,0x188,0x190,0x198,0x240,0x248,0x250,0x258,0x158,0x160,0x2d0})
        Write<uint64_t>(object.b+offset,0);
    return &object;
}
void ClearRenderSettings(RenderSettings& object,AssetSettingsEnv& env){
    ClearScalarString(object.b+0x158,Context(object,env),env);
}
void DefaultRenderSettings(RenderSettings& object,const RenderSettingsDefaults& defaults,AssetSettingsEnv& env){
    Values(object,false,defaults,env);
}
bool ResetRenderSettings(RenderSettings& object,const RenderSettingsDefaults& defaults,AssetSettingsEnv& env){
    if(!Read<void*>(object.b+0x2d0))Write(object.b+0x2d0,env.DefaultContext());
    Values(object,true,defaults,env);return true;
}
bool InitializeRenderSettings(RenderSettings& object,void* context,const RenderSettingsDefaults& defaults,AssetSettingsEnv& env){
    ClearRenderSettings(object,env);Write(object.b+0x2d0,context);return ResetRenderSettings(object,defaults,env);
}
}
