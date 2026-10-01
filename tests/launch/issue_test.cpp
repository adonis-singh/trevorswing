// Differential test of the HeroPerchTargeting sweep issue 0x10c0f70 and the target change update 0x10c5520.
// Each recorded issue call is replayed from the targeting state and view at entry; its world queries come
// from their hooks inside the call (same thread, in order), and every collision request it makes is compared
// (endpoints, radius) with the recorded one. The whole 0xfc0-byte targeting state is compared at return.
// The sweep origin 0x1457040, aim sample 0x10bf850, lift 0x10c1e40 and closest point 0x30d4560 are also
// checked call by call.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>

#include "msm2/launch_issue.h"
#include "msm2/ledge.h"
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

Vec3 vec(std::span<const uint8_t> d) { return {ts::at<float>(d, 0), ts::at<float>(d, 4), ts::at<float>(d, 8)}; }

[[noreturn]] void fail(uint64_t frame, const char* what) {
  std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
  std::abort();
}

bool dump_ok(const ts::Call& c, int phase, const char* label) {
  for (auto& d : c.hook->dumps)
    if (d.phase == phase && d.label == label)
      for (auto& x : (phase ? c.post : c.pre)->dumps)
        if (x.id == d.id) return x.ok;
  fail(c.frame, "dump not in spec");
}

const ts::CallRecord* g_base;
size_t pre_ix(const ts::Call& c) { return c.pre - g_base; }
size_t post_ix(const ts::Call& c) { return (c.post ? c.post : c.pre) - g_base; }
uint64_t ret_rva(const ts::Call& c, uint64_t base) { return ts::at<uint64_t>(c.pre_dump("ret"), 0) - base; }

std::deque<const ts::Call*> inside(const std::vector<ts::Call>& cs, const ts::Call& outer) {
  std::deque<const ts::Call*> r;
  for (auto& c : cs)
    if (c.pre->tid == outer.pre->tid && pre_ix(c) > pre_ix(outer) && pre_ix(c) < post_ix(outer)) r.push_back(&c);
  return r;
}

std::deque<const ts::Call*> merged(std::deque<const ts::Call*> a, const std::deque<const ts::Call*>& b) {
  a.insert(a.end(), b.begin(), b.end());
  std::sort(a.begin(), a.end(), [](auto x, auto y) { return pre_ix(*x) < pre_ix(*y); });
  return a;
}

void eq_vec(ts::Checker& chk, const Vec3& got, const Vec3& want, const char* what, uint64_t f) {
  chk.eq_f32(got.x, want.x, what, f);
  chk.eq_f32(got.y, want.y, what, f);
  chk.eq_f32(got.z, want.z, what, f);
}

void eq_u64(ts::Checker& chk, uint64_t got, uint64_t want, const char* what, uint64_t f) {
  chk.eq_u32((uint32_t)got, (uint32_t)want, what, f);
  chk.eq_u32((uint32_t)(got >> 32), (uint32_t)(want >> 32), what, f);
}

void compare_words(ts::Checker& chk, const void* got, std::span<const uint8_t> want, size_t n, const char* name,
                   uint64_t f) {
  if (want.size() < n) fail(f, "short dump");
  auto g = (const uint8_t*)got;
  for (size_t o = 0; o < n; o += 4) {
    char what[48];
    std::snprintf(what, sizeof what, "%s +0x%zx", name, o);
    uint32_t a, b;
    std::memcpy(&a, g + o, 4);
    std::memcpy(&b, want.data() + o, 4);
    chk.eq_u32(a, b, what, f);
  }
}

// Return sites of the component lookups: issue CustomPointLaunch, issue LedgePathCylinderCrawl, 0x1457130
// BendableLine (Actor_FindComponent / 0x29bea20 each).
int comp_site(uint64_t rva) {
  if (rva == 0x10c10d2 || rva == 0x10c10dd) return 0;
  if (rva == 0x10c111b || rva == 0x10c112a) return 1;
  if (rva == 0x145718c || rva == 0x1457197) return 2;
  return -1;
}

struct Replay final : IssueQueries {
  ts::Checker* chk;
  uint64_t frame, base;
  std::deque<const ts::Call*> comp, cplign, ign, unign, cplact, cplent, sweep, ray;
  bool issueSite = true;  // the next entity lookup is the issue's (else 0x1457130's)
  const ts::Call* lastEnt = nullptr;
  LaunchShape shape;
  int nSweeps = 0, nRays = 0, nCpl = 0;

