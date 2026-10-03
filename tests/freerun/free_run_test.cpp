// Differential test of HeroFreeRunTargeting's batch phases (free_run.spec): inputs 0x109c800, search 0x109c4f0,
// sweeps 0x109c570 and results 0x109c640. Each recorded phase call runs from its recorded component; the hooked
// engine calls answer from the recording in the recorded order (the config reads in any order) and the component
// must end bit-identical, except the kept fit's bytes the original leaves to its stack.
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>

#include "../abilities/kids.h"
#include "common.h"
#include "msm2/freerun.h"

using namespace msm2;
using namespace msm2::freerun;
using ab::Kids;
using ledge::CurveXform;
using ledge::SegPath;

namespace {

constexpr uint64_t kMarkupClass = 0xb1f0c00, kLedgePathClass = 0xb1f8b70, kLedgeRefClass = 0xb215be0;

const char* ValidationName(Validation v) {
  switch (v) {
    case Validation::RunLaunch: return "IssueRunLaunchValidation";
    case Validation::StepUp: return "IssueStepUpValidation";
    case Validation::MeleeVault: return "IssueMeleeVaultTargetValidation";
    case Validation::DismountClearable: return "IssueDismountClearableTests";
    case Validation::ChainTarget: return "PostProcessChainTarget";
  }
  __builtin_trap();
}

ts::Call AsCall(const st::Node& n) { return {n.hook, 0, n.frame, n.pre, n.post}; }

template <class T>
T Load(std::span<const uint8_t> d, size_t off = 0) {
  return st::load<T>(d, off);
}

// The config 0x10a06c0 reads: the override volume's blocks when it has one, else HeroTraversalConfig's.
struct Config {
  FreeRunConfig out{}, in{};
  bool has = false;
  explicit Config(const st::Node& phase) {
    for (const st::Node* k : phase.kids) {
      if (k->name() == "fr_ovvol" && k->dump(1, "ov")) {
        out = Load<FreeRunConfig>(k->post_dump("ov")), in = Load<FreeRunConfig>(k->post_dump("ovin"));
        has = true;
        return;
      }
    }
    for (const st::Node* k : phase.kids) {
      if (k->name() == "fr_travcfg") {
        out = Load<FreeRunConfig>(k->post_dump("cfg")), in = Load<FreeRunConfig>(k->post_dump("cfgin"));
        has = true;
        return;
      }
    }
  }
  const FreeRunConfig& get(bool indoor) const {
    if (!has) __builtin_trap();
    return indoor ? in : out;
  }
};

// An entity the port holds as an opaque value: its first 0x10 bytes (link id) and, from a markup link, its kind 4
// path curve.
struct Ent {
  std::span<const uint8_t> head;
  const CurveXform* curve = nullptr;
};

const std::set<std::string> kKids = {
    "fr_stick", "fr_bind",  "fr_ref",     "fr_resolve", "fr_comp",   "fr_comp2", "fr_hcomp", "fr_eid",
    "fr_ent",   "fr_pos",   "fr_tracker", "fr_links",   "fr_link",   "fr_linked", "fr_ehandle", "fr_lref",
    "fr_sweep", "fr_ray",   "fr_result",  "fr_hitpos",  "fr_dropoff", "fr_indoor"};

struct World final : InputWorld, SearchWorld, ChainWorld, ResultWorld {
  const st::Node& phase;
  Kids k;
  ts::Checker& chk;
  uint64_t img;
  Config cfg;
  std::span<const uint8_t> post;  // the recorded component after the phase
  std::deque<ledgetest::OwnedCurve> curves;
  std::deque<std::vector<uint8_t>> samples;
  std::deque<CurveXform> owners;
  std::map<uint64_t, const CurveXform*> bound;  // handle -> its bound curve (null: not type 4)
  std::deque<Ent> ents;

  World(const st::Node& phase, ts::Checker& chk, uint64_t img)
      : phase(phase), k(phase, kKids, chk), chk(chk), img(img), cfg(phase), post(phase.post_dump("hunt")) {}

