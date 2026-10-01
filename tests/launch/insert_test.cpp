// Differential test of the ranked candidate insert 0x10becc0. Each recorded call is replayed from the
// record array, count and candidate at entry; the array, count and return value are compared. In entries
// from the insertion point on, the bytes the original leaves as stack contents (InsertRanked) are skipped.
#include <cstdio>
#include <cstring>

#include "msm2/launch_gather.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::launch;

namespace {

bool unspecified(size_t o) {
  return (o >= 0x59 && o < 0x80) || (o >= 0x99 && o < 0x9c) || (o >= 0xb9 && o < 0xbc) || o >= 0x12a;
}

bool records_array(const ts::HookDef& h) {
  for (auto& d : h.dumps)
    if (d.label == "recs") return true;
  return false;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"launch_insert " + dir};
    int nCalls = 0, nMoved = 0, nAppend = 0;
    for (const char* name : {"pb_insert", "pb_rank"}) {
      auto* h = rec.hook_by_name(name);
      if (!h || !records_array(*h)) continue;
      for (auto& c : rec.calls(name)) {
        uint64_t f = c.frame;
        PerchRecord recs[10];
        auto pre = c.pre_dump("recs");
        std::memcpy(recs, pre.data(), sizeof recs);
        uint32_t count = ts::at<uint32_t>(c.pre_dump("cnt"), 0), count0 = count;
        PerchRecord cand;
        std::memcpy(&cand, c.pre_dump("cand").data(), sizeof cand);
        uint32_t at = 0;
        while (at < count && !(cand.Score > recs[at].Score)) at++;
        bool r = InsertRanked(recs, count, cand, 10);
        chk.eq_u32(r, c.post_regs().rax & 0xff, "return", f);
        chk.eq_u32(count, ts::at<uint32_t>(c.post_dump("cnt"), 0), "count", f);
        auto want = c.post_dump("recs");
        auto got = (const uint8_t*)recs;
        for (size_t k = 0; k < 10; k++)
          for (size_t o = 0; o < sizeof(PerchRecord); o++) {
            if (k >= at && unspecified(o)) continue;
            size_t i = k * sizeof(PerchRecord) + o;
            char what[48];
            std::snprintf(what, sizeof what, "record %zu +0x%zx", k, o);
            chk.eq_u32(got[i], want[i], what, f);
          }
        nCalls++, nMoved += at < count0, nAppend += count > count0;
      }
    }
    std::printf("%s: %d insert calls, %d moved entries, %d appended\n", dir.c_str(), nCalls, nMoved, nAppend);
    if (!nCalls) continue;
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_insert: no insert calls in the test set\n");
    return 1;
  }
  return rc;
}
