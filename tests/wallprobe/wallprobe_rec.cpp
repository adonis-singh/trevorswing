// Recorded check of port/wallprobe on harness/hook/specs/testset/wallprobe.spec sessions. Every recorded call is
// replayed with the engine's own answers (actor position, hero config, request handles, results with their hits,
// entity ids, live checks, the lane direction, the immediate sweep):
//   clear    0xf56700: requests, results and the state at the next collect on the thread
//   collect  0xf4fd90: results and the post state (contours +0x1a18..+0x1c70 excluded: 0xf55640 is not ported)
//   wall     0xf56fe0: basis taken from the post state (the wall state components are host input)
//   issue    0xf56370 after its 0xf56fe0: requests and the post state
//   chain    the port's own state carried through the calls in order; bytes another system wrote in between are
//            counted and taken from the recording.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>

#include "msm2/wallprobe.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallprobe;

namespace {

constexpr size_t kBase = 0x48, kSize = sizeof(WallContourProbe) - kBase;
constexpr size_t kContourLo = offsetof(WallContourProbe, contour), kContourHi = offsetof(WallContourProbe, clearHandle);

std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }
uint8_t* bytes(WallContourProbe& p) { return reinterpret_cast<uint8_t*>(&p); }
void load(WallContourProbe& p, std::span<const uint8_t> st) { std::memcpy(bytes(p) + kBase, st.data(), kSize); }

bool inside(const ts::Call& inner, const ts::Call& outer) {
  return inner.pre > outer.pre && inner.pre < outer.post && inner.pre->tid == outer.pre->tid;
}

std::vector<std::vector<const ts::Call*>> children(const std::vector<ts::Call>& outer,
                                                   const std::vector<const std::vector<ts::Call>*>& lists) {
  std::vector<std::vector<const ts::Call*>> out(outer.size());
  for (auto* l : lists) {
    size_t j = 0;
    for (size_t i = 0; i < outer.size(); i++) {
      while (j < l->size() && (*l)[j].pre < outer[i].pre) j++;
      while (j < l->size() && inside((*l)[j], outer[i])) out[i].push_back(&(*l)[j++]);
    }
  }
  for (auto& v : out) std::sort(v.begin(), v.end(), [](auto* a, auto* b) { return a->pre < b->pre; });
  return out;
}

void compare(ts::Checker& k, WallContourProbe& got, std::span<const uint8_t> want, bool contours, const char* what,
             uint64_t f) {
  const uint8_t* g = bytes(got) + kBase;
  if (contours) {
    k.eq_bytes(span_of(g, kSize), want, what, f);
    return;
  }
  k.eq_bytes(span_of(g, kContourLo - kBase), want.subspan(0, kContourLo - kBase), what, f);
  k.eq_bytes(span_of(g + kContourHi - kBase, kSize - (kContourHi - kBase)), want.subspan(kContourHi - kBase), what, f);
}

struct RecWorld final : World {
  ts::Checker& k;
  const ts::Call& c;
  const std::vector<const ts::Call*>& kids;
  size_t next = 0;
  float radius = 0.0f;
  std::deque<std::array<uint8_t, 0x100>> configs;
  std::deque<std::array<Hit, 4>> hits;
  std::deque<HitList> lists;
  uint64_t entitySkips = 0;
  RecWorld(ts::Checker& k, const ts::Call& c, const std::vector<const ts::Call*>& kids) : k(k), c(c), kids(kids) {}

  // The engine reads the entity id of every hit it uses; the port asks only for handles with a generation byte
  // (the others are 0 without a lookup), so recorded lookups the port skips must have returned 0.
  void skip_entities() {
    while (next < kids.size() && kids[next]->hook->name == "zip_cq_id") {
      k.eq_u32(ts::at<uint32_t>(kids[next]->post_dump("id"), 0), 0, "skipped entity lookup id", c.frame);
      next++, entitySkips++;
    }
  }
  const ts::Call& pop(const char* hook) {
    if (std::strcmp(hook, "zip_cq_id")) skip_entities();
    if (next == kids.size() || kids[next]->hook->name != hook) {
      std::fprintf(stderr, "%s frame %llu: port calls %s, recording has %s\n", c.hook->name.c_str(),
                   (unsigned long long)c.frame, hook, next == kids.size() ? "nothing" : kids[next]->hook->name.c_str());
      std::exit(1);
    }
    return *kids[next++];
  }
  void finish(const char* what) {
    skip_entities();
    k.eq_u32(uint32_t(next), uint32_t(kids.size()), what, c.frame);
  }
  HitList* list(const ts::Call& r) {
    if (!r.post_regs().rax) return nullptr;
    HitList l = ts::at<HitList>(r.post_dump("hl"), 0);
    if (l.count > 4) {
      std::fprintf(stderr, "frame %llu: result with %u hits\n", (unsigned long long)c.frame, l.count);
      std::exit(1);
    }
    auto& h = hits.emplace_back();
    std::memcpy(h.data(), r.post_dump("hits").data(), l.count * sizeof(Hit));
    l.hits = h.data();
    return &lists.emplace_back(l);
  }
  void eq_vec(const Vec3& got, const ts::Call& r, const char* label, const char* what) {
    k.eq_bytes(span_of(&got, 12), r.pre_dump(label), what, c.frame);
  }

