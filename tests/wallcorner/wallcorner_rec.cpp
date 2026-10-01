// Recorded check of WallCornerHunter (harness/hook/specs/testset/wallcorner.spec): every phase call replayed through
// port/wallcorner from the recorded component with the recorded engine answers, the request arguments and the whole
// component after it compared; every ray batch callback replayed from the component as it found it (worker threads
// run the three poses of a record in parallel, so its output is compared on the fields only its pose writes); every
// record getter replayed on the component after the last phase.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "../wallprobe/rec_world.h"
#include "msm2/wallcorner.h"
#include "recording.h"

namespace {

using namespace msm2;
using namespace msm2::wallcorner;
using wallrec::children;
using wallrec::engine_calls;
using wallrec::span_of;

const char* const kEngine[] = {"wcn_surf", "wcn_vol",  "wcn_ray",     "wcn_sweep",  "wcn_capsule", "wcn_batch",
                               "wcn_take", "wcn_peek", "wcn_release", "wcn_entity", "wcn_nocrawl"};
const char* const kGroup[] = {"wcn_cbh", "wcn_gget", "wcn_gset"};

// A dump that may be unreadable in the game (a null result list).
std::optional<std::span<const uint8_t>> opt_dump(const ts::Call& c, const ts::CallRecord* cr, int phase,
                                                 const char* label) {
  for (auto& def : c.hook->dumps)
    if (def.phase == phase && def.label == label)
      for (auto& d : cr->dumps)
        if (d.id == def.id) return d.ok ? std::optional(std::span<const uint8_t>(d.data)) : std::nullopt;
  std::fprintf(stderr, "hook %s has no dump %s\n", c.hook->name.c_str(), label);
  std::exit(1);
}

struct Stats {
  uint64_t phases[4] = {}, on = 0, toggles = 0, requests = 0, batches = 0, results = 0, hits = 0, callbacks = 0, sets = 0,
           stops = 0, raced = 0, getters = 0;
};

struct Replay {
  ts::Checker& k;
  const ts::Call& c;
  const std::vector<const ts::Call*>& kids;
  size_t next = 0;
  std::deque<std::vector<Hit>> hits;
  std::deque<HitList> lists;
  Stats& st;
  Replay(ts::Checker& k, const ts::Call& c, const std::vector<const ts::Call*>& kids, Stats& st)
      : k(k), c(c), kids(kids), st(st) {}

  const ts::Call& pop(const char* hook) {
    if (next == kids.size() || kids[next]->hook->name != hook) {
      std::fprintf(stderr, "%s frame %llu: port calls %s, recording has %s\n", c.hook->name.c_str(),
                   (unsigned long long)c.frame, hook, next == kids.size() ? "nothing" : kids[next]->hook->name.c_str());
      for (size_t i = 0; i < kids.size(); i++)
        std::fprintf(stderr, "  %c %s\n", i == next ? '>' : ' ', kids[i]->hook->name.c_str());
      std::exit(1);
    }
    return *kids[next++];
  }
  void finish(const char* what) { k.eq_u32(uint32_t(next), uint32_t(kids.size()), what, c.frame); }
  void eq_vec(const Vec3& got, std::span<const uint8_t> want, const char* what) {
    k.eq_bytes(span_of(&got, 12), want.first(12), what, c.frame);
  }
};

struct PhaseWorld final : World, Replay {
  using Replay::Replay;
  bool on = false;
  uint32_t frameId = 0;
  std::span<const uint8_t> xform, mstd;

  int scheduled = 0;