  void no(const char* what) {
    std::fprintf(stderr, "%s at frame %llu\n", what, (unsigned long long)phase.frame);
    std::abort();
  }
  const st::Node& take(const char* name) {
    const st::Node* n = k.take(name);
    if (!n) throw Desync{};
    return *n;
  }
  struct Desync {};
  const st::Node& comp(uint64_t classInfo) {
    const st::Node& n = take(k.cur < k.list.size() && k.list[k.cur]->name() == "fr_comp2" ? "fr_comp2" : "fr_comp");
    k.u32(&n, uint32_t(n.dump_addr(0, "ci") - img), uint32_t(classInfo), "class");
    return n;
  }
  const CurveXform* curve(const st::Node& n) {
    if (!n.dump(1, "R")) return nullptr;
    ledgetest::OwnedCurve& o = curves.emplace_back();
    ledgetest::curve_from(o, AsCall(n), 1);
    const auto smp = n.post_dump("smp");
    o.x.curve.samples = reinterpret_cast<const float*>(samples.emplace_back(smp.begin(), smp.end()).data());
    if ((o.x.f5c >> 24) == 4 && (!o.fits() || o.x.curve.nsamples * 4u > smp.size())) {
      std::fprintf(stderr, "curve: %u points, %u spline segments, %u samples\n", o.x.curve.npts,
                   o.x.curve.spline ? o.s.n : 0u, o.x.curve.nsamples);
      no("ledge curve longer than its dumps");
    }
    return &o.x;
  }
  uint64_t ent(const st::Node& n, const char* label, const CurveXform* c) {
    auto d = n.dump(1, label);
    if (!d) return 0;
    ents.push_back({*d, c});
    return ents.size();
  }
  const Ent& entity(uint64_t e) {
    if (e == 0 || e > ents.size()) no("entity the recording did not hand out");
    return ents[e - 1];
  }

  // InputWorld.
  const Mat4* frame() override {
    auto d = phase.dump(0, "frame");
    return d ? reinterpret_cast<const Mat4*>(d->data()) : nullptr;
  }
  Vec3 stick(const stick::Args&, float* mag) override {
    const st::Node& n = take("fr_stick");
    *mag = Load<float>(n.post_dump("mag"));
    return Load<Vec3>(n.post_dump("out"));
  }
  Mat3 camera() override {
    const Mat4 m = Load<Mat4>(post, offsetof(FreeRunTargeting, camera));
    Mat3 c;
    for (int i = 0; i < 3; ++i) c.r[i] = {m.r[i].x, m.r[i].y, m.r[i].z};
    return c;
  }
  Vec3 velocity() override { return Load<Vec3>(post, offsetof(FreeRunTargeting, vel)); }
  bool flags7c4(uint32_t* out) override {
    auto d = phase.dump(0, "f7c4");
    if (d) *out = Load<uint32_t>(*d);
    return d.has_value();
  }
  std::span<const Entry> paths() override {
    const auto* h = reinterpret_cast<const FreeRunTargeting*>(post.data());
    return {h->paths, h->pathCount};
  }

  // SegLookup / RefLookup.
  bool bind(uint64_t handle, SegPath* out) override {
    const st::Node& n = take("fr_bind");
    k.u32(&n, uint32_t(handle), Load<uint32_t>(n.pre_dump("h")), "handle");
    const auto q = n.post_dump("q");
    if (Load<uint64_t>(q) != n.dump_addr(0, "e")) return false;
    SegPath p;
    p.comp = Load<uint64_t>(q, 8) != 0;
    if (p.comp) {
      const auto c = n.post_dump("comp");
      p.compHandle = Load<uint32_t>(c, 0x1c);
      p.flags78 = Load<uint32_t>(c, 0x78);
      if (auto o = n.dump(1, "owner")) {
        CurveXform& x = owners.emplace_back();
        std::memcpy(&x, o->data(), 0x80);
        p.owner = &x;
      }
    }
    p.x = Load<uint64_t>(q, 0x10) ? curve(n) : nullptr;
    bound[handle] = p.x;
    *out = p;
    return true;
  }
  const CurveXform* resolve(uint64_t handle, Vec3* joint) override {
    const st::Node& n = take("fr_ref");
    k.u32(&n, uint32_t(handle), Load<Entry>(n.pre_dump("e")).handle, "handle");
    *joint = {};
    for (const st::Node* j : n.kids)
      if (j->name() == "fr_joint") *joint = Load<Vec3>(j->post_dump("off"));
    const auto b = bound.find(handle);
    if (b == bound.end()) no("refresh of a handle no bind answered");
    return b->second;
  }

