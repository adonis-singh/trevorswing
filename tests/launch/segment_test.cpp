// Differential test of the perch gather's segment filter 0x10c0970 (with the view test 0x10bf3e0 and the
// curve parameter 0x3109860 ported inside it) and of the control point transform 0x795640.
// Each recorded filter call is replayed from its targeting tail, context, view, curve transform and LedgePath
// component at entry; the control points 0x795640, the LedgeRef set 0xfaa0a0 and refresh 0xfaa060 come
// from their hooks inside the call, in order (index and parameter checked). The result and the context at
// return are compared. 0x795640 is replayed from its curve transform with the point its lookup 0x310dc40
// returned, which must be point r8 of the curve.
#include <cstdio>
#include <cstring>
#include <deque>
#include <vector>

#include "msm2/launch_gather.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::launch;

namespace {

template <class T>
T load(std::span<const uint8_t> d, size_t off = 0) {
  if (d.size() < off + sizeof(T)) {
    std::fprintf(stderr, "dump of %zu bytes, need %zu\n", d.size(), off + sizeof(T));
    std::abort();
  }
  T v;
  std::memcpy(&v, d.data() + off, sizeof(T));
  return v;
}

Vec3 vec(std::span<const uint8_t> d) { return {ts::at<float>(d, 0), ts::at<float>(d, 4), ts::at<float>(d, 8)}; }

[[noreturn]] void fail(uint64_t frame, const char* what) {
  std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
  std::abort();
}

const ts::CallRecord* g_base;
size_t pre_ix(const ts::Call& c) { return c.pre - g_base; }
size_t post_ix(const ts::Call& c) { return c.post - g_base; }

std::deque<const ts::Call*> inside(const std::vector<ts::Call>& cs, const ts::Call& outer) {
  std::deque<const ts::Call*> r;
  for (auto& c : cs)
    if (pre_ix(c) > pre_ix(outer) && pre_ix(c) < post_ix(outer)) r.push_back(&c);
  return r;
}

void compare(ts::Checker& chk, const void* got, std::span<const uint8_t> want, size_t n, const char* name,
             uint64_t f) {
  if (want.size() < n) fail(f, "short dump");
  for (size_t o = 0; o < n; o += 4) {
    char what[48];
    std::snprintf(what, sizeof what, "%s +0x%zx", name, o);
    uint32_t a, b;
    std::memcpy(&a, (const uint8_t*)got + o, 4);
    std::memcpy(&b, want.data() + o, 4);
    chk.eq_u32(a, b, what, f);
  }
}

uint32_t bits(float x) { return __builtin_bit_cast(uint32_t, x); }

struct Replay final : SegmentQueries {
  uint64_t frame;
  ts::Checker* chk;
  std::deque<const ts::Call*> pt, set, ref;

  const ts::Call* pop(std::deque<const ts::Call*>& q, const char* what) {
    if (q.empty()) fail(frame, what);
    const ts::Call* c = q.front();
    q.pop_front();
    return c;
  }
  Vec3 Point(int32_t i) override {
    auto c = pop(pt, "no 0x795640 call");
    chk->eq_u32(uint32_t(c->pre_regs().r8), uint32_t(i), "control point index", frame);
    return vec(c->post_dump("p"));
  }
  void SetLedge(ledge::Entry& e, float t) override {
    auto c = pop(set, "no 0xfaa0a0 call");
    chk->eq_u32(c->pre_regs().xmm_u(2), bits(t), "ledge parameter", frame);
    chk->eq_u32(uint32_t(c->pre_regs().r9 & 0xff), 0, "ledge flag argument", frame);
    e = load<ledge::Entry>(c->post_dump("e"));
  }
  void RefreshLedge(ledge::Entry& e) override {
    auto c = pop(ref, "no 0xfaa060 call");
    if (e.flag != 1) fail(frame, "refresh without the side flag");
    e = load<ledge::Entry>(c->post_dump("e"));
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("sf_filter")) {
      std::printf("%s: no segment filter hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_segment " + dir};

    auto pts = rec.calls("sf_pt"), sets = rec.calls("sf_set"), refs = rec.calls("sf_ref");
    size_t nPass = 0, nSide = 0, nTarget = 0;
    auto filters = rec.calls("sf_filter");
    for (auto& c : filters) {
      uint64_t f = c.frame;
      PerchTargeting t;
      std::memset(&t, 0, sizeof t);
      auto tail = c.pre_dump("ttail");
      std::memcpy((uint8_t*)&t + offsetof(PerchTargeting, View), tail.data(),
                  sizeof t - offsetof(PerchTargeting, View));
      auto ctx = load<CandidateCtx>(c.pre_dump("ctx"));
      auto view = load<TargetingView>(c.pre_dump("cfg"));
      auto xf = load<ledge::CurveXform>(c.pre_dump("xf"));
      auto lp = load<LedgePathComponent>(c.pre_dump("comp"));

      Replay q;
      q.frame = f, q.chk = &chk;
      q.pt = inside(pts, c), q.set = inside(sets, c), q.ref = inside(refs, c);
      bool got = SegmentFilter(t, ctx, view, xf.curve, lp, q);
      chk.eq_u32(got, uint32_t(c.post_regs().rax & 0xff), "filter result", f);
      if (!q.pt.empty() || !q.set.empty() || !q.ref.empty()) fail(f, "recorded filter calls left over");
      compare(chk, &ctx, c.post_dump("ctx"), sizeof ctx, "context", f);
      nPass += got, nSide += ctx.Ledge.flag != 0;
      nTarget += ctx.TargetEntity && ctx.Entity == ctx.TargetEntity && ctx.Segment == ctx.TargetSegment;
    }

    auto xfs = rec.calls("pt_xf"), srcs = rec.calls("pt_src");
    if (xfs.size() != srcs.size()) fail(0, "pt_xf and pt_src call counts differ");
    for (size_t k = 0; k < xfs.size(); k++) {
      auto& c = xfs[k];
      auto& s = srcs[k];
      if (!(pre_ix(s) > pre_ix(c) && pre_ix(s) < post_ix(c))) fail(c.frame, "pt_src outside its pt_xf call");
      auto x = load<ledge::CurveXform>(c.pre_dump("xf"));
      int32_t i = int32_t(c.pre_regs().r8);
      chk.eq_u32(uint32_t(s.post_regs().rax - uint64_t(x.curve.pts)), uint32_t(i) * 12, "point lookup", c.frame);
      std::vector<Vec3> p(size_t(i) + 1);
      p[i] = vec(s.post_dump("p"));
      x.curve.pts = p.data();
      Vec3 w = ControlPointWorld(x, i);
      compare(chk, &w, c.post_dump("p"), sizeof w, "control point", c.frame);
    }
    std::printf("%s: %zu filter calls (%zu pass, %zu side flag, %zu current target), %zu control points\n",
                dir.c_str(), filters.size(), nPass, nSide, nTarget, xfs.size());
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_segment: no segment filter calls in the test set\n");
    return 1;
  }
  return rc;
}
