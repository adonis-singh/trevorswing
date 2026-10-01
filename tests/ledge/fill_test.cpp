// Differential test of the LedgePathHunter list filler 0xfa1bb0 (BoundsCheck, Accept, Side 0xfa5e20, entry
// 0xfaa110). Each filler job is replayed per thread from its records: the job context (hero position), the
// hunter (list config, candidate arrays), then per candidate that passed the transform flag test: the
// entity resolve (lp_ent, with the entity transform), the closest-point call if the candidate passed the
// bounds check and has a LedgePath component, and the entry if it was accepted. Compared: the bounds
// decision, the accept decision, every entry field from +0x04, and the list slot the entry went to.
// The flag-12 skip and the component lookup are not observable here.
#include <algorithm>
#include <cstdio>
#include <map>

#include "common.h"

using namespace ledgetest;

namespace {

struct Ev {
  const ts::Call* c;
  int kind;  // 0 fill, 1 hunter, 2 entity, 3 closest point, 4 entry
};

struct ThreadState {
  bool live = false;
  Vec3 P;
  uint64_t hunter = 0;
  ListConfig cfg;
  int32_t ncand[kLists];
  std::vector<uint64_t> cand;  // 9 * 512
  int list = 0, pos = 0;       // cursor in the candidate arrays
  int count = 0;               // port entries in the current list
  // pending candidate
  bool havePending = false, boundsPass = false, sawClosest = false, accepted = false, nullXform = false;
  uint64_t candPtr = 0;
  Entry entry;
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  ts::set_game_mxcsr();
  const auto rec = ts::Recording::load(std::string(argv[1]) + "/dev/ledge-1s");
  ts::Checker ck{"ledge_fill"};

  const auto fill = rec.calls("lp_fill"), hun = rec.calls("lp_hun"), ent = rec.calls("lp_ent");
  const auto cpl = rec.calls("lp_cpl"), cps = rec.calls("lp_cps"), cpv = rec.calls("lp_cpv"), entry = rec.calls("lp_entry");
  std::map<uint32_t, std::vector<Ev>> by_tid;
  auto add = [&](const std::vector<ts::Call>& v, int kind) {
    for (auto& c : v) by_tid[c.pre->tid].push_back({&c, kind});
  };
  add(fill, 0);
  add(hun, 1);
  add(ent, 2);
  add(cpl, 3);
  add(cps, 3);
  add(cpv, 3);
  add(entry, 4);

  uint64_t candidates = 0, bounds_rejects = 0, no_component = 0, null_xform = 0, entries = 0, lost = 0;
  for (auto& [tid, evs] : by_tid) {
    std::sort(evs.begin(), evs.end(), [](const Ev& a, const Ev& b) { return a.c->pre < b.c->pre; });
    ThreadState st;
    // Closes the pending candidate: the port's bounds decision against whether a closest-point call came.
    auto close = [&](uint64_t frame) {
      if (!st.havePending) return;
      st.havePending = false;
      ++candidates;
      if (!st.boundsPass) {
        ++bounds_rejects;
        ck.eq_u32(st.sawClosest, 0, "bounds reject but closest point called", frame);
      } else if (!st.sawClosest) {
        ++no_component;
        null_xform += st.nullXform;
      } else if (st.accepted) {
        ck.eq_u32(1, 0, "accepted but no entry written", frame);
      }
    };
    for (auto& ev : evs) {
      const ts::Call& c = *ev.c;
      if (ev.kind == 0) {
        close(c.frame);
        st = ThreadState{};
        st.live = true;
        st.P = v3(c.pre_dump("ctx"), 0x34);
        continue;
      }
      if (!st.live) {
        ++lost;
        continue;
      }
      if (ev.kind == 1) {
        st.hunter = c.post_regs().rax;
        std::memcpy(&st.cfg, c.post_dump("cfg").data() + 8, sizeof(ListConfig));
        std::memcpy(st.ncand, c.post_dump("cnt").data(), sizeof(st.ncand));
        auto cd = c.post_dump("cand");
        st.cand.resize(kLists * kCandidateCap);
        std::memcpy(st.cand.data(), cd.data(), st.cand.size() * 8);
        continue;
      }
      if (ev.kind == 2) {
        close(c.frame);
        // rbx (callee-saved) holds list * 512 + candidate index across the resolve call, rsi the list.
        const ts::Regs& r = c.post_regs();
        const int i = int(r.rsi), k = int(r.rbx - r.rsi * kCandidateCap);
        if (r.rdi != st.hunter || i >= kLists || k < st.pos * (i == st.list) || k >= st.ncand[i] || i < st.list) {
          std::fprintf(stderr, "frame %llu: resolve outside the candidate order (list %d, index %d)\n",
                       (unsigned long long)c.frame, i, k);
          return 1;
        }
        const uint64_t ptr = st.cand[i * kCandidateCap + k];
        if (i != st.list) st.count = 0;
        st.list = i;
        st.pos = k + 1;
        auto xd = opt_dump(c, 1, "R");
        CurveXform xf;
        if (!xd.empty()) std::memcpy(&xf, xd.data(), sizeof(xf));
        const ListLimits l = Limits(st.cfg, i);
        st.havePending = true;
        st.candPtr = ptr;
        st.nullXform = xd.empty();
        st.boundsPass = !l.bounds || BoundsCheck(xd.empty() ? nullptr : &xf, st.P, l);
        st.sawClosest = st.accepted = false;
        continue;
      }
      if (ev.kind == 3) {
        if (!st.havePending || c.pre_regs().rcx != st.candPtr) {
          std::fprintf(stderr, "frame %llu: closest-point call without its candidate\n", (unsigned long long)c.frame);
          return 1;
        }
        st.sawClosest = true;
        OwnedCurve o;
        curve_from(o, c, 0);
        if (!o.fits()) {
          std::fprintf(stderr, "frame %llu: curve over 128 points\n", (unsigned long long)c.frame);
          return 1;
        }
        st.accepted = Accept(o.x, st.P, Limits(st.cfg, st.list), 0, &st.entry);
        continue;
      }
      // entry
      if (!st.havePending || !st.sawClosest) {
        std::fprintf(stderr, "frame %llu: entry without its candidate\n", (unsigned long long)c.frame);
        return 1;
      }
      ++entries;
      if (!ck.eq_u32(st.accepted, 1, "entry written but port rejects", c.frame)) {
        st.havePending = false;
        continue;
      }
      st.accepted = false;
      st.havePending = false;
      ++candidates;
      const uint64_t slot = (c.pre_regs().rcx - st.hunter - 0x60) / sizeof(Entry);
      ck.eq_u32(uint32_t(slot / kListCap % kLists), st.list, "entry list", c.frame);
      ck.eq_u32(uint32_t(slot % kListCap), st.count, "entry index", c.frame);
      ++st.count;
      st.entry.handle = c.pre_regs().rdx;
      auto want = c.post_dump("e");
      // +0x04 .. +0x40; 0xfaa110 does not write +0x00 and +0x41..+0x43.
      ck.eq_bytes({reinterpret_cast<const uint8_t*>(&st.entry) + 4, 0x3d}, want.subspan(4, 0x3d), "entry", c.frame);
    }
    close(0);
  }
  std::printf("ledge_fill: %zu jobs, %llu candidates (%llu bounds rejects, %llu without closest point, %llu of them without an "
              "entity transform), %llu entries, %llu records outside a job\n",
              fill.size(), (unsigned long long)candidates, (unsigned long long)bounds_rejects,
              (unsigned long long)no_component, (unsigned long long)null_xform, (unsigned long long)entries, (unsigned long long)lost);
  return ck.report();
}
