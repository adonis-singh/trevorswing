#pragma once
#include <cstdint>
#include <fstream>
#include <string>
#include <span>
#include <vector>

namespace msm2::assets {
// Read-only requested ranges from the user's installed PE sections; no executable mapping or game code execution.
// Values are those the Windows loader leaves at `base`: the file's bytes with every DIR64 base relocation applied for
// base - ImageBase. The one-argument form loads at the preferred ImageBase (no relocation), as the exe oracles map it.
class InstalledImage {
public:
    explicit InstalledImage(const std::string& gameDir);
    InstalledImage(const std::string& gameDir,uint64_t base);
    std::vector<uint8_t> bytes(uint32_t rva,uint32_t count);
    std::span<const uint8_t> headers() const {return headers_;} //Actual DOS/NT/section headers, distinct from section RVAs.
    uint64_t imageBase() const {return imageBase_;}
    uint64_t preferredBase() const {return preferredBase_;}
    uint32_t imageBytes() const {return imageBytes_;}  // SizeOfImage
    uint32_t rva(uint64_t address) const;
    // The whole image as the loader lays it out at imageBase(): headers, every section (zero tails), relocated.
    // `image` holds imageBytes().
    void load(uint8_t* image);
private:
    void read(uint64_t offset,void* out,size_t bytes);
    void raw(uint32_t rva,uint8_t* out,uint32_t count);
    std::ifstream file_;
    struct Section {uint32_t rva,virtualBytes,rawBytes,offset;};
    std::vector<Section> sections_;
    std::vector<uint8_t> headers_;
    std::vector<uint32_t> relocations_;  // DIR64 entries, ascending (only when relocated)
    uint64_t imageBase_=0,preferredBase_=0;
    uint32_t imageBytes_=0;
};
}  //namespace msm2::assets
