// Recorded world queries of the perch targeting pieces in port/launch/issue.cpp (tests/launch/issue_test.cpp,
// tests/launch/frame_test.cpp): each replay pops the hooks recorded inside the replayed call, in call order,
// and checks the arguments the port passes.
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>

#include "msm2/launch_issue.h"
#include "recording.h"

namespace issue_replay {

using namespace msm2;
using namespace msm2::launch;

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

inline Vec3 vec(std::span<const uint8_t> d) { return {ts::at<float>(d, 0), ts::at<float>(d, 4), ts::at<float>(d, 8)}; }

[[noreturn]] inline void fail(uint64_t frame, const char* what) {
  std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
  std::abort();
}

inline bool dump_ok(const ts::Call& c, int phase, const char* label) {
  for (auto& d : c.hook->dumps)
    if (d.phase == phase && d.label == label)
      for (auto& x : (phase ? c.post : c.pre)->dumps)
        if (x.id == d.id) return x.ok;
  fail(c.frame, "dump not in spec");
}

inline const ts::CallRecord* g_base;
inline size_t pre_ix(const ts::Call& c) { return c.pre - g_base; }
inline size_t post_ix(const ts::Call& c) { return (c.post ? c.post : c.pre) - g_base; }
inline uint64_t ret_rva(const ts::Call& c, uint64_t base) { return ts::at<uint64_t>(c.pre_dump("ret"), 0) - base; }

inline std::deque<const ts::Call*> inside(const std::vector<ts::Call>& cs, const ts::Call& outer) {
  std::deque<const ts::Call*> r;
  for (auto& c : cs)
    if (c.pre->tid == outer.pre->tid && pre_ix(c) > pre_ix(outer) && pre_ix(c) < post_ix(outer)) r.push_back(&c);
  return r;
}

inline std::deque<const ts::Call*> merged(std::deque<const ts::Call*> a, const std::deque<const ts::Call*>& b) {
  a.insert(a.end(), b.begin(), b.end());
  std::sort(a.begin(), a.end(), [](auto x, auto y) { return pre_ix(*x) < pre_ix(*y); });
  return a;
}

inline const ts::Call* pop(std::deque<const ts::Call*>& q, uint64_t frame, const char* what) {
  if (q.empty()) fail(frame, what);
  const ts::Call* c = q.front();
  q.pop_front();
  return c;
}

inline void eq_vec(ts::Checker& chk, const Vec3& got, const Vec3& want, const char* what, uint64_t f) {
  chk.eq_f32(got.x, want.x, what, f);
  chk.eq_f32(got.y, want.y, what, f);
  chk.eq_f32(got.z, want.z, what, f);
}

inline void eq_u64(ts::Checker& chk, uint64_t got, uint64_t want, const char* what, uint64_t f) {
  chk.eq_u32((uint32_t)got, (uint32_t)want, what, f);
  chk.eq_u32((uint32_t)(got >> 32), (uint32_t)(want >> 32), what, f);
}

inline void compare_words(ts::Checker& chk, const void* got, std::span<const uint8_t> want, size_t n, const char* name,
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
inline int comp_site(uint64_t rva) {
  if (rva == 0x10c10d2 || rva == 0x10c10dd) return 0;
  if (rva == 0x10c111b || rva == 0x10c112a) return 1;
  if (rva == 0x145718c || rva == 0x1457197) return 2;
  return -1;
}

// Hooks pb_comp / pb_comp2 (issue call sites only), pi_cplign, pi_ign, pi_unign, pi_cplact, pi_cplent, pi_sweep,
// pi_ray.
struct IssueReplay final : IssueQueries {
  ts::Checker* chk;
  uint64_t frame, base;
  std::deque<const ts::Call*> comp, cplign, ign, unign, cplact, cplent, sweep, ray;
  bool issueSite = true;  // the next entity lookup is the issue's (else 0x1457130's)
  const ts::Call* lastEnt = nullptr;
  LaunchShape shape;
  int nSweeps = 0, nRays = 0, nCpl = 0;

  bool empty() const {
    return comp.empty() && cplign.empty() && ign.empty() && unign.empty() && cplact.empty() && cplent.empty() &&
           sweep.empty() && ray.empty();
  }
  uint64_t Entity(uint32_t) override {
    int site = issueSite ? 0 : 2;
    issueSite = !issueSite;
    return !comp.empty() && comp_site(ret_rva(*comp.front(), base)) == site;
  }
  uint64_t Component(uint64_t, uint32_t cls) override {
    auto c = pop(comp, frame, "no component lookup");
    int site = comp_site(ret_rva(*c, base));
    int want = cls == kClassCustomPointLaunch ? 0 : cls == kClassLedgePathCylinderCrawl ? 1 : 2;
    if (site != want) fail(frame, "component lookup from another call site");
    uint64_t r = c->post_regs().rax;
    if (site == 0 && r) issueSite = true;
    return r;
  }
  uint64_t CustomLaunchIgnore(uint64_t) override { return pop(cplign, frame, "no 0xf981d0 call")->post_regs().rax; }
  bool CustomLaunchActive(uint64_t) override {
    return (pop(cplact, frame, "no 0xf98540 call")->post_regs().rax & 0xff) != 0;
  }
  uint64_t CustomLaunchEntity(uint64_t) override {
    lastEnt = pop(cplent, frame, "no 0xf98190 call");
    return lastEnt->post_regs().rax;
  }
  const LaunchShape* Shape(uint64_t) override {
    if (!dump_ok(*lastEnt, 1, "shape")) return nullptr;
    shape = load<LaunchShape>(lastEnt->post_dump("shape"));
    nCpl++;
    return &shape;
  }
  void Ignore(uint64_t obj) override {
    eq_u64(*chk, obj, pop(ign, frame, "no 0x2bd6bc0 call")->pre_regs().rdx, "ignore object", frame);
  }
  void Unignore(uint64_t obj) override {
    eq_u64(*chk, obj, pop(unign, frame, "no 0x2bd7300 call")->pre_regs().rdx, "unignore object", frame);
  }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
    auto c = pop(sweep, frame, "no Coll_IssueSweep call");
    eq_vec(*chk, from, vec(c->pre_dump("from")), "sweep from", frame);
    eq_vec(*chk, to, vec(c->pre_dump("to")), "sweep to", frame);
    chk->eq_f32(radius, ts::at<float>(c->pre_dump("rad"), 0), "sweep radius", frame);
    nSweeps++;
    return ts::at<uint32_t>(c->post_dump("h"), 0);
  }
  uint32_t Ray(const Vec3& from, const Vec3& to) override {
    auto c = pop(ray, frame, "no Coll_IssueRay call");
    eq_vec(*chk, from, vec(c->pre_dump("from")), "ray from", frame);
    eq_vec(*chk, to, vec(c->pre_dump("to")), "ray to", frame);
    nRays++;
    return ts::at<uint32_t>(c->post_dump("h"), 0);
  }
};

constexpr uint32_t kHashes[4] = {0xba97209d, 0xe6500e4c, 0xca101019, 0xbcb32d6a};
constexpr uint64_t kMsgRet[4] = {0x10c5614, 0x10c56d9, 0x10c577f, 0x10c5839};

// Hooks pi_msg and the payload hooks pi_pay1..4.
struct ChangeReplay final : ChangeQueries {
  ts::Checker* chk;
  uint64_t frame, base;
  std::deque<const ts::Call*> msg, pay[4];
  int nPosts = 0;

