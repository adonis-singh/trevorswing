// MSM2's cloth reflection post-load callbacks on all 21 suit tagfiles: compare the whole object and guards with
// the executable, including arbitrary ignored-field bytes, and check the inherited callback chain.
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>
#include <vector>

#include "msm2/assets.h"
#include "msm2/havok_tagfile.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))

int main() {
  auto& o = ts::Oracle::get();
  ts::Checker k{"cloth_finish_load_oracle"};
  const msm2::assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  std::set<uint64_t> reached;
  uint64_t cases = 0;
  std::ifstream suits(std::string(TS_SOURCE_DIR) + "/re/cloth/suits.txt");
  for (std::string suit; std::getline(suits, suit);) {
    const auto asset = archives.Extract(suit);
    msm2::havok::Tagfile tag(msm2::assets::Dat1(asset).Section(0xEFD92E68));
    tag.finishLoaded([&](std::string_view name, void* object) {
      const uint64_t rva = msm2::havok::ClothFinishRva(name);
      if (!rva) return;
      reached.insert(rva);
      const auto it = std::find_if(tag.types().begin(), tag.types().end(),
                                   [&](const auto& t) { return t.name == name; });
      if (it == tag.types().end()) std::abort();
      std::vector<uint8_t> a(it->size + 32), b;
      for (uint32_t variant = 0; variant < 4; variant++) {
        std::fill(a.begin(), a.end(), uint8_t(variant * 85));
        if (!variant) std::memcpy(a.data() + 16, object, it->size);
        b = a;
        o.fn<void(MSABI*)(void*)>(rva)(a.data() + 16);
        msm2::havok::ClothFinishLoaded(name, b.data() + 16);
        k.eq_bytes(b, a, std::string(name).c_str(), ++cases);
      }
      // Mutate the real object too, so the following derived callback sees the original's base result.
      o.fn<void(MSABI*)(void*)>(rva)(object);
    });
  }
  k.eq_u32(uint32_t(reached.size()), 23, "all cloth post-load callbacks reached", cases);
  return k.report();
}