  Vec3 actorPosition() override { return ts::at<Vec3>(pop("wrx_pos").post_dump("pos"), 0); }
  const uint8_t* heroConfig() override {
    auto& cfg = configs.emplace_back();
    std::memcpy(cfg.data(), pop("wr_cfg_dd60").post_dump("ret").data(), cfg.size());
    return cfg.data();
  }
  uint32_t ray(const Vec3& from, const Vec3& to, const Filter&, uint8_t) override {
    const ts::Call& r = pop("pi_ray");
    eq_vec(from, r, "from", "ray from");
    eq_vec(to, r, "to", "ray to");
    return ts::at<uint32_t>(r.post_dump("h"), 0);
  }
  uint32_t sweep(const Vec3& from, const Vec3& to, float rad, const Filter&) override {
    const ts::Call& r = pop("pi_sweep");
    eq_vec(from, r, "from", "sweep from");
    eq_vec(to, r, "to", "sweep to");
    k.eq_bytes(span_of(&rad, 4), r.pre_dump("rad"), "sweep radius", c.frame);
    return ts::at<uint32_t>(r.post_dump("h"), 0);
  }
  uint32_t capsule(const Vec3& a, const Vec3& b, float rad, const Vec3& move, const Filter&) override {
    const ts::Call& r = pop("wp_capsule");
    eq_vec(a, r, "a", "capsule a");
    eq_vec(b, r, "b", "capsule b");
    eq_vec(move, r, "move", "capsule move");
    k.eq_bytes(span_of(&rad, 4), r.pre_dump("rad"), "capsule radius", c.frame);
    return ts::at<uint32_t>(r.post_dump("h"), 0);
  }
  HitList* result(uint32_t& h) override {
    const ts::Call& r = pop("sel_result");
    k.eq_u32(h, ts::at<uint32_t>(r.pre_dump("h"), 0), "result handle", c.frame);
    h = ts::at<uint32_t>(r.post_dump("h"), 0);
    return list(r);
  }
  uint32_t entity(uint32_t) override { return ts::at<uint32_t>(pop("zip_cq_id").post_dump("id"), 0); }
  Vec3 lane(const Vec3& normal, float) override {
    const ts::Call& r = pop("wp_lane");
    eq_vec(normal, r, "n", "lane normal");
    return ts::at<Vec3>(r.post_dump("out"), 0);
  }
  bool live(uint32_t h) override {
    const ts::Call& r = pop("dh_ready");
    k.eq_u32(h, ts::at<uint32_t>(r.pre_dump("h"), 0), "live handle", c.frame);
    return r.post_regs().rax & 0xff;
  }
  HitList* sweepNow(const Vec3& from, const Vec3& to, float rad, const Filter&) override {
    const ts::Call& r = pop("wp_now");
    eq_vec(from, r, "from", "immediate sweep from");
    eq_vec(to, r, "to", "immediate sweep to");
    k.eq_bytes(span_of(&rad, 4), r.pre_dump("rad"), "immediate sweep radius", c.frame);
    return list(r);
  }
  float moverRadius() override { return radius; }
  Vec3 platformPoint(uint32_t, const Vec3&) override { std::abort(); }  // WallHunter only; not in these recordings
};