  bool empty() const { return msg.empty() && pay[0].empty() && pay[1].empty() && pay[2].empty() && pay[3].empty(); }
  bool Entity(uint32_t) override { return !msg.empty() && ret_rva(*msg.front(), base) == kMsgRet[0]; }
  void Post(uint32_t hash, uint32_t a138, uint32_t a13c, uint32_t n13c) override {
    int k = 0;
    while (kHashes[k] != hash) k++;
    auto c = pop(msg, frame, "no message call");
    if (ret_rva(*c, base) != kMsgRet[k]) fail(frame, "message from another call site");
    chk->eq_u32(hash, (uint32_t)c->pre_regs().rdx, "message hash", frame);
    auto m = pop(pay[k], frame, "no message payload")->pre_dump("m");
    chk->eq_u32(a138, ts::at<uint32_t>(m, 0), "message +0x138", frame);
    for (uint32_t i = 0; i < n13c; i++)
      chk->eq_u32(a13c >> (8 * i) & 0xff, ts::at<uint8_t>(m, 4 + i), "message +0x13c", frame);
    nPosts++;
  }
};

// Hooks pi_cfg, pi_pos, pi_range, pi_angle, pi_flag22, pi_vel, pi_lockent, pi_hunter.
struct SetupReplay final : SetupQueries {
  ts::Checker* chk;
  uint64_t frame;
  std::deque<const ts::Call*> cfg, pos, range, angle, flag, vel, lockent, hunter;
  PerchRangeData r;
  PerchAngleData a;

