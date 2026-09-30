// Differential test of the HeroPerchTargeting resolve 0x10c4190 (with 0x14582a0). Each recorded call is
// replayed from the targeting state at entry; the collision result queries come from their hooks inside the
// call, in order. The whole 0xfc0-byte targeting state is compared word by word at return.
#include <cstdio>
#include <cstring>
#include <deque>

#include "msm2/launch_select.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::launch;

namespace {

template <class T>
T load(std::span<const uint8_t> d) {
  if (d.size() < sizeof(T)) {
    std::fprintf(stderr, "dump of %zu bytes, need %zu\n", d.size(), sizeof(T));
    std::abort();
  }
  T v;
  std::memcpy(&v, d.data(), sizeof(T));
  return v;
}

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

struct Replay final : SweepQueries {
  ts::Checker* chk;
  uint64_t frame;
  std::deque<const ts::Call*> ready, result, kind, hit, hitpos;
  CollHitInfo hitBuf;

  const ts::Call* pop(std::deque<const ts::Call*>& q, const char* what) {
    if (q.empty()) fail(frame, what);
    const ts::Call* c = q.front();
    q.pop_front();
    return c;
  }
  const ts::Call* popFor(std::deque<const ts::Call*>& q, uint64_t res, const char* what) {
    auto c = pop(q, what);
    if (c->pre_regs().rcx != res) fail(frame, "collision result argument");
    return c;
  }
  bool Ready(uint32_t sweep) override {
    auto c = pop(ready, "no 0x2beead0 call");
    chk->eq_u32(sweep, ts::at<uint32_t>(c->pre_dump("h"), 0), "ready sweep handle", frame);
    return (c->post_regs().rax & 0xff) != 0;
  }
  uint64_t Result(uint32_t sweep) override {
    auto c = pop(result, "no Coll_GetResult call");
    chk->eq_u32(sweep, ts::at<uint32_t>(c->pre_dump("h"), 0), "result sweep handle", frame);
    return c->post_regs().rax;
  }
  uint32_t HitKind(uint64_t res) override { return (uint32_t)popFor(kind, res, "no 0x2bf1920 call")->post_regs().rax; }
  const CollHitInfo* Hit(uint64_t res) override {
    auto c = popFor(hit, res, "no 0x2bf1720 call");
    if (c->post_regs().rax == 0) return nullptr;
    hitBuf = load<CollHitInfo>(c->post_dump("info"));
    return &hitBuf;
  }
  Vec3 HitPos(uint64_t res) override {
    auto p = popFor(hitpos, res, "no CollResult_HitPosition call")->post_dump("pos");
    return {ts::at<float>(p, 0), ts::at<float>(p, 4), ts::at<float>(p, 8)};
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
    if (!rec.hook_by_name("sel_resolve")) {
      std::printf("%s: no resolve hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_select " + dir};
    auto resolves = rec.calls("sel_resolve");
    auto ready = rec.calls("sel_ready"), result = rec.calls("sel_result"), kind = rec.calls("sel_kind");
    auto hit = rec.calls("sel_hit"), hitpos = rec.calls("sel_hitpos");
    int nRun = 0, nFound = 0, nNoAnim = 0;
    size_t nCand = 0;
    for (auto& c : resolves) {
      uint64_t f = c.frame;
      uint64_t tAddr = c.pre_regs().rcx;
      auto t = load<PerchTargeting>(c.pre_dump("t"));
      uint32_t frame = ts::at<uint32_t>(c.pre_dump("frame"), 0);
      bool dbg = ts::at<uint8_t>(c.pre_dump("dbg"), 0) != 0;
      PerchRecord* ranked[10];
      std::memcpy(ranked, t.Ranked, sizeof ranked);
      uint32_t n = t.Count < 8 ? t.Count : 8;
      PerchRecord* local[8];
      for (uint32_t k = 0; k < n; k++) {
        uint64_t off = (uint64_t)t.Ranked[k] - tAddr - offsetof(PerchTargeting, Records);
        if (off >= sizeof t.Records || off % sizeof(PerchRecord)) fail(f, "ranked pointer outside the records");
        t.Ranked[k] = local[k] = &t.Records[off / sizeof(PerchRecord)];
      }
      bool runs = t.IssueFrame != 0 && t.IssueFrame != frame;
      Replay q;
      q.chk = &chk, q.frame = f;
      q.ready = inside(ready, c), q.result = inside(result, c), q.kind = inside(kind, c);
      q.hit = inside(hit, c), q.hitpos = inside(hitpos, c);
      Resolve(t, frame, dbg, q);
      if (!q.ready.empty() || !q.result.empty() || !q.kind.empty() || !q.hit.empty() || !q.hitpos.empty())
        fail(f, "recorded collision calls left over");
      std::memcpy(t.Ranked, ranked, sizeof ranked);
      auto want = c.post_dump("t");
      auto g = (const uint8_t*)&t;
      for (size_t o = 0; o < sizeof t; o += 4) {
        char what[48];
        std::snprintf(what, sizeof what, "targeting +0x%zx", o);
        uint32_t a, b;
        std::memcpy(&a, g + o, 4);
        std::memcpy(&b, want.data() + o, 4);
        chk.eq_u32(a, b, what, f);
      }
      if (!runs) continue;
      nRun++, nFound += t.Found, nCand += n;
      for (uint32_t k = 0; k < n; k++) nNoAnim += local[k]->NoAnim;
    }
    std::printf("%s: %zu resolve calls, %d ran (%zu candidates, %d with another entity hit), %d found a target\n",
                dir.c_str(), resolves.size(), nRun, nCand, nNoAnim, nFound);
    if (resolves.empty()) continue;
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_select: no resolve calls in the test set\n");
    return 1;
  }
  return rc;
}
