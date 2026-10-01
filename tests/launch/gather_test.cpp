// Differential test of the perch gather 0x10bfbd0 and its scoring mode select 0x1458500.
// Each recorded gather is replayed from its targeting tail, view, current target and scoring set at entry.
// Its world queries (standing ledge, entity resolves, FindComponent, LedgeRef set) and the calls it makes
// (segment filter, builders, forced insert, post filter) come from the hooks at its call sites, merged in
// call order; the port must make the same calls in the same order. Each filter and builder call compares
// the candidate context (the scoring mode the context points to as well), the forced insert the whole
// record. A filter passes when a builder call follows it, and then sets the context the builder got.
// Frames where a capped hook reached its cap are skipped. Every mode select call is replayed on its own.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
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

[[noreturn]] void fail(uint64_t frame, const char* what) {
  std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
  std::abort();
}

const ts::Dump& raw(const ts::Call& c, int phase, const char* label) {
  for (auto& d : c.hook->dumps)
    if (d.phase == phase && d.label == label)
      for (auto& x : (phase ? c.post : c.pre)->dumps)
        if (x.id == d.id) return x;
  fail(c.frame, "dump not in spec");
}

const ts::CallRecord* g_base;
size_t pre_ix(const ts::Call& c) { return c.pre - g_base; }
size_t post_ix(const ts::Call& c) { return c.post - g_base; }

uint32_t bits(float x) { return __builtin_bit_cast(uint32_t, x); }

// Context bytes the gather leaves as stack contents: the mode pointer (a stack address), LedgeRef bytes
// +0x01..+0x03 and +0x41..+0x43 (0xfa5480 does not write them) and the padding.
bool unspecified(size_t o) {
  return o < 8 || (o >= 0x09 && o < 0x0c) || (o >= 0x49 && o < 0x4c) || (o >= 0x6c && o < 0x70) || o >= 0x85;
}

// got[base, base + n) against want (a dump starting at base); ctx: skip the unspecified context bytes.
void compare(ts::Checker& chk, const void* got, std::span<const uint8_t> want, size_t base, size_t n,
             const char* name, uint64_t f, bool ctx) {
  if (want.size() < n) fail(f, "short dump");
  for (size_t o = base; o < base + n; o++) {
    if (ctx && unspecified(o)) continue;
    char what[48];
    std::snprintf(what, sizeof what, "%s +0x%zx", name, o);
    chk.eq_u32(((const uint8_t*)got)[o], want[o - base], what, f);
  }
}

enum Kind { kRes, kId, kComp, kSet, kFilter, kBuild, kAltBuild, kForce, kPost };
struct Event {
  Kind kind;
  const ts::Call* c;
};

constexpr uint64_t kStandingSite = 0x10bfc54, kEntrySite = 0x10bfd5b;
constexpr uint64_t kCompSites[] = {0x10bfd84, 0x10bff61, 0x10bfd9a, 0x10bff6c};

struct Replay final : GatherQueries {
  uint64_t frame, img;
  ts::Checker* chk;
  std::vector<Event> ev;
  size_t next = 0;
  std::vector<ledge::Entry> list;
  std::map<uint64_t, std::vector<uint8_t>> ent;  // entity -> +0x00..+0x0f
  std::map<uint64_t, ledge::CurveXform> xf;
  std::map<uint64_t, LedgePathComponent> comp;
  std::vector<uint8_t> mode;  // gt_mode result
  int filters = 0, builds = 0, kind4 = 0, forced = 0;

  bool peek(Kind k) const { return next < ev.size() && ev[next].kind == k; }
  const ts::Call* pop(Kind k, const char* what) {
    if (!peek(k)) fail(frame, what);
    return ev[next++].c;
  }
  uint64_t ret(const ts::Call* c) { return ts::at<uint64_t>(c->pre_dump("ret"), 0) - img; }
  void entity(const ts::Call* c) {
    auto& e = raw(*c, 1, "ent");
    if (!e.ok) return;
    ent[e.addr].assign(e.data.begin(), e.data.end());
  }

