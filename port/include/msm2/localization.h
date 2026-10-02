// MSM2's text table, read from the player's install: localization/localization_all.localization, one toc span per
// language, the first English (data/msm2/loc/loc_en.bin). DAT1 sections, u32 each: 0xD540A903 entry count,
// 0xA4EA55B2 key offsets into the key strings 0x4D73CEBD, 0xF80DEEB4 text offsets into the UTF-8 texts 0x70A382B8.
#pragma once
#include <string>
#include <string_view>
#include <unordered_map>

#include "msm2/assets.h"

namespace msm2 {

class Localization {
 public:
  explicit Localization(const assets::Archives& a);
  // The English text of a key (a config's DisplayName); fails on a key not in the table.
  const std::string& Text(std::string_view key) const;

 private:
  std::unordered_map<std::string, std::string> text_;
};

}  // namespace msm2
