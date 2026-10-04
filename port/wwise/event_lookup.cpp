#include "msm2/event_lookup.h"
#include "msm2/assets.h"
#include "event_search.h"
#include <cstring>
#include <stdexcept>
#include <utility>

namespace msm2::audio {
namespace {
template<class T> T Get(const uint8_t* p) { T v; std::memcpy(&v,p,sizeof v); return v; }
const uint8_t* SectionEntry(const assets::Dat1& d, uint32_t tag) {
  const int64_t index=FindEventKey(d.base+16,Get<uint16_t>(d.base+12),12,tag);
  return index<0 ? nullptr : d.base+16+index*12;
}
}
bool ReadEventLookup(const assets::Dat1& d, EventLookupView& out) {
  if (Get<uint32_t>(d.base+4) != 0x3ecef00c) return false; //295bad0, no additional header side effects
  const auto section=[&](uint32_t tag) -> std::span<const uint8_t> {
    const auto* row=SectionEntry(d,tag);
    if (!row) return {};
    return {d.base+Get<uint32_t>(row+4),Get<uint32_t>(row+8)};
  };
  const auto ids=section(0x7f9a96aa), banks=section(0x52b343e8), records=section(0x739b21e0);
  if (!ids.data() || !banks.data() || !records.data()) return false;
  out={ids.data(),banks.data(),records.data(),uint32_t(ids.size()/4),uint32_t(banks.size()/12)};
  return true;
}
bool ReadBankEventMetadata(const assets::Dat1& d, BankEventMetadataView& out) {
  if (Get<uint32_t>(d.base+4)!=0x66350fbb) return false;
  const auto* header=SectionEntry(d,0x4765351a);
  const auto* events=SectionEntry(d,0x0e19e37f);
  const auto* resources=SectionEntry(d,0x3e8490a3);
  const auto* extra=SectionEntry(d,0x024a788b);
  if (!header) return false;
  const auto* data=d.base+Get<uint32_t>(header+4);
  out.bankId=Get<uint32_t>(data);out.dataSize=Get<uint32_t>(data+4);out.count38=Get<uint16_t>(data+8);
  out.eventCount=events ? uint16_t(Get<uint32_t>(events+8)/16) : 0;
  out.count3c=extra ? uint16_t(Get<uint32_t>(extra+8)/8) : 0;
  out.runtimeFlags.fill(0);out.kind=data[10];
  out.resources=resources ? reinterpret_cast<const std::byte*>(d.base+Get<uint32_t>(resources+4)) : nullptr;
  out.events=events ? reinterpret_cast<const EventPolicyRow*>(d.base+Get<uint32_t>(events+4)) : nullptr;
  out.extraRecords=extra ? d.base+Get<uint32_t>(extra+4) : nullptr;
  const auto* payload=SectionEntry(d,0x53f25238);
  out.payload=payload ? d.base+Get<uint32_t>(payload+4) : nullptr;
  out.payloadSize=payload ? Get<uint32_t>(payload+8) : 0;
  return true;
}
bool ReadExternalEventPlayPolicy(uint32_t event,EventPlayPolicy& output,ExternalEventPolicyContext& context,
                                 ExternalEventPolicyEnv& env) {
  const auto* lookup=reinterpret_cast<const uint8_t*>(context.lookup);
  if(!lookup||lookup[0]!=4)return false;
  const auto* ids=Get<const uint8_t*>(lookup+0x30);
  const int64_t index=FindEventKey(ids,Get<uint32_t>(lookup+0x48),4,event);
  if(index<0)return false;
  const auto* row=Get<const uint8_t*>(lookup+0x40)+uint64_t(index)*36;
  if(row[0x22]&1) {
    output.kind=2;const float distance=context.maxDistance;output.resource=context.emptyResource;output.maxDistance=distance;
    output.distanceFlags=0;output.sourceType=1;return true;
  }
  const uint64_t asset=Get<uint64_t>(row);
  if(!asset)return false;
  const auto* resolved=env.ResolveBank(asset);
  if(!resolved)return false;
  const auto* bank=reinterpret_cast<const uint8_t*>(uintptr_t(context.banks)+uint64_t(*resolved)*context.bankStride);
  if(!bank)return false;
  const auto* policies=Get<const EventPolicyRow*>(bank+0x50);
  return ReadEventPlayPolicy({policies,size_t(policies?Get<uint16_t>(bank+0x3a):0)},
                             reinterpret_cast<const std::byte*>(Get<const uint8_t*>(bank+0x48)),event,output);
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
