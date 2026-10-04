#include "msm2/installed_image.h"
#include <array>
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace msm2::assets {
namespace {
template<class T> T Read(const uint8_t* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
}
void InstalledImage::read(uint64_t offset,void* out,size_t bytes) {
    file_.seekg(std::streamoff(offset));
    if(!file_.read(static_cast<char*>(out),std::streamsize(bytes)))
        throw std::runtime_error("MSM2 installed data: short PE read");
}
InstalledImage::InstalledImage(const std::string& dir):file_(dir+"/Spider-Man2.exe",std::ios::binary) {
    std::array<uint8_t,64> dos;read(0,dos.data(),dos.size());
    const uint32_t nt=Read<uint32_t>(dos.data()+0x3c);
    if(dos[0]!='M'||dos[1]!='Z')throw std::runtime_error("MSM2 installed data: invalid DOS header");
    std::array<uint8_t,56> head;read(nt,head.data(),head.size());
    if(std::memcmp(head.data(),"PE\0\0",4)||Read<uint16_t>(head.data()+24)!=0x20b)
        throw std::runtime_error("MSM2 installed data: invalid PE32+ header");
    imageBase_=Read<uint64_t>(head.data()+48);
    const uint16_t count=Read<uint16_t>(head.data()+6),optional=Read<uint16_t>(head.data()+20);
    headers_.resize(size_t(uint64_t(nt)+24+optional+uint64_t(count)*40));
    read(0,headers_.data(),headers_.size());
    for(uint32_t i=0;i<count;++i) {
        std::array<uint32_t,10> s;read(uint64_t(nt)+24+optional+40*i,s.data(),40);
        sections_.push_back({s[3],s[2],s[4],s[5]});
    }
}
std::vector<uint8_t> InstalledImage::bytes(uint32_t rva,uint32_t count) {
    for(const auto& s:sections_)if(rva>=s.rva && uint64_t(rva)+count<=uint64_t(s.rva)+s.virtualBytes) {
        // PE loader semantics: the declared section tail has no file bytes and
        // is zero-filled. Cold static ClassInfo storage lives in this tail.
        std::vector<uint8_t> data(count);
        const uint32_t offset=rva-s.rva;
        if(offset<s.rawBytes)read(uint64_t(s.offset)+offset,data.data(),std::min(count,s.rawBytes-offset));
        return data;
    }
    throw std::runtime_error("MSM2 installed data: table absent from installed PE sections");
}
uint32_t InstalledImage::rva(uint64_t address) const {
    if(address<imageBase_ || address-imageBase_>UINT32_MAX)
        throw std::runtime_error("MSM2 installed data: address outside PE image");
    return uint32_t(address-imageBase_);
}
}  //namespace msm2::assets
