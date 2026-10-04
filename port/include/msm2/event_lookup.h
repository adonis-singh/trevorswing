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

// Native SoundBank metadata30..6f, initialized by2d32ff0; unused bytes retain caller state.
struct BankEventMetadataView {
  uint32_t bankId, dataSize;
  uint16_t count38, eventCount, count3c;
  std::array<uint8_t,4> runtimeFlags;
  uint8_t kind;
  std::array<uint8_t,5> reserved;
  const std::byte* resources;
  const EventPolicyRow* events;
  const uint8_t* extraRecords;
  const uint8_t* payload;
  uint32_t payloadSize, tail;
};
static_assert(sizeof(BankEventMetadataView) == 64);
// DAT1type66350fbb, required4765351a header; missing optional sections produce native null/count0.
bool ReadBankEventMetadata(const assets::Dat1&, BankEventMetadataView&);

struct ExternalEventPolicyContext {
  const std::byte*& lookup; //actual9f740e8, ready byte0==4
  const float& maxDistance; //actual9f6aad0
  const std::byte* emptyResource; //actual initialized empty resource name52fa863,borrowed lifetime
  const std::byte*& banks;const uint64_t& bankStride; //actual9f6ae00/08, reread after Resolve
};
struct ExternalEventPolicyEnv {
  virtual const uint32_t* ResolveBank(uint64_t asset) = 0; //3093c20(actual9f6adc8), actual retained asset index
};
//Complete2d2bc80: special external rows preserve unwritten flags/padding; other rows use checked bank policy.
bool ReadExternalEventPlayPolicy(uint32_t event,EventPlayPolicy&,ExternalEventPolicyContext&,ExternalEventPolicyEnv&);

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
