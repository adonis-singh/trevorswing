// Differential test of HeroStateScaledAnimToLedge (port/state/scaled_ledge.cpp) on recordings made with
// harness/hook/specs/testset/scaled_ledge.spec. Every recorded call of a processor function (OnEnter, grab, early,
// hold, mid, late, tail, OnExit) and a driver function (OnEnter, Jump OnEnter, OnExit, camera blend, land read,
// land probe, CheckTransitions, Jump CheckTransitions) is replayed from its recorded object. The port's worlds
// answer from the recorded callees, which must come in the recorded order with the recorded arguments; the
// functions the port calls directly (0x121c520, 0x121cc80, 0x121cd20, 0x121f240, 0x121f490) contribute their
// callees in place. Engine calls that write the object (LedgePath base OnEnter/OnExit, 0x32d1340, 0x32d21a0, fx handles)
// apply their recorded results. The object after the call (processor +0x108..+0x2d8, driver +0x148..+0x190, the
// Jump driver to +0x198) and the CheckTransitions results must match. Sessions recorded before the spec dumped the
// sweep radius ('rad') and the full 0x18-byte binding descriptor do not check those two values.
// Usage: state_scaled_ledge <recordings> <test set>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

#include "msm2/state_scaled_ledge.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

constexpr uint64_t kProcCls = 0xb238de0, kProcJumpCls = 0xb238ee0, kPathCls = 0xb1f8b70;
constexpr uint64_t kBeamIdleCls = 0xb237840, kOverLedgeCls = 0xb2475b0, kLedgeVaultCls = 0xb2388e0;

// Functions the port calls directly (processor helpers, the driver OnEnter under the Jump OnEnter); their callees
// count as the caller's.
const std::set<std::string> kInline = {"sal_pclip", "sal_ptarget", "sal_pbasis", "sal_jhelp", "sal_denter"};
// Callees the port reads through another call or does not make (lookups, the Hold phase's unused layer time and
// duration, the fx object, the event id): skipped unless asked for.
const std::set<std::string> kPassive = {"lookup", "comp", "compb", "cfgbegin", "now", "dur", "fxobj", "id"};

std::string Suffix(const std::string& name) { return name.substr(name.find('_', 4) + 1); }

// The sweep radius (by value at rsp+0x30) is dumped as 'rad'; sessions recorded before that have no radius.
std::optional<std::span<const uint8_t>> Radius(const st::Node& k) {
  for (auto& def : k.hook->dumps)
    if (def.phase == 0 && def.label == "rad") return k.dump(0, "rad");
  return std::nullopt;
}

struct Stream {
  const st::Node& on;
  ts::Checker& chk;
  uint64_t base;
  std::vector<const st::Node*> seq;
  size_t next = 0;
  bool desync = false;

  Stream(const st::Node& n, ts::Checker& c, uint64_t imageBase) : on(n), chk(c), base(imageBase) { flatten(n); }
  void flatten(const st::Node& n) {
    for (const st::Node* k : n.kids) {
      if (kInline.count(k->name()))
        flatten(*k);
      else
        seq.push_back(k);
    }
  }
  bool passive(size_t i) const { return seq[i]->name().starts_with("sal_") && kPassive.count(Suffix(seq[i]->name())); }
  void fail(const char* what) {
    if (!desync) chk.eq_u32(0, 1, what, on.frame);
    desync = true;
  }
  const st::Node* kid(const std::string& name) {
    if (desync) return nullptr;
    while (next < seq.size() && passive(next) && seq[next]->name() != name) next++;
    if (next >= seq.size() || seq[next]->name() != name) {
      std::fprintf(stderr, "%s frame %llu: expected %s, recording has %s\n", on.name().c_str(),
                   (unsigned long long)on.frame, name.c_str(),
                   next < seq.size() ? seq[next]->name().c_str() : "no further call");
      fail("call order");
      return nullptr;
    }
    return seq[next++];
  }
  // The next non-passive callee, when it is `name`.
  const st::Node* maybe(const std::string& name) {
    size_t i = next;
    while (i < seq.size() && passive(i) && seq[i]->name() != name) i++;
    if (desync || i >= seq.size() || seq[i]->name() != name) return nullptr;
    next = i + 1;
    return seq[i];
  }
  // Component lookups right after a resolve: the one of class cls, or null.
  const st::Node* comp(const std::string& prefix, uint64_t cls) {
    const st::Node* found = nullptr;
    while (next < seq.size() && (seq[next]->name() == prefix + "comp" || seq[next]->name() == prefix + "compb")) {
      const st::Node* k = seq[next++];
      if (k->pre_regs().rdx == base + cls && k->post_regs().rax) found = k;
    }
    return found;
  }
  bool done() {
    if (desync) return false;
    while (next < seq.size() && passive(next)) next++;
    if (next != seq.size()) {
      std::fprintf(stderr, "%s frame %llu: recording has further calls: %s\n", on.name().c_str(),
                   (unsigned long long)on.frame, seq[next]->name().c_str());
      fail("call order");
      return false;
    }
    return true;
  }

