// HeroTraversalTargeting perch pipeline (port/zip/webzip_perch.cpp) against harness/hook/specs/testset/zip_perch.spec.
// Gather 0x1142750: replayed from the targeting context and hunter list 2 at entry, the world calls served from
// the hooks inside the call (standing entity, entity resolves, component lookups, and the ledge paths 0xfa1530
// reads with their curves); compared on the record lists at return and every record a builder wrote.
// Issue 0x1149db0 (sessions with pi_sweep): the type-2 records and flags at return, with the sweep arguments.
// Selection 0x1148210: on the records the previous issue left, with the collision result hooks inside it.
#include <algorithm>
#include <deque>
#include <map>
#include <set>

#include "../launch/issue_replay.h"
#include "msm2/zip_perch.h"
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;
namespace ir = issue_replay;

namespace {

constexpr uint64_t kPool = 0x9b10;
constexpr size_t kListsLen = sizeof(PerchPool) - offsetof(PerchPool, count);

const ts::Recording* g_rec;

// Calls of cs (sorted by pre record) on outer's thread made inside outer.
std::deque<const ts::Call*> within(const std::vector<ts::Call>& cs, const ts::Call& outer) {
  std::deque<const ts::Call*> r;
  const size_t a = ir::pre_ix(outer), b = ir::post_ix(outer);
  auto it = std::upper_bound(cs.begin(), cs.end(), a, [](size_t v, const ts::Call& c) { return v < ir::pre_ix(c); });
  for (; it != cs.end() && ir::pre_ix(*it) < b; ++it)
    if (it->pre->tid == outer.pre->tid) r.push_back(&*it);
  return r;
}

std::vector<ts::Call> sorted_calls(const ts::Recording& rec, const char* name) {
  if (!rec.hook_by_name(name)) return {};
  auto v = rec.calls(name);
  std::sort(v.begin(), v.end(), [](const ts::Call& x, const ts::Call& y) { return ir::pre_ix(x) < ir::pre_ix(y); });
  return v;
}

// max_calls_per_frame of a hook in the session's spec (0: none).
uint32_t frame_cap(const std::string& dir, const char* hook) {
  FILE* f = std::fopen((dir + "/spec.spec").c_str(), "r");
  if (!f) ir::fail(0, "no spec.spec in the session");
  char line[512];
  bool inHook = false;
  uint32_t cap = 0;
  while (std::fgets(line, sizeof line, f)) {
    char a[64], b[64];
    if (std::sscanf(line, "hook %63s %63s", a, b) == 2) inHook = std::strcmp(a, hook) == 0;
    else if (inHook) std::sscanf(line, " max_calls_per_frame %u", &cap);
  }
  std::fclose(f);
  return cap;
}

bool in(uint64_t rva, uint64_t lo, uint64_t hi) { return rva >= lo && rva < hi; }

// Pool lists (targeting +0x13310 ..) from a dump, game record pointers rebased onto pool.rec.
void load_lists(PerchPool& pool, std::span<const uint8_t> d, uint64_t base) {
  std::memcpy(&pool.count, d.data(), kListsLen);
  auto rebase = [&](launch::PerchRecord*& p) {
    p = (launch::PerchRecord*)((uintptr_t)pool.rec + ((uintptr_t)p - base));
  };
  for (auto& p : pool.alt) rebase(p);
  for (auto& p : pool.near) rebase(p);
}
uint64_t game_ptr(const PerchPool& pool, const launch::PerchRecord* p, uint64_t base) {
  return base + ((uintptr_t)p - (uintptr_t)pool.rec);
}
uint32_t rec_index(uint64_t addr, uint64_t base, uint64_t frame) {
  const uint64_t o = addr - base;
  if (o % sizeof(launch::PerchRecord) || o / sizeof(launch::PerchRecord) >= 0x80) ir::fail(frame, "record outside the pool");
  return uint32_t(o / sizeof(launch::PerchRecord));
}

void compare_lists(ts::Checker& chk, const PerchPool& pool, std::span<const uint8_t> want, uint64_t base, uint64_t f) {
  chk.eq_u32(pool.count, ts::at<uint32_t>(want, 0), "record count", f);
  chk.eq_u32(pool.nAlt, ts::at<uint32_t>(want, offsetof(PerchPool, nAlt) - offsetof(PerchPool, count)), "type-2 count", f);
  chk.eq_u32(pool.nNear, ts::at<uint32_t>(want, offsetof(PerchPool, nNear) - offsetof(PerchPool, count)), "type-1 count", f);
  for (int k = 0; k < 4; ++k)
    ir::eq_u64(chk, game_ptr(pool, pool.alt[k], base),
               ts::at<uint64_t>(want, offsetof(PerchPool, alt) - offsetof(PerchPool, count) + 8 * k), "type-2 list", f);
  for (int k = 0; k < 2; ++k)
    ir::eq_u64(chk, game_ptr(pool, pool.near[k], base),
               ts::at<uint64_t>(want, offsetof(PerchPool, near) - offsetof(PerchPool, count) + 8 * k), "type-1 list", f);
}

// A pre dump's bytes for a pointer the game held (orig), null for a null pointer.
const uint8_t* pointee(const ts::Call& c, const char* label, uint64_t orig) {
  if (!orig) return nullptr;
  const ts::Dump* d = zt::raw(*g_rec, c.pre, label);
  if (!d) ir::fail(c.frame, "curve storage not readable");
  return d->data.data();
}

struct GatherReplay final : PerchWorld {
  ts::Checker& chk;
  uint64_t frame;
  std::deque<const ts::Call*> stand, resolves, comp, accept, ledgeat;
  std::map<uint64_t, PerchEntity> ents;
  std::map<uint64_t, ledge::CurveXform> xforms;
  std::map<uint64_t, launch::LedgePathComponent> comps;
  ledge::CurveXform x{};
  ledge::Spline spl{};
  launch::LedgePathComponent pathComp{};
  uint64_t handle = 0;
  int nPaths = 0;
  bool tooBig = false;  // a curve longer than the spec's dumps: the gather is not replayable