struct Session {
  std::vector<ts::Call> clears, collects, walls, issues;
  std::vector<std::vector<ts::Call>> engine;
  std::vector<std::vector<const ts::Call*>> clearKids, collectKids, issueKids;
  explicit Session(const ts::Recording& r)
      : clears(r.calls("wp_clear")), collects(r.calls("wp_collect")), walls(r.calls("wp_wall")),
        issues(r.calls("wp_issue")) {
    std::vector<const std::vector<ts::Call>*> lists;
    for (const char* h : {"pi_ray", "pi_sweep", "wp_capsule", "wp_now", "sel_result", "dh_ready", "zip_cq_id",
                          "wrx_pos", "wr_cfg_dd60", "wp_lane"})
      engine.push_back(r.calls(h));
    for (auto& e : engine) lists.push_back(&e);
    clearKids = children(clears, lists);
    collectKids = children(collects, lists);
    issueKids = children(issues, lists);
  }
  // The call of `list` on the same thread that starts first after `c` returns (the collect after a clearance) or
  // inside `c` (the wall update inside an issue).
  const ts::Call* after(const std::vector<ts::Call>& list, const ts::Call& c, bool within) const {
    for (auto& x : list)
      if (x.pre->tid == c.pre->tid && (within ? inside(x, c) : x.pre > c.post)) return &x;
    return nullptr;
  }
};

struct Stats {
  uint64_t active = 0, timed = 0, results = 0, hits = 0, entitySkips = 0, clearNoCollect = 0, external = 0,
           externalContour = 0, chain = 0, wallValid = 0, fanA = 0;
};

WallBasis basis_from(const WallContourProbe& pre, const WallContourProbe& post) {
  WallBasis b{};
  b.active = post.active;
  b.up = post.up;
  b.rawNormal = post.rawNormal;
  b.offset = post.offset;
  b.laneAngle = post.laneAngle;
  b.x84 = post.x84;
  b.timed = post.wallTimeOn && (!pre.wallTimeOn || std::memcmp(&pre.wallTime, &post.wallTime, 4));
  return b;
}

