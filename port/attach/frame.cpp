#include <cstring>

#include "internal.h"

namespace msm2::attach {
using namespace detail;

namespace {

// The constructor writes 0xffff into the nine u32 slots at the start of the selected and queued records.
void reset_handles(QueueRecord& q) {
  const uint32_t none = kNoLineTest;
  for (int i = 0; i < 9; i++) std::memcpy(reinterpret_cast<uint8_t*>(&q) + 4 * i, &none, 4);
}

}  // namespace

void detail::hunt_job(Hunter& h, const VolumeDatabase& db, LineTestService& lines) {
  const SwingVolume* found[0x600];
  gather_volumes(h, found, h.disabled ? 0 : query_volumes(h, db, found));
  generate_candidates(h);
  issue_line_tests(h, lines);
}

// Constructor 0xf40a30 (reached through 0xf430a0) on zero-filled component memory.
void init_hunter(Hunter& h) {
  std::memset(&h, 0, sizeof h);
  reset_handles(h.selected);
  for (QueueRecord& q : h.queue) reset_handles(q);
}

// BatchSelect 0xf40890, BatchPre 0xf40900, then the HeroOrderedAsync job 0xf44c60.
void hunter_frame(Hunter& h, float dt, InputHost& host, const VolumeDatabase& db, LineTestService& lines) {
  if (h.pending) select_best(h, lines);
  std::memset(h.log, 0, sizeof h.log);
  h.logCount = 0;
  update_input_state(h, dt, host);
  slope_bounds(h);
  hunt_job(h, db, lines);
}

}  // namespace msm2::attach