  uint64_t Standing() override {
    if (!peek(kRes) || ret(ev[next].c) != kStandingSite) return 0;
    const ts::Call* c = pop(kRes, "");
    return raw(*c, 1, "ent").addr;
  }
  const ledge::Entry* List(int32_t* n) override {
    for (size_t k = next; k < ev.size(); k++)
      if (ev[k].kind == kRes) {
        if (ret(ev[k].c) != kEntrySite) fail(frame, "standing resolve after the list");
        ledge::Entry e{};
        e.handle = ts::at<uint64_t>(ev[k].c->pre_dump("h"), 0);
        list.push_back(e);
      }
    *n = int32_t(list.size());
    return list.data();
  }
  uint64_t Resolve(uint64_t handle) override {
    const ts::Call* c = pop(kRes, "no entity resolve");
    chk->eq_u32(uint32_t(ts::at<uint64_t>(c->pre_dump("h"), 0)), uint32_t(handle), "resolve handle", frame);
    entity(c);
    auto& xt = raw(*c, 1, "xt");
    if (xt.ok) {
      ledge::CurveXform x{};
      x.f5c = ts::at<uint32_t>(std::span<const uint8_t>(xt.data), 0);
      auto xc = c->post_dump("xc");
      x.curve.npts = ts::at<uint16_t>(xc, 2);
      x.curve.flags = ts::at<uint8_t>(xc, 6);
      xf[xt.addr - 0x5c] = x;
    }
    return raw(*c, 1, "ent").addr;
  }
  uint64_t ResolveId(uint32_t id) override {
    const ts::Call* c = pop(kId, "no id resolve");
    chk->eq_u32(ts::at<uint32_t>(c->pre_dump("id"), 0), id, "resolved id", frame);
    entity(c);
    return raw(*c, 1, "ent").addr;
  }
  uint64_t LedgePath(uint64_t) override {
    const ts::Call* c = pop(kComp, "no FindComponent");
    uint64_t p = c->post_regs().rax;
    if (p) comp[p] = load<LedgePathComponent>(c->post_dump("comp"));
    return p;
  }
  const LedgePathComponent& Component(uint64_t p) override { return comp.at(p); }
  uint32_t EntityId(uint64_t e) override {
    auto& d = ent.at(e);
    std::span<const uint8_t> s(d);
    return (uint32_t)(ts::at<uint16_t>(s, 8) & 0x7ff) << 20 | (ts::at<uint32_t>(s, 0xc) & 0xfffff);
  }
  uint64_t Curve(uint64_t e) override {
    auto it = ent.find(e);
    if (it == ent.end()) fail(frame, "curve of an entity without a dump");
    uint64_t p = ts::at<uint64_t>(std::span<const uint8_t>(it->second), 0);
    auto x = xf.find(p);
    if (!p || x == xf.end()) return 0;
    return uint8_t(x->second.f5c >> 24) == 4 ? p : 0;
  }
  const ledge::CurveXform& CurveData(uint64_t p) override { return xf.at(p); }
  void SetLedge(ledge::Entry& e, uint64_t, float t) override {
    e = load<ledge::Entry>(pop(kSet, "no 0xfaa0a0 call")->post_dump("e"));
    chk->eq_u32(bits(e.t), bits(t), "ledge parameter", frame);
    chk->eq_u32(e.flag, 0, "ledge flag", frame);
  }
  void checkMode(const CandidateCtx& c) {
    if (mode.empty()) fail(frame, "no mode select call");
    compare(*chk, reinterpret_cast<const uint8_t*>(c.Mode), std::span<const uint8_t>(mode).subspan(8), 8, 0x54,
            "mode", frame, false);
  }
  bool Filter(PerchTargeting&, CandidateCtx& c) override {
    const ts::Call* f = pop(kFilter, "no filter call");
    compare(*chk, &c, f->pre_dump("ctxt"), offsetof(CandidateCtx, Segment), sizeof c - offsetof(CandidateCtx, Segment),
            "filter context", frame, true);
    filters++;
    if (!(peek(kBuild) || peek(kAltBuild))) return false;
    auto next_ctx = ev[next].c->pre_dump("ctx");
    std::memcpy(&c.Ledge, next_ctx.data() + offsetof(CandidateCtx, Ledge), sizeof c.Ledge);
    return true;
  }
  void Build(PerchTargeting&, CandidateCtx& c, bool alt) override {
    const ts::Call* b = pop(alt ? kAltBuild : kBuild, alt ? "no 0x10c2ca0 call" : "no 0x10c3490 call");
    compare(*chk, &c, b->pre_dump("ctx"), 0, sizeof c, "builder context", frame, true);
    checkMode(c);
    c.LockEntity = ts::at<uint64_t>(b->post_dump("lock"), 0);
    builds++;
  }
  void Insert(PerchTargeting&, const PerchRecord& r) override {
    const ts::Call* c = pop(kForce, "no forced insert");
    compare(*chk, &r, c->pre_dump("cand"), 0, sizeof r, "forced record", frame, false);
    forced++;
  }
  void PostFilter(PerchTargeting&) override { pop(kPost, "no 0x10c1fe0 call"); }
};