  template <class T>
  void eq(const T& got, std::span<const uint8_t> want, const char* what) {
    chk.eq_bytes({reinterpret_cast<const uint8_t*>(&got), sizeof got}, want.subspan(0, sizeof got), what, on.frame);
  }
  void eqf(float got, float want, const char* what) {
    chk.eq_u32(__builtin_bit_cast(uint32_t, got), __builtin_bit_cast(uint32_t, want), what, on.frame);
  }
  void equ(uint64_t got, uint64_t want, const char* what) {
    chk.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 8}, {reinterpret_cast<const uint8_t*>(&want), 8}, what,
                 on.frame);
  }
  static bool al(const st::Node* k) { return k && uint8_t(k->post_regs().rax); }
  Mat4 actor() const {
    const auto m = on.dump(0, "amat");
    return m ? st::load<Mat4>(*m) : Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  }
  uint64_t ptr(const char* label) const { return st::load<uint64_t>(on.pre_dump(label)); }
  bool layerDone() const {
    auto g = on.pre_dump("gflag");
    return !(g[0] & 1) || (g[8] & 1);
  }
};

// Processor world, prefix sal_proc_.
struct ProcCalls final : ScaledLedgeFrameWorld {
  Stream& s;
  ScaledLedgeProc* p = nullptr;
  LedgeRef ledge{};
  std::span<const uint8_t> inst;
  std::span<const uint8_t> enterPost;  // OnEnter's processor after the call (the reswing event fields)
  int n = 0;

  explicit ProcCalls(Stream& st) : s(st) {}
  const st::Node* kid(const char* suffix) {
    const st::Node* k = s.kid(std::string("sal_proc_") + suffix);
    n += k != nullptr;
    return k;
  }

  Mat4 ActorMatrix() override { return s.actor(); }
  Vec3 ActorPosition() override {
    const st::Node* k = kid("pos");
    return k ? st::load<Vec3>(k->post_dump("pos")) : Vec3{};
  }
  const st::Node* pathComp() {
    const st::Node* r = kid("resolve");
    if (!r) return nullptr;
    s.eq(p->ledge->handle, r->pre_dump("h"), "resolve handle");
    return r->post_regs().rax ? s.comp("sal_proc_", kPathCls) : nullptr;
  }
  bool PathAdjust(Vec3& point, Vec3& dir) override {
    const st::Node* c = pathComp();
    if (!c) return false;
    const st::Node* k = kid("vf60");
    if (!k) return false;
    s.equ(k->pre_regs().rcx, c->post_regs().rax, "path adjust component");
    s.eq(point, k->pre_dump("point"), "path adjust point");
    s.eq(dir, k->pre_dump("dir"), "path adjust dir");
    point = st::load<Vec3>(k->post_dump("point"));
    dir = st::load<Vec3>(k->post_dump("dir"));
    return true;
  }
  void PathFlags(bool* flag9, bool* adjust) override {
    *flag9 = *adjust = false;
    const st::Node* c = pathComp();
    if (!c) return;
    const st::Node* f = kid("flag");
    const st::Node* v = kid("vf58");
    if (!f || !v) return;
    s.equ(f->pre_regs().rcx, c->post_regs().rax, "flag component");
    s.chk.eq_u32(uint32_t(f->pre_regs().rdx), 9, "flag bit", s.on.frame);
    *flag9 = Stream::al(f), *adjust = Stream::al(v);
  }
  void LedgePathOnEnter(const ScaledLedgeData& d) override {
    const st::Node* k = s.kid("sal_benter");
    if (!k) return;
    s.eq(d, k->pre_dump("data"), "LedgePath OnEnter data");
    std::memcpy(p, k->post_dump("proc").data(), 0x118);
    ledge = st::load<LedgeRef>(k->post_dump("ledge"));
    p->ledge = &ledge;
  }
  bool Clip(uint32_t anim) override {
    const st::Node* k = kid("cliph");
    const st::Node* l = kid("lookup");
    if (!k || !l) return false;
    s.chk.eq_u32(uint32_t(k->pre_regs().r8), anim, "clip anim", s.on.frame);
    if (!l->post_regs().rax) return false;
    inst = l->post_dump("inst");
    return true;
  }
  float ClipLength() override { return st::load<float>(inst, 0x10); }
  bool Reswing(float* time, uint32_t* fxType, uint64_t* fxId) override {
    const st::Node* k = kid("reswing");
    if (!k) return false;
    s.chk.eq_u32(uint32_t(k->pre_regs().rdx), 0xc2b52c3b, "reswing hash", s.on.frame);
    if (!k->post_regs().rax) return false;
    *time = st::load<float>(k->post_dump("ev"), 8);
    // StartWebLineEvent fields of the event the engine constructs from the reswing entry.
    *fxType = st::load<uint32_t>(enterPost, 0x12c);
    *fxId = st::load<uint64_t>(enterPost, 0x130);
    return true;
  }
  float Config(uint32_t hash) override {
    const st::Node* k = kid("config");
    if (!k) return 0.0f;
    s.chk.eq_u32(uint32_t(k->pre_regs().rdx), hash, "config hash", s.on.frame);
    return k->post_regs().xmm_f(0);
  }
  Mat4 SampleBone(float t) override {
    const st::Node* k = kid("sample");
    if (!k) return {};
    s.eqf(t, k->pre_regs().xmm_f(3), "sample time");
    s.chk.eq_u32(st::load<uint32_t>(k->pre_dump("stk")), 0xbc899af4, "sample bone", s.on.frame);
    return st::load<Mat4>(k->post_dump("out"));
  }
  Vec3 RootMotion() override {
    const st::Node* k = kid("rootm");
    return k ? st::load<Vec3>(k->post_dump("out"), 0x14) : Vec3{};
  }
  void ClipDone() override { kid("done"); }
  void Activate() override { kid("activate"); }
  void GraphReset() override { kid("reset"); }
  void GraphVar(uint32_t hash, float v) override {
    const st::Node* k = kid("var");
    if (!k) return;
    s.chk.eq_u32(uint32_t(k->pre_regs().rdx), hash, "graph var hash", s.on.frame);
    s.eqf(v, k->pre_regs().xmm_f(2), "graph var value");
  }
  void StartClip(uint32_t anim, float rate) override {
    const st::Node* r = kid("request");
    if (r) s.chk.eq_u32(uint32_t(r->pre_regs().r8), anim, "start clip anim", s.on.frame);
    const st::Node* w = kid("warpclip");
    if (w) p->warp = st::load<launch::MotionWarp>(w->post_dump("warp"));
    const st::Node* k = kid("rate");
    if (k) s.eqf(rate, k->pre_regs().xmm_f(1), "clip rate");
  }
  void Enter() override {
    kid("flags");
    kid("flags2");
  }
  void Callbacks() override {
    kid("cb");
    kid("event");
  }

