// Differential test of the perch gather's segment filter 0x10c0970 (with the view test 0x10bf3e0 and the
// curve parameter 0x3109860 ported inside it) and of the control point transform 0x795640.
// Each recorded filter call is replayed from its targeting tail, context, view, curve transform and LedgePath
// component at entry; the control points 0x795640, the LedgeRef set 0xfaa0a0 and refresh 0xfaa060 come
// from their hooks inside the call, in order (parameter checked). The filter passed when it set the
// LedgeRef (it returns true right after); the result and the context at return are compared.
// 0x795640 is replayed from its curve transform and the curve points its lookup 0x310dc40 saw (first 64);
// the lookup's point is checked against point CurvePointIndex(i) of those.
#include <algorithm>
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
    if (c.pre->tid == outer.pre->tid && pre_ix(c) > pre_ix(outer) && pre_ix(c) < post_ix(outer)) r.push_back(&c);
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

const ts::Dump& raw(const ts::Call& c, int phase, const char* label) {
  for (auto& d : c.hook->dumps)
    if (d.phase == phase && d.label == label)
      for (auto& x : (phase ? c.post : c.pre)->dumps)
        if (x.id == d.id) return x;
  fail(c.frame, "dump not in spec");
}

uint32_t bits(float x) { return __builtin_bit_cast(uint32_t, x); }

constexpr size_t kViewBytes = 0xf0;   // sf_filter view: what the filter and the view test read
constexpr size_t kXformBytes = 0xb8;  // pt_xf: matrix .. curve point count and flags

struct Replay final : SegmentQueries {
  uint64_t frame;
  ts::Checker* chk;
  std::deque<const ts::Call*> pt, set, ref;
  size_t refreshed = 0;

  const ts::Call* pop(std::deque<const ts::Call*>& q, const char* what) {
    if (q.empty()) fail(frame, what);
    const ts::Call* c = q.front();
    q.pop_front();
    return c;
  }
  Vec3 Point(int32_t) override { return vec(pop(pt, "no 0x795640 call")->post_dump("p")); }
  void SetLedge(ledge::Entry& e, float t) override {
    e = load<ledge::Entry>(pop(set, "no 0xfaa0a0 call")->post_dump("e"));
    chk->eq_u32(bits(e.t), bits(t), "ledge parameter", frame);
    chk->eq_u32(e.flag, 0, "ledge flag", frame);
  }
  void RefreshLedge(ledge::Entry& e) override {
    auto c = pop(ref, "no 0xfaa060 call");
    if (e.flag != 1) fail(frame, "refresh without the side flag");
    refreshed++;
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
      TargetingView view{};
      std::memcpy(&view, c.pre_dump("view").data(), kViewBytes);
      auto xf = load<ledge::CurveXform>(c.pre_dump("xf"));
      LedgePathComponent lp{};
      lp.Flags = ts::at<uint32_t>(c.pre_dump("flags"), 0);

      Replay q;
      q.frame = f, q.chk = &chk;
      q.pt = inside(pts, c), q.set = inside(sets, c), q.ref = inside(refs, c);
      const bool want = !q.set.empty();
      bool got = SegmentFilter(t, ctx, view, xf.curve, lp, q);
      chk.eq_u32(got, want, "filter result", f);
      if (!q.pt.empty() || !q.set.empty() || !q.ref.empty()) fail(f, "recorded filter calls left over");
      compare(chk, &ctx, c.post_dump("ctx"), sizeof ctx, "context", f);
      nPass += got, nSide += q.refreshed;
      nTarget += ctx.TargetEntity && ctx.Entity == ctx.TargetEntity && ctx.Segment == ctx.TargetSegment;
    }

    auto xfs = rec.calls("pt_xf"), srcs = rec.calls("pt_src");
    size_t nPoint = 0, nPointCap = 0, nPointFar = 0, nWrapped = 0;
    for (auto& c : xfs) {
      auto in = inside(srcs, c);
      if (in.size() > 1) fail(c.frame, "two 0x310dc40 calls in one 0x795640 call");
      if (in.empty()) {
        nPointCap++;
        continue;
      }
      auto& s = *in.front();
      nPoint++;
      ledge::CurveXform x{};
      std::memcpy(&x, c.pre_dump("xf").data(), kXformBytes);
      const int32_t i = int32_t(c.pre_regs().r8);
      chk.eq_u32(uint32_t(s.pre_regs().r8), uint32_t(i), "point lookup index", c.frame);
      const auto cv = load<ledge::Curve>(s.pre_dump("c"));
      chk.eq_bytes({(const uint8_t*)&cv + 8, sizeof cv - 8}, {(const uint8_t*)&x.curve + 8, sizeof cv - 8},
                   "point lookup curve", c.frame);
      const int32_t k = CurvePointIndex(x.curve, i);
      nWrapped += k != i;
      const ts::Dump& pd = raw(s, 0, "pts");
      std::vector<Vec3> p(std::max<size_t>(size_t(k) + 1, pd.ok ? pd.data.size() / 12 : 0));
      if (pd.ok) std::memcpy(p.data(), pd.data.data(), pd.data.size() / 12 * 12);
      if (pd.ok && size_t(k) < pd.data.size() / 12)
        compare(chk, &p[k], s.post_dump("p"), 12, "point lookup", c.frame);
      else
        nPointFar++, p[k] = vec(s.post_dump("p"));
      x.curve.pts = p.data();
      Vec3 w = ControlPointWorld(x, i);
      compare(chk, &w, c.post_dump("p"), sizeof w, "control point", c.frame);
    }
    std::printf("%s: %zu filter calls (%zu pass, %zu side flag, %zu current target), %zu control points (%zu wrapped or "
                "clamped, %zu past the dumped points, %zu with the lookup past its hook cap)\n",
                dir.c_str(), filters.size(), nPass, nSide, nTarget, nPoint, nWrapped, nPointFar, nPointCap);
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_segment: no segment filter calls in the test set\n");
    return 1;
  }
  return rc;
}
