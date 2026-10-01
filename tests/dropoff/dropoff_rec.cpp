// Recorded check of port/dropoff on harness/hook/specs/testset/dropoff.spec sessions. Every recorded call is
// replayed with the engine's own answers (macro bits, velocity, probe handles, ready/result/hit position):
//   issue      AsyncRequestCollision 0xf0af60: probe segments and the post state
//   collect    0xf0c700: probe reads and the post state
//   highest    0xf0bb50 (SwingPointHunter's floor probes), nearest 0xf0b700 (swing physics via 0xf0baa0)
//   chain      the port's own state carried over the whole session (snapshot 0xf0abd0 between an issue and the
//              next collect); only the fields other systems write are taken from the recording: direction
//              request +0x438..+0x447, overrides +0x450..+0x463, direction override +0x490..+0x49f.
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>

#include "msm2/dropoff.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::dropoff;

namespace {

std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }
uint8_t* bytes(DropoffHunter& d) { return reinterpret_cast<uint8_t*>(&d); }

bool inside(const ts::Call& inner, const ts::Call& outer) {
  return inner.pre > outer.pre && inner.pre < outer.post && inner.pre->tid == outer.pre->tid;
}

// Children of each outer call, in call order (all lists are in call order).
std::vector<std::vector<const ts::Call*>> children(const std::vector<ts::Call>& outer,
                                                   std::initializer_list<const std::vector<ts::Call>*> lists) {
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

void compare_state(ts::Checker& k, const DropoffHunter& got, std::span<const uint8_t> want, const char* what,
                   uint64_t f) {
  k.eq_bytes(span_of(reinterpret_cast<const uint8_t*>(&got) + 0x50, sizeof got - 0x50), want.subspan(0x50), what, f);
}

struct RecIssue final : DropoffHost, ProbeService {
  ts::Checker& k;
  const ts::Call& c;
  const std::vector<const ts::Call*>& kids;
  size_t next = 0;
  uint32_t macro;
  float m[4][4];
  RecIssue(ts::Checker& k, const ts::Call& c, const std::vector<const ts::Call*>& kids)
      : k(k), c(c), kids(kids), macro(ts::at<uint32_t>(c.pre_dump("macro"), 0)) {
    std::memcpy(m, c.pre_dump("m").data(), 64);
  }

  const ts::Call& pop(const char* hook) {
    if (next == kids.size() || kids[next]->hook->name != hook) {
      std::fprintf(stderr, "frame %llu: port calls %s, recording has %s\n", (unsigned long long)c.frame, hook,
                   next == kids.size() ? "nothing" : kids[next]->hook->name.c_str());
      std::exit(1);
    }
    return *kids[next++];
  }
  void transform(float out[4][4]) override { std::memcpy(out, m, 64); }
  bool suspended() override { return macro & 0x14004; }
  bool swinging() override { return macro & 0x10001000; }
  Vec3 velocity() override {
    const ts::Call& v = pop("dh_vel");
    k.eq_u32(uint32_t(v.pre_regs().r8 & 0xff), 1, "issue velocity excludePlatform", c.frame);
    return ts::at<Vec3>(v.post_dump("v"), 0);
  }
  uint32_t probe(const char* hook, const float from[3], const float to[3]) {
    const ts::Call& p = pop(hook);
    k.eq_bytes(span_of(from, 12), p.pre_dump("from"), "issue probe from", c.frame);
    k.eq_bytes(span_of(to, 12), p.pre_dump("to"), "issue probe to", c.frame);
    return ts::at<uint32_t>(p.post_dump("h"), 0);
  }
  uint32_t sweep(const float from[3], const float to[3], float radius) override {
    const uint32_t h = probe("dh_sweep", from, to);
    k.eq_bytes(span_of(&radius, 4), kids[next - 1]->pre_dump("rad"), "issue sweep radius", c.frame);
    return h;
  }
  uint32_t ray(const float from[3], const float to[3]) override { return probe("dh_ray", from, to); }
  bool ready(uint32_t) const override { std::abort(); }
  bool hit(uint32_t, float[3]) const override { std::abort(); }
};

struct RecCollect final : ProbeService {
  ts::Checker& k;
  const ts::Call& c;
  const std::vector<const ts::Call*>& kids;
  mutable size_t next = 0;
  RecCollect(ts::Checker& k, const ts::Call& c, const std::vector<const ts::Call*>& kids) : k(k), c(c), kids(kids) {}

  const ts::Call& pop(const char* hook) const {
    if (next == kids.size() || kids[next]->hook->name != hook) {
      std::fprintf(stderr, "frame %llu: port calls %s, recording has %s\n", (unsigned long long)c.frame, hook,
                   next == kids.size() ? "nothing" : kids[next]->hook->name.c_str());
      std::exit(1);
    }
    return *kids[next++];
  }
  uint32_t sweep(const float*, const float*, float) override { std::abort(); }
  uint32_t ray(const float*, const float*) override { std::abort(); }
  bool ready(uint32_t h) const override {
    const ts::Call& r = pop("dh_ready");
    k.eq_u32(h, ts::at<uint32_t>(r.pre_dump("h"), 0), "collect ready handle", c.frame);
    return r.post_regs().rax & 0xff;
  }
  bool hit(uint32_t h, float pos[3]) const override {
    const ts::Call& r = pop("dh_result");
    k.eq_u32(h, ts::at<uint32_t>(r.pre_dump("h"), 0), "collect result handle", c.frame);
    if (!r.post_regs().rax) return false;
    // The game reads the hit position only for probes short of the forward distance; the port's state never
    // holds a position the game did not read, so any NaN here would show up in the state comparison.
    if (next < kids.size() && kids[next]->hook->name == "dh_hitpos") {
      std::memcpy(pos, pop("dh_hitpos").post_dump("pos").data(), 12);
    } else {
      pos[0] = pos[1] = pos[2] = NAN;
    }
    return true;
  }
};

struct Session {
  const ts::Recording& rec;
  std::vector<ts::Call> issues, collects, vel, sweeps, rays, ready, result, hitpos, high, near;
  std::vector<std::vector<const ts::Call*>> issueKids, collectKids;
  explicit Session(const ts::Recording& r)
      : rec(r), issues(r.calls("dh_issue")), collects(r.calls("dh_collect")), vel(r.calls("dh_vel")),
        sweeps(r.calls("dh_sweep")), rays(r.calls("dh_ray")), ready(r.calls("dh_ready")), result(r.calls("dh_result")),
        hitpos(r.calls("dh_hitpos")), high(r.calls("dh_high")), near(r.calls("dh_near")) {
    issueKids = children(issues, {&vel, &sweeps, &rays});
    collectKids = children(collects, {&ready, &result, &hitpos});
  }
};

struct Stats {
  uint64_t suspended = 0, swinging = 0, sweeps = 0, rays = 0, notReady = 0, drops = 0, dropsNoFloor = 0,
           highFound = 0, nearFound = 0, external = 0, raced = 0;
};

// The issue runs on a job thread while the main thread writes the hero matrix, so the translation it reads can
// differ from the one dumped at entry. When the forward sweep start S = U * height + T computed from the dump
// differs from the recorded one, the issue is replayed with the translation rebuilt from the recorded S, and the
// comparison of every probe and the post state decides.
void issue(ts::Checker& k, DropoffHunter& d, const ts::Call& c, const std::vector<const ts::Call*>& kids, Stats& st) {
  RecIssue r(k, c, kids);
  auto sweep = std::find_if(kids.begin(), kids.end(), [](auto* p) { return p->hook->name == "dh_sweep"; });
  if (sweep != kids.end()) {
    const Vec3 S = ts::at<Vec3>((*sweep)->pre_dump("from"), 0);
    const float H = ts::at<float>(c.post_dump("st"), 0x468);
    const float(&m)[4][4] = r.m;
    const Vec3 E = {m[1][0] * H + m[3][0], m[3][1] + m[1][1] * H, m[3][2] + m[1][2] * H};
    if (std::memcmp(&E, &S, 12)) {
      const float T[3] = {S.x - m[1][0] * H, S.y - m[1][1] * H, S.z - m[1][2] * H};
      std::printf("frame %llu: hero translation moved during the issue job: (%a %a %a) -> (%a %a %a)\n",
                  (unsigned long long)c.frame, m[3][0], m[3][1], m[3][2], T[0], T[1], T[2]);
      std::memcpy(r.m[3], T, 12);
      st.raced++;
    }
  }
  issue_probes(d, r, r);
  k.eq_u32(uint32_t(r.next), uint32_t(kids.size()), "issue engine calls", c.frame);
  compare_state(k, d, c.post_dump("st"), "issue state", c.frame);
  st.suspended += r.suspended(), st.swinging += !r.suspended() && r.swinging();
  for (auto* p : kids) st.sweeps += p->hook->name == "dh_sweep", st.rays += p->hook->name == "dh_ray";
}

void collect(ts::Checker& k, DropoffHunter& d, const ts::Call& c, const std::vector<const ts::Call*>& kids, Stats& st) {
  RecCollect r(k, c, kids);
  float m[4][4];
  std::memcpy(m, c.pre_dump("m").data(), 64);
  collect_probes(d, m, r);
  k.eq_u32(uint32_t(r.next), uint32_t(kids.size()), "collect engine calls", c.frame);
  compare_state(k, d, c.post_dump("st"), "collect state", c.frame);
  st.notReady += kids.size() == 1;
  st.drops += d.dropDist >= 0.0f;
  st.dropsNoFloor += d.dropHeight == 1000000.0f;
}

int test_session(const ts::Recording& rec, const std::string& s) {
  ts::Checker k{s};
  Session S(rec);
  Stats st;
  auto d = std::make_unique<DropoffHunter>();

  for (size_t i = 0; i < S.issues.size(); i++) {
    std::memcpy(d.get(), S.issues[i].pre_dump("st").data(), sizeof *d);
    issue(k, *d, S.issues[i], S.issueKids[i], st);
  }
  for (size_t i = 0; i < S.collects.size(); i++) {
    std::memcpy(d.get(), S.collects[i].pre_dump("st").data(), sizeof *d);
    collect(k, *d, S.collects[i], S.collectKids[i], st);
  }
  for (auto& c : S.high) {
    std::memset(d.get(), 0, sizeof *d);
    std::memcpy(bytes(*d) + 0x290, c.pre_dump("pts").data(), 0x200);
    const ts::Regs& r = c.pre_regs();
    const Vec3 out = highest_point(*d, ts::at<Vec3>(c.pre_dump("pos"), 0), r.xmm_f(2), r.xmm_f(3));
    k.eq_bytes(span_of(&out, 12), c.post_dump("out"), "highest point", c.frame);
    st.highFound += out.x != 0.0f || out.y != 0.0f || out.z != 0.0f;
  }
  for (auto& c : S.near) {
    std::memset(d.get(), 0, sizeof *d);
    std::memcpy(bytes(*d) + 0x290, c.pre_dump("pts").data(), 0x200);
    Vec3 out;
    const bool found = nearest_point(*d, ts::at<Vec3>(c.pre_dump("a"), 0), &out);
    k.eq_u32(found, uint32_t(c.post_regs().rax & 0xff), "nearest point found", c.frame);
    if (found) k.eq_bytes(span_of(&out, 12), c.post_dump("out"), "nearest point", c.frame);
    st.nearFound += found;
  }

  // Chain: issues and collects in call order on the port's own state.
  std::vector<std::pair<const ts::Call*, size_t>> order;
  for (size_t i = 0; i < S.issues.size(); i++) order.push_back({&S.issues[i], i});
  for (size_t i = 0; i < S.collects.size(); i++) order.push_back({&S.collects[i], i});
  std::sort(order.begin(), order.end(), [](auto& a, auto& b) { return a.first->pre < b.first->pre; });
  std::memcpy(d.get(), order[0].first->pre_dump("st").data(), sizeof *d);
  bool issued = false;
  for (auto& [c, i] : order) {
    const bool isIssue = c->hook->name == "dh_issue";
    if (!isIssue && issued) snapshot_starts(*d);
    auto pre = c->pre_dump("st");
    for (auto [lo, hi] : {std::pair{0x438, 0x448}, {0x450, 0x464}, {0x490, 0x4a0}}) {
      st.external += std::memcmp(bytes(*d) + lo, pre.data() + lo, hi - lo) != 0;
      std::memcpy(bytes(*d) + lo, pre.data() + lo, hi - lo);
    }
    compare_state(k, *d, pre, isIssue ? "chain issue pre" : "chain collect pre", c->frame);
    Stats ignore;
    if (isIssue) issue(k, *d, *c, S.issueKids[i], ignore);
    else collect(k, *d, *c, S.collectKids[i], ignore);
    issued = isIssue;
  }

  std::printf("%s: %zu issues (%llu suspended, %llu swinging; %llu sweeps, %llu rays), %zu collects (%llu forward "
              "sweep not ready, %llu drop-offs, %llu without floor), %zu highest-point (%llu found), %zu "
              "nearest-point (%llu found), chain over %zu calls with %llu external writes; %llu issues with the hero "
              "moved during the job\n",
              s.c_str(), S.issues.size(), (unsigned long long)st.suspended, (unsigned long long)st.swinging,
              (unsigned long long)st.sweeps, (unsigned long long)st.rays, S.collects.size(),
              (unsigned long long)st.notReady, (unsigned long long)st.drops, (unsigned long long)st.dropsNoFloor,
              S.high.size(), (unsigned long long)st.highFound, S.near.size(), (unsigned long long)st.nearFound,
              order.size(), (unsigned long long)st.external, (unsigned long long)st.raced);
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
  if (const char* env = std::getenv("DROPOFF_SESSIONS")) {
    std::string s = env;
    for (size_t p = 0; p <= s.size();) {
      size_t q = s.find(',', p);
      if (q == std::string::npos) q = s.size();
      if (q > p) dirs.push_back(std::string(argv[1]) + "/" + s.substr(p, q - p));
      p = q + 1;
    }
  } else {
    dirs = ts::testset(argv[1], argv[2]);
  }
  int rc = 0;
  for (auto& dir : dirs) {
    ts::Recording rec = ts::Recording::load(dir);
    const std::string s = dir.substr(dir.rfind('/') + 1);
    if (!rec.hook_by_name("dh_issue")) {
      std::printf("%s: no dropoff hooks\n", s.c_str());
      rc = 1;
      continue;
    }
    rc |= test_session(rec, s);
  }
  return rc;
}
