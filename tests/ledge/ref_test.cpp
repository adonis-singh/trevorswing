// Differential test of the LedgeRef refresh 0xfa9d80: the whole 0x44-byte entry after the call, from the entry
// and candidate curve at entry and the joint offset 0xf9bf20 left at rsp+0x20 (lp_refoff: same thread, same
// entry, qpc between the call's entry and exit).
#include <algorithm>
#include <cstdio>
#include <map>
#include <vector>

#include "common.h"

using namespace ledgetest;

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker ck{"ledge_ref"};
  uint64_t refs = 0, changed = 0, flipped = 0, offset = 0, skipped = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    const auto rec = ts::Recording::load(dir, {"lp_ref", "lp_refoff"});
    const auto refc = rec.calls("lp_ref"), offc = rec.calls("lp_refoff");
    std::map<uint32_t, std::vector<const ts::Call*>> by_tid;
    for (auto& o : offc) by_tid[o.pre->tid].push_back(&o);
    for (auto& [tid, v] : by_tid)
      std::sort(v.begin(), v.end(), [](const ts::Call* a, const ts::Call* b) { return a->pre->qpc < b->pre->qpc; });
    for (auto& c : refc) {
      const uint64_t ea = c.pre_regs().rcx;
      const auto& v = by_tid[c.pre->tid];
      const ts::Call* off = nullptr;
      auto it = std::lower_bound(v.begin(), v.end(), c.pre->qpc,
                                 [](const ts::Call* a, uint64_t q) { return a->pre->qpc < q; });
      for (; it != v.end() && (*it)->pre->qpc <= c.post->qpc; ++it)
        if (addr(**it, "e") == ea) off = *it;
      if (!off) {
        std::fprintf(stderr, "lp_ref frame %u: no lp_refoff inside the call\n", c.frame);
        std::abort();
      }
      OwnedCurve o;
      curve_from(o, c, 0);
      if (!o.fits()) {
        ++skipped;
        continue;
      }
      Entry e;
      std::memcpy(&e, c.pre_dump("e").data(), sizeof(e));
      const Vec3 jo = v3(off->pre_dump("o"));
      RefreshEntry(e, o.x, jo);
      ck.eq_bytes({reinterpret_cast<const uint8_t*>(&e), sizeof(e)}, c.post_dump("e"), "entry", c.frame);
      ++refs;
      changed += std::memcmp(c.pre_dump("e").data(), c.post_dump("e").data(), sizeof(e)) != 0;
      flipped += e.flag != 0;
      offset += jo.x != 0.0f || jo.y != 0.0f || jo.z != 0.0f;
    }
  }
  std::printf(
      "ledge_ref: %llu refreshes (%llu change the entry, %llu flipped, %llu with a joint offset), %llu curves over "
      "the dumps\n",
      (unsigned long long)refs, (unsigned long long)changed, (unsigned long long)flipped, (unsigned long long)offset,
      (unsigned long long)skipped);
  return ck.report();
}
