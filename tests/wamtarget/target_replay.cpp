// Replay of 0xfc8320 (msm2/wam_target.h TargetPick) on a recording made with
// data/scratch/claude-wam-targets/take/rp.spec (dev/wamtgt-3: Peter in the Motorpool hunter base, air punches, swing
// kicks and air combos next to hunters, then the same moves with none in range). Every engine answer the original
// got inside one target pick (the halo query, the component lookups and their fields, the Health / OnGround /
// MoverManager vfuncs, the awareness test, the bounds, the suggested target, HeroMeleeConfig, the traversal
// adjustment, the ground check, the actor lookups and transforms) is served to the port in a World; the port's
// picker, target handle, direction, point, flags and result id are compared with the recorded ones (the picker
// after the call, the query as 0xfc9460 reads it next). Picks on the ground (type 0 without the in-air flag:
// 0xfb0580 / 0xfb0020) are not ported and are counted, not replayed. The context target 0xfc97e0 is checked on the
// fields the take records (handle, actor, flags, id, location, direction, distance, height, WAMTarget flags).
// Usage: wamtarget_replay <recordings dir> <session>
#include <cstdio>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "msm2/wam_target.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wamtarget;

namespace {

using Bytes = std::span<const uint8_t>;

// A call's dump by label, empty when absent or unreadable.
Bytes Dmp(const ts::HookDef& h, const ts::CallRecord* cr, const char* label) {
  if (!cr) return {};
  for (const auto& def : h.dumps) {
    if (def.phase != cr->phase || def.label != label) continue;
    for (const auto& d : cr->dumps)
      if (d.id == def.id) return d.ok ? d.data : Bytes{};
  }
  return {};
}
const ts::Regs* RegsOf(const ts::HookDef& h, const ts::CallRecord* cr) {
  if (!cr) return nullptr;
  for (const auto& def : h.dumps) {
    if (def.phase != cr->phase || def.kind != 1) continue;
    for (const auto& d : cr->dumps)
      if (d.id == def.id && d.ok) return reinterpret_cast<const ts::Regs*>(d.data.data());
  }
  return nullptr;
}
template <class T>
T Get(Bytes b, size_t off) {
  if (off + sizeof(T) > b.size()) throw std::runtime_error("dump too short");
  T v;
  std::memcpy(&v, b.data() + off, sizeof v);
  return v;
}

struct Sub {  // one child call: its hook and records
  const ts::HookDef* h;
  const ts::CallRecord* pre;
  const ts::CallRecord* post;
};

[[noreturn]] void Missing(const char* what) { throw std::runtime_error(std::string("not recorded: ") + what); }

struct Comp {
  uint64_t ptr = 0;
  std::vector<uint8_t> c, c1b0, c6d8, pr;
};

struct ReplayWorld : World {
  uint64_t base = 0;
  uint64_t hero = 0;
  std::map<uint64_t, std::optional<Transform>> xf;  // actor -> transform (nullopt: none)
  std::map<uint64_t, uint32_t> handles;             // actor -> handle
  std::map<uint32_t, uint64_t> actors;              // handle -> actor (0x28a8970)
  std::map<std::pair<uint64_t, uint64_t>, Comp> comps;  // (actor, ClassInfo rva) -> component
  std::map<uint32_t, uint64_t> hcomps;              // component handle -> component (0x29bd7b0)
  std::map<uint64_t, Bytes> hcompData;              // component -> its +0x6d8 bytes
  std::map<uint64_t, bool> dead, ground, visible;   // by component
  std::map<uint64_t, std::pair<float, Vec3>> vel;   // by MoverManager
  std::map<uint64_t, float> bounds;                 // by actor
  std::vector<std::tuple<uint64_t, uint32_t, Vec3>> subs;
  std::vector<std::tuple<uint64_t, uint32_t, bool>> gnd;  // (wt, x bits, result)
  std::vector<Sub> halos;
  size_t haloNext = 0;
  std::optional<bool> sct;
  uint32_t sctHandle = 0;
  uint32_t meleeTarget = 0;
  std::optional<Vec3> move;
  std::vector<std::pair<Vec3, Vec3>> trav;
  size_t travNext = 0;
  uint32_t ownAware = 0;
  int mismatchCalls = 0;