  GatherReplay(ts::Checker& c, uint64_t f) : chk(c), frame(f) {}
  bool empty() const { return stand.empty() && resolves.empty() && comp.empty() && accept.empty() && ledgeat.empty(); }

  const PerchEntity* entity(uint64_t p) { return p ? &ents[p] : nullptr; }
  const PerchEntity* Standing() override {
    const ts::Call* s = ir::pop(stand, frame, "no 0xf2f5b0 call");
    if (!s->post_regs().rax) return nullptr;
    const ts::Call* r = ir::pop(resolves, frame, "no standing resolve");
    ir::eq_u64(chk, ts::at<uint64_t>(s->post_dump("e"), 0x34), ts::at<uint64_t>(r->pre_dump("h"), 0), "standing handle",
               frame);
    return entity(r->post_regs().rax);
  }
  const PerchEntity* Entity(uint64_t h, const launch::LedgePathComponent** c) override {
    const ts::Call* r = ir::pop(resolves, frame, "no 0x34d2d20 call");
    ir::eq_u64(chk, h, ts::at<uint64_t>(r->pre_dump("h"), 0), "entry handle", frame);
    *c = nullptr;
    const uint64_t p = r->post_regs().rax;
    if (!p) return nullptr;
    const ts::Call* k = ir::pop(comp, frame, "no LedgePath component lookup");
    if (const uint64_t cp = k->post_regs().rax) *c = &(comps[cp] = zt::load<launch::LedgePathComponent>(k->post_dump("comp")));
    return entity(p);
  }
  const ledge::CurveXform* Path(uint64_t h, const launch::LedgePathComponent** c) override {
    const ts::Call* a = ir::pop(accept, frame, "no 0xfa1470 call");
    ir::eq_u64(chk, h, ts::at<uint64_t>(a->pre_dump("src"), 0x34), "ledge path handle", frame);
    if (ledgeat.empty() || ir::pre_ix(*ledgeat.front()) > ir::post_ix(*a)) return nullptr;
    const ts::Call* l = ir::pop(ledgeat, frame, "no 0xfa1530 call");
    auto R = l->pre_dump("R");
    std::memcpy(&x, R.data(), sizeof x);
    ledge::Curve& cv = x.curve;
    const ts::HookDef& hd = *l->hook;
    auto size = [&](const char* label) {
      for (auto& d : hd.dumps)
        if (d.label == label) return d.size;
      ir::fail(frame, "dump not in spec");
    };
    const uint16_t ns = ts::at<uint64_t>(R, 0x90) ? ts::at<uint16_t>(l->pre_dump("spl"), 0x20) : 0;
    if (cv.npts * 12u > size("pts") || cv.npts * 12u > size("up") || cv.nsamples * 4u > size("smp") ||
        ns * 0x30u > size("coef") || ns * 12u > size("sup") || ns * 8u > size("seg")) {
      tooBig = true;
      return nullptr;
    }
    cv.pts = (const Vec3*)pointee(*l, "pts", ts::at<uint64_t>(R, 0x80));
    cv.up = (const Vec3*)pointee(*l, "up", ts::at<uint64_t>(R, 0x88));
    cv.samples = (const float*)pointee(*l, "smp", ts::at<uint64_t>(R, 0xa0));
    if (ts::at<uint64_t>(R, 0x90)) {
      auto S = l->pre_dump("spl");
      std::memcpy(&spl, S.data(), sizeof spl);
      spl.coef = (const Vec3*)pointee(*l, "coef", ts::at<uint64_t>(S, 0));
      spl.up = (const Vec3*)pointee(*l, "sup", ts::at<uint64_t>(S, 8));
      spl.seg = (const float*)pointee(*l, "seg", ts::at<uint64_t>(S, 0x10));
      cv.spline = &spl;
    }
    pathComp = zt::load<launch::LedgePathComponent>(l->pre_dump("comp"));
    if (pathComp.pad80[6] & 2) ir::fail(frame, "LedgePath with an animated joint");
    handle = ts::at<uint64_t>(l->post_dump("e"), 0x34);
    *c = &pathComp;
    nPaths++;
    return &x;
  }
  uint64_t PathHandle(const ledge::CurveXform&) override { return handle; }
  const ledge::CurveXform* resolve(uint64_t h, Vec3* j) override {
    if (h != handle) ir::fail(frame, "LedgeRef of another path");
    *j = {};
    return &x;
  }
};

// Hooks tp_cpl, pb_comp / pb_comp2, pi_cplign, pi_ign, pi_unign, pi_sweep inside 0x1149db0.
struct IssueWorld final : launch::IssueQueries {
  ts::Checker& chk;
  uint64_t frame, base;
  std::deque<const ts::Call*> ent, comp, cplign, ign, unign, sweep;
  int nSweeps = 0;