  // DirectedWorld.
  bool targetPosition(uint32_t handle, Vec3* p) override {
    const st::Node& e = take("fr_ent");
    k.u32(&e, handle, Load<uint32_t>(e.pre_dump("id")), "id");
    if (!e.dump(1, "ent")) return false;
    *p = Load<Vec3>(take("fr_pos").post_dump("p"));
    return true;
  }

  // ScoreWorld.
  bool markup(uint64_t handle, uint32_t* f1c, bool* f133) override {
    const st::Node& r = take("fr_resolve");
    k.u32(&r, uint32_t(handle), Load<uint32_t>(r.pre_dump("h")), "handle");
    auto c = comp(kMarkupClass).dump(1, "comp");
    if (!c) return false;
    *f1c = Load<uint32_t>(*c, 0x1c);
    *f133 = Load<uint8_t>(*c, 0x133) != 0;
    return true;
  }
  void pathComponent(uint32_t handle, uint64_t* flags78, uint8_t* kind) override {
    const st::Node& n = take("fr_hcomp");
    k.u32(&n, handle, Load<uint32_t>(n.pre_dump("h")), "handle");
    const auto c = n.post_dump("comp");
    *flags78 = Load<uint64_t>(c, 0x78);
    *kind = Load<uint8_t>(c, 0x87);
  }
  const CurveXform* transform(uint64_t handle) override {
    const st::Node& r = take("fr_resolve");
    k.u32(&r, uint32_t(handle), Load<uint32_t>(r.pre_dump("h")), "handle");
    if (!r.dump(1, "ent")) return nullptr;
    const auto b = bound.find(handle);
    if (b == bound.end()) no("transform of a handle no bind answered");
    return b->second;
  }

  // FitWorld.
  uint32_t entityId(uint64_t handle) override {
    const st::Node& n = take("fr_eid");
    k.u32(&n, uint32_t(handle), Load<uint32_t>(n.pre_dump("h")), "handle");
    return Load<uint32_t>(n.post_dump("id"));
  }
  uint64_t scoreMarkup(uint32_t handle, uint8_t out[4]) override {
    const st::Node& n = take("fr_hcomp");
    k.u32(&n, handle, Load<uint32_t>(n.pre_dump("h")), "handle");
    auto c = n.dump(1, "comp");
    if (!c) return 0;
    std::memcpy(out, c->data() + 0x12e, 4);
    return n.dump_addr(1, "comp");
  }

  // EntityWorld.
  uint64_t entityOf(uint32_t id) override {
    const st::Node& n = take("fr_ent");
    k.u32(&n, id, Load<uint32_t>(n.pre_dump("id")), "id");
    return ent(n, "ent", nullptr);
  }
  Vec3 position(uint64_t e) override {
    entity(e);
    return Load<Vec3>(take("fr_pos").post_dump("p"));
  }

  // ValidationWorld.
  uint32_t issue(const char* hook, Validation v, const Vec3& from, const Vec3& to, const float* radius) {
    const st::Node& n = take(hook);
    k.v3(&n, from, n.pre_dump("from"), "from");
    k.v3(&n, to, n.pre_dump("to"), "to");
    if (radius) k.f32(&n, *radius, Load<float>(n.pre_dump("rad")), "radius");
    const auto name = n.pre_dump("name");
    const std::string s(reinterpret_cast<const char*>(name.data()), strnlen((const char*)name.data(), name.size()));
    k.u32(&n, s.find(std::string("::") + ValidationName(v) + "(") != std::string::npos, 1, "validation name");
    return Load<uint32_t>(n.post_dump("h"));
  }
  uint32_t issueSweep(Validation v, const Vec3& from, const Vec3& to, float radius) override {
    return issue("fr_sweep", v, from, to, &radius);
  }
  uint32_t issueRay(Validation v, const Vec3& from, const Vec3& to) override {
    return issue("fr_ray", v, from, to, nullptr);
  }