int test_session(const ts::Recording& rec, const std::string& s) {
  ts::Checker k{s};
  Session S(rec);
  Stats st;
  auto p = std::make_unique<WallContourProbe>();
  auto q = std::make_unique<WallContourProbe>();

  for (size_t i = 0; i < S.clears.size(); i++) {
    const ts::Call& c = S.clears[i];
    const ts::Call* next = S.after(S.collects, c, false);
    if (!next || next->frame != c.frame) {
      st.clearNoCollect++;
      continue;
    }
    load(*p, c.pre_dump("st"));
    RecWorld w(k, c, S.clearKids[i]);
    w.radius = ts::at<float>(c.pre_dump("rad"), 0);
    update_clearance(*p, w, c.pre_regs().xmm_f(1));
    w.finish("clearance engine calls");
    compare(k, *p, next->pre_dump("st"), true, "clearance state", c.frame);
  }
  for (size_t i = 0; i < S.collects.size(); i++) {
    const ts::Call& c = S.collects[i];
    load(*p, c.pre_dump("st"));
    RecWorld w(k, c, S.collectKids[i]);
    collect_all(*p, w);
    w.finish("collect engine calls");
    compare(k, *p, c.post_dump("st"), false, "collect state", c.frame);
    st.results += w.lists.size() + std::count_if(S.collectKids[i].begin(), S.collectKids[i].end(), [](auto* x) {
                    return x->hook->name == "sel_result" && !x->post_regs().rax;
                  });
    for (auto& l : w.lists) st.hits += l.count;
    st.entitySkips += w.entitySkips;
    st.wallValid += p->valid;
  }
  for (auto& c : S.walls) {
    load(*p, c.pre_dump("st"));
    load(*q, c.post_dump("st"));
    const WallBasis b = basis_from(*p, *q);
    set_wall(*p, b, c.pre_regs().xmm_f(1));
    compare(k, *p, c.post_dump("st"), true, "wall state", c.frame);
    st.active += b.active, st.timed += b.timed;
  }
  for (size_t i = 0; i < S.issues.size(); i++) {
    const ts::Call& c = S.issues[i];
    const ts::Call* wall = S.after(S.walls, c, true);
    if (!wall) {
      std::fprintf(stderr, "frame %llu: issue without a wall update\n", (unsigned long long)c.frame);
      std::exit(1);
    }
    load(*p, wall->post_dump("st"));
    RecWorld w(k, c, S.issueKids[i]);
    issue_frame(*p, w);
    w.finish("issue engine calls");
    compare(k, *p, c.post_dump("st"), true, "issue state", c.frame);
    st.fanA += p->fanAPending;
  }

  // Chain: clear (+ its collect), collect, wall (+ its issue) in call order on the port's own state. The clearance
  // is carried into its collect; the wall update and the issue are one step (issue post state).
  struct Step {
    const ts::Call* c;
    size_t i;
    int kind;  // 0 clear, 1 collect, 2 issue
  };
  std::vector<Step> order;
  for (size_t i = 0; i < S.clears.size(); i++) order.push_back({&S.clears[i], i, 0});
  for (size_t i = 0; i < S.collects.size(); i++) order.push_back({&S.collects[i], i, 1});
  for (size_t i = 0; i < S.issues.size(); i++) order.push_back({&S.issues[i], i, 2});
  std::sort(order.begin(), order.end(), [](auto& a, auto& b) { return a.c->pre < b.c->pre; });
  bool have = false;
  for (const Step& o : order) {
    const ts::Call& c = *o.c;
    const ts::Call* wall = o.kind == 2 ? S.after(S.walls, c, true) : nullptr;
    const std::span<const uint8_t> pre = o.kind == 2 ? wall->pre_dump("st") : c.pre_dump("st");
    if (!have) {
      load(*p, pre);
      have = true;
    }
    const uint8_t* g = bytes(*p) + kBase;
    if (std::memcmp(g, pre.data(), kContourLo - kBase) ||
        std::memcmp(g + kContourHi - kBase, pre.data() + kContourHi - kBase, kSize - (kContourHi - kBase)))
      st.external++;
    if (std::memcmp(g + kContourLo - kBase, pre.data() + kContourLo - kBase, kContourHi - kContourLo))
      st.externalContour++;
    load(*p, pre);
    if (o.kind == 0) {
      RecWorld w(k, c, S.clearKids[o.i]);
      w.radius = ts::at<float>(c.pre_dump("rad"), 0);
      update_clearance(*p, w, c.pre_regs().xmm_f(1));
    } else if (o.kind == 1) {
      RecWorld w(k, c, S.collectKids[o.i]);
      collect_all(*p, w);
      std::memcpy(bytes(*p) + kContourLo, c.post_dump("st").data() + kContourLo - kBase, kContourHi - kContourLo);
    } else {
      load(*q, wall->post_dump("st"));
      set_wall(*p, basis_from(*p, *q), wall->pre_regs().xmm_f(1));
      RecWorld w(k, c, S.issueKids[o.i]);
      issue_frame(*p, w);
    }
    st.chain++;
  }

  std::printf("%s: %zu clearances (%llu without a collect), %zu collects (%llu results, %llu hits, %llu id lookups "
              "of map hits, %llu with a valid wall), %zu wall updates (%llu active, %llu timed), %zu issues (%llu with "
              "fan A), chain over %llu calls with %llu external writes (%llu to the contours)\n",
              s.c_str(), S.clears.size(), (unsigned long long)st.clearNoCollect, S.collects.size(),
              (unsigned long long)st.results, (unsigned long long)st.hits, (unsigned long long)st.entitySkips,
              (unsigned long long)st.wallValid, S.walls.size(), (unsigned long long)st.active,
              (unsigned long long)st.timed, S.issues.size(), (unsigned long long)st.fanA,
              (unsigned long long)st.chain, (unsigned long long)st.external, (unsigned long long)st.externalContour);
  return k.report();
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recordings dir> <testset file>\n", argv[0]);
    return 2;
  }
  ts::set_game_mxcsr();
  std::vector<std::string> dirs;
  if (const char* env = std::getenv("WALLPROBE_SESSIONS")) {
    std::string s = env;
    for (size_t at = 0; at <= s.size();) {
      size_t e = s.find(',', at);
      if (e == std::string::npos) e = s.size();
      if (e > at) dirs.push_back(std::string(argv[1]) + "/" + s.substr(at, e - at));
      at = e + 1;
    }
  } else {
    dirs = ts::testset(argv[1], argv[2]);
  }
  int rc = 0;
  for (auto& dir : dirs) {
    ts::Recording rec = ts::Recording::load(dir);
    const std::string s = dir.substr(dir.rfind('/') + 1);
    if (!rec.hook_by_name("wp_collect")) {
      std::printf("%s: no wallprobe hooks\n", s.c_str());
      rc = 1;
      continue;
    }
    rc |= test_session(rec, s);
  }
  return rc;
}
