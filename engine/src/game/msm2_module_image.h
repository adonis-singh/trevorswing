// Spider-Man2.exe's address range in this process, as the Windows loader lays the module out: SizeOfImage bytes at a
// 64 KiB-aligned base the kernel picks, headers, every section (zero tails) and every DIR64 base relocation applied
// for that base. Not executable: code and constants are identities and data; translated code (msm2/lifted.h) and the
// ports address their statics here.
#pragma once
#include <cstdint>
#include <string>
#include "msm2/installed_image.h"

namespace tse {
class Msm2ModuleImage {
public:
    explicit Msm2ModuleImage(const std::string& gameDir);
    // At a requested base (fails when that range is taken), e.g. the preferred 0x140000000 in oracles that also run
    // the exe's own code at it; 0: a base the kernel picks.
    Msm2ModuleImage(const std::string& gameDir,uint64_t base);
    ~Msm2ModuleImage();
    Msm2ModuleImage(const Msm2ModuleImage&)=delete;
    Msm2ModuleImage& operator=(const Msm2ModuleImage&)=delete;
    uint8_t* base() const {return base_;}
    const std::string& gameDir() const {return gameDir_;}  // the install (Spider-Man2.exe and its DLLs)
    uint64_t bytes() const {return bytes_;}
    uint8_t* at(uint32_t rva,uint32_t count) const;  // the module's storage at rva (fails outside the image)
    msm2::assets::InstalledImage& installed() {return installed_;}  // installed values relocated to base()
private:
    static uint8_t* Map(uint64_t bytes,uint64_t& mapped);
    static uint8_t* MapAt(uint64_t base,uint64_t bytes,uint64_t& mapped);
    std::string gameDir_;
    uint64_t bytes_,mapped_;
    uint8_t* base_;
    msm2::assets::InstalledImage installed_;
};
}  // namespace tse