  IssueWorld(ts::Checker& c, uint64_t f, uint64_t b) : chk(c), frame(f), base(b) {}
  bool empty() const { return ent.empty() && comp.empty() && cplign.empty() && ign.empty() && unign.empty() && sweep.empty(); }
  std::map<uint64_t, const launch::PerchRecord*> recs;  // game address -> the port's record
  uint64_t Entity(uint32_t id) override {
    const ts::Call* c = ir::pop(ent, frame, "no 0x28a8970 call");
    auto it = recs.find(c->pre_regs().rcx - offsetof(launch::PerchRecord, Id));
    if (it == recs.end()) ir::fail(frame, "entity lookup of another record's id");
    chk.eq_u32(id, it->second->Id, "entity id", frame);
    return c->post_regs().rax;
  }
  uint64_t Component(uint64_t, uint32_t cls) override {
    const ts::Call* c = ir::pop(comp, frame, "no component lookup");
    const uint64_t r = zt::ret_rva(*g_rec, *c);
    const bool direct = in(r, 0x1457130, 0x1457440);
    if (direct != (cls != launch::kClassCustomPointLaunch)) ir::fail(frame, "component lookup from another call site");
    return c->post_regs().rax;
  }
  uint64_t CustomLaunchIgnore(uint64_t) override { return ir::pop(cplign, frame, "no 0xf981d0 call")->post_regs().rax; }
  bool CustomLaunchActive(uint64_t) override { ir::fail(frame, "0xf98540 in the perch issue"); }
  uint64_t CustomLaunchEntity(uint64_t) override { ir::fail(frame, "0xf98190 in the perch issue"); }
  const launch::LaunchShape* Shape(uint64_t) override { ir::fail(frame, "launch shape in the perch issue"); }
  void Ignore(uint64_t o) override {
    ir::eq_u64(chk, o, ir::pop(ign, frame, "no 0x2bd6bc0 call")->pre_regs().rdx, "ignore object", frame);
  }
  void Unignore(uint64_t o) override {
    ir::eq_u64(chk, o, ir::pop(unign, frame, "no 0x2bd7300 call")->pre_regs().rdx, "unignore object", frame);
  }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
    const ts::Call* c = ir::pop(sweep, frame, "no Coll_IssueSweep call");
    ir::eq_vec(chk, from, ir::vec(c->pre_dump("from")), "sweep from", frame);
    ir::eq_vec(chk, to, ir::vec(c->pre_dump("to")), "sweep to", frame);
    chk.eq_f32(radius, ts::at<float>(c->pre_dump("rad"), 0), "sweep radius", frame);
    nSweeps++;
    return ts::at<uint32_t>(c->post_dump("h"), 0);
  }
  uint32_t Ray(const Vec3&, const Vec3&) override { ir::fail(frame, "Coll_IssueRay in the perch issue"); }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker gchk{"zip_perch_gather"}, ichk{"zip_perch_issue"}, schk{"zip_perch_select"};
  uint64_t nGather = 0, nCapped = 0, nTooBig = 0, nLong = 0, nBuilt[2] = {}, nPaths = 0, nIssue = 0, nSweeps = 0, nSel = 0, nPicked = 0;
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>(argv + 3, argv + argc) : ts::testset(argv[1], argv[2]);
  static PerchPool pool;
  for (auto& dir : dirs) {
    zt::SessionLines lines(dir, gchk, ichk, schk);
    auto rec = ts::Recording::load(dir, {"tp_gather", "tp_list", "tp_stand", "pld_resolve", "pb_comp", "pb_comp2", "tp_b1",
                                         "tp_b2", "tp_bounds", "tp_accept", "tp_ledgeat", "tp_issue", "tp_cpl", "pi_cplign",
                                         "pi_ign", "pi_unign", "pi_sweep", "tp_perch", "sel_ready", "sel_result",
                                         "sel_kind", "sel_hit", "sel_hitpos"});
    if (!rec.hook_by_name("tp_gather")) continue;
    g_rec = &rec;
    ir::g_base = rec.records.data();
    const auto gathers = sorted_calls(rec, "tp_gather"), lists = sorted_calls(rec, "tp_list"),
               stands = sorted_calls(rec, "tp_stand"), resolves = sorted_calls(rec, "pld_resolve"),
               pbc = sorted_calls(rec, "pb_comp"), pbc2 = sorted_calls(rec, "pb_comp2"), b1s = sorted_calls(rec, "tp_b1"),
               b2s = sorted_calls(rec, "tp_b2"), bounds = sorted_calls(rec, "tp_bounds"),
               accepts = sorted_calls(rec, "tp_accept"), ledgeats = sorted_calls(rec, "tp_ledgeat"),
               issues = sorted_calls(rec, "tp_issue"), cpls = sorted_calls(rec, "tp_cpl"),
               cplign = sorted_calls(rec, "pi_cplign"), ign = sorted_calls(rec, "pi_ign"),
               unign = sorted_calls(rec, "pi_unign"), sweeps = sorted_calls(rec, "pi_sweep"),
               perches = sorted_calls(rec, "tp_perch"), ready = sorted_calls(rec, "sel_ready"),
               result = sorted_calls(rec, "sel_result"), kind = sorted_calls(rec, "sel_kind"),
               hit = sorted_calls(rec, "sel_hit"), hitpos = sorted_calls(rec, "sel_hitpos");

    const uint32_t cap = frame_cap(dir, "tp_ledgeat");
    std::map<uint64_t, uint32_t> perFrame;
    for (auto& l : ledgeats) perFrame[l.frame]++;
    for (auto& g : gathers) {
      const uint64_t f = g.frame, base = g.pre_regs().rcx + kPool;
      if (cap && perFrame[f] >= cap) {
        nCapped++;
        continue;
      }
      auto dbg = g.pre_dump("dbg");
      if (dbg[0] || dbg[1]) ir::fail(f, "targeting debug bytes set");
      const PerchCtx ctx = zt::load<PerchCtx>(g.pre_dump("ctx"));
      load_lists(pool, g.pre_dump("lists"), base);

      GatherReplay w(gchk, f);
      w.stand = within(stands, g);
      w.resolves = within(resolves, g);
      w.comp = ir::merged(within(pbc, g), within(pbc2, g));
      w.accept = within(accepts, g);
      w.ledgeat = within(ledgeats, g);
      const auto builders = ir::merged(within(b1s, g), within(b2s, g));
      std::map<uint32_t, const ts::Call*> last;
      for (const ts::Call* b : builders) {
        const uint32_t i = rec_index(b->pre_regs().rdx, base, f);
        if (!last.count(i)) pool.rec[i] = zt::load<launch::PerchRecord>(b->pre_dump("rec"));
        last[i] = b;
        if (b->hook->name != "tp_b2") continue;
        const uint64_t p = ts::at<uint64_t>(b->pre_dump("stk"), 0x28);
        PerchEntity pe = zt::load<PerchEntity>(b->pre_dump("ent5"));
        pe.xform = nullptr;
        for (const ts::Call* x : within(bounds, *b))
          if (const ts::Dump* d = zt::raw(rec, x->pre, "x")) {
            ledge::CurveXform& cx = w.xforms[p];
            std::memset(&cx, 0, sizeof cx);
            std::memcpy(&cx, d->data.data(), 0x80);
            pe.xform = &cx;
          }
        w.ents[p] = pe;
      }
      for (uint32_t k = 0; k < pool.nAlt; ++k)
        if (!last.count(rec_index(game_ptr(pool, pool.alt[k], base), base, f))) ir::fail(f, "type-2 list from before the gather");
      for (uint32_t k = 0; k < pool.nNear; ++k)
        if (!last.count(rec_index(game_ptr(pool, pool.near[k], base), base, f))) ir::fail(f, "type-1 list from before the gather");

      auto tl = within(lists, g);
      if (tl.size() != 1) ir::fail(f, "not one hunter list call");
      const uint32_t n = ts::at<uint32_t>(tl[0]->post_dump("n"), 0);
      auto ents = tl[0]->post_dump("ents");
      if (n * sizeof(ledge::Entry) > ents.size()) {
        nLong++;
        continue;
      }
      std::vector<ledge::Entry> list(n);
      std::memcpy(list.data(), ents.data(), n * sizeof(ledge::Entry));

      const uint32_t before = pool.count;
      GatherPerches(ctx, pool, list.data(), n, w);
      if (w.tooBig) {
        nTooBig++;
        continue;
      }
      if (!w.empty()) ir::fail(f, "game made world calls the port did not");
      compare_lists(gchk, pool, g.post_dump("lists"), base, f);
      for (auto& [i, b] : last)
        ir::compare_words(gchk, &pool.rec[i], b->post_dump("rec"), sizeof(launch::PerchRecord), "record", f);
      for (uint32_t i = before; i < pool.count; ++i) nBuilt[pool.rec[i].Type == 2]++;
      nPaths += w.nPaths;
      nGather++;
    }

    // Issue and selection in record order; the pick persists between them as in the targeting object.
    PerchPick pick{};
    const ts::Call* lastIssue = nullptr;
    std::vector<const ts::Call*> events;
    for (auto& c : issues) events.push_back(&c);
    for (auto& c : perches) events.push_back(&c);
    std::sort(events.begin(), events.end(), [](auto x, auto y) { return ir::pre_ix(*x) < ir::pre_ix(*y); });
    for (const ts::Call* e : events) {
      const uint64_t f = e->frame, base = e->pre_regs().rcx + kPool;
      if (e->hook->name == "tp_issue") {
        lastIssue = e;
        if (!rec.hook_by_name("pi_sweep")) {
          pick.issued = true;
          pick.count = 0;
          continue;
        }
        load_lists(pool, e->pre_dump("lists"), base);
        static const char* kR[4] = {"r0", "r1", "r2", "r3"};
        uint32_t idx[4];
        for (uint32_t k = 0; k < pool.nAlt; ++k) {
          idx[k] = rec_index(game_ptr(pool, pool.alt[k], base), base, f);
          pool.rec[idx[k]] = zt::load<launch::PerchRecord>(e->pre_dump(kR[k]));
        }
        auto fl = e->pre_dump("flags");
        pick.issued = fl[0] != 0;
        IssueWorld q(ichk, f, base);
        for (uint32_t k = 0; k < pool.nAlt; ++k) q.recs[game_ptr(pool, pool.alt[k], base)] = pool.alt[k];
        q.ent = within(cpls, *e);
        q.comp = ir::merged(within(pbc, *e), within(pbc2, *e));
        q.cplign = within(cplign, *e);
        q.ign = within(ign, *e);
        q.unign = within(unign, *e);
        q.sweep = within(sweeps, *e);
        IssueAltSweeps(pool, pick, zt::vec(e->pre_dump("o")), q);
        if (!q.empty()) ir::fail(f, "game made issue calls the port did not");
        // +0x15038 / +0x15039 belong to the sibling issues 0x114b750 / 0x114b8f0 running on other threads.
        auto post = e->post_dump("flags");
        ichk.eq_u32(pick.issued, post[0], "issued flag", f);
        ichk.eq_u32(0, post[0xc], "debug copy +0x1503c", f);
        for (uint32_t k = 0; k < pool.nAlt; ++k)
          ir::compare_words(ichk, &pool.rec[idx[k]], e->post_dump(kR[k]), sizeof(launch::PerchRecord), "issued record", f);
        nSweeps += q.nSweeps;
        nIssue++;
        continue;
      }
      // Selection: the records as the last issue left them.
      const bool issued = e->pre_dump("flags")[0] != 0;
      if (issued) {
        if (!lastIssue || lastIssue->pre_regs().rcx != e->pre_regs().rcx) ir::fail(f, "selection without an issue");
        load_lists(pool, lastIssue->pre_dump("lists"), base);
        static const char* kR[4] = {"r0", "r1", "r2", "r3"};
        for (uint32_t k = 0; k < pool.nAlt; ++k)
          pool.rec[rec_index(game_ptr(pool, pool.alt[k], base), base, f)] =
              zt::load<launch::PerchRecord>(lastIssue->post_dump(kR[k]));
      }
      pick.issued = issued;
      ir::SweepReplay q;
      q.chk = &schk;
      q.frame = f;
      q.ready = within(ready, *e);
      q.result = within(result, *e);
      q.kind = within(kind, *e);
      q.hit = within(hit, *e);
      q.hitpos = within(hitpos, *e);
      const launch::PerchRecord* got = SelectPerch(pool, pick, q);
      if (!q.empty()) ir::fail(f, "game made collision result calls the port did not");
      schk.eq_u32(got != nullptr, e->post_regs().rax != 0, "selection result", f);
      if (issued) {
        schk.eq_u32(pick.count, ts::at<uint32_t>(e->post_dump("cnt"), 0), "selection count", f);
        if (pick.count)
          ir::compare_words(schk, &pick.rec, e->post_dump("out"), sizeof(launch::PerchRecord), "selected record", f);
        else
          schk.eq_u32(pick.rec.Type, ts::at<uint32_t>(e->post_dump("out"), 0), "selected record type", f);
      }
      nSel++;
      nPicked += got != nullptr;
    }
  }
  std::printf("perch: %llu gathers (%llu ledge paths, %llu type-1 and %llu type-2 records built; not replayable: %llu "
              "in frames at the tp_ledgeat cap, %llu with curves and %llu with hunter lists beyond the dumps), %llu issues (%llu sweeps), %llu "
              "selections (%llu picked)\n",
              (unsigned long long)nGather, (unsigned long long)nPaths, (unsigned long long)nBuilt[0],
              (unsigned long long)nBuilt[1], (unsigned long long)nCapped, (unsigned long long)nTooBig, (unsigned long long)nLong,
              (unsigned long long)nIssue, (unsigned long long)nSweeps,
              (unsigned long long)nSel, (unsigned long long)nPicked);
  int rc = gchk.report();
  rc |= ichk.report();
  rc |= schk.report();
  return rc;
}
