#include "msm2/gpu_resources.h"
#include <cstring>

namespace msm2::gpu {
namespace {
template<class T>T Read(const void* p){T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T>void Write(void* p,T value){std::memcpy(p,&value,sizeof value);}
}
uint32_t BufferBindFlags(const void* description){
    const uint32_t flags=Read<uint32_t>(static_cast<const uint8_t*>(description)+0x34);
    uint32_t out=(~flags)&8;
    if(flags&1)out|=0x20;
    if(flags&2)out|=0x40;
    if(flags&4)out|=0x80;
    if(flags&0x800)out|=0x13;
    else if(flags&0x400)out|=3;
    if(flags&0x1000)out|=4;
    if(flags&0x4000000)out|=0x4000080;
    return out;
}
void* BufferDescription(void* output,const void* description){
    auto* out=static_cast<uint8_t*>(output);const auto* in=static_cast<const uint8_t*>(description);
    const uint32_t bytes=Read<uint32_t>(in+0x10),flags=Read<uint32_t>(in+0x34);
    Write(out,bytes);
    uint32_t access=0;
    //The source rereads bind flags after storing Usage; input/output may alias.
    if((flags&0x180)==0x180){Write<uint32_t>(out+4,0);Write(out+8,BufferBindFlags(in));access=0x10000;}
    else if(flags&0x100){Write<uint32_t>(out+4,2);Write(out+8,BufferBindFlags(in));access=0x10000;}
    else if(flags&0x80){Write<uint32_t>(out+4,3);Write(out+8,BufferBindFlags(in));}
    else if(flags&0x200){Write<uint32_t>(out+4,1);Write(out+8,BufferBindFlags(in));}
    else {Write<uint32_t>(out+4,0);Write(out+8,BufferBindFlags(in));}
    if(!(flags&0x200)){
        access|=(flags&0x80)<<10;
        if(Read<uint32_t>(in+0x30)==1)access|=0x10000;
    }else access=0;
    Write(out+0xc,access);
    uint32_t misc=(flags>>11)&4;
    if(flags&0x4000)misc|=0x80;
    if(flags&0x8000)misc|=1;
    if(flags&0x10000)misc|=0x40;
    if(flags&0x20000)misc|=0x10;
    if(flags&0x40000)misc|=0x20;
    if(flags&0x8000000)misc|=0x8000000;
    //Native captures NumElements before the final MiscFlags store.
    const uint32_t elements=Read<uint32_t>(in+0x1c);
    Write(out+0x10,misc);Write(out+0x14,elements?bytes/elements:0);
    return output;
}
void* BufferResourceDescription(void* output,const void* description){
    auto* out=static_cast<uint8_t*>(output);const auto* in=static_cast<const uint8_t*>(description);
    Write<uint64_t>(out,1);Write<uint64_t>(out+0x10,0);Write<uint64_t>(out+0x18,0);
    Write<uint64_t>(out+0x20,0);Write<uint64_t>(out+0x28,0);Write<uint64_t>(out+0x30,0);Write<uint64_t>(out+8,0);
    if(in[0x10]&0x40)Write<uint64_t>(out+8,Read<uint32_t>(in+0x14));
    const bool constant=in[8]&4;
    uint64_t bytes=Read<uint32_t>(in);
    if(constant)bytes=(bytes+0xff)&~uint64_t(0xff);
    Write(out+0x10,bytes);Write<uint32_t>(out+0x18,1);Write<uint32_t>(out+0x1c,0x10001);
    Write<uint32_t>(out+0x24,1);Write<uint32_t>(out+0x2c,1);
    uint32_t flags=0;
    if(in[8]&0x80){flags=4;Write(out+0x30,flags);}
    if(in[8]&0x40){flags|=2;Write(out+0x30,flags);if(!(in[8]&8)){flags|=8;Write(out+0x30,flags);}}
    return output;
}
void* HeapProperties(void* output,const uint32_t* type){
    const uint32_t actual=Read<uint32_t>(type);auto* out=static_cast<uint8_t*>(output);
    Write(out,actual);Write<uint64_t>(out+4,0);Write<uint32_t>(out+0xc,1);Write<uint32_t>(out+0x10,1);return output;
}
uint32_t BufferHeapType(uint32_t usage){return ((usage&0x20000)|0x10000)>>16;}
} //namespace msm2::gpu
