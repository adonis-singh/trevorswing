// Differential test of the LedgePathHunter list filler 0xfa1bb0 on sampled records
// (harness/hook/specs/testset/ledge.spec):
//  - lp_bnd, at the bounds precheck branch: BoundsCheck against the game's decision (vcomiss xmm3, xmm0; ja).
//  - lp_dec, after the closest point and tangent: Accept from the candidate curve, list config and hero
//    position. The candidate was accepted iff the entry write 0xfaa110 (lp_acc, every call) went to its list
//    slot (buffer, list, current count) with its candidate index; the entry bytes +0x04..+0x40 (side 0xfa5e20
//    included) are compared where the sampled lp_entry recorded them.
#include <cstdio>
#include <map>
#include <tuple>
#include <vector>

#include "common.h"

using namespace ledgetest;

namespace {

using Key = std::pair<uint64_t, uint64_t>;  // entry address, candidate index

// Address a dump was taken at (for size-0 dumps: the register value).
uint64_t addr(const ts::Call& c, const char* label, int phase = 0) {
  for (auto& def : c.hook->dumps)
    if (def.phase == phase && def.label == label)
      for (auto& d : (phase ? c.post : c.pre)->dumps)
        if (d.id == def.id) return d.addr;
  std::fprintf(stderr, "hook %s has no dump %s\n", c.hook->name.c_str(), label);
  std::abort();
}

ListConfig config(const ts::Call& c) {
  ListConfig cfg;
  std::memcpy(&cfg, c.pre_dump("cfg").data() + 8, sizeof(cfg));
  return cfg;
}

// The call at `key` in frame f or f + 1 (a filler job can straddle the frame tick; the list buffer alternates
// per frame, so the same address and index in those two frames are the same job's). Null if none; aborts on two.
const ts::Call* find(const std::map<Key, std::vector<const ts::Call*>>& m, const Key& key, uint64_t frame) {
  const ts::Call* hit = nullptr;
  if (auto f = m.find(key); f != m.end())
    for (auto* c : f->second)
      if (c->frame == frame || c->frame == frame + 1) {
        if (hit) {
          std::fprintf(stderr, "frame %llu: two entry writes at one slot\n", (unsigned long long)frame);
          std::abort();
        }
        hit = c;
      }
  return hit;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker ck{"ledge_fill"};
  uint64_t bounds = 0, bounds_rejects = 0, null_xform = 0, accepted = 0, rejected = 0, with_bytes = 0, skipped = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    const auto rec = ts::Recording::load(dir);

    for (auto& c : rec.calls("lp_bnd")) {
      const ts::Regs& r = c.pre_regs();
      const ListLimits l = Limits(config(c), int(r.rsi));
      ck.eq_u32(l.bounds, 1, "bounds flag", c.frame);
      auto xd = opt_dump(c, 0, "X");
      CurveXform xf;
      if (!xd.empty()) std::memcpy(&xf, xd.data(), sizeof(xf));
      const bool want = !(r.xmm_f(3) > r.xmm_f(0));
      ck.eq_u32(BoundsCheck(xd.empty() ? nullptr : &xf, v3(c.pre_dump("P")), l), want, "bounds", c.frame);
      ++bounds;
      bounds_rejects += !want;
      null_xform += xd.empty();
    }

    const auto acc = rec.calls("lp_acc"), ent = rec.calls("lp_entry");
    std::map<Key, std::vector<const ts::Call*>> by_acc, by_ent;
    for (auto& a : acc) by_acc[{addr(a, "e"), ts::at<uint64_t>(a.pre_dump("k"), 0)}].push_back(&a);
    for (auto& e : ent) by_ent[{addr(e, "e", 1), ts::at<uint64_t>(e.pre_dump("k"), 0)}].push_back(&e);

    for (auto& c : rec.calls("lp_dec")) {
      OwnedCurve o;
      curve_from(o, c, 0);
      if (!o.fits()) {
        ++skipped;
        continue;
      }
      const uint64_t hunter = addr(c, "hun"), bl = addr(c, "bl");
      const uint64_t slot = hunter + 0x60 + (bl * kListCap + ts::at<uint32_t>(c.pre_dump("cnt"), bl * 4)) * sizeof(Entry);
      const Key key{slot, ts::at<uint64_t>(c.pre_dump("k"), 0)};
      Entry e;
      const bool got = Accept(o.x, v3(c.pre_dump("P")), Limits(config(c), int(addr(c, "ls"))), 0, &e);
      const bool want = find(by_acc, key, c.frame) != nullptr;
      accepted += want;
      rejected += !want;
      if (!ck.eq_u32(got, want, "accept", c.frame) || !want) continue;
      const ts::Call* w = find(by_ent, key, c.frame);
      if (!w) continue;
      ++with_bytes;
      e.handle = addr(*w, "h");
      // +0x04 .. +0x40; 0xfaa110 does not write +0x00 and +0x41..+0x43.
      ck.eq_bytes({reinterpret_cast<const uint8_t*>(&e) + 4, 0x3d}, w->post_dump("e").subspan(4, 0x3d), "entry", c.frame);
    }
  }
  std::printf("ledge_fill: %llu bounds checks (%llu rejects, %llu without an entity transform); %llu accept decisions "
              "(%llu accepted, %llu of them with entry bytes; %llu rejected), %llu curves over the dumps\n",
              (unsigned long long)bounds, (unsigned long long)bounds_rejects, (unsigned long long)null_xform,
              (unsigned long long)(accepted + rejected), (unsigned long long)accepted, (unsigned long long)with_bytes,
              (unsigned long long)rejected, (unsigned long long)skipped);
  return ck.report();
}
