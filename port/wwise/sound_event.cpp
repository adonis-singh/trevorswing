#include "msm2/sound_event.h"
#include <stdexcept>

namespace msm2::audio {
bool ReadEventPlayPolicy(std::span<const EventPolicyRow> rows, const std::byte* resources,
                         uint32_t event, EventPlayPolicy& out) {
  if (rows.size() > 0xffff) throw std::invalid_argument("native sound policy row count exceeds uint16");
  //308def0 checks the middle equality before choosing either half; duplicate IDs retain that selection.
  size_t first = 0, count = rows.size();
  while (count) {
    const size_t middle = count / 2;
    const auto& row = rows[first + middle];
    if (row.event > event) { count = middle; continue; }
    if (row.event < event) { first += middle + 1; count = (count - 1) / 2; continue; }
    out.resource = resources && row.resourceOffset ? resources + uint32_t(row.resourceOffset) * 4 : nullptr;
    out.flags = row.flags;
    if (!(row.flags & 0x80)) return false;
    out.kind = row.flags & 0x200 ? 2 : 1 | ((row.flags >> 9) & 2);
    out.sourceType = (row.flags >> 11) & 1;
    out.distanceFlags = ((row.flags >> 14) & 1) | ((row.flags >> 12) & 2);
    out.maxDistance = 0 < row.maxDistance ? row.maxDistance : 1e30f;
    return true;
  }
  return false;
}

SourceEventResult DispatchSourceEvent(SourceEventContext& context, const SourceSoundEvent& event,
                                      uint64_t callback, uint64_t user, uint8_t postFlag, SourceEventEnv& env) {
  SourceEventResult result;
  if (event.kind != SourceEventKind::Sound && event.kind != SourceEventKind::Dialog) return result;
  auto& locators = context.locators;
  if (locators.entries.size() < 16 || locators.count > 16)
    throw std::invalid_argument("invalid source event locator storage");
  const bool npc = event.useNpcVersion && !env.IsHero(env.ActorId());
  uint32_t id = event.id;
  const SourceEventMetadata* row = context.metadataReady ? env.FindEventMetadata(id) : nullptr;
  bool special = false;
  if (npc) {
    if (!row) env.NpcUnavailable(id,event.initiator,true);
    else if (row->npcIndex == -1) env.NpcUnavailable(id,event.initiator,false);
    else {
      const auto mapped = env.NpcVersion(row->npcIndex);
      id = mapped.id;
      row = mapped.metadata;
    }
  }
  const SourceEventAsset* asset = nullptr;
  if (row) {
    special = row->flags & 1;
    if (!special && row->asset) asset = env.ResolveEventAsset(row->asset);
  }
  uint32_t source = 0x8001;
  for (const auto& entry : locators.entries.first(locators.count))
    if (entry.locator == event.locator) source = entry.source; //native event scan uses last match
  bool acquired = false;
  if (!source || (source & 0x7fff) == 0x7fff || (source & 0x8000)) {
    source = env.AcquireEventSource(event.locator,event.locatorName);
    acquired = true;
  }
  uint8_t flag = 0;
  if (event.action >= 1 && event.action <= 3) {
    result.status = uint32_t(env.ControlEvent(event.action,source,id,flag,event.initiator,0,0xffff)) ^ 1;
    return result;
  }
  if (event.action != 0 || id == 0) return result;
  EventPlayPolicy policy{};
  if (asset && ReadEventPlayPolicy(asset->rows,asset->resources,id,policy)) {
    special = policy.sourceType; //native replaces the metadata flag even for kind2/3
    if (policy.kind == 1 && !(policy.distanceFlags & 2)) {
      bool inRange = false;
      if (const auto* position = env.SourcePosition(source)) {
        const float dx = (*position)[0] - context.listenerPosition[0];
        const float dy = (*position)[1] - context.listenerPosition[1];
        const float dz = (*position)[2] - context.listenerPosition[2];
        const float distance2 = (dy * dy + dx * dx) + dz * dz;
        inRange = policy.maxDistance * policy.maxDistance >= distance2;
      }
      if (!inRange) {
        if (acquired) {
          for (uint32_t i = 0; i < locators.count; ++i) {
            if (locators.entries[i].locator != event.locator) continue;
            env.ClearSourceSwitches(locators.entries[i].source);
            env.DestroySource(locators.entries[i].source);
            --locators.count;
            locators.entries[i] = locators.entries[locators.count];
            if (!locators.count) context.firstActiveFrame = -1;
            break;
          }
        }
        return result;
      }
    }
  }
  const uint64_t metadata = special ? 0x1274b991 : asset ? asset->identity : 0;
  const uint32_t flags = ((uint32_t(context.flags) & 0x20) << 6) | (uint32_t(postFlag) << 5);
  return env.PostEvent(source,metadata,id,flag,event.initiator,callback,user,0xffff,flags);
}
}  // namespace msm2::audio
