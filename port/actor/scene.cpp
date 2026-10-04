#include "msm2/actor.h"
#include "msm2/ledge.h"
#include <cstring>

namespace msm2::actor {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
}
void CopyScene(void* destination,const void* source,uint32_t bytes) {
    //Installed UCRT memcpy supports overlap; original2cf4380 then clears only this ownership bit.
    std::memmove(destination,source,bytes);
    auto* scene=static_cast<uint8_t*>(destination);
    Write(scene+0x7c,Read<uint32_t>(scene+0x7c)&0x7fffffff);
}
void PlaceScene(void* destination,const Mat4& transform) {
    auto* scene=static_cast<uint8_t*>(destination);
    const auto* source=reinterpret_cast<const float*>(&transform);
    auto* target=reinterpret_cast<float*>(scene);
    //28a8cf0: each native32-byte load precedes its store; the second load follows the first store.
    for(unsigned row=0;row<4;row+=2) {
        const auto first=tse::simd::loadu_ps(source+row*4);
        const auto second=tse::simd::loadu_ps(source+(row+1)*4);
        tse::simd::storeu_ps(target+row*4,first);
        tse::simd::storeu_ps(target+(row+1)*4,second);
    }
    std::memset(scene+0x40,0,0x1c);
    const uint8_t flags=ledge::MatrixClass(transform,reinterpret_cast<Vec3*>(scene+0x70));
    Write(scene+0x5c,(Read<uint32_t>(scene+0x5c)&0xffffffe0)|flags);
}
void SetCreationTransform(Creation& creation,const Mat4& transform,SceneServices& services) {
    void* scene=Read<void*>(creation.b+8);
    if(scene)PlaceScene(scene,transform);
    else {
        const auto* record=Read<const uint8_t*>(creation.b);
        if(record)if(const auto* source=Read<const uint8_t*>(record+0x40)) {
            const uint32_t bytes=Read<uint32_t>(source+0x7c)&0x7fffffff;
            void* allocated=services.AllocateScene(bytes,"Actor Prius Scene Object",0);
            Write(creation.b+8,allocated);
            if(allocated) {
                CopyScene(allocated,source,bytes);
                PlaceScene(Read<void*>(creation.b+8),transform);
            }
        }
    }
    if(auto* current=Read<uint8_t*>(creation.b+8);current && current[0x5f]==2)
        Write(current+0x88,Read<uint32_t>(current+0x88)&0xffffffdf);
}
}  //namespace msm2::actor
