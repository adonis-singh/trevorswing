// Differential test of the HeroPerchTargeting candidate builders 0x10c3490 (base score 0x1456be0) and
// 0x10c2ca0 (score 0x1456b40).
// Each recorded builder call is replayed from its targeting state, candidate context, view, configs and
// LedgePath component at entry; the world queries come from their hooks inside the call, in order. The
// candidate passed to the ranked insert 0x10becc0 (all 0x130 bytes), the targeting tail +0xf28..+0xfc0 and
// the context at return are compared. The base-score calls inside are replayed on their own as well.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>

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

// Whether the dump `label` of a phase was readable in the game.
bool dump_ok(const ts::Call& c, int phase, const char* label) {
  for (auto& d : c.hook->dumps)
    if (d.phase == phase && d.label == label)
      for (auto& x : (phase ? c.post : c.pre)->dumps)
        if (x.id == d.id) return x.ok;
  fail(c.frame, "dump not in spec");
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

void compare(ts::Checker& chk, const void* got, std::span<const uint8_t> want, size_t n, size_t base,
             const char* name, uint64_t f) {
  if (want.size() < n) fail(f, "short dump");
  for (size_t o = 0; o < n; o += 4) {
    char what[48];
    std::snprintf(what, sizeof what, "%s +0x%zx", name, base + o);
    uint32_t a, b;
    std::memcpy(&a, (const uint8_t*)got + o, 4);
    std::memcpy(&b, want.data() + o, 4);
    chk.eq_u32(a, b, what, f);
  }
}

// Return addresses of the two FindComponent variants (0x29bd860, 0x29bea20) per query of a builder.
struct Sites {
  uint64_t blocked[2], override_[2], cpl[2];
};
constexpr Sites kDefault{{0x10c3560, 0x10c356b}, {0, 0}, {0x10c3b3e, 0x10c3b49}};
constexpr Sites kAlt{{0x10c2d85, 0x10c2d90}, {0x10c2e86, 0x10c2e91}, {0x10c3206, 0x10c3211}};

struct Replay final : BuildQueries {
  uint64_t frame;
  const Sites* sites;
  std::deque<const ts::Call*> comp, cpl, adj, blocked, cplset, insert;
  // scored: the game called the base score, which it does exactly when it inserts; the insert hook has a
  // per-frame cap, so the insert itself may be unrecorded.
  bool compared = false, skipped = false, inserted = false, scored = false;
  ts::Checker* chk;

  const ts::Call* pop(std::deque<const ts::Call*>& q, const char* what) {
    if (q.empty()) fail(frame, what);
    const ts::Call* c = q.front();
    q.pop_front();
    return c;
  }
  const ts::Call* findComp(const uint64_t* site) {
    auto c = pop(comp, "no FindComponent call");
    uint64_t ret = ts::at<uint64_t>(c->pre_dump("ret"), 0);
    if (ret != img_ + site[0] && ret != img_ + site[1]) fail(frame, "FindComponent from an unexpected site");
    return c;
  }
  bool CustomBlocked(uint64_t) override {
    auto c = findComp(sites->blocked);
    if (c->post_regs().rax == 0) return false;
    return (ts::at<uint8_t>(c->post_dump("comp"), 0xb0) & 2) != 0;
  }
  bool TargetingOverride(uint64_t, float* horz, float* vert) override {
    auto c = findComp(sites->override_);
    if (c->post_regs().rax == 0) return false;
    *horz = ts::at<float>(c->post_dump("comp"), 0x48);
    *vert = ts::at<float>(c->post_dump("comp"), 0x4c);
    return true;
  }
  uint64_t CustomLaunch(uint64_t) override { return findComp(sites->cpl)->post_regs().rax; }
  bool CustomLaunchPoint(Vec3& p, uint64_t) override {
    auto c = pop(cpl, "no 0x10c5ec0 call");
    Vec3 in = vec(c->pre_dump("pt"));
    chk->eq_u32(__builtin_bit_cast(uint32_t, p.x), __builtin_bit_cast(uint32_t, in.x), "cpl point x", frame);
    chk->eq_u32(__builtin_bit_cast(uint32_t, p.y), __builtin_bit_cast(uint32_t, in.y), "cpl point y", frame);
    chk->eq_u32(__builtin_bit_cast(uint32_t, p.z), __builtin_bit_cast(uint32_t, in.z), "cpl point z", frame);
    p = vec(c->post_dump("pt"));
    return (c->post_regs().rax & 0xff) != 0;
  }
  void LedgeAdjust(Vec3& adjusted, Vec3& p, Vec3& dir) override {
    auto c = pop(adj, "no 0x10bf080 call");
    adjusted = vec(c->post_dump("a"));
    p = vec(c->post_dump("b"));
    dir = vec(c->post_dump("c"));
  }
  bool Blocked(const Vec3&) override { return (pop(blocked, "no 0x146ad80 call")->post_regs().rax & 0xff) != 0; }
  bool CustomLaunchForward(uint64_t cpl_, Vec3* fwd) override {
    auto c = pop(cplset, "no 0xf98190 call");
    if (c->pre_regs().rcx != cpl_) fail(frame, "0xf98190 component argument");
    if (c->post_regs().rax == 0) return false;
    auto m = c->post_dump("m");
    *fwd = {ts::at<float>(m, 0x20), ts::at<float>(m, 0x24), ts::at<float>(m, 0x28)};
    return true;
  }
  void Insert(const PerchRecord& r) override {
    inserted = true;
    if (insert.empty()) {
      if (!scored) fail(frame, "no 0x10becc0 call");
      skipped = true;
      return;
    }
    compared = true;
    auto want = pop(insert, "")->pre_dump("cand");
    // Another thread may set LedgePath +0x78 bits between the builder's entry and its copy into the record:
    // flags equal to the component's at exit instead of at entry are that race.
    PerchRecord got = r;
    if (exitOk && got.PathFlags[0] != ts::at<uint32_t>(want, 0xb0) && ts::at<uint32_t>(want, 0xb0) == exitFlags)
      got.PathFlags[0] = exitFlags, nRace++;
    compare(*chk, &got, want, sizeof got, 0, "candidate", frame);
  }
  uint64_t img_;
  bool exitOk = false;
  uint32_t exitFlags = 0;
  int nRace = 0;
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("pb_build")) {
      std::printf("%s: no builder hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_build " + dir};
    uint64_t img = rec.image_base;

    auto comp = rec.calls("pb_comp"), comp2 = rec.calls("pb_comp2"), cpl = rec.calls("pb_cpl");
    auto adj = rec.calls("pb_ledgeadj"), blocked = rec.calls("pb_inside"), cplset = rec.calls("pb_cplset");
    auto inserts = rec.calls("pb_insert");
    int nIns = 0, nSkip = 0, nScore = 0, nRace = 0;
    bool exitCompAll = false;
    size_t nBuild[2] = {};
    for (int alt = 0; alt < 2; alt++) {
      if (alt && !rec.hook_by_name("pa_build")) continue;
      auto builds = rec.calls(alt ? "pa_build" : "pb_build");
      bool exitComp = false;
      for (auto& d : rec.hook_by_name(alt ? "pa_build" : "pb_build")->dumps)
        exitComp |= d.phase == 1 && d.label == "comp";
      exitCompAll |= exitComp;
      auto scores = rec.calls(alt ? "pa_score" : "pb_score");
      nBuild[alt] = builds.size();
      for (auto& c : builds) {
        uint64_t f = c.frame;
        PerchTargeting t;
        std::memset(&t, 0, sizeof t);
        auto tail = c.pre_dump("ttail");
        std::memcpy((uint8_t*)&t + offsetof(PerchTargeting, View), tail.data(),
                    sizeof t - offsetof(PerchTargeting, View));
        auto ctx = load<CandidateCtx>(c.pre_dump("ctx"));
        auto view = load<TargetingView>(c.pre_dump("cfg"));
        auto common = load<PerchCommon>(c.pre_dump("shared"));
        auto lp = load<LedgePathComponent>(c.pre_dump("comp"));
        auto ent = c.pre_dump("ent");
        uint32_t id = (uint32_t)(ts::at<uint16_t>(ent, 8) & 0x7ff) << 20 | (ts::at<uint32_t>(ent, 0xc) & 0xfffff);
        PerchMode mode{};
        bool hasMode = ctx.Mode != 0;
        if (hasMode) mode = load<PerchMode>(c.pre_dump("sctx"));

        Replay q;
        q.frame = f, q.chk = &chk, q.img_ = img, q.sites = alt ? &kAlt : &kDefault;
        if (exitComp) q.exitOk = true, q.exitFlags = ts::at<uint32_t>(c.post_dump("comp"), 0x78);
        for (auto* x : inside(comp, c)) q.comp.push_back(x);
        for (auto* x : inside(comp2, c)) q.comp.push_back(x);
        std::sort(q.comp.begin(), q.comp.end(), [](auto* a, auto* b) { return pre_ix(*a) < pre_ix(*b); });
        q.cpl = inside(cpl, c), q.adj = inside(adj, c), q.blocked = inside(blocked, c);
        q.cplset = inside(cplset, c), q.insert = inside(inserts, c);
        auto sc = inside(scores, c);
        q.scored = !sc.empty();
        if (alt)
          BuildCandidateAlt(t, ctx, view, lp, id, q);
        else
          BuildCandidate(t, ctx, view, common, hasMode ? &mode : nullptr, lp, id, q);
        chk.eq_u32(q.inserted, q.scored, "candidate inserted", f);
        if (!q.comp.empty() || !q.cpl.empty() || !q.adj.empty() || !q.blocked.empty() || !q.cplset.empty() ||
            !q.insert.empty())
          fail(f, "recorded builder calls left over");
        nIns += q.compared, nSkip += q.skipped, nRace += q.nRace;
        for (auto* s : sc) {
          auto r = load<PerchRecord>(s->pre_dump("rec"));
          float got;
          if (alt) {
            got = PerchAltScore(r, (s->pre_regs().rdx & 0xff) != 0);
          } else {
            float M[9];
            std::memcpy(M, s->pre_dump("cam").data(), sizeof M);
            got = PerchBaseScore(r, vec(s->pre_dump("vec")), M, hasMode ? &mode : nullptr);
          }
          chk.eq_f32(got, s->post_regs().xmm_f(0), alt ? "alternate score" : "base score", f);
          nScore++;
        }
        compare(chk, (uint8_t*)&t + offsetof(PerchTargeting, View), c.post_dump("ttail"),
                sizeof t - offsetof(PerchTargeting, View), offsetof(PerchTargeting, View), "targeting", f);
        compare(chk, &ctx, c.post_dump("ctx"), sizeof ctx, 0, "context", f);
      }
    }
    std::printf("%s: %zu default + %zu alternate builder calls, %d inserts compared, %d past the insert hook cap, "
                "%d scores; %d candidate flags from the component at exit (%s)\n", dir.c_str(), nBuild[0], nBuild[1], nIns,
                nSkip, nScore, nRace, exitCompAll ? "dumped" : "not in the spec");
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_build: no builder calls in the test set\n");
    return 1;
  }
  return rc;
}