  const ts::Call* pop(std::deque<const ts::Call*>& q, const char* what) {
    if (q.empty()) fail(frame, what);
    const ts::Call* c = q.front();
    q.pop_front();
    return c;
  }
  uint64_t Entity(uint32_t) override {
    int site = issueSite ? 0 : 2;
    issueSite = !issueSite;
    return !comp.empty() && comp_site(ret_rva(*comp.front(), base)) == site;
  }
  uint64_t Component(uint64_t, uint32_t cls) override {
    auto c = pop(comp, "no component lookup");
    int site = comp_site(ret_rva(*c, base));
    int want = cls == kClassCustomPointLaunch ? 0 : cls == kClassLedgePathCylinderCrawl ? 1 : 2;
    if (site != want) fail(frame, "component lookup from another call site");
    uint64_t r = c->post_regs().rax;
    if (site == 0 && r) issueSite = true;
    return r;
  }
  uint64_t CustomLaunchIgnore(uint64_t) override { return pop(cplign, "no 0xf981d0 call")->post_regs().rax; }
  bool CustomLaunchActive(uint64_t) override { return (pop(cplact, "no 0xf98540 call")->post_regs().rax & 0xff) != 0; }
  uint64_t CustomLaunchEntity(uint64_t) override {
    lastEnt = pop(cplent, "no 0xf98190 call");
    return lastEnt->post_regs().rax;
  }
  const LaunchShape* Shape(uint64_t) override {
    if (!dump_ok(*lastEnt, 1, "shape")) return nullptr;
    shape = load<LaunchShape>(lastEnt->post_dump("shape"));
    nCpl++;
    return &shape;
  }
  void Ignore(uint64_t obj) override { eq_u64(*chk, obj, pop(ign, "no 0x2bd6bc0 call")->pre_regs().rdx, "ignore object", frame); }
  void Unignore(uint64_t obj) override {
    eq_u64(*chk, obj, pop(unign, "no 0x2bd7300 call")->pre_regs().rdx, "unignore object", frame);
  }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
    auto c = pop(sweep, "no Coll_IssueSweep call");
    eq_vec(*chk, from, vec(c->pre_dump("from")), "sweep from", frame);
    eq_vec(*chk, to, vec(c->pre_dump("to")), "sweep to", frame);
    chk->eq_f32(radius, ts::at<float>(c->pre_dump("rad"), 0), "sweep radius", frame);
    nSweeps++;
    return ts::at<uint32_t>(c->post_dump("h"), 0);
  }
  uint32_t Ray(const Vec3& from, const Vec3& to) override {
    auto c = pop(ray, "no Coll_IssueRay call");
    eq_vec(*chk, from, vec(c->pre_dump("from")), "ray from", frame);
    eq_vec(*chk, to, vec(c->pre_dump("to")), "ray to", frame);
    nRays++;
    return ts::at<uint32_t>(c->post_dump("h"), 0);
  }
};

constexpr uint32_t kHashes[4] = {0xba97209d, 0xe6500e4c, 0xca101019, 0xbcb32d6a};
constexpr uint64_t kMsgRet[4] = {0x10c5614, 0x10c56d9, 0x10c577f, 0x10c5839};

struct ChangeReplay final : ChangeQueries {
  ts::Checker* chk;
  uint64_t frame, base;
  std::deque<const ts::Call*> msg, pay[4];
  int nPosts = 0;

  bool Entity(uint32_t) override { return !msg.empty() && ret_rva(*msg.front(), base) == kMsgRet[0]; }
  void Post(uint32_t hash, uint32_t a138, uint32_t a13c, uint32_t n13c) override {
    int k = 0;
    while (kHashes[k] != hash) k++;
    if (msg.empty()) fail(frame, "no message call");
    auto c = msg.front();
    msg.pop_front();
    if (ret_rva(*c, base) != kMsgRet[k]) fail(frame, "message from another call site");
    chk->eq_u32(hash, (uint32_t)c->pre_regs().rdx, "message hash", frame);
    if (pay[k].empty()) fail(frame, "no message payload");
    auto m = pay[k].front()->pre_dump("m");
    pay[k].pop_front();
    chk->eq_u32(a138, ts::at<uint32_t>(m, 0), "message +0x138", frame);
    for (uint32_t i = 0; i < n13c; i++)
      chk->eq_u32(a13c >> (8 * i) & 0xff, ts::at<uint8_t>(m, 4 + i), "message +0x13c", frame);
    nPosts++;
  }
};

struct SetupReplay final : SetupQueries {
  ts::Checker* chk;
  uint64_t frame;
  std::deque<const ts::Call*> cfg, pos, range, angle, flag, vel, lockent, hunter;
  Vec3 actor;
  PerchRangeData r;
  PerchAngleData a;
  bool entityAsked = false;