  const Comp* C(uint64_t a, uint64_t cls) const {
    auto it = comps.find({a, cls});
    return it == comps.end() || !it->second.ptr ? nullptr : &it->second;
  }
  Actor Hero() override { return hero; }
  const Transform* TransformOf(Actor a) override {
    auto it = xf.find(a);
    if (it == xf.end()) Missing("an actor transform");
    return it->second ? &*it->second : nullptr;
  }
  uint32_t HandleOf(Actor a) override {
    auto it = handles.find(a);
    if (it == handles.end()) Missing("an actor handle");
    return it->second;
  }
  Actor ActorOf(uint32_t h) override {
    auto it = actors.find(h);
    if (it == actors.end()) Missing("a handle lookup");
    return it->second;
  }
  uint32_t Halo(int, float radius, bool needC, bool needD, HaloHit* out, uint32_t max) override {
    if (haloNext >= halos.size()) Missing("a halo query");
    const Sub& s = halos[haloNext++];
    const ts::Regs* r = RegsOf(*s.h, s.pre);
    const Bytes stk = Dmp(*s.h, s.pre, "stk");
    if (r->xmm_u(2) != __builtin_bit_cast(uint32_t, radius) || uint8_t(r->r9) != needC ||
        Get<uint8_t>(stk, 0x28) != needD || Get<uint32_t>(stk, 0x38) != max)
      mismatchCalls++;
    const uint32_t n = Get<uint32_t>(Dmp(*s.h, s.post, "n"), 0);
    const Bytes hits = Dmp(*s.h, s.post, "hits");
    for (uint32_t i = 0; i < n; ++i)
      out[i] = {Get<uint64_t>(hits, 16 * i), Get<float>(hits, 16 * i + 8), Get<uint8_t>(hits, 16 * i + 12),
                Get<uint8_t>(hits, 16 * i + 13)};
    return n;
  }
  void Info(Actor a, TargetInfo* o) override {
    *o = TargetInfo{};
    if (const Comp* wt = C(a, 0xb2173d0)) {
      o->hasWamTarget = true;
      o->wamTarget = wt->ptr;
      o->wamFlags = Get<uint32_t>(wt->c, 0x108) | Get<uint32_t>(wt->c, 0x10c);
      if (!wt->pr.empty()) {
        o->nearGroundHeight = Get<float>(wt->pr, 0xb8);
        if (wt->c[0x11e]) o->subLocations = Get<uint32_t>(wt->pr, 0x70);
      }
      auto g = hcomps.find(Get<uint32_t>(wt->c, 0x70));
      o->hasGroundProvider = g != hcomps.end() && g->second;
      auto m = hcomps.find(Get<uint32_t>(wt->c, 0x5c));
      if (m != hcomps.end() && m->second) {
        o->hasWtMover = true;
        o->wtMoverHeight = Get<float>(hcompData.at(m->second), 8);
      }
    }
    if (const Comp* td = C(a, 0xc24ffc0)) {
      o->hasTargetData = true;
      o->targetTypes = Get<uint32_t>(td->c, 0x4c);
      o->targetable = td->c1b0.size() > 6 ? td->c1b0[6] : 1;
    }
    if (const Comp* h = C(a, 0xc21e6b0)) {
      o->hasHealth = true;
      auto d = dead.find(h->ptr);
      o->dead = d != dead.end() && d->second;
      o->healthFlags = h->c[0x100];
    }
    if (const Comp* e = C(a, 0xb2174c0)) {
      o->hasExclude = true;
      o->excludeFinishers = e->c[0x48];
      o->excludeCounters = e->c[0x49];
    }
    o->hasAwareness = C(a, 0xae7e600) != nullptr;
    if (const Comp* g = C(a, 0xb2175c0)) {
      o->hasOnGround = true;
      auto it = ground.find(g->ptr);
      o->onGround = it != ground.end() && it->second;
    }
    if (const Comp* m = C(a, 0xc22b320)) {
      o->hasMover = true;
      o->moverGround = Get<float>(m->c6d8, 4);
      o->moverHeight = Get<float>(m->c6d8, 8);
    }
    o->hasMoverManager = C(a, 0xc22b210) != nullptr;
  }
  bool Visible(Actor a) override {
    const Comp* aw = C(a, 0xae7e600);
    auto it = aw ? visible.find(aw->ptr) : visible.end();
    if (it == visible.end()) Missing("an awareness test");
    return it->second;
  }
  bool HeroAwareness() override {
    auto it = hcomps.find(ownAware);
    if (it == hcomps.end()) Missing("the hero's AwarenessTargetability");
    return it->second != 0;
  }
  bool GroundProvider(Actor a, float x) override {
    const Comp* wt = C(a, 0xb2173d0);
    for (auto& [w, xb, res] : gnd)
      if (wt && w == wt->ptr && xb == __builtin_bit_cast(uint32_t, x)) return res;
    Missing("a ground provider answer");
  }
  Vec3 SubLocation(Actor a, uint32_t j) override {
    const Comp* wt = C(a, 0xb2173d0);
    for (auto& [w, i, p] : subs)
      if (wt && w == wt->ptr && i == j) return p;
    Missing("a sub-location");
  }
  float Velocity(Actor a, Vec3* dir) override {
    const Comp* m = C(a, 0xc22b210);
    auto it = m ? vel.find(m->ptr) : vel.end();
    if (it == vel.end()) Missing("a velocity");
    *dir = it->second.second;
    return it->second.first;
  }
  float BoundsCenterY(Actor a) override {
    auto it = bounds.find(a);
    if (it == bounds.end()) Missing("bounds");
    return it->second;
  }
  bool SuggestedTarget(uint32_t* h) override {
    if (!sct) Missing("the suggested target");
    *h = sctHandle;
    return *sct;
  }
  uint32_t MeleeTarget() override { return meleeTarget; }
  Vec3 MoveDirection() override {
    if (!move) Missing("the move direction");
    return *move;
  }
  uint32_t RangedTargets(uint32_t*, uint32_t) override { Missing("the ranged targets"); }
  Actor CollTarget(uint32_t) override { Missing("the ranged collider's target"); }
  bool FreeRunTarget(uint32_t*) override { Missing("the free run target (0x10a1170)"); }
  bool HasUser() override { Missing("the WAMUser (filter flag 0x40)"); }
  uint32_t FinisherLevel() override { Missing("the finisher level (0xfb9c00)"); }
  bool UserFba4d0() override { Missing("0xfba4d0"); }
  bool FinisherAllowed(Actor, uint32_t) override { Missing("0xfc4580"); }
  float RangedValue(uint32_t) override { Missing("the ranged target value (0x10ddb10)"); }
  uint32_t AttackPickerTarget() override { Missing("the attack picker's +0x64"); }
  bool MeleeManagerHas(uint32_t) override { Missing("0x10b7060"); }
  bool NavPointAt(uint32_t, NavPoint*) override { Missing("the nav position tracker"); }
  bool NavPosition(uint32_t, Vec3*) override { Missing("the nav position tracker"); }
  bool NavRay(const NavPoint&, const Vec3&, const Vec3&, Vec3*) override { Missing("a navmesh ray"); }
  void TraversalAdjust(Vec3* dir) override {
    if (travNext >= trav.size()) Missing("the traversal adjustment");
    auto& [in, out] = trav[travNext++];
    if (std::memcmp(&in, dir, 12)) mismatchCalls++;
    *dir = out;
  }
};

Transform ToTransform(Bytes b) {
  Transform t{};
  std::memcpy(&t, b.data(), std::min<size_t>(b.size(), sizeof t));
  return t;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: wamtarget_replay <recordings dir> <session>\n");
    return 2;
  }
  ts::set_game_mxcsr();
  const std::string dir = std::string(argv[1]) + "/" + argv[2];
  const std::set<std::string> keep = {"wam_tgt", "wam_ctxu", "wam_ctxt", "rp_halo", "rp_comp", "rp_comp2",
                                      "rp_hcomp", "rp_health", "rp_health2", "rp_ground", "rp_ground2", "rp_vis",
                                      "rp_vel", "rp_bounds", "rp_sct", "rp_sctget", "rp_cfg", "rp_sub", "rp_trav",
                                      "rp_pos", "rp_gnd", "rp_move", "rp_handle", "tp_sel_faf920", "tp_sel_fb0580",
                                      "tp_sel_fb0020", "tq_loc", "tq_comp", "tq_comp2", "tq_handle", "tq_side",
                                      "tq_flags"};
  const ts::Recording rec = ts::Recording::load(dir, keep);
  std::map<uint32_t, const ts::HookDef*> byId;
  for (const auto& [id, h] : rec.hooks) byId[id] = &h;
  ts::Checker ck{"wamtarget_replay"};
  long picks = 0, skippedGround = 0, incomplete = 0, withTarget = 0;
  std::map<std::pair<int, int>, std::pair<long, long>> kinds;  // (type, kind) -> picks, with a target
  const auto& R = rec.records;
  // The query each wam_tgt fills: the next wam_ctxu's source on the thread.
  for (size_t i = 0; i < R.size(); ++i) {
    const ts::HookDef& h = *byId.at(R[i].hook);
    if (h.name != "wam_tgt" || R[i].phase != 0) continue;
    const ts::CallRecord* pre = &R[i];
    // Children until this call's post record.
    std::vector<Sub> kids;
    std::map<std::pair<uint32_t, uint64_t>, size_t> open;
    const ts::CallRecord* post = nullptr;
    size_t j = i + 1;
    for (; j < R.size(); ++j) {
      const ts::HookDef& k = *byId.at(R[j].hook);
      if (R[j].tid != pre->tid) continue;
      if (&k == &h && R[j].seq == pre->seq) {
        post = &R[j];
        break;
      }
      if (k.name.rfind("rp_", 0) != 0 && k.name.rfind("tp_sel_", 0) != 0) continue;
      if (R[j].phase == 0) {
        open[{R[j].hook, R[j].seq}] = kids.size();
        kids.push_back({&k, &R[j], nullptr});
      } else {
        auto it = open.find({R[j].hook, R[j].seq});
        if (it != open.end()) kids[it->second].post = &R[j];
        else kids.push_back({&k, nullptr, &R[j]});
      }
    }
    if (!post) continue;
    // The query as fc9460 reads it after this pick.
    Bytes after;
    for (size_t m = j + 1; m < R.size(); ++m) {
      const ts::HookDef& k = *byId.at(R[m].hook);
      if (R[m].tid != pre->tid) continue;
      if (k.name == "wam_ctxu" && R[m].phase == 0) {
        after = Dmp(k, &R[m], "src");
        break;
      }
      if (k.name == "wam_tgt") break;
    }
    const Bytes q = Dmp(h, pre, "q"), tp = Dmp(h, pre, "tp"), amp = Dmp(h, pre, "amp"), stk = Dmp(h, pre, "stk");
    const Bytes tpAfter = Dmp(h, post, "tp");
    if (q.empty() || tp.size() != sizeof(Picker) || amp.empty() || tpAfter.size() != sizeof(Picker)) {
      incomplete++;
      continue;
    }
    Query qq{Get<Vec3>(q, 4), Get<int32_t>(q, 0x14), Get<int32_t>(q, 0x20), Get<uint32_t>(q, 0x2c)};
    bool air = false, ground = false;
    for (const Sub& s : kids) {
      air |= s.h->name == "tp_sel_faf920";
      ground |= s.h->name == "tp_sel_fb0580" || s.h->name == "tp_sel_fb0020";
    }
    const bool typeDefault = qq.type < 1 || qq.type > 16;
    if (typeDefault && (ground || !air)) {
      skippedGround++;
      continue;
    }
    // The world from the children.
    ReplayWorld w;
    w.base = rec.image_base;
    w.hero = Get<uint64_t>(amp, 0x10);
    w.xf[w.hero] = std::nullopt;
    if (Bytes hx = Dmp(h, pre, "hxf"); !hx.empty()) w.xf[w.hero] = ToTransform(hx);
    if (Bytes ha = Dmp(h, pre, "hact"); !ha.empty())
      w.handles[w.hero] = uint32_t(Get<uint16_t>(ha, 8) & 0x7ff) << 20 | (Get<uint32_t>(ha, 0xc) & 0xfffff);
    w.meleeTarget = Get<uint32_t>(Dmp(h, pre, "mt"), 0);
    w.ownAware = Get<uint32_t>(tp, 0x58);
    MeleeConfig cfg{};
    bool haveCfg = false;
    auto actorBytes = [&](uint64_t a, Bytes act, Bytes x) {
      if (!a) return;
      if (!act.empty()) w.handles[a] = uint32_t(Get<uint16_t>(act, 8) & 0x7ff) << 20 | (Get<uint32_t>(act, 0xc) & 0xfffff);
      if (!act.empty()) {
        if (Get<uint64_t>(act, 0) == 0) w.xf[a] = std::nullopt;
        else if (!x.empty()) w.xf[a] = ToTransform(x);
      }
    };
    for (const Sub& s : kids) {
      const std::string& n = s.h->name;
      const ts::Regs* r0 = RegsOf(*s.h, s.pre);
      const ts::Regs* r1 = RegsOf(*s.h, s.post);
      if (n == "rp_halo") w.halos.push_back(s);
      else if ((n == "rp_comp" || n == "rp_comp2") && r0 && r1) {
        const uint64_t a = r0->rcx - (n == "rp_comp" ? 0x80 : 0x58);
        Comp& c = w.comps[{a, r0->rdx - rec.image_base}];
        c.ptr = r1->rax;
        auto cp = [](Bytes b) { return std::vector<uint8_t>(b.begin(), b.end()); };
        c.c = cp(Dmp(*s.h, s.post, "c"));
        c.c1b0 = cp(Dmp(*s.h, s.post, "c1b0"));
        c.c6d8 = cp(Dmp(*s.h, s.post, "c6d8"));
        c.pr = cp(Dmp(*s.h, s.post, "pr"));
      } else if (n == "rp_hcomp" && r1) {
        const uint32_t hh = Get<uint32_t>(Dmp(*s.h, s.pre, "h"), 0);
        w.hcomps[hh] = r1->rax;
        if (r1->rax) w.hcompData[r1->rax] = Dmp(*s.h, s.post, "c6d8");
      } else if ((n == "rp_health" || n == "rp_health2") && r0 && r1) w.dead[r0->rcx] = uint8_t(r1->rax);
      else if ((n == "rp_ground" || n == "rp_ground2") && r0 && r1) w.ground[r0->rcx] = uint8_t(r1->rax);
      else if (n == "rp_vis" && r0 && r1) w.visible[r0->rdx] = uint8_t(r1->rax);
      else if (n == "rp_vel" && r0 && r1) w.vel[r0->rcx] = {r1->xmm_f(0), Get<Vec3>(Dmp(*s.h, s.post, "dir"), 0)};
      else if (n == "rp_bounds" && r0) w.bounds[r0->rcx] = Get<float>(Dmp(*s.h, s.post, "b"), 4);
      else if (n == "rp_sct" && r1) w.sct = uint8_t(r1->rax);
      else if (n == "rp_sctget") w.sctHandle = Get<uint32_t>(Dmp(*s.h, s.post, "h"), 0);
      else if (n == "rp_cfg" && r1 && r1->rax) {
        const Bytes rng = Dmp(*s.h, s.post, "rng"), acc = Dmp(*s.h, s.post, "acc");
        auto range = [&](size_t off) {
          Range g;
          std::memcpy(&g, rng.data() + off + 8, 0x18);
          g.ignoreSnapNoInput = rng[off + 0x20];
          return g;
        };
        cfg.airMelee = range(0x58 - 0x58);
        cfg.airToGround = range(0x80 - 0x58);
        cfg.swingKick = range(0xf8 - 0x58);
        cfg.perch = range(0x1c0 - 0x58);
        std::memcpy(&cfg.distNear, acc.data() + 8, 24);
        haveCfg = true;
      } else if (n == "rp_sub" && r0) w.subs.push_back({r0->rcx, uint32_t(r0->r8), Get<Vec3>(Dmp(*s.h, s.post, "out"), 0)});
      else if (n == "rp_trav") w.trav.push_back({Get<Vec3>(Dmp(*s.h, s.pre, "dir"), 0), Get<Vec3>(Dmp(*s.h, s.post, "dir"), 0)});
      else if (n == "rp_pos" && r0) actorBytes(r0->rcx, Dmp(*s.h, s.pre, "act"), Dmp(*s.h, s.pre, "xf"));
      else if (n == "rp_gnd" && r0 && r1) w.gnd.push_back({r0->rcx, r0->xmm_u(1), uint8_t(r1->rax) != 0});
      else if (n == "rp_move") w.move = Get<Vec3>(Dmp(*s.h, s.post, "out"), 0);
      else if (n == "rp_handle" && r1) {
        const uint32_t hh = Get<uint32_t>(Dmp(*s.h, s.pre, "h"), 0);
        w.actors[hh] = r1->rax;
        actorBytes(r1->rax, Dmp(*s.h, s.post, "act"), Dmp(*s.h, s.post, "xf"));
      }
    }
    // Candidates whose transform the original never read through a call: the halo hits it read inline.
    for (const Sub& s : w.halos) {
      const uint32_t n = Get<uint32_t>(Dmp(*s.h, s.post, "n"), 0);
      const Bytes hits = Dmp(*s.h, s.post, "hits");
      for (uint32_t k = 0; k < n; ++k) w.xf.try_emplace(Get<uint64_t>(hits, 16 * k), std::nullopt);
    }
    Picker p;
    std::memcpy(&p, tp.data(), sizeof p);
    const LockEntry lock{Get<uint32_t>(amp, 0x78c), Get<int32_t>(amp, 0x790), Get<int32_t>(amp, 0x794)};
    AttackPickerView av{Get<uint32_t>(amp, 0x64), &lock, Get<int32_t>(amp, 0x798), air ? 4u : 0u};
    const Actor override = stk.empty() ? 0 : Get<uint64_t>(stk, 0x40);
    PickResult res;
    try {
      if (!haveCfg && (qq.type == 1 || qq.type == 5 || typeDefault)) Missing("HeroMeleeConfig");
      res = TargetPick(av, p, qq, override, cfg, w);
    } catch (const std::exception& e) {
      incomplete++;
      if (incomplete <= 5) std::fprintf(stderr, "frame %lu: %s\n", (unsigned long)pre->frame, e.what());
      continue;
    }
    picks++;
    withTarget += res.handle != 0;
    auto& kc = kinds[{qq.type, qq.kind}];
    kc.first++;
    kc.second += res.handle != 0;
    const uint64_t f = pre->frame;
    ck.eq_bytes({(const uint8_t*)&p, sizeof p}, tpAfter, "picker", f);
    ck.eq_u32(res.handle, Get<uint32_t>(Dmp(h, post, "out"), 0), "handle", f);
    const Vec3 od = Get<Vec3>(Dmp(h, post, "dir"), 0);
    ck.eq_bytes({(const uint8_t*)&res.dir, 12}, {(const uint8_t*)&od, 12}, "dir", f);
    ck.eq_u32(w.mismatchCalls, 0, "engine call arguments", f);
    if (res.hasPoint) {
      const Vec3 op = Get<Vec3>(Dmp(h, post, "pos"), 0);
      ck.eq_bytes({(const uint8_t*)&res.point, 12}, {(const uint8_t*)&op, 12}, "point", f);
    }
    if (!after.empty()) {
      ck.eq_u32(res.handle, Get<uint32_t>(after, 0), "query handle", f);
      ck.eq_u32(res.resultId, Get<uint32_t>(after, 0x24), "query result id", f);
      ck.eq_u32(res.flags, Get<uint8_t>(after, 0x28), "query entry flags", f);
    }
  }
  std::printf("wamtarget_replay %s: %ld target picks replayed (%ld with a target), %ld on the ground skipped (not "
              "ported), %ld incomplete\n",
              argv[2], picks, withTarget, skippedGround, incomplete);
  for (const auto& [tk, n] : kinds)
    std::printf("  type %d kind %d: %ld picks, %ld with a target\n", tk.first, tk.second, n.first, n.second);
  return ck.report();
}
