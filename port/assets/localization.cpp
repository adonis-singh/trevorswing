#include "msm2/localization.h"

#include <cstring>
#include <stdexcept>
#include <vector>

namespace msm2 {

namespace {

uint32_t U32(std::span<const uint8_t> s, size_t i) {
  uint32_t v;
  std::memcpy(&v, s.data() + 4 * i, 4);
  return v;
}

}  // namespace

Localization::Localization(const assets::Archives& a) {
  const std::vector<uint8_t> asset = a.Extract("localization/localization_all.localization", 0);
  const assets::Dat1 d(asset);
  const uint32_t n = U32(d.Section(0xD540A903), 0);
  const auto keyAt = d.Section(0xA4EA55B2), textAt = d.Section(0xF80DEEB4);
  const auto keys = d.Section(0x4D73CEBD), texts = d.Section(0x70A382B8);
  if (keyAt.size() != 4 * size_t(n) || textAt.size() != 4 * size_t(n)) throw std::runtime_error("localization: offset tables");
  text_.reserve(n);
  for (uint32_t i = 0; i < n; ++i)
    text_.emplace(reinterpret_cast<const char*>(keys.data() + U32(keyAt, i)),
                  reinterpret_cast<const char*>(texts.data() + U32(textAt, i)));
}

const std::string& Localization::Text(std::string_view key) const {
  const auto it = text_.find(std::string(key));
  if (it == text_.end()) throw std::runtime_error("localization: no key " + std::string(key));
  return it->second;
}

}  // namespace msm2
