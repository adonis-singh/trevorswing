#pragma once
#include <cstdint>
#include <fstream>
#include <string>
#include <span>
#include <vector>

namespace msm2::assets {
//Read-only requested ranges from the user's installed PE sections; no executable mapping or game code execution.
class InstalledImage {
public:
    explicit InstalledImage(const std::string& gameDir);
    std::vector<uint8_t> bytes(uint32_t rva,uint32_t count);
    std::span<const uint8_t> headers() const {return headers_;} //Actual DOS/NT/section headers, distinct from section RVAs.
    uint64_t imageBase() const {return imageBase_;}
    uint32_t rva(uint64_t address) const;
private:
    void read(uint64_t offset,void* out,size_t bytes);
    std::ifstream file_;
    struct Section {uint32_t rva,virtualBytes,rawBytes,offset;};
    std::vector<Section> sections_;
    std::vector<uint8_t> headers_;
    uint64_t imageBase_=0;
};
}  //namespace msm2::assets