  // MeleeVaultWorld.
  uint32_t frameCounter() override { return Load<uint32_t>(phase.pre_dump("clock")); }

  // MarkupWorld.
  uint64_t trackerTarget() override { return take("fr_tracker").dump_addr(1, "t"); }
  uint64_t markup(uint64_t, uint8_t bytes[4]) override {
    const st::Node& n = comp(kMarkupClass);
    auto c = n.dump(1, "comp");
    if (!c) return 0;
    std::memcpy(bytes, c->data() + 0x12e, 4);
    return n.dump_addr(1, "comp");
  }
  uint32_t linkCount(uint64_t m) override {
    const st::Node& n = take("fr_links");
    k.u32(&n, uint32_t(m), uint32_t(n.dump_addr(0, "m")), "markup");
    return uint32_t(n.dump_addr(1, "n"));
  }
  uint64_t link(uint64_t m, uint32_t i) override {
    const st::Node& n = take("fr_link");
    k.u32(&n, uint32_t(m), uint32_t(n.dump_addr(0, "m")), "markup");
    k.u32(&n, i, uint32_t(n.dump_addr(0, "i")), "index");
    return ent(n, "ent", curve(n));
  }
  bool ledgeMid(uint64_t e, Mat4* m, Vec3* local) override {
    const Ent& x = entity(e);
    if (!comp(kLedgePathClass).dump(1, "comp")) return false;
    if (!x.curve || (x.curve->f5c >> 24) != 4) return false;
    *m = x.curve->m;
    *local = ledge::Eval(x.curve->curve, 0.5f);
    return true;
  }
  uint32_t linkId(uint64_t e) override {
    const Ent& x = entity(e);
    return (Load<uint16_t>(x.head, 8) & 0x7ffu) << 20 | (Load<uint32_t>(x.head, 0xc) & 0xfffffu);
  }
  Vec3 ledgeDir(uint64_t e, float t) override {
    entity(e);
    const st::Node& h = take("fr_ehandle");
    const st::Node& b = take("fr_lref");
    k.u32(&b, uint32_t(b.pre_regs().rdx), Load<uint32_t>(h.post_dump("h")), "handle");
    k.f32(&b, t, b.pre_regs().xmm_f(2), "t");
    return Load<Vec3>(b.post_dump("out"), 0x10);
  }

  // ChainWorld.
  bool linked(uint64_t m, uint32_t id) override {
    const st::Node& n = take("fr_linked");
    k.u32(&n, uint32_t(m), uint32_t(n.dump_addr(0, "m")), "markup");
    k.u32(&n, id, uint32_t(n.dump_addr(0, "id")), "id");
    return n.dump_addr(1, "r") & 0xff;
  }

