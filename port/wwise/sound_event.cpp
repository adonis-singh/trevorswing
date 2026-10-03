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
}  // namespace msm2::audio
