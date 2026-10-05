#include "msm2_module_image.h"
#include <cerrno>
#include <stdexcept>
#include <system_error>
#include <sys/mman.h>

namespace tse {
uint8_t* Msm2ModuleImage::Map(uint64_t bytes,uint64_t& mapped) {
    const uint64_t reserve=bytes+0x10000;
    void* m=mmap(nullptr,reserve,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);
    if(m==MAP_FAILED)throw std::system_error(errno,std::generic_category(),"MSM2 module image mapping");
    const uintptr_t start=uintptr_t(m),aligned=(start+0xffff)&~uintptr_t(0xffff);
    if(aligned>start)munmap(m,aligned-start);
    const uintptr_t end=start+reserve,used=aligned+((bytes+0xfff)&~uint64_t(0xfff));
    if(end>used)munmap(reinterpret_cast<void*>(used),end-used);
    mapped=used-aligned;
    return reinterpret_cast<uint8_t*>(aligned);
}
Msm2ModuleImage::Msm2ModuleImage(const std::string& gameDir)
    :gameDir_(gameDir),bytes_(msm2::assets::InstalledImage(gameDir).imageBytes()),mapped_(0),base_(Map(bytes_,mapped_)),
     installed_(gameDir,uint64_t(uintptr_t(base_))) {
    installed_.load(base_);
}
uint8_t* Msm2ModuleImage::MapAt(uint64_t base,uint64_t bytes,uint64_t& mapped) {
    mapped=(bytes+0xfff)&~uint64_t(0xfff);
    void* m=mmap(reinterpret_cast<void*>(base),mapped,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE|MAP_FIXED_NOREPLACE,-1,0);
    if(m==MAP_FAILED||m!=reinterpret_cast<void*>(base))throw std::system_error(errno,std::generic_category(),"MSM2 module image mapping at its requested base");
    return static_cast<uint8_t*>(m);
}
Msm2ModuleImage::Msm2ModuleImage(const std::string& gameDir,uint64_t base)
    :gameDir_(gameDir),bytes_(msm2::assets::InstalledImage(gameDir).imageBytes()),mapped_(0),
     base_(base?MapAt(base,bytes_,mapped_):Map(bytes_,mapped_)),installed_(gameDir,uint64_t(uintptr_t(base_))) {
    installed_.load(base_);
}
Msm2ModuleImage::~Msm2ModuleImage() {munmap(base_,mapped_);}
uint8_t* Msm2ModuleImage::at(uint32_t rva,uint32_t count) const {
    if(uint64_t(rva)+count>bytes_)throw std::logic_error("MSM2 module storage outside the image: "+std::to_string(rva));
    return base_+rva;
}
}  // namespace tse