  const ts::Call* pop(std::deque<const ts::Call*>& q, const char* what) {
    if (q.empty()) fail(frame, what);
    const ts::Call* c = q.front();
    q.pop_front();
    return c;
  }
  uint64_t Config() override { return pop(cfg, "no 0x107e2d0 call")->post_regs().rax; }
  Vec3 ActorPosition() override { return actor = vec(pop(pos, "no actor position call")->post_dump("p")); }
  const PerchRangeData& RangeData(const Vec3& p, uint32_t mode) override {
    auto c = pop(range, "no 0x107d590 call");
    eq_vec(*chk, p, vec(c->pre_dump("pos")), "range data position", frame);
    chk->eq_u32(mode, (uint32_t)c->pre_regs().r8, "range data mode", frame);
    return r = load<PerchRangeData>(c->post_dump("d"));
  }
  const PerchAngleData& AngleData(const Vec3& p, uint32_t mode) override {
    auto c = pop(angle, "no 0x107d480 call");
    eq_vec(*chk, p, vec(c->pre_dump("pos")), "angle data position", frame);
    chk->eq_u32(mode, (uint32_t)c->pre_regs().r8, "angle data mode", frame);
    return a = load<PerchAngleData>(c->post_dump("d"));
  }
  bool OnlyFlag22() override { return (pop(flag, "no 0xfa5000 call")->post_regs().rax & 0xff) != 0; }
  Vec3 Velocity() override { return vec(pop(vel, "no velocity")->pre_dump("v")); }
  bool Entity(uint32_t) override {
    entityAsked = true;
    if (lockent.empty()) return false;
    lockent.pop_front();
    return true;
  }
  void HunterRange(float rr) override {
    if (hunter.empty()) return;
    auto c = pop(hunter, "no 0xfa2420 call");
    chk->eq_f32(rr, c->pre_regs().xmm_f(1), "hunter range", frame);
    chk->eq_u32(1, (uint32_t)(c->pre_regs().r8 & 0xff), "hunter range flag", frame);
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
    if (!rec.hook_by_name("pi_issue")) {
      std::printf("%s: no issue hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_issue " + dir};
    uint64_t base = rec.image_base;

    auto issues = rec.calls("pi_issue");
    auto comp = rec.calls("pb_comp"), comp2 = rec.calls("pb_comp2"), cplign = rec.calls("pi_cplign");
    auto ign = rec.calls("pi_ign"), unign = rec.calls("pi_unign"), cplact = rec.calls("pi_cplact");
    auto cplent = rec.calls("pi_cplent"), sweep = rec.calls("pi_sweep"), ray = rec.calls("pi_ray");
    int nRecs = 0, nSweeps = 0, nRays = 0, nCpl = 0;
    for (auto& c : issues) {
      uint64_t f = c.frame;
      uint64_t tAddr = c.pre_regs().rcx;
      auto t = load<PerchTargeting>(c.pre_dump("t"));
      auto view = load<TargetingView>(c.pre_dump("view"));
      Vec3 origin = vec(c.pre_dump("origin"));
      uint32_t frame = ts::at<uint32_t>(c.pre_dump("frame"), 0);
      PerchRecord* ranked[10];
      std::memcpy(ranked, t.Ranked, sizeof ranked);
      uint32_t n = t.Count < 8 ? t.Count : 8;
      for (uint32_t k = 0; k < n; k++) {
        uint64_t off = (uint64_t)t.Ranked[k] - tAddr - offsetof(PerchTargeting, Records);
        if (off >= sizeof t.Records || off % sizeof(PerchRecord)) fail(f, "ranked pointer outside the records");
        t.Ranked[k] = &t.Records[off / sizeof(PerchRecord)];
        nRecs += t.Ranked[k]->Selected != 0;
      }
      Replay q;
      q.chk = &chk, q.frame = f, q.base = base;
      q.comp = merged(inside(comp, c), inside(comp2, c));
      q.cplign = inside(cplign, c), q.ign = inside(ign, c), q.unign = inside(unign, c);
      q.cplact = inside(cplact, c), q.cplent = inside(cplent, c), q.sweep = inside(sweep, c), q.ray = inside(ray, c);
      IssueSweeps(t, view, origin, frame, q);
      if (!q.comp.empty() || !q.cplign.empty() || !q.ign.empty() || !q.unign.empty() || !q.cplact.empty() ||
          !q.cplent.empty() || !q.sweep.empty() || !q.ray.empty())
        fail(f, "recorded issue calls left over");
      nSweeps += q.nSweeps, nRays += q.nRays, nCpl += q.nCpl;
      std::memcpy(t.Ranked, ranked, sizeof ranked);
      compare_words(chk, &t, c.post_dump("t"), sizeof t, "targeting", f);
    }
    std::printf("%s: %zu issue calls, %d records issued, %d sweeps, %d rays, %d custom launch sweeps\n", dir.c_str(),
                issues.size(), nRecs, nSweeps, nRays, nCpl);

    int nHelp = 0;
    for (auto& c : rec.calls("pi_origin")) {
      auto v = load<TargetingView>(c.pre_dump("view"));
      eq_vec(chk, SweepOrigin(v, c.pre_regs().xmm_f(2)), vec(c.post_dump("out")), "sweep origin", c.frame);
      nHelp++;
    }
    for (auto& c : rec.calls("pi_aim")) {
      Vec3 got = AimSample(vec(c.pre_dump("o")), vec(c.pre_dump("p")), c.pre_regs().xmm_f(3), 0.6f);
      eq_vec(chk, got, vec(c.post_dump("out")), "aim sample", c.frame);
      nHelp++;
    }
    for (auto& c : rec.calls("pi_lift")) {
      Vec3 got = LiftSample(vec(c.pre_dump("o")), vec(c.pre_dump("p")), vec(c.pre_dump("n")), vec(c.pre_dump("v")));
      eq_vec(chk, got, vec(c.post_dump("out")), "lift sample", c.frame);
      nHelp++;
    }
    for (auto& c : rec.calls("pi_closest")) {
      float s, sc;
      Vec3 got = ledge::ClosestOnSegment(vec(c.pre_dump("a")), vec(c.pre_dump("b")), vec(c.pre_dump("p")), &s, &sc);
      eq_vec(chk, got, vec(c.post_dump("out")), "closest point", c.frame);
      nHelp++;
    }

    auto changes = rec.calls("pi_change");
    auto msgs = rec.calls("pi_msg");
    std::vector<ts::Call> pays[4] = {rec.calls("pi_pay1"), rec.calls("pi_pay2"), rec.calls("pi_pay3"),
                                     rec.calls("pi_pay4")};
    int nPosts = 0, nChanged = 0;
    for (auto& c : changes) {
      uint64_t f = c.frame;
      auto t = load<PerchTargeting>(c.pre_dump("t"));
      uint32_t lastBefore = t.LastTargetId;
      ChangeReplay q;
      q.chk = &chk, q.frame = f, q.base = base;
      q.msg = inside(msgs, c);
      for (int k = 0; k < 4; k++) q.pay[k] = inside(pays[k], c);
      UpdateTargetChange(t, c.pre_regs().xmm_f(1), q);
      if (!q.msg.empty() || !q.pay[0].empty() || !q.pay[1].empty() || !q.pay[2].empty() || !q.pay[3].empty())
        fail(f, "recorded messages left over");
      nPosts += q.nPosts, nChanged += t.LastTargetId != lastBefore;
      compare_words(chk, &t, c.post_dump("t"), sizeof t, "change targeting", f);
    }
    std::printf("%s: %d helper calls, %zu change updates (%d target changes, %d messages)\n", dir.c_str(), nHelp,
                changes.size(), nChanged, nPosts);

    auto setups = rec.calls("pi_setup");
    auto cfg = rec.calls("pi_cfg"), pos = rec.calls("pi_pos"), range = rec.calls("pi_range");
    auto angle = rec.calls("pi_angle"), flag = rec.calls("pi_flag22"), vel = rec.calls("pi_vel");
    auto lockent = rec.calls("pi_lockent"), hunter = rec.calls("pi_hunter");
    int nAlt = 0, nLock = 0;
    for (auto& c : setups) {
      uint64_t f = c.frame;
      auto t = load<PerchTargeting>(c.pre_dump("t"));
      auto view = load<TargetingView>(c.pre_dump("view"));
      SetupReplay q;
      q.chk = &chk, q.frame = f;
      q.cfg = inside(cfg, c), q.pos = inside(pos, c), q.range = inside(range, c), q.angle = inside(angle, c);
      q.flag = inside(flag, c), q.vel = inside(vel, c), q.lockent = inside(lockent, c), q.hunter = inside(hunter, c);
      SetupTargeting(t, view, c.pre_regs().xmm_f(1), q);
      if (!q.cfg.empty() || !q.pos.empty() || !q.range.empty() || !q.angle.empty() || !q.flag.empty() ||
          !q.vel.empty() || !q.lockent.empty() || !q.hunter.empty())
        fail(f, "recorded setup calls left over");
      nAlt += t.AltBuilder, nLock += t.Lock;
      compare_words(chk, &t, c.post_dump("t"), sizeof t, "setup targeting", f);
    }
    std::printf("%s: %zu setup calls (%d alternate builder, %d locked)\n", dir.c_str(), setups.size(), nAlt, nLock);
    if (issues.empty() && changes.empty() && setups.empty()) continue;
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_issue: no issue calls in the test set\n");
    return 1;
  }
  return rc;
}
