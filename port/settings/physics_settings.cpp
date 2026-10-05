// Physics settings (type 9ffeff0, object c143be0): constructor 2fea4e0 and DDL Reset 2fea5e0 -> 2feae10.
#include "msm2/settings.h"
#include <cstring>

namespace msm2::settings {
namespace {
template<class T>void Write(uint8_t* p,T v){std::memcpy(p,&v,sizeof v);}
}
PhysicsSettings* ConstructPhysicsSettings(PhysicsSettings& object){std::memset(object.b,0,0xbc);return &object;}
bool ResetPhysicsSettings(PhysicsSettings& object){
    auto* b=object.b;
    Write<uint32_t>(b,0x1010101);Write<uint16_t>(b+4,0x101);Write<uint32_t>(b+8,0x3e8);b[0xc]=1;
    constexpr uint32_t words[]{0x1000,0x1000,0x100,0x200,0x80,0x200,0x1000,0x5000,0x5000,0x5000,0x800,0x4ce,0x500000,
        0x800040,0x1400100,0x2a00220,0x3400320,0x46003c0,0x8400560,0x15000c00,0x40002680,0x1d00000,0x1d00000};
    for(size_t i=0;i<std::size(words);++i)Write<uint32_t>(b+0x10+4*i,words[i]);
    Write<uint32_t>(b+0x6c,0x45800000);Write<uint32_t>(b+0x70,0x45800000);Write<uint32_t>(b+0x74,0x45800000);
    Write<uint32_t>(b+0x78,0x411ccccd);Write<uint32_t>(b+0x7c,0x3f800000);Write<uint32_t>(b+0x80,0x41f00000);
    Write<uint32_t>(b+0x84,0x1010001);Write<uint32_t>(b+0x88,2);Write<uint16_t>(b+0x8c,0xafc9);
    Write<uint32_t>(b+0x90,0x3e800000);Write<uint32_t>(b+0x94,0x3e800000);Write<uint32_t>(b+0x98,0);
    Write<uint32_t>(b+0x9c,0x80);Write<uint32_t>(b+0xa0,0x80);Write<uint32_t>(b+0xa4,0x1000001);b[0xa8]=1;
    Write<uint32_t>(b+0xac,0);Write<uint32_t>(b+0xb0,0x200);Write<uint32_t>(b+0xb4,0x20);b[0xb8]=1;
    return true;
}
}  // namespace msm2::settings