  // Request params (0x18 bytes): +4 hit limit, +6 preset mask with the added bits.
  void filter(const ts::Call& r, const Filter& f, const char* what) {
    const auto req = r.pre_dump("req");
    k.eq_u32(f.maxHits, ts::at<uint16_t>(req, 4), what, c.frame);
    k.eq_u32(ts::at<uint16_t>(req, 6) & f.addMask, f.addMask, what, c.frame);
    st.requests++;
  }
  HitList* list(const ts::Call& r) {
    if (!r.post_regs().rax) return nullptr;
    HitList l = ts::at<HitList>(*opt_dump(r, r.post, 1, "list"), 0);
    if (l.count > 8) {
      std::fprintf(stderr, "frame %llu: result with %u hits\n", (unsigned long long)c.frame, l.count);
      std::exit(1);
    }
    auto& v = hits.emplace_back(l.count);
    std::memcpy(v.data(), opt_dump(r, r.post, 1, "hits")->data(), l.count * sizeof(Hit));
    l.hits = v.data();
    st.results++, st.hits += l.count;
    return &lists.emplace_back(l);
  }

  bool macroOn() override { return on; }
  void schedule(bool) override { scheduled++; }
  uint32_t frame() override { return frameId; }
  Mat4 actorMatrix() override { return ts::at<Mat4>(xform, 0); }
  float moverRadius() override { return ts::at<float>(mstd, 0); }
  float moverHeight() override { return ts::at<float>(mstd, 4); }
  bool actorQuery() override { return pop("wcn_vol").post_regs().rax & 0xff; }
  bool hasMover() override {
    for (auto* x : kids)
      if (x->hook->name == "wcn_surf") return true;
    return false;
  }
  bool moverSurface(int row, int col, Vec3* n) override {
    const ts::Call& r = pop("wcn_surf");
    k.eq_u32(uint32_t(row) << 8 | uint32_t(col), uint32_t(r.pre_regs().r8 << 8 | (r.pre_regs().r9 & 0xff)),
             "surface sample row/col", c.frame);
    const auto out = r.post_dump("out");
    if (!out[0x24]) return false;
    *n = ts::at<Vec3>(out, 0xc);
    return true;
  }
  uint32_t ray(const Vec3& from, const Vec3& to, const Filter& f) override {
    const ts::Call& r = pop("wcn_ray");
    eq_vec(from, r.pre_dump("from"), "ray from");
    eq_vec(to, r.pre_dump("to"), "ray to");
    filter(r, f, "ray filter");
    return ts::at<uint32_t>(r.post_dump("h"), 0);
  }
  uint32_t sweep(const Vec3& from, const Vec3& to, float rad, const Filter& f) override {
    const ts::Call& r = pop("wcn_sweep");
    eq_vec(from, r.pre_dump("from"), "sweep from");
    eq_vec(to, r.pre_dump("to"), "sweep to");
    k.eq_bytes(span_of(&rad, 4), r.pre_dump("rad"), "sweep radius", c.frame);
    filter(r, f, "sweep filter");
    return ts::at<uint32_t>(r.post_dump("h"), 0);
  }
  uint32_t capsule(const Vec3& a, const Vec3& b, float rad, const Vec3& move, const Filter& f) override {
    const ts::Call& r = pop("wcn_capsule");
    eq_vec(a, r.pre_dump("a"), "capsule a");
    eq_vec(b, r.pre_dump("b"), "capsule b");
    eq_vec(move, r.pre_dump("move"), "capsule move");
    k.eq_bytes(span_of(&rad, 4), r.pre_dump("rad"), "capsule radius", c.frame);
    filter(r, f, "capsule filter");
    return ts::at<uint32_t>(r.post_dump("h"), 0);
  }
  void rayBatch(const Vec3* from, const Vec3* to, uint64_t user, uint32_t* out, const Filter& f) override {
    const ts::Call& r = pop("wcn_batch");
    k.eq_bytes(span_of(from, 0xc0), r.pre_dump("from"), "batch from", c.frame);
    k.eq_bytes(span_of(to, 0xc0), r.pre_dump("to"), "batch to", c.frame);
    k.eq_bytes(span_of(&user, 8), r.pre_dump("user"), "batch user", c.frame);
    filter(r, f, "batch filter");
    std::memcpy(out, r.post_dump("out").data(), 0x40);
    st.batches++;
  }
  HitList* take(uint32_t& h) override {
    const ts::Call& r = pop("wcn_take");
    k.eq_u32(h, ts::at<uint32_t>(r.pre_dump("h"), 0), "take handle", c.frame);
    // Coll_GetResult ends in a tail jump to the release, which the hook sees with the hunter's return address.
    k.eq_u32(h, ts::at<uint32_t>(pop("wcn_release").pre_dump("h"), 0), "take release handle", c.frame);
    h = kNoProbe;
    return list(r);
  }
  HitList* peek(uint32_t h) override {
    const ts::Call& r = pop("wcn_peek");
    k.eq_u32(h, ts::at<uint32_t>(r.pre_dump("h"), 0), "peek handle", c.frame);
    return list(r);
  }
  void release(uint32_t& h) override {
    const ts::Call& r = pop("wcn_release");
    k.eq_u32(h, ts::at<uint32_t>(r.pre_dump("h"), 0), "release handle", c.frame);
    h = kNoProbe;
  }
  uint32_t entity(HitList*, int) override { return ts::at<uint32_t>(pop("wcn_entity").post_dump("out"), 0); }
  bool noCrawl(const Vec3& p, const Vec3& n) override {
    const ts::Call& r = pop("wcn_nocrawl");
    eq_vec(p, r.pre_dump("p"), "no-crawl point");
    eq_vec(n, r.pre_dump("n"), "no-crawl normal");
    return r.post_regs().rax & 0xff;
  }
};

struct GroupReplay final : RayGroup, Replay {
  using Replay::Replay;
  void get(int j, Vec3* from, Vec3* to) override {
    const ts::Call& r = pop("wcn_gget");
    k.eq_u32(uint32_t(j), uint32_t(r.pre_regs().rdx), "group get ray", c.frame);
    *from = ts::at<Vec3>(r.post_dump("from"), 0);
    *to = ts::at<Vec3>(r.post_dump("to"), 0);
  }
  void set(int j, const Vec3& from, const Vec3& to) override {
    const ts::Call& r = pop("wcn_gset");
    k.eq_u32(uint32_t(j), uint32_t(r.pre_regs().rdx), "group set ray", c.frame);
    eq_vec(from, r.pre_dump("from"), "group set from");
    eq_vec(to, r.pre_dump("to"), "group set to");
    st.sets++;
  }
};

void load(Hunter& h, std::span<const uint8_t> d) {
  if (d.size() != sizeof(Hunter)) std::abort();
  std::memcpy(&h, d.data(), sizeof(Hunter));
}

// The component as the callback's lookup 0x29bd7b0 returned it: records 0, 1, 7 of both banks and the tail.
void load_cb(Hunter& h, const ts::Call& cbh) {
  std::memset(&h, 0, sizeof h);
  auto* b = reinterpret_cast<uint8_t*>(&h);
  const std::pair<const char*, size_t> parts[] = {
      {"r01a", 0x50}, {"r7a", 0xf68}, {"r01b", 0x1190}, {"r7b", 0x20a8}, {"tail", 0x22d0}};
  for (auto& [label, off] : parts) {
    const auto d = cbh.post_dump(label);
    std::memcpy(b + off, d.data(), d.size());
  }
}

// Record bytes (bank, idx) of a later snapshot: a callback lookup or a phase 3 entry.
std::span<const uint8_t> snapshot_record(const ts::Call& s, int bank, int idx) {
  if (s.hook->name == "wcn_p3") return s.pre_dump("h").subspan(0x50 + (bank * 8 + idx) * 0x228, 0x228);
  const size_t at = idx == 7 ? 0 : idx * 0x228;
  return s.post_dump(idx == 7 ? (bank ? "r7b" : "r7a") : (bank ? "r01b" : "r01a")).subspan(at, 0x228);
}

int test_session(const ts::Recording& rec, const std::string& s) {
  ts::Checker k{"wallcorner_rec " + s};
  Stats st;
  std::vector<ts::Call> eng[std::size(kEngine)], grp[std::size(kGroup)];
  std::vector<const std::vector<ts::Call>*> engp, grpp;
  for (size_t i = 0; i < std::size(kEngine); i++) eng[i] = engine_calls(rec, kEngine[i]), engp.push_back(&eng[i]);
  for (size_t i = 0; i < std::size(kGroup); i++) grp[i] = engine_calls(rec, kGroup[i]), grpp.push_back(&grp[i]);

  // Phases.
  const char* const names[] = {"wcn_p0", "wcn_p1", "wcn_p2", "wcn_p3"};
  std::vector<ts::Call> phase[4];
  for (int p = 0; p < 4; p++) phase[p] = rec.calls(names[p]);
  Hunter h{};
  for (int p = 0; p < 4; p++) {
    const auto kids = children(phase[p], engp);
    for (size_t i = 0; i < phase[p].size(); i++) {
      const ts::Call& c = phase[p][i];
      PhaseWorld w(k, c, kids[i], st);
      load(h, c.pre_dump("h"));
      const auto post = c.post_dump("h");
      w.on = post[0x2337];
      switch (p) {
        case 0:
          w.frameId = ts::at<uint32_t>(c.pre_dump("frame"), 0);
          w.xform = c.pre_dump("xform");
          w.mstd = c.pre_dump("mstd");
          update0(h, w, c.pre_regs().xmm_f(1));
          st.on += w.on;
          break;
        case 1: update1(h, w); break;
        case 2: update2(h, w); break;
        case 3: update3(h, w); break;
      }
      w.finish("engine calls made");
      // The scheduler (0x29ba9f0 / 0x29ba130) keeps its registrations in the header at +0x2c..+0x37 and +0x40.
      const bool toggled = p == 0 && c.pre_dump("h")[0x2337] != post[0x2337];
      k.eq_u32(w.scheduled, toggled, "schedule on toggle", c.frame);
      if (toggled) {
        std::memcpy(h.component + 0x2c, post.data() + 0x2c, 0xc);
        std::memcpy(h.component + 0x40, post.data() + 0x40, 4);
        st.toggles++;
      }
      k.eq_bytes(span_of(&h, sizeof h), post, names[p], c.frame);
      st.phases[p]++;
    }
  }

  // Callbacks.
  // Worker threads take sequence numbers out of record order; children() wants record order.
  std::vector<ts::Call> cbs = rec.calls("wcn_cb");
  std::sort(cbs.begin(), cbs.end(), [](const ts::Call& a, const ts::Call& b) { return a.pre < b.pre; });
  const auto ckids = children(cbs, grpp);
  std::vector<const ts::Call*> snaps;
  for (auto& x : grp[0]) snaps.push_back(&x);
  for (auto& x : phase[3]) snaps.push_back(&x);
  std::sort(snaps.begin(), snaps.end(), [](auto* a, auto* b) {
    return (a->hook->name == "wcn_p3" ? a->pre : a->post) < (b->hook->name == "wcn_p3" ? b->pre : b->post);
  });
  auto snap_at = [](const ts::Call* x) { return x->hook->name == "wcn_p3" ? x->pre : x->post; };
  for (size_t i = 0; i < cbs.size(); i++) {
    const ts::Call& c = cbs[i];
    GroupReplay g(k, c, ckids[i], st);
    const ts::Call& look = g.pop("wcn_cbh");
    load_cb(h, look);
    const ts::Regs& r = c.pre_regs();
    const uint64_t user = r.rcx;
    const int j = int(uint32_t(r.rdx)), count = int(uint32_t(r.r9)), kk = int(user >> 16 & 0xffff),
              idx = int(user & 0xffff);
    BatchHit hit{};
    if (count > 0) hit = ts::at<BatchHit>(c.pre_dump("hit"), 0);
    const bool ret = batch_callback(h, user, j, count > 0 ? &hit : nullptr, count, g);
    g.finish("group calls made");
    k.eq_u32(ret, uint32_t(c.post_regs().rax & 0xff), "callback return", c.frame);
    st.callbacks++, st.stops += !ret;

    auto it = std::upper_bound(snaps.begin(), snaps.end(), c.post,
                               [&](const ts::CallRecord* p, const ts::Call* x) { return p < snap_at(x); });
    if (it == snaps.end()) continue;
    const auto want = snapshot_record(**it, h.writeBank, idx);
    const Record& got = h.rec[h.writeBank][idx];
    const auto field = [&](const void* p, size_t n, const char* what) {
      const size_t off = static_cast<const uint8_t*>(p) - reinterpret_cast<const uint8_t*>(&got);
      k.eq_bytes(span_of(p, n), want.subspan(off, n), what, c.frame);
    };
    field(&got.clearance[kk], 4, "callback clearance");
    field(&got.last[kk], 12, "callback last point");
    field(&got.refNormal[kk], 12, "callback reference normal");
    field(&got.refPoint[kk], 12, "callback reference point");
    if (kk == 0) {
      field(&got.fwd, 12, "callback fwd");
      field(&got.normal, 12, "callback normal");
      field(&got.walkNormal, 24, "callback walk normal and point");
    }
    // fwd2 is written by all three poses: compared when no other pose of the record ran in between.
    bool raced = false;
    for (auto& o : cbs)
      if (&o != &c && (o.pre_regs().rcx & 0xffff) == uint64_t(idx) && o.frame + 1 >= c.frame &&
          o.frame <= c.frame + 1 && o.post > c.pre && o.pre < snap_at(*it))
        raced = true;
    if (raced)
      st.raced++;
    else
      field(&got.fwd2, 12, "callback fwd2");
  }

  // Getters: the record from the component after the last phase on the main thread, with the getter's flip state.
  std::vector<const ts::Call*> after;
  for (auto& x : phase[0]) after.push_back(&x);
  for (auto& x : phase[3]) after.push_back(&x);
  std::sort(after.begin(), after.end(), [](auto* a, auto* b) { return a->post < b->post; });
  for (const ts::Call& c : rec.calls("wcn_get")) {
    auto it = std::upper_bound(after.begin(), after.end(), c.pre,
                               [](const ts::CallRecord* p, const ts::Call* x) { return p < x->post; });
    if (it == after.begin()) continue;
    load(h, (*std::prev(it))->post_dump("h"));
    const auto tail = c.pre_dump("tail");
    std::memcpy(reinterpret_cast<uint8_t*>(&h) + 0x22d0, tail.data(), tail.size());
    const Record& got = record(h, int(uint32_t(c.pre_regs().rdx)), ts::at<uint32_t>(c.pre_dump("frame"), 0));
    k.eq_bytes(span_of(&got, sizeof got), c.post_dump("rec"), "getter record", c.frame);
    st.getters++;
  }

  std::printf("%s: phases %llu/%llu/%llu/%llu (%llu on, %llu toggles), %llu requests (%llu batches), %llu results with %llu hits, "
              "%llu callbacks (%llu stops, %llu ray re-aims, fwd2 skipped on %llu raced), %llu getters\n",
              s.c_str(), (unsigned long long)st.phases[0], (unsigned long long)st.phases[1],
              (unsigned long long)st.phases[2], (unsigned long long)st.phases[3], (unsigned long long)st.on,
              (unsigned long long)st.toggles,
              (unsigned long long)st.requests, (unsigned long long)st.batches, (unsigned long long)st.results,
              (unsigned long long)st.hits, (unsigned long long)st.callbacks, (unsigned long long)st.stops,
              (unsigned long long)st.sets, (unsigned long long)st.raced, (unsigned long long)st.getters);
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
  if (const char* env = std::getenv("WALLCORNER_SESSIONS")) {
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
    std::set<std::string> keep = {"wcn_p0", "wcn_p1", "wcn_p2", "wcn_p3", "wcn_cb", "wcn_get"};
    keep.insert(std::begin(kEngine), std::end(kEngine));
    keep.insert(std::begin(kGroup), std::end(kGroup));
    ts::Recording rec = ts::Recording::load(dir, keep);
    const std::string s = dir.substr(dir.rfind('/') + 1);
    if (!rec.hook_by_name("wcn_p0")) {
      std::printf("%s: no wallcorner hooks\n", s.c_str());
      rc = 1;
      continue;
    }
    rc |= test_session(rec, s);
  }
  return rc;
}