  bool empty() const {
    return cfg.empty() && pos.empty() && range.empty() && angle.empty() && flag.empty() && vel.empty() &&
           lockent.empty() && hunter.empty();
  }
  uint64_t Config() override { return pop(cfg, frame, "no 0x107e2d0 call")->post_regs().rax; }
  Vec3 ActorPosition() override { return vec(pop(pos, frame, "no actor position call")->post_dump("p")); }
  const PerchRangeData& RangeData(const Vec3& p, uint32_t mode) override {
    auto c = pop(range, frame, "no 0x107d590 call");
    eq_vec(*chk, p, vec(c->pre_dump("pos")), "range data position", frame);
    chk->eq_u32(mode, (uint32_t)c->pre_regs().r8, "range data mode", frame);
    return r = load<PerchRangeData>(c->post_dump("d"));
  }
  const PerchAngleData& AngleData(const Vec3& p, uint32_t mode) override {
    auto c = pop(angle, frame, "no 0x107d480 call");
    eq_vec(*chk, p, vec(c->pre_dump("pos")), "angle data position", frame);
    chk->eq_u32(mode, (uint32_t)c->pre_regs().r8, "angle data mode", frame);
    return a = load<PerchAngleData>(c->post_dump("d"));
  }
  bool OnlyFlag22() override { return (pop(flag, frame, "no 0xfa5000 call")->post_regs().rax & 0xff) != 0; }
  Vec3 Velocity() override { return vec(pop(vel, frame, "no velocity")->pre_dump("v")); }
  bool Entity(uint32_t) override {
    if (lockent.empty()) return false;
    lockent.pop_front();
    return true;
  }
  void HunterRange(float rr) override {
    if (hunter.empty()) return;
    auto c = pop(hunter, frame, "no 0xfa2420 call");
    chk->eq_f32(rr, c->pre_regs().xmm_f(1), "hunter range", frame);
    chk->eq_u32(1, (uint32_t)(c->pre_regs().r8 & 0xff), "hunter range flag", frame);
  }
};

// Hooks pm_list, pm_comp, pm_ent, pb_comp / pb_comp2 (markup call sites), pm_set, pm_world, pm_ins. Inserts go
// through InsertRanked after the candidate is compared with the recorded one.
struct MarkupReplay final : MarkupQueries {
  ts::Checker* chk;
  uint64_t frame;
  std::deque<const ts::Call*> list, comp, ent, lp, set, world, ins;
  const ts::Call* cur = nullptr;
  const ts::Call* curEnt = nullptr;
  const ts::Call* curLp = nullptr;
  ZipToPerchMarkup m;
  LedgePathComponent lpc;
  int nMarkups = 0, nInserts = 0;

