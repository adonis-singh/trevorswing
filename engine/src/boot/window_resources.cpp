#include "window_resources.h"
#include "tse/gta_image.h"
#include "tse/cache.h"
#include <algorithm>
#include <cstring>
#include <span>

namespace tse::boot {
namespace {
template<class T> T read(std::span<const uint8_t> bytes,size_t offset) {
    if(offset>bytes.size()||sizeof(T)>bytes.size()-offset)fatal("boot: truncated window resource");
    T value;std::memcpy(&value,bytes.data()+offset,sizeof value);return value;
}
// PE resource offsets are relative to the resource-directory base, including nested directories.
uint32_t entry(std::span<const uint8_t> tree,uint32_t directory,uint16_t id,bool nested) {
    const uint32_t count=uint32_t(read<uint16_t>(tree,directory+12))+read<uint16_t>(tree,directory+14);
    for(uint32_t i=0;i<count;++i) {
        const uint32_t at=directory+16+8*i;
        if(read<uint32_t>(tree,at)!=id)continue;
        const uint32_t value=read<uint32_t>(tree,at+4);
        if(bool(value&0x80000000)!=nested)fatal("boot: invalid window resource directory");
        return value&0x7fffffff;
    }
    fatal("boot: installed window resource missing");
}
std::span<const uint8_t> resource(std::span<const uint8_t> tree,uint16_t type,uint16_t id) {
    const uint32_t kind=entry(tree,0,type,true),name=entry(tree,kind,id,true);
    const uint32_t data=entry(tree,name,0x409,false); // Installed32512 and each icon use English-US0409.
    const uint32_t rva=read<uint32_t>(tree,data),size=read<uint32_t>(tree,data+4);
    const uint64_t at=gtaAddr(rva),begin=reinterpret_cast<uint64_t>(tree.data());
    if(at<begin||at-begin>tree.size()||size>tree.size()-(at-begin))fatal("boot: window resource outside .rsrc");
    return {reinterpret_cast<const uint8_t*>(at),size};
}
}
WindowIcon loadWindowIcon(const std::string& gtaDir,uint32_t size) {
    const auto mapped=mapGtaImage(gtaDir);
    const std::span<const uint8_t> header{reinterpret_cast<const uint8_t*>(kGtaImageBase),0x1000};
    const auto pe=read<uint32_t>(header,0x3c);
    if(read<uint16_t>(header,pe+24)!=0x20b)fatal("boot: window resource requires PE32+");
    const uint32_t rva=read<uint32_t>(header,pe+24+112+16),bytes=read<uint32_t>(header,pe+24+112+20);
    const uint64_t base=gtaAddr(rva);
    if(base<mapped.lo||base>mapped.hi||bytes>mapped.hi-base)fatal("boot: invalid window resource range");
    const std::span<const uint8_t> tree{reinterpret_cast<const uint8_t*>(base),bytes};
    const auto group=resource(tree,14,32512);
    if(read<uint16_t>(group,0)||read<uint16_t>(group,2)!=1)fatal("boot: invalid installed group icon");
    uint16_t selected=0;
    for(unsigned i=0;i<read<uint16_t>(group,4);++i) {
        const uint32_t at=6+14*i;
        if(read<uint8_t>(group,at)==size&&read<uint8_t>(group,at+1)==size&&read<uint16_t>(group,at+6)==32)
            selected=read<uint16_t>(group,at+12);
    }
    if(!selected)fatal("boot: unmeasured window icon size");
    const auto dib=resource(tree,3,selected);
    if(read<uint32_t>(dib,0)!=40||read<int32_t>(dib,4)!=int32_t(size)||read<int32_t>(dib,8)!=int32_t(size*2)||
       read<uint16_t>(dib,12)!=1||read<uint16_t>(dib,14)!=32||read<uint32_t>(dib,16))
        fatal("boot: unmeasured installed icon encoding");
    WindowIcon result{size,size,std::vector<uint8_t>(size_t(size)*size*4)};
    for(uint32_t y=0;y<size;++y)for(uint32_t x=0;x<size;++x) {
        const size_t src=40+4*(size_t(size-1-y)*size+x),dst=4*(size_t(y)*size+x);
        result.rgba[dst]=read<uint8_t>(dib,src+2);
        result.rgba[dst+1]=read<uint8_t>(dib,src+1);
        result.rgba[dst+2]=read<uint8_t>(dib,src);
        result.rgba[dst+3]=read<uint8_t>(dib,src+3);
    }
    return result;
}
}
