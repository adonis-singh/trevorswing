// Recorded check of port/wallprobe on harness/hook/specs/testset/wallprobe.spec sessions. Every recorded call is
// replayed with the engine's own answers (actor position, hero config, request handles, results with their hits,
// entity ids, live checks, the lane direction, the immediate sweep):
//   clear    0xf56700: requests and the post state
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
#include <iterator>
#include <memory>
#include <set>
#include <string>

#include "msm2/wallprobe.h"
#include "rec_world.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallprobe;
using namespace wallrec;

namespace {

// Engine calls the probe makes, answered from the recording.
constexpr const char* kEngine[] = {"pi_ray",   "pi_sweep",  "wp_capsule", "wp_now",      "sel_result",
                                   "dh_ready", "zip_cq_id", "wrx_pos",    "wr_cfg_dd60", "wp_lane"};

constexpr size_t kBase = 0x48, kSize = sizeof(WallContourProbe) - kBase;
constexpr size_t kContourLo = offsetof(WallContourProbe, contour), kContourHi = offsetof(WallContourProbe, clearHandle);

uint8_t* bytes(WallContourProbe& p) { return reinterpret_cast<uint8_t*>(&p); }
void load(WallContourProbe& p, std::span<const uint8_t> st) { std::memcpy(bytes(p) + kBase, st.data(), kSize); }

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

struct Session {
  std::vector<ts::Call> clears, collects, walls, issues;
  std::vector<std::vector<ts::Call>> engine;
  std::vector<std::vector<const ts::Call*>> clearKids, collectKids, issueKids;
  explicit Session(const ts::Recording& r)
      : clears(r.calls("wp_clear")), collects(r.calls("wp_collect")), walls(r.calls("wp_wall")),
        issues(r.calls("wp_issue")) {
    std::vector<const std::vector<ts::Call>*> lists;
    for (const char* h : kEngine) engine.push_back(r.calls(h));
    for (auto& e : engine) lists.push_back(&e);
    clearKids = children(clears, lists);
    collectKids = children(collects, lists);
    issueKids = children(issues, lists);
  }
  // The wall update inside an issue.
  const ts::Call* wall_in(const ts::Call& c) const {
    for (auto& x : walls)
      if (inside(x, c)) return &x;
    return nullptr;
  }
};

struct Stats {
  uint64_t active = 0, timed = 0, results = 0, hits = 0, entitySkips = 0, clearActive = 0, external = 0,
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
    load(*p, c.pre_dump("st"));
    RecWorld w(k, c, S.clearKids[i]);
    w.radius = ts::at<float>(c.pre_dump("rad"), 0);
    update_clearance(*p, w, c.pre_regs().xmm_f(1));
    w.finish("clearance engine calls");
    compare(k, *p, c.post_dump("st"), true, "clearance state", c.frame);
    st.clearActive += c.pre_dump("st")[0x1ca5 - kBase] || c.pre_dump("st")[0x1ca6 - kBase];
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
    const ts::Call* wall = S.wall_in(c);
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
    const ts::Call* wall = o.kind == 2 ? S.wall_in(c) : nullptr;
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

  std::printf("%s: %zu clearances (%llu active), %zu collects (%llu results, %llu hits, %llu id lookups "
              "of map hits, %llu with a valid wall), %zu wall updates (%llu active, %llu timed), %zu issues (%llu with "
              "fan A), chain over %llu calls with %llu external writes (%llu to the contours)\n",
              s.c_str(), S.clears.size(), (unsigned long long)st.clearActive, S.collects.size(),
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
    std::set<std::string> keep = {"wp_clear", "wp_collect", "wp_wall", "wp_issue"};
    keep.insert(std::begin(kEngine), std::end(kEngine));
    ts::Recording rec = ts::Recording::load(dir, keep);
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
