// Writes one MSM2 asset from the player's install to a file, as msm2::assets::Archives::Extract returns it (toc header
// + body; LZ4 and GDeflate blocks decoded): span 0 is the asset, span 1 a texture's HD mips.
//   tse_msm2_extract <msm2 dir> <asset path> <span> <out file>
#include <cstdio>
#include <stdexcept>
#include <string>

#include "msm2/assets.h"

int main(int argc, char** argv) {
    if (argc != 5) {
        std::fprintf(stderr, "usage: tse_msm2_extract <msm2 dir> <asset path> <span> <out file>\n");
        return 2;
    }
    const msm2::assets::Archives archives(argv[1]);
    const auto bytes = archives.Extract(argv[2], uint32_t(std::stoul(argv[3])));
    FILE* f = std::fopen(argv[4], "wb");
    if (!f || std::fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size() || std::fclose(f) != 0)
        throw std::runtime_error(std::string("cannot write ") + argv[4]);
    return 0;
}