  bool empty() const {
    return list.empty() && comp.empty() && ent.empty() && lp.empty() && set.empty() && world.empty() && ins.empty();
  }
  uint32_t MarkupCount() override { return ts::at<uint32_t>(pop(list, frame, "no 0x2cf8190 call")->post_dump("list"), 8); }
  const ZipToPerchMarkup& Markup(uint32_t) override {
    cur = pop(comp, frame, "no 0x29bd7b0 call");
    nMarkups++;
    return m = load<ZipToPerchMarkup>(cur->post_dump("comp"));
  }
  bool OwnerActive(uint64_t) override { return ts::at<uint8_t>(cur->post_dump("owner"), 0x10) & 1; }
  Vec3 OwnerPosition(uint64_t) override {
    return vec(dump_ok(*cur, 1, "pos") ? cur->post_dump("pos") : cur->post_dump("def"));
  }
  uint64_t Entity(uint32_t id) override {
    curEnt = pop(ent, frame, "no 0x28a8970 call");
    chk->eq_u32(id, ts::at<uint32_t>(curEnt->pre_dump("id"), 0), "markup entity id", frame);
    return curEnt->post_regs().rax;
  }
  uint64_t LedgePath(uint64_t) override {
    curLp = pop(lp, frame, "no LedgePath lookup");
    return curLp->post_regs().rax;
  }
  const LedgePathComponent& Component(uint64_t) override { return lpc = load<LedgePathComponent>(curLp->post_dump("comp")); }
  uint32_t EntityId(uint64_t) override {
    auto d = curEnt->post_dump("idw");
    return uint32_t(ts::at<uint16_t>(d, 0) & 0x7ff) << 20 | (ts::at<uint32_t>(d, 4) & 0xfffff);
  }
  void SetLedge(ledge::Entry& e, uint64_t, float t) override {
    auto c = pop(set, frame, "no 0xfaa0a0 call");
    chk->eq_f32(t, c->pre_regs().xmm_f(2), "markup ledge t", frame);
    e = load<ledge::Entry>(c->post_dump("e"));
  }
  Mat4 OwnerWorld(uint64_t) override { return load<Mat4>(pop(world, frame, "no 0x3967b0 call")->post_dump("m")); }
  void Insert(PerchTargeting& t, const PerchRecord& r) override {
    compare_words(*chk, &r, pop(ins, frame, "no 0x10becc0 call")->pre_dump("cand"), sizeof r, "markup record", frame);
    InsertRanked(t.Records, t.Count, r, 10);
    nInserts++;
  }
};

// Hooks sel_ready, sel_result, sel_kind, sel_hit, sel_hitpos (launch.spec).
struct SweepReplay final : SweepQueries {
  ts::Checker* chk;
  uint64_t frame;
  std::deque<const ts::Call*> ready, result, kind, hit, hitpos;
  CollHitInfo hitBuf;

  bool empty() const { return ready.empty() && result.empty() && kind.empty() && hit.empty() && hitpos.empty(); }
  const ts::Call* popFor(std::deque<const ts::Call*>& q, uint64_t res, const char* what) {
    auto c = pop(q, frame, what);
    if (c->pre_regs().rcx != res) fail(frame, "collision result argument");
    return c;
  }
  bool Ready(uint32_t sweep) override {
    auto c = pop(ready, frame, "no 0x2beead0 call");
    chk->eq_u32(sweep, ts::at<uint32_t>(c->pre_dump("h"), 0), "ready sweep handle", frame);
    return (c->post_regs().rax & 0xff) != 0;
  }
  uint64_t Result(uint32_t sweep) override {
    auto c = pop(result, frame, "no Coll_GetResult call");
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
  Vec3 HitPos(uint64_t res) override { return vec(popFor(hitpos, res, "no CollResult_HitPosition call")->post_dump("pos")); }
};

}  // namespace issue_replay