  void Advance(float) override { s.fail("Advance is batch-only"); }
  float TimeInPhase() override {
    const st::Node* k = kid("tip");
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  void LedgeTick(const Vec3&) override { s.fail("LedgeTick is batch-only"); }
  bool SweepReady() override { return Stream::al(kid("ready")); }
  uint64_t SweepResult(uint32_t* h) override {
    const st::Node* k = kid("result");
    if (!k) return 0;
    s.chk.eq_u32(*h, st::load<uint32_t>(k->pre_dump("h")), "sweep handle", s.on.frame);
    *h = 0xffff;
    return k->post_regs().rax;
  }
  Vec3 SweepHitPosition(uint64_t r) override {
    const st::Node* k = kid("hitpos");
    if (!k) return {};
    s.equ(k->pre_regs().rcx, r, "hit position result");
    return st::load<Vec3>(k->post_dump("pos"));
  }
  uint32_t Sweep(float radius, const Vec3& from, const Vec3& to) override {
    const st::Node* k = kid("sweep");
    if (!k) return 0;
    if (auto r = Radius(*k)) s.eq(radius, *r, "sweep radius");
    s.eq(from, k->pre_dump("from"), "sweep from");
    s.eq(to, k->pre_dump("to"), "sweep to");
    return st::load<uint32_t>(k->post_dump("h"));
  }
  Mat4 MoverMatrix() override {
    const st::Node* k = kid("movermat");
    return k ? st::load<Mat4>(k->post_dump("out")) : Mat4{};
  }
  void Move(const Vec3& step, const Vec3& dir) override {
    const st::Node* k = kid("move");
    if (!k) return;
    s.eq(step, k->pre_dump("step"), "move step");
    s.eq(dir, k->pre_dump("dir"), "move dir");
  }
  Vec3 RootStep() override {
    const st::Node* k = kid("rootstep");
    return k ? st::load<Vec3>(k->post_dump("out"), 0x14) : Vec3{};
  }
  Vec3 RootRemaining() override {
    const st::Node* k = kid("rootrem");
    return k ? st::load<Vec3>(k->post_dump("out"), 0x14) : Vec3{};
  }
  launch::RootDelta Root(float t0, float t1) override {
    const st::Node* k = kid("root");
    if (!k) return {};
    s.eqf(t0, k->pre_regs().xmm_f(2), "root t0");
    s.eqf(t1, k->pre_regs().xmm_f(3), "root t1");
    return st::load<launch::RootDelta>(k->post_dump("out"), 4);
  }
  float LayerTime() override {
    const st::Node* k = kid("now");
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  bool LayerDone() override { return s.layerDone(); }
  void ClipPhase(float* phase, float* prev, float* duration) override {
    *phase = *prev = *duration = 0.0f;
    const st::Node* h = kid("handle");
    const st::Node* l = kid("lookup");
    if (!h || !l) return;
    s.chk.eq_u32(uint32_t(l->pre_regs().rdx), st::load<uint32_t>(h->post_dump("h")), "clip phase handle",
                 s.on.frame);
    auto d = l->post_dump("inst");
    *phase = st::load<float>(d, 4), *prev = st::load<float>(d, 0), *duration = st::load<float>(d, 0x10);
  }
  void WarpUpdate(launch::MotionWarp& wp, Vec3* pos, Vec3* dir, const Vec3& inPos, const Vec3& inDir, float t,
                  float dt) override {
    const st::Node* k = kid("warp");
    if (!k) return;
    s.eq(wp, k->pre_dump("warp"), "warp state");
    s.eq(inPos, k->pre_dump("inpos"), "warp target point");
    s.eq(inDir, k->pre_dump("indir"), "warp target dir");
    auto stk = k->pre_dump("stk");
    s.eq(t, stk, "warp t");
    s.eq(dt, stk.subspan(8), "warp dt");
    wp = st::load<launch::MotionWarp>(k->post_dump("warp"));
    *pos = st::load<Vec3>(k->post_dump("pos"));
    *dir = st::load<Vec3>(k->post_dump("dir"));
  }
  void FxSpawn(uint32_t* h, bool first, uint64_t) override {
    const st::Node* k = kid("spawn");
    if (!k) return;
    s.chk.eq_u32(uint32_t(k->pre_regs().r8), 3, "fx spawn kind", s.on.frame);
    s.chk.eq_u32(uint8_t(k->pre_regs().r9), first, "fx spawn first", s.on.frame);
    *h = st::load<uint32_t>(k->post_dump("h"));
  }
  void FxMove(uint32_t h, const Vec3& point) override {
    const st::Node* k = kid("fxmove");
    if (!k) return;
    s.chk.eq_u32(uint32_t(k->pre_regs().rdx), h, "fx move handle", s.on.frame);
    s.eq(point, k->pre_dump("point"), "fx move point");
  }
  void FxStop(uint32_t* h) override {
    const st::Node* k = kid("fxstop");
    if (!k) return;
    s.eq(*h, k->pre_dump("h"), "fx stop handle");
    *h = st::load<uint32_t>(k->post_dump("h"));
  }
  void FxClear(uint32_t* h) override {
    const st::Node* k = kid("fxclear");
    if (!k) return;
    s.eq(*h, k->pre_dump("h"), "fx clear handle");
    *h = st::load<uint32_t>(k->post_dump("h"));
  }
  bool HasFx() override { return s.ptr("fx") != 0; }
  void LedgePathOnExit() override {
    const st::Node* k = s.kid("sal_bexit");
    if (!k) return;
    LedgeRef* l = p->ledge;
    std::memcpy(p, k->post_dump("proc").data(), 0x118);
    p->ledge = l;
  }
  void MoverExit() override {}
  void Deactivate() override {}
  void ExitEvents() override {
    if (s.ptr("ltrk")) kid("exittick");
    kid("event");
  }
};

// Driver world, prefix sal_drv_.
struct DrvCalls final : ScaledLedgeDriverWorld {
  Stream& s;
  ProcCalls procWorld;
  ScaledLedgeDriver* d = nullptr;
  ScaledLedgeProc proc{};
  LedgeRef ledge{}, procLedge{};
  bool haveProc = false;
  const st::Node* pathComp = nullptr;
  int n = 0, nReq = 0;

  explicit DrvCalls(Stream& st) : s(st), procWorld(st) {
    for (const st::Node* k : s.seq) {
      const std::string nm = k->name();
      if (nm != "sal_drv_comp" && nm != "sal_drv_compb") continue;
      const uint64_t cls = k->pre_regs().rdx;
      if (cls != s.base + kProcCls && cls != s.base + kProcJumpCls) continue;
      std::memcpy(&proc, k->post_dump("proc").data(), sizeof proc);
      procLedge = st::load<LedgeRef>(k->post_dump("pledge"));
      proc.ledge = &procLedge;
      haveProc = true;
      break;
    }
    procWorld.p = &proc;
  }
  const st::Node* kid(const char* suffix) {
    const st::Node* k = s.kid(std::string("sal_drv_") + suffix);
    n += k != nullptr;
    return k;
  }
  // The ledge fields 0x12189b0 copies into the LedgePath request data.
  void ledgeFill(std::span<const uint8_t> data) {
    s.eq(d->ledge->handle, data.subspan(0x23), "request ledge handle");
    s.eq(d->ledge->offset, data.subspan(0x2b), "request ledge offset");
    s.eq(d->ledge->t, data.subspan(0x37), "request ledge t");
    s.eq(d->ledge->flag, data.subspan(0x3b), "request ledge flag");
  }
  const st::Node* request(uint64_t cls) {
    const st::Node* k = kid("request");
    if (!k) return nullptr;
    s.equ(k->pre_regs().rdx, s.base + cls, "request class");
    nReq++;
    return k;
  }

  ScaledLedgeProc& Processor() override {
    if (!haveProc) s.fail("processor lookup");
    return proc;
  }
  ScaledLedgeWorld& ProcessorWorld() override { return procWorld; }
  Mat4 ActorMatrix() override { return s.actor(); }
  Vec3 ActorPosition() override {
    const st::Node* k = kid("pos");
    return k ? st::load<Vec3>(k->post_dump("pos")) : Vec3{};
  }
  bool resolved() {
    const st::Node* r = kid("resolve");
    if (!r) return false;
    s.eq(d->ledge->handle, r->pre_dump("h"), "resolve handle");
    return r->post_regs().rax != 0;
  }
  bool PathComponent() override {
    pathComp = resolved() ? s.comp("sal_drv_", kPathCls) : nullptr;
    return pathComp != nullptr;
  }
  bool PathFlag(uint32_t bit) override {
    const st::Node* k = kid("flag");
    if (!k) return false;
    s.equ(k->pre_regs().rcx, pathComp ? pathComp->post_regs().rax : 0, "flag component");
    s.chk.eq_u32(uint32_t(k->pre_regs().rdx), bit, "flag bit", s.on.frame);
    return Stream::al(k);
  }
  bool PathFlag78() override { return pathComp && (pathComp->post_dump("bits")[0] & 0x80); }

  void BaseOnEnter(const ScaledLedgeData& r) override {
    const st::Node* k = s.kid("sal_bdenter");
    if (!k) return;
    s.eq(r, k->pre_dump("data"), "base OnEnter data");
    std::memcpy(d, k->post_dump("drv").data(), 0x148);
    ledge = st::load<LedgeRef>(k->post_dump("ledge"));
    d->ledge = &ledge;
  }
  uint32_t EntityId(const uint8_t* handle) override {
    const st::Node* k = kid("entityid");
    if (!k) return 0;
    chk_bytes(handle, k->pre_dump("h"), 8, "entity id handle");
    return st::load<uint32_t>(k->post_dump("id"));
  }
  void chk_bytes(const uint8_t* got, std::span<const uint8_t> want, size_t n, const char* what) {
    s.chk.eq_bytes({got, n}, want.subspan(0, n), what, s.on.frame);
  }
  void CameraEnter(bool motion, Vec3* start) override {
    if (!motion) return;
    *start = st::load<Vec3>(s.on.pre_dump("camst"));
    const st::Node* k = kid("camapply");
    if (!k) return;
    s.eq(*start, k->pre_dump("start"), "camera start");
    s.chk.eq_u32(uint32_t(k->pre_regs().r9), 0x19, "camera mode", s.on.frame);
  }
  void CameraMotionCallback() override { kid("cb"); }
  void BaseUpdateA(float) override { s.fail("BaseUpdateA is batch-only"); }
  void BaseUpdateB(float) override { s.fail("BaseUpdateB is batch-only"); }
  float ExitEventTime() override {
    s.fail("ExitEventTime is batch-only");
    return 0.0f;
  }
  bool LandSweepReady() override { return Stream::al(kid("ready")); }
  uint64_t LandResult(uint32_t* h) override {
    const st::Node* k = kid("result");
    if (!k) return 0;
    s.chk.eq_u32(*h, st::load<uint32_t>(k->pre_dump("h")), "land sweep handle", s.on.frame);
    *h = 0xffff;
    return k->post_regs().rax;
  }
  Vec3 LandHitPosition(uint64_t r) override {
    const st::Node* k = kid("hitpos");
    if (!k) return {};
    s.equ(k->pre_regs().rcx, r, "land hit result");
    return st::load<Vec3>(k->post_dump("pos"));
  }
  bool ClipRoot(uint32_t anim, float t, Vec3* root) override {
    const st::Node* c = kid("clip");
    const st::Node* l = kid("lookup");
    if (!c || !l) return false;
    s.chk.eq_u32(uint32_t(c->pre_regs().r8), anim, "clip root anim", s.on.frame);
    const bool has = l->post_regs().rax != 0;
    if (has) {
      const st::Node* k = kid("cliproot");
      if (!k) return false;
      s.eqf(t, k->pre_regs().xmm_f(2), "clip root t");
      s.eqf(st::load<float>(l->post_dump("inst"), 0x10), k->pre_regs().xmm_f(3), "clip root duration");
      *root = st::load<Vec3>(k->post_dump("out"), 0x14);
    }
    const st::Node* e = kid("clipdone");
    if (e) s.chk.eq_u32(uint32_t(e->pre_regs().rdx), st::load<uint32_t>(c->post_dump("h")), "clip done handle",
                        s.on.frame);
    return has;
  }
  uint32_t LandSweep(float radius, const Vec3& from, const Vec3& to) override {
    const st::Node* k = kid("sweep");
    if (!k) return 0;
    if (auto r = Radius(*k)) s.eq(radius, *r, "land sweep radius");
    s.eq(from, k->pre_dump("from"), "land sweep from");
    s.eq(to, k->pre_dump("to"), "land sweep to");
    return st::load<uint32_t>(k->post_dump("h"));
  }
  float LayerDuration() override {
    const st::Node* k = kid("dur");
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  float LayerTime() override {
    const st::Node* k = kid("now");
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  bool LayerDone() override { return s.layerDone(); }
  void CameraBlend(float rate) override {
    const st::Node* b = kid("camblend0");
    if (b) {
      s.chk.eq_u32(uint32_t(b->pre_regs().rdx), 6, "camera blend kind", s.on.frame);
      s.chk.eq_u32(uint8_t(b->pre_regs().r8), 1, "camera blend flag", s.on.frame);
    }
    const st::Node* k = kid("camrate");
    if (k) s.eqf(rate, k->pre_regs().xmm_f(1), "camera blend rate");
  }
  void BaseOnExit() override {
    const st::Node* k = s.kid("sal_bdexit");
    if (k) std::memcpy(d, k->post_dump("drv").data(), 0x140);
  }
  void CameraExit() override {
    if (!s.ptr("cam")) return;
    const st::Node* k = kid("camexit");
    if (k) s.chk.eq_u32(uint8_t(k->pre_regs().rdx), 1, "camera exit flag", s.on.frame);
  }
  void ReleaseCameraCurve(uint32_t h) override {
    const st::Node* k = kid("soundfind");
    if (!k) return;
    s.chk.eq_u32(st::load<uint32_t>(k->pre_dump("h")), h, "camera curve handle", s.on.frame);
    s.chk.eq_u32(uint32_t(k->pre_regs().rdx), h & 0xffffff, "camera curve id", s.on.frame);
    // OnExit tail-jumps to 0x2cf4590 with the found curve; the hook DLL takes OnExit's caller as its caller,
    // so the caller filter never records it.
  }
  // The camera motion vf19 is checked by the exe oracle only.
  bool CameraCurveLive(uint32_t) override { std::abort(); }
  uint32_t CameraCurveNew(const Vec3*, uint32_t) override { std::abort(); }
  const ledge::CurveXform* CameraCurve(uint32_t) override { std::abort(); }
  bool ClipPhase(uint32_t, float*) override { std::abort(); }
  float MoverRadius() override { std::abort(); }
  void CameraMove(const Vec3&) override { std::abort(); }
  bool SprintHeld() override {
    const st::Node* b = s.maybe("sal_drv_binding");
    if (!b) return false;
    // The descriptor is 0x18 bytes; sessions recorded with a 0x10-byte dump do not have the action at +0x14.
    if (const auto desc = b->pre_dump("desc"); desc.size() >= 0x18)
      s.chk.eq_u32(st::load<uint32_t>(desc, 0x14), 0x83646ce7, "sprint action", s.on.frame);
    if (!b->post_regs().rax) return false;
    return Stream::al(kid("held"));
  }
  bool Indoor() override { return Stream::al(kid("indoor")); }
  bool RequestBeamIdle(uint32_t anim, bool timed) override {
    const st::Node* k = request(kBeamIdleCls);
    if (!k) return false;
    auto data = k->pre_dump("data");
    ledgeFill(data);
    s.eq(anim, data.subspan(0x3c), "beam idle anim");
    s.eq(uint8_t(1), data.subspan(0x48), "beam idle +0x48");
    s.eq(uint8_t(timed), data.subspan(0x4a), "beam idle timed");
    return Stream::al(k);
  }
  bool WallRun() override {
    const st::Node* k = kid("wallrun");
    if (!k) return false;
    const ts::Regs& g = k->pre_regs();
    s.chk.eq_u32(uint32_t(g.rdx), 3, "wall run arg 1", s.on.frame);
    s.chk.eq_u32(uint32_t(g.r8), 0, "wall run arg 2", s.on.frame);
    s.chk.eq_u32(uint32_t(g.r9), 0, "wall run arg 3", s.on.frame);
    return Stream::al(k);
  }
  bool SprintMount() override {
    const st::Node* k = kid("mount");
    if (!k) return false;
    const ts::Regs& g = k->pre_regs();
    s.chk.eq_u32(uint8_t(g.rdx), 1, "sprint mount arg 1", s.on.frame);
    s.chk.eq_u32(uint8_t(g.r8), 0, "sprint mount arg 2", s.on.frame);
    s.chk.eq_u32(uint8_t(g.r9), 0, "sprint mount arg 3", s.on.frame);
    return Stream::al(k);
  }
  bool JumpDown(const Vec3& facing) override {
    const st::Node* k = kid("jumpdown");
    if (!k) return false;
    auto data = k->pre_dump("data");
    s.eq(uint32_t(0), data, "jump down +0");
    s.eq(facing, data.subspan(4), "jump down facing");
    return Stream::al(k);
  }
  SwingJumpData LedgeJump(float height) override {
    kid("ljprep");
    const st::Node* k = kid("ledgejump");
    if (!k) return {};
    s.chk.eq_u32(uint32_t(k->pre_regs().rdx), 7, "ledge jump type", s.on.frame);
    s.eqf(height, k->pre_regs().xmm_f(3), "ledge jump height");
    return st::load<SwingJumpData>(k->post_dump("sj"));
  }
  std::array<uint8_t, 8> PathEntityHandle() override {
    std::array<uint8_t, 8> h{};
    resolved();
    const st::Node* k = kid("fromentity");
    if (k) std::memcpy(h.data(), k->post_dump("out").data(), 8);
    return h;
  }
  bool RequestOverLedge(const OverLedgeData& j) override {
    const st::Node* k = request(kOverLedgeCls);
    if (!k) return false;
    uint8_t got[0xb0], want[0xb0];
    std::memcpy(got, &j, sizeof got);
    std::memcpy(want, k->pre_dump("data").data(), sizeof want);
    for (uint8_t* b : {got, want}) {
      for (int i : {0x1d, 0x1e, 0x1f, 0x20, 0x23, 0x93, 0x9b, 0xab}) b[i] = 0;
      b[0x9a] &= 3;
    }
    s.chk.eq_bytes({got, sizeof got}, {want, sizeof want}, "over-ledge data", s.on.frame);
    return Stream::al(k);
  }
  void ReleaseBlend(float a, float b) override {
    const st::Node* k = kid("rel");
    if (!k) return;
    s.eqf(a, k->pre_regs().xmm_f(1), "release blend a");
    s.eqf(b, k->pre_regs().xmm_f(2), "release blend b");
  }
  void JumpBlend(float a, float b) override {
    const st::Node* k = kid("jb");
    if (!k) return;
    s.eqf(a, k->pre_regs().xmm_f(1), "jump blend a");
    s.eqf(b, k->pre_regs().xmm_f(2), "jump blend b");
  }
  void SetF3d0(float x) override {
    const st::Node* k = kid("f3d0");
    if (k) s.eqf(x, k->pre_regs().xmm_f(1), "tracker +0x3d0");
  }
  void SetF3d8(float x) override {
    const st::Node* k = kid("f3d8");
    if (k) s.eqf(x, k->pre_regs().xmm_f(1), "tracker +0x3d8");
  }
  void TmA88() override {}
  bool RequestScaledLedge(uint32_t anim, const Vec3&) override {
    const st::Node* k = request(kProcCls);
    if (!k) return false;
    auto data = k->pre_dump("data");
    ledgeFill(data);
    s.eq(anim, data.subspan(0x54), "scaled ledge anim");
    s.eq(uint8_t(0), data.subspan(0x60), "scaled ledge +0x60");
    s.eq(uint8_t(0), data.subspan(0x64), "scaled ledge +0x64");
    s.eq(uint8_t(1), data.subspan(0x66), "scaled ledge +0x66");
    s.eq(uint16_t(0x101), data.subspan(0x67), "scaled ledge +0x67");
    return Stream::al(k);
  }
  bool RequestLedgeVault(const Vec3& vault) override {
    const st::Node* k = request(kLedgeVaultCls);
    if (!k) return false;
    auto data = k->pre_dump("data");
    ledgeFill(data);
    s.eq(vault, data.subspan(0x3c), "ledge vault point");
    return Stream::al(k);
  }
  bool Fall() override {
    const st::Node* k = kid("fall");
    if (!k) return false;
    s.eq(Vec3{0, 0, 0}, k->pre_dump("vel"), "fall velocity");
    s.chk.eq_u32(uint8_t(k->pre_regs().r8), 1, "fall force", s.on.frame);
    s.equ(k->pre_regs().r9, 0, "fall arg 3");
    return Stream::al(k);
  }
  bool AnimNearEnd(float t) override {
    const st::Node* k = kid("instate");
    if (!k) return false;
    s.eqf(t, k->pre_regs().xmm_f(1), "near end time");
    return Stream::al(k);
  }
  std::array<uint8_t, 8> entityObject(const char* handleFn) {
    std::array<uint8_t, 8> h{};
    const st::Node* e = kid("entobj");
    if (e) s.chk.eq_u32(st::load<uint32_t>(e->pre_dump("id")), d->entity, "entity object id", s.on.frame);
    const st::Node* k = kid(handleFn);
    if (k) std::memcpy(h.data(), k->post_dump("out").data(), 8);
    return h;
  }
  std::array<uint8_t, 8> EntityPathHandle() override { return entityObject("pathhandle"); }
  std::array<uint8_t, 8> EntityHandle() override { return entityObject("fromentity"); }
};

enum Fn { kPEnter, kPGrab, kPEarly, kPHold, kPMid, kPLate, kPTail, kPExit,
          kDEnter, kJEnter, kDExit, kDBlend, kDRead, kDProbe, kDCheck, kJCheck, kFnCount };
const char* const kFnHook[kFnCount] = {"sal_penter", "sal_pgrab", "sal_pearly", "sal_phold", "sal_pmid",
                                       "sal_plate", "sal_ptail", "sal_pexit", "sal_denter", "sal_jenter",
                                       "sal_dexit", "sal_dvf20", "sal_dphA1", "sal_dland", "sal_dcheck",
                                       "sal_jcheck"};

void replay_proc(Fn f, const st::Node& on, ts::Checker& chk, uint64_t base, int& nCalls) {
  Stream s(on, chk, base);
  ProcCalls w(s);
  ScaledLedgeProc p;
  std::memcpy(&p, on.pre_dump("proc").data(), sizeof p);
  LedgeRef ledge{};
  if (auto l = on.dump(0, "ledge")) ledge = st::load<LedgeRef>(*l);
  p.ledge = &ledge;
  w.p = &p;
  const float dt = on.pre_regs().xmm_f(1);
  switch (f) {
    case kPEnter: {
      const uint64_t vt = st::load<uint64_t>(on.pre_dump("proc")) - base;
      const bool sprint = vt == 0x5459d58 || vt == 0x545a100;
      if (!sprint && vt != 0x5446570 && vt != 0x54466b0) {
        chk.eq_u32(uint32_t(vt), 0x5446570, "processor vtable", on.frame);
        return;
      }
      w.enterPost = on.post_dump("proc");
      ScaledLedgeOnEnter(p, sprint ? kSprintMountClass : kScaledAnimToLedgeClass,
                         st::load<ScaledLedgeData>(on.pre_dump("data")), w);
      break;
    }
    case kPGrab: ScaledLedgeGrab(p, w); break;
    case kPEarly: ScaledLedgeEarly(p, dt, w); break;
    case kPHold: ScaledLedgeHold(p, dt, w); break;
    case kPMid: ScaledLedgeMid(p, dt, w); break;
    case kPLate: ScaledLedgeLate(p, dt, w); break;
    case kPTail: ScaledLedgeTail(p, w); break;
    case kPExit: ScaledLedgeOnExit(p, w); break;
    default: std::abort();
  }
  if (!s.done()) return;
  auto want = on.post_dump("proc");
  chk.eq_bytes({reinterpret_cast<const uint8_t*>(&p) + 0x108, sizeof p - 0x108}, want.subspan(0x108, sizeof p - 0x108),
               kFnHook[f], on.frame);
  nCalls += w.n;
}

void replay_drv(Fn f, const st::Node& on, ts::Checker& chk, uint64_t base, int& nCalls, int& nReq) {
  Stream s(on, chk, base);
  DrvCalls w(s);
  ScaledLedgeDriver d;
  std::memcpy(&d, on.pre_dump("drv").data(), sizeof d);
  LedgeRef ledge{};
  if (auto l = on.dump(0, "ledge")) ledge = st::load<LedgeRef>(*l);
  d.ledge = &ledge;
  w.d = &d;
  bool result = false, hasResult = false;
  switch (f) {
    case kDEnter: ScaledLedgeDriverOnEnter(d, st::load<ScaledLedgeData>(on.pre_dump("data")), w); break;
    case kJEnter: ScaledLedgeJumpOnEnter(d, st::load<ScaledLedgeJumpData>(on.pre_dump("data")), w); break;
    case kDExit: ScaledLedgeDriverOnExit(d, w); break;
    case kDBlend: ScaledLedgeCameraBlend(d, w); break;
    case kDRead: ScaledLedgeLandRead(d, w); break;
    case kDProbe: ScaledLedgeLandProbe(d, w); break;
    case kDCheck:
      result = ScaledLedgeCheckTransitions(d, st::load<uint32_t>(on.pre_dump("olt")), w), hasResult = true;
      break;
    case kJCheck:
      result = ScaledLedgeJumpCheckTransitions(d, st::load<uint32_t>(on.pre_dump("olt")), w), hasResult = true;
      break;
    default: std::abort();
  }
  if (!s.done()) return;
  const size_t end = f == kJEnter || f == kJCheck ? 0x198 : 0x190;
  auto want = on.post_dump("drv");
  chk.eq_bytes({reinterpret_cast<const uint8_t*>(&d) + 0x148, end - 0x148}, want.subspan(0x148, end - 0x148),
               kFnHook[f], on.frame);
  if (hasResult) chk.eq_u32(result, uint8_t(on.post_regs().rax), "CheckTransitions result", on.frame);
  nCalls += w.n + w.procWorld.n;
  nReq += w.nReq;
}

// Calls made inside another replayed call (the processor OnEnter's clip setup, the Jump driver's 0x121f240).
void mark_nested(const st::Node& n, std::set<const st::Node*>& nested) {
  for (const st::Node* k : n.kids) {
    nested.insert(k);
    mark_nested(*k, nested);
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_scaled_ledge"};
  std::set<std::string> keep = {"sal_pclip", "sal_ptarget", "sal_pbasis", "sal_jhelp", "sal_benter", "sal_bexit",
                                "sal_bdenter", "sal_bdexit", "sal_bphA", "sal_bphB", "sal_dcam", "sal_dvf5",
                                "sal_pbatch", "sal_ba00"};
  for (const char* h : kFnHook) keep.insert(h);
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_scaled_ledge"};
    for (auto& [id, h] : rec.hooks)
      if (h.name.starts_with("sal_proc_") || h.name.starts_with("sal_drv_")) keep.insert(h.name);
    st::Tree tree(rec, keep);
    std::set<const st::Node*> nested;
    for (const char* h : kFnHook)
      for (const st::Node* on : tree.calls(h)) mark_nested(*on, nested);
    int count[kFnCount] = {}, nCalls = 0, nReq = 0;
    for (int f = 0; f < kFnCount; ++f) {
      for (const st::Node* on : tree.calls(kFnHook[f])) {
        if (nested.count(on)) continue;
        if (f <= kPExit)
          replay_proc(Fn(f), *on, chk, rec.image_base, nCalls);
        else
          replay_drv(Fn(f), *on, chk, rec.image_base, nCalls, nReq);
        count[f]++;
      }
    }
    std::string line;
    for (int f = 0; f < kFnCount; ++f)
      if (count[f]) line += " " + std::string(kFnHook[f] + 4) + " " + std::to_string(count[f]);
    std::fprintf(stderr, "%s:%s; %d callees, %d requests\n", st::session_name(dir).c_str(), line.c_str(), nCalls,
                 nReq);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
