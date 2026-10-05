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
    std::array<uint8_t,0x108> head;read(nt,head.data(),head.size());
    if(std::memcmp(head.data(),"PE\0\0",4)||Read<uint16_t>(head.data()+24)!=0x20b)
        throw std::runtime_error("MSM2 installed data: invalid PE32+ header");
    preferredBase_=imageBase_=Read<uint64_t>(head.data()+48);
    imageBytes_=Read<uint32_t>(head.data()+24+56);
    const uint16_t count=Read<uint16_t>(head.data()+6),optional=Read<uint16_t>(head.data()+20);
    headers_.resize(size_t(uint64_t(nt)+24+optional+uint64_t(count)*40));
    read(0,headers_.data(),headers_.size());
    for(uint32_t i=0;i<count;++i) {
        std::array<uint32_t,10> s;read(uint64_t(nt)+24+optional+40*i,s.data(),40);
        sections_.push_back({s[3],s[2],s[4],s[5]});
    }
}
InstalledImage::InstalledImage(const std::string& dir,uint64_t base):InstalledImage(dir) {
    if(base==preferredBase_)return;
    // Base relocation directory (data directory 5): blocks {page rva, block bytes, u16 entries type<<12|offset}.
    const auto* optional=headers_.data()+Read<uint32_t>(headers_.data()+0x3c)+24;
    const uint32_t directory=Read<uint32_t>(optional+112+5*8),directoryBytes=Read<uint32_t>(optional+112+5*8+4);
    std::vector<uint8_t> table(directoryBytes);
    raw(directory,table.data(),directoryBytes);
    for(uint32_t at=0;at+8<=directoryBytes;) {
        const uint32_t page=Read<uint32_t>(table.data()+at),block=Read<uint32_t>(table.data()+at+4);
        if(block<8||at+block>directoryBytes)throw std::runtime_error("MSM2 installed data: malformed base relocation block");
        for(uint32_t e=at+8;e+2<=at+block;e+=2) {
            const uint16_t entry=Read<uint16_t>(table.data()+e);
            if((entry>>12)==10)relocations_.push_back(page+(entry&0xfff));
            else if(entry>>12)throw std::runtime_error("MSM2 installed data: base relocation type other than DIR64");
        }
        at+=block;
    }
    std::sort(relocations_.begin(),relocations_.end());
    imageBase_=base;
}
void InstalledImage::raw(uint32_t rva,uint8_t* data,uint32_t count) {
    for(const auto& s:sections_)if(rva>=s.rva && uint64_t(rva)+count<=uint64_t(s.rva)+s.virtualBytes) {
        // PE loader semantics: the declared section tail has no file bytes and
        // is zero-filled. Cold static ClassInfo storage lives in this tail.
        std::memset(data,0,count);
        const uint32_t offset=rva-s.rva;
        if(offset<s.rawBytes)read(uint64_t(s.offset)+offset,data,std::min(count,s.rawBytes-offset));
        return;
    }
    throw std::runtime_error("MSM2 installed data: table absent from installed PE sections");
}
std::vector<uint8_t> InstalledImage::bytes(uint32_t rva,uint32_t count) {
    std::vector<uint8_t> data(count);
    raw(rva,data.data(),count);
    if(relocations_.empty())return data;
    const uint64_t delta=imageBase_-preferredBase_;
    const uint32_t first=rva<7?0:rva-7;
    for(auto it=std::lower_bound(relocations_.begin(),relocations_.end(),first);
        it!=relocations_.end()&&*it<uint64_t(rva)+count;++it) {
        uint8_t slot[8];raw(*it,slot,8);
        const uint64_t value=Read<uint64_t>(slot)+delta;std::memcpy(slot,&value,8);
        for(uint32_t k=0;k<8;++k) {
            const uint64_t at=uint64_t(*it)+k;
            if(at>=rva&&at<uint64_t(rva)+count)data[size_t(at-rva)]=slot[k];
        }
    }
    return data;
}
void InstalledImage::load(uint8_t* image) {
    std::memset(image,0,imageBytes_);
    std::memcpy(image,headers_.data(),headers_.size());
    for(const auto& s:sections_)raw(s.rva,image+s.rva,s.virtualBytes);
    const uint64_t delta=imageBase_-preferredBase_;
    for(uint32_t at:relocations_) {
        uint64_t value;std::memcpy(&value,image+at,8);value+=delta;std::memcpy(image+at,&value,8);
    }
}
uint32_t InstalledImage::rva(uint64_t address) const {
    if(address<imageBase_ || address-imageBase_>UINT32_MAX)
        throw std::runtime_error("MSM2 installed data: address outside PE image");
    return uint32_t(address-imageBase_);
}
}  //namespace msm2::assets