struct Capped {
  const char* hook;
  size_t cap;
};
// Hooks that can run out before the first gather of a frame ends (gt_gather records one per frame; gt_id,
// gt_force and gt_post have room for all of its calls).
constexpr Capped kCaps[] = {
    {"gt_res", 128}, {"gt_set", 16}, {"gt_filter", 256}, {"gt_build", 64}, {"gt_abuild", 64}};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("gt_gather")) {
      std::printf("%s: no gather hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_gather " + dir};

    size_t nMode = 0;
    for (auto& c : rec.calls("gt_mode")) {
      PerchMode out;
      std::memcpy(&out, c.post_dump("mode").data(), sizeof out);
      auto set = load<PerchModeSet>(c.pre_dump("mset"));
      auto v = c.pre_dump("v");
      Vec3 facing = {ts::at<float>(v, 0x20), ts::at<float>(v, 0x24), ts::at<float>(v, 0x28)};
      PerchMode got = out;
      SelectMode(got, set, facing, (c.pre_regs().r9 & 0xff) != 0);
      compare(chk, &got, c.post_dump("mode"), 0, sizeof got, "mode select", c.frame, false);
      nMode++;
    }

    std::map<uint64_t, bool> capped;
    std::vector<std::vector<ts::Call>> all;
    std::vector<Kind> kinds;
    auto add = [&](const char* name, Kind k) {
      all.push_back(rec.calls(name));
      kinds.push_back(k);
    };
    add("gt_res", kRes), add("gt_id", kId), add("pb_comp", kComp), add("pb_comp2", kComp), add("gt_set", kSet);
    add("gt_filter", kFilter), add("gt_build", kBuild), add("gt_abuild", kAltBuild), add("gt_force", kForce);
    add("gt_post", kPost);
    for (auto& cap : kCaps) {
      std::map<uint64_t, size_t> n;
      for (auto& c : rec.calls(cap.hook)) n[c.frame]++;
      for (auto& [f, k] : n)
        if (k >= cap.cap) capped[f] = true;
    }

    size_t nGather = 0, nEarly = 0, nSkip = 0, nFilter = 0, nBuild = 0, nForced = 0, nEntries = 0;
    auto gathers = rec.calls("gt_gather");
    for (auto& g : gathers) {
      if (capped.count(g.frame)) {
        nSkip++;
        continue;
      }
      Replay q;
      q.frame = g.frame, q.img = rec.image_base, q.chk = &chk;
      for (size_t h = 0; h < all.size(); h++)
        for (auto& c : all[h]) {
          if (c.pre->tid != g.pre->tid || !(pre_ix(c) > pre_ix(g) && pre_ix(c) < post_ix(g))) continue;
          if (kinds[h] == kComp) {
            uint64_t site = ts::at<uint64_t>(c.pre_dump("ret"), 0) - rec.image_base;
            if (std::find(std::begin(kCompSites), std::end(kCompSites), site) == std::end(kCompSites)) continue;
          }
          q.ev.push_back({kinds[h], &c});
        }
      std::sort(q.ev.begin(), q.ev.end(), [](const Event& a, const Event& b) { return pre_ix(*a.c) < pre_ix(*b.c); });
      for (auto& m : rec.calls("gt_mode"))
        if (m.pre->tid == g.pre->tid && pre_ix(m) > pre_ix(g) && pre_ix(m) < post_ix(g)) {
          auto d = m.post_dump("mode");
          q.mode.assign(d.begin(), d.end());
        }

      PerchTargeting t;
      std::memset(&t, 0, sizeof t);
      auto tail = g.pre_dump("ttail");
      std::memcpy((uint8_t*)&t + offsetof(PerchTargeting, View), tail.data(), sizeof t - offsetof(PerchTargeting, View));
      t.Target = load<PerchRecord>(g.pre_dump("tgt"));
      auto view = load<TargetingView>(g.pre_dump("cfg"));
      auto set = load<PerchModeSet>(g.pre_dump("mset"));
      bool glob = ts::at<uint8_t>(g.pre_dump("glob"), 0) != 0;
      Gather(t, view, set, glob, q);
      if (q.next != q.ev.size()) fail(g.frame, "recorded gather calls left over");
      chk.eq_u32(t.Target.Selected, ts::at<uint8_t>(g.post_dump("tgt"), offsetof(PerchRecord, Selected)),
                 "target selected", g.frame);
      nGather++, nEarly += q.ev.empty(), nFilter += q.filters, nBuild += q.builds, nForced += q.forced;
      nEntries += q.list.size();
    }
    std::printf("%s: %zu gathers (%zu skipped at a hook cap, %zu without calls), %zu list entries, %zu filter and "
                "%zu builder calls, %zu forced targets; %zu mode selects\n",
                dir.c_str(), nGather, nSkip, nEarly, nEntries, nFilter, nBuild, nForced, nMode);
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_gather: no gather calls in the test set\n");
    return 1;
  }
  return rc;
}