  // ResultWorld.
  uint64_t result(uint32_t handle) override {
    const st::Node& n = take("fr_result");
    k.u32(&n, handle, Load<uint32_t>(n.pre_dump("h")), "handle");
    return n.dump_addr(1, "r");
  }
  Vec3 hitPosition(uint64_t r) override {
    const st::Node& n = take("fr_hitpos");
    k.u32(&n, uint32_t(r), uint32_t(n.dump_addr(0, "r")), "result");
    return Load<Vec3>(n.post_dump("pos"));
  }
  const FreeRunConfig& config(bool indoor) override { return cfg.get(indoor); }
  bool nearDropoff() override { return take("fr_dropoff").dump_addr(1, "r") & 0xff; }
  bool indoor() override { return take("fr_indoor").dump_addr(1, "r") & 0xff; }
  bool perchPath(uint8_t* flagB, uint32_t* id) override {
    auto ref = comp(kLedgeRefClass).dump(1, "comp");
    if (!ref) return false;
    const st::Node& r = take("fr_resolve");
    k.u32(&r, Load<uint32_t>(*ref, 0x7c), Load<uint32_t>(r.pre_dump("h")), "perch handle");
    auto e = r.dump(1, "ent");
    if (!e) return false;
    auto c = comp(kLedgePathClass).dump(1, "comp");
    if (!c) return false;
    *flagB = Load<uint64_t>(*c, 0x78) >> 0xb & 1;
    *id = (Load<uint16_t>(*e, 8) & 0x7ffu) << 20 | (Load<uint32_t>(*e, 0xc) & 0xfffffu);
    return true;
  }
};

void MaskUnwritten(FitTarget& t) {
  std::memset(t._1c, 0, sizeof t._1c), std::memset(t._34, 0, sizeof t._34), std::memset(t.land, 0, sizeof t.land);
  std::memset(t._4d, 0, sizeof t._4d);
  t.prio = t.blockAlong = 0.0f;
  t.flag42 = t.nearDropoff = t.dismount = 0;
}

// A listed target is a stack copy too; the list writes its priority, blockAlong and flag42, and the search sets
// dismount on the first one only.
void MaskListed(FitTarget& t, bool dismount) {
  std::memset(t._1c, 0, sizeof t._1c), std::memset(t._34, 0, sizeof t._34), std::memset(t.land, 0, sizeof t.land);
  std::memset(t._4d, 0, sizeof t._4d);
  t.nearDropoff = 0;
  if (!dismount) t.dismount = 0;
}

void MaskSearch(FreeRunTargeting& h, FreeRunTargeting& want) {
  for (FreeRunTargeting* s : {&h, &want}) {
    MaskUnwritten(s->fit), MaskUnwritten(s->stepUp);
    // 0x109e0db copies the stack FitResult into meleeVault too (as in fit_oracle's mask).
    MaskUnwritten(s->meleeVault);
    for (int i = 0; i < 4; ++i) MaskListed(s->targets[i], h.targets[i].dismount), MaskListed(s->stepTargets[i], false);
  }
}

const std::set<std::string> kHooks = {"fr_inputs", "fr_search", "fr_sweeps", "fr_results", "fr_ovvol", "fr_travcfg",
                                      "fr_joint"};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"freerun_replay"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("fr_search")) {
      std::printf("%s: no free_run hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    std::set<std::string> keep = kHooks;
    keep.insert(kKids.begin(), kKids.end());
    st::Tree tree(rec, keep);
    ts::Checker chk{"freerun_replay " + st::session_name(dir)};
    int n[4] = {}, active = 0, fits = 0, targets = 0, stepUps = 0, vaults = 0, desyncs = 0;
    const char* kPhase[4] = {"fr_inputs", "fr_search", "fr_sweeps", "fr_results"};
    for (int f = 0; f < 4; ++f) {
      for (const st::Node* c : tree.calls(kPhase[f])) {
        if (c->dump_addr(0, "n") != 1) {
          std::fprintf(stderr, "%s with %llu components at frame %llu\n", kPhase[f],
                       (unsigned long long)c->dump_addr(0, "n"), (unsigned long long)c->frame);
          std::abort();
        }
        static FreeRunTargeting h, want;
        h = st::load<FreeRunTargeting>(c->pre_dump("hunt"));
        want = st::load<FreeRunTargeting>(c->post_dump("hunt"));
        World w(*c, chk, rec.image_base);
        try {
          switch (f) {
            case 0: InputsPhase(h, w); break;
            case 1:
              if (!(h.compFlags & 2) && (h.compFlags & 1)) Search(h, w.cfg.get(h.indoor), w);
              break;
            case 2: SweepsPhase(h, w); break;
            case 3: ResultsPhase(h, w); break;
          }
          w.k.done();
        } catch (World::Desync&) {
          desyncs++;
          continue;
        }
        if (f == 1) MaskSearch(h, want);
        chk.eq_bytes({reinterpret_cast<const uint8_t*>(&h), sizeof h},
                     {reinterpret_cast<const uint8_t*>(&want), sizeof want}, kPhase[f], c->frame);
        n[f]++;
        if (f == 1 && !(h.compFlags & 2) && (h.compFlags & 1)) {
          active++;
          fits += want.fit.found;
          targets += want.targetCount != 0;
          stepUps += want.stepUp.found;
          vaults += want.meleeVault.found;
        }
      }
    }
    std::printf("%s: inputs %d, search %d (%d active: %d run-launch fits, %d with targets, %d step-ups, %d melee "
                "vaults), sweeps %d, results %d, %d desynced\n",
                dir.c_str(), n[0], n[1], active, fits, targets, stepUps, vaults, n[2], n[3], desyncs);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
