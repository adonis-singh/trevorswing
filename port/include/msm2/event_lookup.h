// Native compiled Events.wwiselookup loader2d53f90 and ID lookup2d54400, retained from the user's install.
#pragma once
#include "msm2/sound_event.h"
#include <vector>
namespace msm2::assets { class Archives; struct Dat1; }
namespace msm2::audio {
struct EventLookupView {
  const uint8_t* ids = nullptr;
  const uint8_t* banks = nullptr;
  const uint8_t* records = nullptr;
  uint32_t eventCount = 0, bankCount = 0;
};
static_assert(sizeof(EventLookupView) == 32);
// Native type3ecef00c, IDs7f9a96aa, bank rows52b343e8 (12 bytes), event records739b21e0 (36 bytes).
// Wrong type or missing section preserves all existing view fields. Views borrow the DAT1 storage.
bool ReadEventLookup(const assets::Dat1&, EventLookupView&);

class EventLookup {
 public:
  explicit EventLookup(const assets::Archives&);
  explicit EventLookup(std::vector<uint8_t> asset);
  EventLookup(const EventLookup&) = delete;
  EventLookup& operator=(const EventLookup&) = delete;
  EventLookup(EventLookup&&) = default;
  EventLookup& operator=(EventLookup&&) = default;
  const SourceEventMetadata* Find(uint32_t event) const;
  SourceNpcEvent NpcVersion(int32_t index) const;
  const EventLookupView& view() const { return view_; }
 private:
  std::vector<uint8_t> asset_;
  EventLookupView view_;
  std::vector<SourceEventMetadata> metadata_;
};
}  // namespace msm2::audio
