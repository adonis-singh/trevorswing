#include "msm2/event_lookup.h"
#include "msm2/assets.h"
#include "event_search.h"
#include <cstring>
#include <stdexcept>
#include <utility>

namespace msm2::audio {
namespace {
template<class T> T Get(const uint8_t* p) { T v; std::memcpy(&v,p,sizeof v); return v; }
}
bool ReadEventLookup(const assets::Dat1& d, EventLookupView& out) {
  if (Get<uint32_t>(d.base+4) != 0x3ecef00c) return false; //295bad0, no additional header side effects
  const auto section=[&](uint32_t tag) -> std::span<const uint8_t> {
    const int64_t index=FindEventKey(d.base+16,Get<uint16_t>(d.base+12),12,tag);
    if (index<0) return {};
    const auto* row=d.base+16+index*12;
    return {d.base+Get<uint32_t>(row+4),Get<uint32_t>(row+8)};
  };
  const auto ids=section(0x7f9a96aa), banks=section(0x52b343e8), records=section(0x739b21e0);
  if (!ids.data() || !banks.data() || !records.data()) return false;
  out={ids.data(),banks.data(),records.data(),uint32_t(ids.size()/4),uint32_t(banks.size()/12)};
  return true;
}
EventLookup::EventLookup(const assets::Archives& archives)
    : EventLookup(archives.Extract("sound/banks/Events.wwiselookup")) {}
EventLookup::EventLookup(std::vector<uint8_t> asset) : asset_(std::move(asset)) {
  const assets::Dat1 d(asset_);
  if (!ReadEventLookup(d,view_)) throw std::invalid_argument("invalid native Wwise event lookup");
  if (d.Find(0x739b21e0).size() < uint64_t(view_.eventCount)*36)
    throw std::invalid_argument("truncated native Wwise event lookup records");
  metadata_.reserve(view_.eventCount);
  for (uint32_t i=0;i<view_.eventCount;++i) {
    const uint8_t* p=view_.records+uint64_t(i)*36;
    metadata_.push_back({Get<uint64_t>(p),Get<int32_t>(p+0x1c),p[0x22]});
  }
}
const SourceEventMetadata* EventLookup::Find(uint32_t event) const {
  const int64_t index=FindEventKey(view_.ids,view_.eventCount,4,event);
  return index<0 ? nullptr : &metadata_[index];
}
SourceNpcEvent EventLookup::NpcVersion(int32_t index) const {
  if (index<0 || uint32_t(index)>=view_.eventCount) throw std::out_of_range("native NPC event index");
  return {Get<uint32_t>(view_.ids+uint64_t(uint32_t(index))*4),&metadata_[index]};
}
}  // namespace msm2::audio
