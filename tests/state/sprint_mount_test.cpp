// Differential test of HeroStateSprintMount / SprintMountToVault (port/state/sprint_mount.cpp) on recordings made with
// harness/hook/specs/testset/sprint_mount.spec. Every recorded call of a processor function (OnEnter, ToVault OnEnter,
// update, OnExit) and a driver function (OnEnter, ToVault OnEnter, update 0x131d2a0, CheckTransitions, ToVault
// CheckTransitions, OnExit, camera motion vf19) is replayed from its recorded object. The port's worlds answer from
// the recorded callees, which must come in the recorded order with the recorded arguments. Callees the port does not
// count (handle and clip lookups, component lookups, the processor, entity resolves, the collision object, the hit
// position, the event constructor and parser, input bindings) are read when the port asks for them and skipped
// otherwise. The ScaledAnimToLedge base calls and the motion warp apply their recorded results. The object after the
// call (processor from +0x108, driver from +0x148), the look component and the CheckTransitions results must match.
// The processor update's pending-transition peek runs the driver's CheckTransitions (vf12) nested; that call is also
// replayed on its own.
// Usage: state_sprint_mount <recordings> <test set>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <set>

#include "msm2/state_sprint_mount.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

constexpr uint64_t kProcVt = 0x5459d58, kProcVaultVt = 0x545a100, kDrvVt = 0x5459ed8, kDrvVaultVt = 0x545a200;
constexpr uint64_t kLocalCls = 0xb24a2e0, kPathCls = 0xb1f8b70, kMarkupCls = 0xb1f0c00, kCamTargetCls = 0xae73660;
constexpr uint64_t kMountCls = 0xb24a1f0, kPend2462b0 = 0xb2462b0, kPend247bb0 = 0xb247bb0;
constexpr uint64_t kJumpLandCls = 0xb246af0, kVaultCls = 0xb24ba40;

const std::set<std::string> kPassive = {"lookup", "handle", "comp",  "compb",  "collobj", "self",   "hitpos",
                                        "proc",   "resolve", "isa",  "evctor", "evparse", "binding"};

struct Stream {
  const st::Node& on;
  ts::Checker& chk;
  uint64_t base;
  std::string prefix;
  std::vector<const st::Node*> seq;
  size_t next = 0;
  bool desync = false;

  // inl: a state function the replayed one calls (the ToVault OnEnters run the shared OnEnter); its callees count
  // as the caller's.
  Stream(const st::Node& n, ts::Checker& c, uint64_t imageBase, std::string pre, const std::string& inl)
      : on(n), chk(c), base(imageBase), prefix(std::move(pre)) {
    for (const st::Node* k : n.kids) {
      if (k->name() == inl)
        seq.insert(seq.end(), k->kids.begin(), k->kids.end());
      else
        seq.push_back(k);
    }
  }
  bool passive(size_t i) const {
    const std::string& nm = seq[i]->name();
    return nm.starts_with(prefix) && kPassive.count(nm.substr(prefix.size()));
  }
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
  // The passive callee `name` among the passive callees before the next counted one, or null.
  const st::Node* maybe(const std::string& name) {
    size_t i = next;
    while (i < seq.size() && passive(i) && seq[i]->name() != name) i++;
    if (desync || i >= seq.size() || seq[i]->name() != name) return nullptr;
    next = i + 1;
    return seq[i];
  }
  // The passive callee `name` right after the counted callee `over`, which the port makes after reading it.
  const st::Node* after(const std::string& over, const std::string& name) {
    size_t i = next;
    while (i < seq.size() && passive(i)) i++;
    if (desync || i >= seq.size() || seq[i]->name() != over) return nullptr;
    for (i++; i < seq.size() && passive(i) && seq[i]->name() != name; i++) {}
    return i < seq.size() && seq[i]->name() == name ? seq[i] : nullptr;
  }
  // Component lookups at this point: the one of class cls, or null.
  const st::Node* comp(uint64_t cls) {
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

  void eqb(const void* got, std::span<const uint8_t> want, size_t n, const char* what) {
    chk.eq_bytes({static_cast<const uint8_t*>(got), n}, want.subspan(0, n), what, on.frame);
  }
  template <class T>
  void eq(const T& got, std::span<const uint8_t> want, const char* what) {
    eqb(&got, want, sizeof got, what);
  }
  void eqf(float got, float want, const char* what) {
    chk.eq_u32(__builtin_bit_cast(uint32_t, got), __builtin_bit_cast(uint32_t, want), what, on.frame);
  }
  void equ(uint64_t got, uint64_t want, const char* what) {
    chk.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 8}, {reinterpret_cast<const uint8_t*>(&want), 8}, what,
                 on.frame);
  }
  void eq32(uint32_t got, uint32_t want, const char* what) { chk.eq_u32(got, want, what, on.frame); }
  static bool al(const st::Node* k) { return k && uint8_t(k->post_regs().rax); }
  Mat4 actor() const {
    const auto m = on.dump(0, "amat");
    return m ? st::load<Mat4>(*m) : Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  }
  // [cache + off]; the function hooks dump the cache from +0x50.
  uint64_t cache(size_t off) const { return st::load<uint64_t>(on.pre_dump("cache"), off - 0x50); }
};

// Clip instances (EntityRegistry_Lookup results) with their recorded addresses.
struct Clips {
  std::deque<AnimClip> store;
  std::map<const AnimClip*, uint64_t> addr;
  AnimClip* make(const st::Node* lookup) {
    if (!lookup || !lookup->post_regs().rax) return nullptr;
    AnimClip& c = store.emplace_back();
    std::memset(&c, 0, sizeof c);
    std::memcpy(&c, lookup->post_dump("hdr").data(), 0xc);
    std::memcpy(reinterpret_cast<uint8_t*>(&c) + 0x3d0, lookup->post_dump("inst").data(), 0x38);
    addr[&c] = lookup->post_regs().rax;
    return &c;
  }
  uint64_t at(const AnimClip* c) const { return c ? addr.at(c) : 0; }
};

uint32_t EntityId(std::span<const uint8_t> idBytes) {
  return (uint32_t(st::load<uint16_t>(idBytes) & 0x7ff) << 20) | (st::load<uint32_t>(idBytes, 4) & 0xfffff);
}

// Processor world, prefix smp_.
struct ProcCalls final : SprintMountWorld {
  Stream& s;
  SprintMountProc* p = nullptr;
  LedgeRef ledge{};
  Clips clips;
  const st::Node* camComp = nullptr;
  bool collObj = false, haveCollObj = false;
  int n = 0;

  explicit ProcCalls(Stream& st) : s(st) {}
  const st::Node* kid(const char* suffix) {
    const st::Node* k = s.kid(std::string("smp_") + suffix);
    n += k != nullptr;
    return k;
  }
  const st::Node* pas(const char* suffix) {
    const st::Node* k = s.maybe(std::string("smp_") + suffix);
    if (!k) {
      std::fprintf(stderr, "%s frame %llu: no %s where the port reads it\n", s.on.name().c_str(),
                   (unsigned long long)s.on.frame, suffix);
      s.fail("passive call");
    }
    n += k != nullptr;
    return k;
  }
  // A ScaledAnimToLedge base call: the base part of the processor after it.
  void base(const st::Node* k) {
    std::memcpy(p, k->post_dump("proc").data(), sizeof(ScaledLedgeProc));
    p->s.ledge = &ledge;
  }

  void BaseOnEnter(const ScaledLedgeData&) override {
    const st::Node* k = kid("benter");
    if (!k) return;
    base(k);
    ledge = st::load<LedgeRef>(k->post_dump("ledge"));
  }
  void ClipSetup() override {
    if (const st::Node* k = kid("clip")) base(k);
  }
  Mat4 TargetBasis() override {
    const st::Node* k = kid("basis");
    return k ? st::load<Mat4>(k->post_dump("out")) : Mat4{};
  }
  Mat4 TargetWorld() override {
    const st::Node* k = kid("world");
    return k ? st::load<Mat4>(k->post_dump("out")) : Mat4{};
  }
  void BaseUpdate(float dt) override {
    const st::Node* k = kid("bupdate");
    if (!k) return;
    s.eqf(dt, k->pre_regs().xmm_f(1), "base update dt");
    base(k);
  }
  void BaseOnExit() override {
    if (const st::Node* k = kid("bexit")) base(k);
  }
  Mat4 ActorMatrix() override { return s.actor(); }
  Mat4 ActorWorld() override {
    const st::Node* k = kid("aworld");
    return k ? st::load<Mat4>(k->post_dump("out")) : Mat4{};
  }
  Vec3 ActorPosition() override {
    const st::Node* k = kid("pos");
    return k ? st::load<Vec3>(k->post_dump("pos")) : Vec3{};
  }
  float MoverF6dc() override { return st::load<float>(s.on.pre_dump("f6dc")); }
  bool Low() override {
    if (!s.cache(0x78)) return false;
    const st::Node* k = kid("low");
    const uint32_t v = k ? uint32_t(k->post_regs().rax) : 2;
    return v == 0 || v == 1;
  }
  bool CameraOption(uint32_t bit) override {
    if (!s.cache(0xa8)) return false;
    const st::Node* k = kid("option");
    if (!k) return false;
    s.eq32(uint32_t(k->pre_regs().rdx), bit, "camera option bit");
    return Stream::al(k);
  }
  double FrameTime() override { return st::load<double>(s.on.pre_dump("ft")); }

  AnimClip* lookup(uint32_t h) {
    const st::Node* l = pas("lookup");
    if (!l) return nullptr;
    s.eq32(uint32_t(l->pre_regs().rdx), h, "lookup handle");
    return clips.make(l);
  }
  AnimClip* CurrentClip() override {
    const st::Node* h = pas("handle");
    return h ? lookup(st::load<uint32_t>(h->post_dump("h"))) : nullptr;
  }
  AnimClip* Request(uint32_t anim) override {
    const st::Node* k = kid("request");
    if (!k) return nullptr;
    s.eq32(uint32_t(k->pre_regs().r8), anim, "request anim");
    return lookup(st::load<uint32_t>(k->post_dump("h")));
  }
  void GraphReset() override { kid("reset"); }
  void GraphVar(uint32_t hash, float v) override {
    const st::Node* k = kid("var");
    if (!k) return;
    s.eq32(uint32_t(k->pre_regs().rdx), hash, "graph var hash");
    s.eqf(v, k->pre_regs().xmm_f(2), "graph var value");
  }
  void Warp(const AnimClip* clip) override {
    const st::Node* k = kid("warp");
    if (!k) return;
    s.equ(k->pre_regs().r8, clips.at(clip), "warp clip");
    p->s.warp = st::load<launch::MotionWarp>(k->post_dump("warp"));
  }
  void Rate(float rate) override {
    const st::Node* k = kid("rate");
    if (k) s.eqf(rate, k->pre_regs().xmm_f(1), "clip rate");
  }
  float LayerTime() override {
    const st::Node* k = kid("now");
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  float LayerDuration() override {
    const st::Node* k = kid("dur");
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  uint32_t EventTimes(uint32_t hash, float* t, uint32_t max) override {
    const st::Node* k = kid("events");
    if (!k) return 0;
    s.eq32(uint32_t(k->pre_regs().rdx), hash, "event times hash");
    s.eq32(uint32_t(k->pre_regs().r9), max, "event times max");
    std::memcpy(t, k->post_dump("t").data(), 4 * max);
    return uint32_t(k->post_regs().rax);
  }
  float TimeInPhase() override {
    const st::Node* k = kid("tip");
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  void ProcFlags(int f) override {
    const st::Node* k = kid("flags");
    if (k) s.eq32(uint32_t(k->pre_regs().rdx), uint32_t(f), "proc flags");
  }
  void ProcFlags2(bool a, bool b, bool c) override {
    const st::Node* k = kid("flags2");
    if (!k) return;
    s.eq32(uint8_t(k->pre_regs().rdx), a, "proc flags2 a");
    s.eq32(uint8_t(k->pre_regs().r8), b, "proc flags2 b");
    s.eq32(uint8_t(k->pre_regs().r9), c, "proc flags2 c");
  }
  void Move(const Vec3& step, const Vec3& dir, bool a) override {
    const st::Node* k = kid("move");
    if (!k) return;
    s.eq(step, k->pre_dump("step"), "move step");
    s.eq(dir, k->pre_dump("dir"), "move dir");
    s.eq32(uint8_t(k->pre_regs().r9), a, "move flag");
  }
  launch::RootDelta GraphRoot() override { return st::load<launch::RootDelta>(s.on.pre_dump("groot"), 4); }
  launch::RootDelta ClipRoot(const AnimClip* clip, float t0, float t1) override {
    const st::Node* k = kid("cliproot");
    if (!k) return {};
    s.equ(k->pre_regs().rcx, clips.at(clip), "clip root clip");
    s.eqf(t0, k->pre_regs().xmm_f(2), "clip root t0");
    s.eqf(t1, k->pre_regs().xmm_f(3), "clip root t1");
    return st::load<launch::RootDelta>(k->post_dump("out"), 4);
  }
  bool GroundRay(const Vec3& from, const Vec3& to, Vec3* hit) override {
    const st::Node* k = kid("ray");
    if (!k) return false;
    s.eq(from, k->pre_dump("from"), "ground ray from");
    s.eq(to, k->pre_dump("to"), "ground ray to");
    if (!k->post_regs().rax) return false;
    const st::Node* h = s.after("smp_pos", "smp_hitpos");
    if (!h) {
      std::fprintf(stderr, "%s frame %llu: no hitpos after the ground ray\n", s.on.name().c_str(),
                   (unsigned long long)s.on.frame);
      s.fail("passive call");
      return false;
    }
    s.equ(h->pre_regs().rcx, k->post_regs().rax, "ground ray result");
    *hit = st::load<Vec3>(h->post_dump("pos"));
    return true;
  }
  bool CameraTarget() override {
    const st::Node* k = kid("exists");
    camComp = k && k->post_regs().rax ? s.comp(kCamTargetCls) : nullptr;
    return camComp != nullptr;
  }
  void CameraTargetBlend(float) override {}
  Vec3 CameraTargetOffset() override { return st::load<Vec3>(camComp->post_dump("camoff")); }
  void CameraCollision(bool on) override {
    const st::Node* k = kid("camcoll");
    if (k) s.eq32(uint8_t(k->pre_regs().rdx), on, "camera collision");
  }
  const AnimClip* ClipFor(uint32_t anim, uint32_t* h) override {
    const st::Node* k = kid("clipfor");
    if (!k) return nullptr;
    s.eq32(uint32_t(k->pre_regs().r8), anim, "clip for anim");
    *h = st::load<uint32_t>(k->post_dump("h"));
    return lookup(*h);
  }
  void ClipDone(uint32_t h) override {
    const st::Node* k = kid("clipdone");
    if (k) s.eq32(uint32_t(k->pre_regs().rdx), h, "clip done handle");
  }
  Mat4 SampleBone(const AnimClip* clip, float t, uint32_t bone) override {
    const st::Node* k = kid("sample");
    if (!k) return {};
    s.equ(k->pre_regs().rcx, clips.at(clip), "sample clip");
    s.eqf(t, k->pre_regs().xmm_f(3), "sample time");
    s.eq32(st::load<uint32_t>(k->pre_dump("stk")), bone, "sample bone");
    return st::load<Mat4>(k->post_dump("out"));
  }
  bool CameraSweep(const Vec3& from, const Vec3& to, float radius) override {
    const st::Node* k = kid("sweep");
    if (!k) return false;
    s.eq(from, k->pre_dump("from"), "camera sweep from");
    s.eq(to, k->pre_dump("to"), "camera sweep to");
    s.eq(radius, k->pre_dump("rad"), "camera sweep radius");
    return k->post_regs().rax != 0;
  }
  int32_t SweepCount() override {
    const st::Node* k = kid("count");
    return k ? int32_t(k->post_regs().rax) : 0;
  }
  bool SweepHit(uint32_t i, uint32_t* id) override {
    const st::Node* k = kid("hit");
    if (!k) return false;
    s.eq32(uint32_t(k->pre_regs().rdx), i, "sweep hit index");
    if (!k->post_regs().rax) return false;
    *id = EntityId(k->post_dump("hit"));
    return true;
  }
  bool CollisionObject() override {
    if (const st::Node* k = s.maybe("smp_collobj")) collObj = k->post_regs().rax != 0, haveCollObj = true;
    if (!haveCollObj) pas("collobj");
    return collObj;
  }
  bool Ignored(uint32_t id) override {
    const st::Node* k = kid("ignored");
    if (!k) return false;
    s.eq32(uint32_t(k->pre_regs().rdx), id, "ignored id");
    return Stream::al(k);
  }
  void Ignore(uint32_t id) override {
    const st::Node* k = kid("ignore");
    if (k) s.eq32(uint32_t(k->pre_regs().rdx), id, "ignore id");
  }
  void Unignore(uint32_t id) override {
    const st::Node* k = kid("unignore");
    if (k) s.eq32(uint32_t(k->pre_regs().rdx), id, "unignore id");
  }
  uint32_t LedgeEntity() override {
    const st::Node* k = kid("ledgeent");
    if (!k) return 0;
    s.eqb(ledge.handle, k->pre_dump("h"), 8, "ledge entity handle");
    return st::load<uint32_t>(k->post_dump("id"));
  }
  bool EntityExists(uint32_t id) override {
    const st::Node* k = kid("exists");
    if (!k) return false;
    s.eq32(st::load<uint32_t>(k->pre_dump("id")), id, "entity exists id");
    return k->post_regs().rax != 0;
  }
  bool LedgeCollisionId(uint32_t, uint32_t* id) override {
    const st::Node* c = s.comp(kPathCls);
    if (!c) return false;
    const st::Node* k = kid("colid");
    if (!k) return false;
    s.equ(k->pre_regs().rcx, c->post_regs().rax, "collision id component");
    *id = st::load<uint32_t>(k->post_dump("id"));
    return true;
  }
  void TraversalEnter() override { kid("tenter"); }
  void TraversalExit() override {
    if (s.cache(0x1f0)) kid("texit");
  }
  uint32_t SelfId() override {
    const st::Node* k = pas("self");
    return k ? st::load<uint32_t>(k->post_dump("id")) : 0;
  }
  void Event(uint32_t hash, uint32_t id, bool targeted, bool first) override {
    const st::Node* k = kid("event");
    if (!k) return;
    const ts::Regs& g = k->pre_regs();
    s.eq32(uint32_t(g.rdx), hash, "event hash");
    s.eq32(uint32_t(g.r8), id, "event id");
    s.eq32(g.r9 != 0, targeted, "event target pointer");
    auto stk = k->pre_dump("stk");
    s.eq32(st::load<uint32_t>(stk), targeted, "event targeted");
    s.eq32(stk[0x20], first, "event first");
  }
  void VaultVariant(int32_t) override {
    const st::Node* h = s.maybe("smp_handle");
    const st::Node* l = h ? s.maybe("smp_lookup") : nullptr;
    if (l && l->post_regs().rax) {
      const st::Node* k = kid("varclip");
      if (k) {
        s.equ(k->pre_regs().rcx, l->post_regs().rax, "variant clip");
        s.eq32(uint32_t(k->pre_regs().rdx), 0x6db5aa73, "variant clip hash");
      }
    }
    const st::Node* k = kid("variant");
    if (k) s.eq32(uint32_t(k->pre_regs().rdx), 0x6db5aa73, "variant hash");
  }
  bool NextTarget() override {
    const st::Node* k = kid("next");
    return k && k->post_regs().rax;
  }
  SprintMountPending Pending() override {
    SprintMountPending r{};
    const st::Node* c = s.comp(kLocalCls);
    if (!c || !s.cache(0xb8)) return r;
    peek(1);
    r.peeked = true;
    const st::Node* v = s.kid("sm_dcheck");
    if (!v) return r;
    s.equ(v->pre_regs().rcx, c->post_regs().rax, "pending peek component");
    if (!Stream::al(v)) return r;
    const st::Node* k = kid("pending");
    if (!k) return r;
    s.equ(k->pre_regs().rcx, ssm, "pending state machine");
    const uint64_t cls = st::load<uint64_t>(k->post_dump("cls"));
    const auto data = k->dump(1, "pdata");
    if (cls == s.base + kMountCls) {
      r.kind = SprintMountPending::kSprintMount;
      pendData = st::load<SprintMountData>(*data);
      r.mount = &pendData;
    } else if (cls == s.base + kPend2462b0) {
      r.kind = SprintMountPending::kB2462b0;
      r.anim2c = st::load<uint32_t>(*data, 0x2c);
    } else if (cls == s.base + kPend247bb0) {
      r.kind = SprintMountPending::kB247bb0;
      r.b3d = (*data)[0x3d];
      r.anim38 = st::load<uint32_t>(*data, 0x38);
    }
    return r;
  }
  void EndPeek() override { peek(0); }
  // 0x3678470(ssm, on); the first call gives the state machine the others are checked against.
  uint64_t ssm = 0;
  void peek(uint8_t on) {
    const st::Node* k = kid("pendprep");
    if (!k) return;
    s.eq32(uint8_t(k->pre_regs().rdx), on, "peek mode");
    if (on) ssm = k->pre_regs().rcx;
    else s.equ(k->pre_regs().rcx, ssm, "peek state machine");
  }
  SprintMountData pendData{};
  Vec3 LedgePoint(const ScaledLedgeData& d) override {
    const st::Node* k = kid("ledgept");
    if (!k) return {};
    s.eqb(d.handle, {reinterpret_cast<const uint8_t*>(&k->pre_regs().rdx), 8}, 8, "ledge point handle");
    s.eqf(d.t, k->pre_regs().xmm_f(2), "ledge point t");
    s.eq32(uint8_t(k->pre_regs().r9), d.flag != 0, "ledge point flag");
    s.eq(d.offset, k->pre_dump("off"), "ledge point offset");
    return st::load<Vec3>(k->post_dump("pt"));
  }
};

// Driver world, prefix smd_.
struct DrvCalls final : SprintMountDriverWorld {
  Stream& s;
  SprintMountDriver* d = nullptr;
  uint64_t ledgeAddr = 0;  // the recorded ledge pointer (+0x140)
  LedgeRef ledge{};
  SprintMountProc proc{};
  bool haveProc = false;
  Clips clips;
  uint64_t curClip = 0;
  const st::Node* ent = nullptr;  // the ledge entity resolve
  const st::Node* pathComp = nullptr;
  uint64_t markupComp = 0;
  uint8_t look[0x10] = {};
  int n = 0, nReq = 0;

  explicit DrvCalls(Stream& st) : s(st) {}
  const st::Node* kid(const char* suffix) {
    const st::Node* k = s.kid(std::string("smd_") + suffix);
    n += k != nullptr;
    return k;
  }
  const st::Node* pas(const char* suffix) {
    const st::Node* k = s.maybe(std::string("smd_") + suffix);
    if (!k) {
      std::fprintf(stderr, "%s frame %llu: no %s where the port reads it\n", s.on.name().c_str(),
                   (unsigned long long)s.on.frame, suffix);
      s.fail("passive call");
    }
    n += k != nullptr;
    return k;
  }
  ScaledLedgeDriver& drv() { return *reinterpret_cast<ScaledLedgeDriver*>(d); }
  // A ScaledAnimToLedge driver call: the base part of the driver after it.
  void base(const st::Node* k) {
    std::memcpy(d, k->post_dump("drv").data(), sizeof d->base);
    drv().ledge = &ledge;
  }
  bool hasInput() const { return st::load<uint64_t>(s.on.pre_dump("input")) != 0; }

  void BaseOnEnter(const ScaledLedgeData&) override {
    const st::Node* k = kid("benter");
    if (!k) return;
    ledgeAddr = st::load<uint64_t>(k->post_dump("drv"), 0x140);
    base(k);
    ledge = st::load<LedgeRef>(k->post_dump("ledge"));
  }
  void BaseUpdateA(float dt) override {
    const st::Node* k = kid("bupdate");
    if (!k) return;
    s.eqf(dt, k->pre_regs().xmm_f(1), "base update dt");
    base(k);
  }
  void LandRead() override {
    if (const st::Node* k = kid("landread")) base(k);
  }
  void LandProbe() override {
    if (const st::Node* k = kid("landprobe")) base(k);
  }
  void CameraBlend() override {
    if (const st::Node* k = kid("camblend")) base(k);
  }
  void BaseOnExit() override {
    if (const st::Node* k = kid("bexit")) base(k);
  }
  const SprintMountProc& Processor() override {
    if (const st::Node* k = s.maybe("smd_proc")) {
      std::memset(&proc, 0, sizeof proc);
      proc.s.anim = st::load<uint32_t>(k->post_dump("pa"));
      std::memcpy(reinterpret_cast<uint8_t*>(&proc) + 0x2a0, k->post_dump("pb").data(), 0x50);
      haveProc = true;
      n++;
    }
    if (!haveProc) pas("proc");
    return proc;
  }
  Mat4 TargetBasis() override {
    const st::Node* k = kid("basis");
    return k ? st::load<Mat4>(k->post_dump("out")) : Mat4{};
  }
  Mat4 ActorMatrix() override { return s.actor(); }
  Vec3 ActorRoot() override {
    const st::Node* k = kid("root");
    return k ? st::load<Vec3>(k->post_dump("pos")) : Vec3{};
  }
  float ActorEvent(uint32_t hash) override {
    const st::Node* k = kid("evtime");
    if (!k) return 0.0f;
    s.eq32(uint32_t(k->pre_regs().rdx), hash, "actor event hash");
    return k->post_regs().xmm_f(0);
  }
  float ActorDt() override {
    const st::Node* k = kid("adt");
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  float TimeInPhase() override {
    const st::Node* k = kid("tip");
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  float TimeInState() override {
    const st::Node* k = kid("tis");
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  bool ClipEvent(SprintMountEvent* e) override {
    const st::Node* k = kid("findcfg");
    if (!k) return false;
    s.equ(k->pre_regs().rdx, curClip, "event config clip");
    s.eq32(uint32_t(k->pre_regs().r8), 0x91a6e23c, "event config hash");
    if (!k->post_regs().rax) return false;
    const st::Node* ev = pas("evctor");
    if (!ev) return false;
    if (st::load<uint64_t>(k->post_dump("cfg")) & 1) ev = pas("evparse");
    if (!ev) return false;
    auto b = ev->post_dump("ev");
    e->clipExit = st::load<uint32_t>(b), e->clipIdle = st::load<uint32_t>(b, 0x10);
    e->clipPath = st::load<uint32_t>(b, 0x20);
    e->land = b[0x25], e->noFall = b[0x26];
    return true;
  }
  bool Graph() override { return s.cache(0x50) != 0; }
  const AnimClip* lookup(uint32_t h) {
    const st::Node* l = pas("lookup");
    if (!l) return nullptr;
    s.eq32(uint32_t(l->pre_regs().rdx), h, "lookup handle");
    return clips.make(l);
  }
  const AnimClip* CurrentClip() override {
    const st::Node* h = pas("handle");
    const AnimClip* c = h ? lookup(st::load<uint32_t>(h->post_dump("h"))) : nullptr;
    curClip = clips.at(c);
    return c;
  }
  const AnimClip* ClipFor(uint32_t anim, uint32_t* h) override {
    const st::Node* k = kid("clipfor");
    if (!k) return nullptr;
    s.eq32(uint32_t(k->pre_regs().r8), anim, "clip for anim");
    *h = st::load<uint32_t>(k->post_dump("h"));
    return lookup(*h);
  }
  void ClipDone(uint32_t h) override {
    const st::Node* k = kid("clipdone");
    if (k) s.eq32(uint32_t(k->pre_regs().rdx), h, "clip done handle");
  }
  Mat4 SampleBone(const AnimClip* clip, float t, uint32_t bone) override {
    const st::Node* k = kid("sample");
    if (!k) return {};
    s.equ(k->pre_regs().rcx, clips.at(clip), "sample clip");
    s.eqf(t, k->pre_regs().xmm_f(3), "sample time");
    s.eq32(st::load<uint32_t>(k->pre_dump("stk")), bone, "sample bone");
    return st::load<Mat4>(k->post_dump("out"));
  }
  float LayerTime() override {
    const st::Node* k = kid("now");
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  float LayerDuration() override {
    const st::Node* k = kid("dur");
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  bool LayerDone() override {
    auto g = s.on.pre_dump("gflag");
    return !(g[0] & 1) || (g[8] & 1);
  }
  float GraphVarGet(uint32_t hash) override {
    const st::Node* k = kid("varget");
    if (!k) return 0.0f;
    s.eq32(uint32_t(k->pre_regs().r8), hash, "graph var get hash");
    s.eq32(st::load<uint32_t>(k->pre_dump("v")), 0, "graph var get default");
    return st::load<float>(k->post_dump("v"));
  }
  void GraphVar(uint32_t hash, float v) override {
    const st::Node* k = kid("var");
    if (!k) return;
    s.eq32(uint32_t(k->pre_regs().rdx), hash, "graph var hash");
    s.eqf(v, k->pre_regs().xmm_f(2), "graph var value");
  }
  // The input binding of an action: null without one.
  const st::Node* binding(uint32_t hash) {
    const st::Node* b = pas("binding");
    if (!b) return nullptr;
    s.eq32(st::load<uint32_t>(b->pre_dump("key"), 0x14), hash, "binding action");
    return b->post_regs().rax ? b : nullptr;
  }
  bool Button(uint32_t hash, float window) override {
    if (!hasInput() || !binding(hash)) return false;
    const st::Node* k = kid("held");
    if (!k) return false;
    const float prm[5] = {0.0f, window, 0.0f, 0.2f, 0.2f};
    s.eqb(prm, k->pre_dump("prm"), sizeof prm, "button window");
    return Stream::al(k);
  }
  bool SprintAnalog() override {
    if (!hasInput() || !binding(0x83646ce7)) return false;
    return Stream::al(kid("analog"));
  }
  Vec3 Stick(float* mag) override {
    const st::Node* k = kid("stick");
    if (!k) return {};
    *mag = st::load<float>(k->post_dump("mag"));
    return st::load<Vec3>(k->post_dump("out"));
  }
  uint32_t DismountSweep(float radius, const Vec3& from, const Vec3& to) override {
    const st::Node* k = kid("sweep");
    if (!k) return 0;
    s.eq(radius, k->pre_dump("rad"), "dismount sweep radius");
    s.eq(from, k->pre_dump("from"), "dismount sweep from");
    s.eq(to, k->pre_dump("to"), "dismount sweep to");
    return st::load<uint32_t>(k->post_dump("h"));
  }
  uint64_t SweepResult(uint32_t* h) override {
    const st::Node* k = kid("result");
    if (!k) return 0;
    s.eq32(*h, st::load<uint32_t>(k->pre_dump("h")), "sweep result handle");
    *h = 0xffff;
    return k->post_regs().rax;
  }
  Vec3 HitPosition(uint64_t r) override {
    const st::Node* k = pas("hitpos");
    if (!k) return {};
    s.equ(k->pre_regs().rcx, r, "hit position result");
    return st::load<Vec3>(k->post_dump("pos"));
  }
  bool LedgeEntity() override {
    if (const st::Node* k = s.maybe("smd_resolve")) {
      s.eqb(ledge.handle, k->pre_dump("h"), 8, "ledge entity handle");
      ent = k;
      n++;
    }
    if (!ent) pas("resolve");
    return ent && ent->post_regs().rax;
  }
  uint64_t entity() const { return ent ? ent->post_regs().rax : 0; }
  uint8_t PathKind() override {
    pathComp = s.comp(kPathCls);
    return pathComp ? pathComp->post_dump("cdat")[0xf] : 0;
  }
  bool PathComponent() override {
    pathComp = s.comp(kPathCls);
    return pathComp != nullptr;
  }
  bool PathBit16() override { return pathComp && (st::load<uint32_t>(pathComp->post_dump("cdat")) >> 16 & 1); }
  bool MarkupTarget() override {
    const st::Node* c = s.comp(kMarkupCls);
    if (!c) return false;
    const st::Node* k = kid("f0f150");
    if (!k) return false;
    s.equ(k->pre_regs().rcx, c->post_regs().rax, "markup target component");
    return k->post_regs().rax != 0;
  }
  bool Tracker() override { return s.cache(0x250) != 0; }
  void TrackerReset() override { kid("trkreset"); }
  void TrackerTarget() override {
    const st::Node* k = kid("trktarget");
    if (k && ent) s.eq32(uint32_t(k->pre_regs().rdx), EntityId(ent->post_dump("ent")), "tracker target id");
  }
  int TrackerMarkup() override {
    markupComp = 0;
    const st::Node* k = kid("trkmarkup");
    if (!k || !k->post_regs().rax) return -1;
    const st::Node* c = s.comp(kMarkupCls);
    if (!c) return -1;
    markupComp = c->post_regs().rax;
    return c->post_dump("mk")[0];
  }
  void HunterReset() override {
    if (s.cache(0x240)) kid("hunter");
  }
  void Cache60(bool on) override {
    if (!s.cache(0x60)) return;
    const st::Node* k = kid(on ? "lockon" : "lockoff");
    if (!k) return;
    s.eq32(uint32_t(k->pre_regs().rdx), 0x3b, "ability lock index");
    s.eq32(uint32_t(k->pre_regs().r8), 2, "ability lock kind");
    if (on) s.eqf(k->pre_regs().xmm_f(3), 0.0f, "ability lock time");
  }
  bool Look() override { return s.cache(0xe8) != 0; }
  void LookAt(const Vec3& dir) override {
    std::memcpy(look, &dir, 12);
    look[0xc] = 1;
  }
  void LookOff() override { look[0xc] = 0; }
  bool Mover() override { return s.cache(0xf8) != 0; }
  Vec3 MoverUp() override {
    const st::Node* k = kid("moverup");
    return k ? st::load<Vec3>(k->post_dump("up")) : Vec3{};
  }
  SprintMountMover MoverState() override {
    SprintMountMover m;
    auto a = s.on.pre_dump("mvA");
    m.pos = st::load<Vec3>(a), m.normal = st::load<Vec3>(a, 0xc), m.up = st::load<Vec3>(a, 0x18);
    m.offset = st::load<Vec3>(a, 0x30);
    m.prev = st::load<Vec3>(s.on.pre_dump("mvB"));
    m.dt = st::load<float>(s.on.pre_dump("mvC"));
    m.f716 = s.on.pre_dump("mvD")[0];
    return m;
  }
  Vec3 CameraDirection() override {
    const st::Node* k = kid("camdir");
    return k ? st::load<Vec3>(k->post_dump("dir")) : Vec3{};
  }
  uint32_t CameraHandle() override {
    const auto h = s.on.dump(0, "camh");
    return h ? st::load<uint32_t>(*h) : 0;
  }
  void CameraRelease() override { kid("camrel"); }
  void CameraTargetAt(const Vec3& p) override {
    const st::Node* k = kid("camtarget");
    if (k) s.eq(p, k->pre_dump("p"), "camera target point");
  }
  bool FacingUpdate(uint32_t handle, const Vec3& dir) override {
    const st::Node* k = kid("modres");
    if (!k) return false;
    s.eq32(st::load<uint32_t>(k->pre_dump("h")), handle, "facing handle");
    if (!k->post_regs().rax) return false;
    const st::Node* i = pas("isa");
    if (!Stream::al(i)) return false;
    const st::Node* f = kid("facing");
    if (!f) return false;
    s.equ(f->pre_regs().rcx, k->post_regs().rax, "facing modifier");
    s.eq(dir, f->pre_dump("dir"), "facing dir");
    return true;
  }
  uint32_t FacingCreate(const Vec3& dir) override {
    const st::Node* k = kid("facenew");
    if (!k) return 0;
    s.eq(dir, k->pre_dump("prm"), "facing create dir");
    return st::load<uint32_t>(k->post_dump("h"));
  }
  bool GroundBelow(float* h) override {
    const st::Node* k = kid("ground");
    if (!Stream::al(k)) return false;
    *h = st::load<float>(k->post_dump("h"));
    return true;
  }
  bool F0c150() override { return Stream::al(kid("f0c150")); }

  void Tm1139b70() override { kid("tm1139b70"); }
  bool TmA98() override { return Stream::al(kid("tma98")); }
  void Tm113a470(float t) override {
    const st::Node* k = kid("tm113a470");
    if (k) s.eqf(t, k->pre_regs().xmm_f(1), "TM 0x113a470 time");
  }
  void Tm11396a0(float t) override {
    const st::Node* k = kid("tm11396a0");
    if (k) s.eqf(t, k->pre_regs().xmm_f(1), "TM 0x11396a0 time");
  }
  bool TmE38() override { return s.on.pre_dump("e38")[0] != 0; }
  bool Tm7c4() override { return s.on.pre_dump("t7c4")[0] & 1; }
  bool Tm178() override { return Stream::al(kid("tm178")); }
  bool Tm2a8(uint8_t a, uint32_t b, const Vec3& dir, const SwingJumpData* jd) override {
    const st::Node* k = kid("tm2a8");
    if (!k) return false;
    s.eq32(uint8_t(k->pre_regs().rdx), a, "TM +0x2a8 a");
    s.eq32(uint32_t(k->pre_regs().r8), b, "TM +0x2a8 b");
    s.eq(dir, k->pre_dump("dir"), "TM +0x2a8 dir");
    auto stk = k->pre_dump("stk");
    s.eq32(st::load<uint64_t>(stk) != 0, jd != nullptr, "TM +0x2a8 jump data");
    s.eqf(st::load<float>(stk, 8), 0.2f, "TM +0x2a8 blend");
    if (jd) {
      auto want = k->pre_dump("jd");
      s.eqb(jd, want, 0x3f, "TM +0x2a8 jump data bytes");
      s.eqb(reinterpret_cast<const uint8_t*>(jd) + 0x40, want.subspan(0x40), 0x18, "TM +0x2a8 jump data tail");
    }
    return Stream::al(k);
  }
  bool Tm3e0(uint32_t mask) override {
    const st::Node* k = kid("tm3e0");
    if (k) s.eq32(uint32_t(k->pre_regs().rdx), mask, "TM +0x3e0 mask");
    return Stream::al(k);
  }
  bool Tm6d8(float t, uint32_t anim) override {
    const st::Node* k = kid("tm6d8");
    if (!k) return false;
    s.equ(k->pre_regs().rdx, entity(), "TM +0x6d8 entity");
    s.eqf(t, k->pre_regs().xmm_f(2), "TM +0x6d8 t");
    s.eq32(uint32_t(k->pre_regs().r9), anim, "TM +0x6d8 anim");
    return Stream::al(k);
  }
  bool Tm6f0() override {
    const st::Node* k = kid("tm6f0");
    if (k) s.eq32(k->pre_dump("data")[0], 1, "TM +0x6f0 data");
    return Stream::al(k);
  }
  bool Tm68(uint32_t anim) override {
    const st::Node* k = kid("tm68");
    if (!k) return false;
    auto stk = k->pre_dump("stk");
    s.eq32(stk[0], anim != 0, "TM +0x68 has anim");
    s.eq32(st::load<uint32_t>(stk, 8), anim, "TM +0x68 anim");
    return Stream::al(k);
  }
  bool Tm358(uint32_t clip) override {
    const st::Node* k = kid("tm358");
    if (!k) return false;
    s.equ(k->pre_regs().rdx, markupComp, "TM +0x358 markup");
    s.eq32(uint32_t(k->pre_regs().r8), clip, "TM +0x358 clip");
    return Stream::al(k);
  }
  bool Tm348(uint8_t a, bool b) override {
    const st::Node* k = kid("tm348");
    if (!k) return false;
    s.eq32(uint8_t(k->pre_regs().r8), a, "TM +0x348 a");
    s.eq32(uint8_t(k->pre_regs().r9), b, "TM +0x348 b");
    s.equ(st::load<uint64_t>(k->pre_dump("stk"), 8), entity(), "TM +0x348 entity");
    return Stream::al(k);
  }
  bool Tm350() override {
    const st::Node* k = kid("tm350");
    if (!k) return false;
    s.equ(k->pre_regs().rdx, entity(), "TM +0x350 entity");
    s.equ(k->pre_regs().r8, ledgeAddr, "TM +0x350 ledge");
    return Stream::al(k);
  }
  bool Tm310(const Vec3& dir) override {
    const st::Node* k = kid("tm310");
    if (k) s.eq(dir, k->pre_dump("dir"), "TM +0x310 dir");
    return Stream::al(k);
  }
  bool Tm6e8() override { return Stream::al(kid("tm6e8")); }
  bool Tm70(uint32_t type, uint32_t anim) override {
    const st::Node* k = kid("tm70");
    if (!k) return false;
    s.eq32(uint32_t(k->pre_regs().rdx), type, "TM +0x70 type");
    auto stk = k->pre_dump("stk");
    s.eq32(stk[0], anim != 0, "TM +0x70 has anim");
    s.eq32(st::load<uint32_t>(stk, 8), anim, "TM +0x70 anim");
    s.eq32(st::load<uint32_t>(stk, 0x10), anim, "TM +0x70 anim 2");
    return Stream::al(k);
  }
  bool TmB0(const Vec3& v, bool a) override {
    const st::Node* k = kid("tmb0");
    if (!k) return false;
    s.eq(v, k->pre_dump("v"), "TM +0xb0 velocity");
    s.eq32(uint8_t(k->pre_regs().r8), a, "TM +0xb0 flag");
    return Stream::al(k);
  }
  bool Tm320(const Vec3& dir, float dist, bool b19, bool b1a) override {
    const st::Node* k = kid("tm320");
    if (!k) return false;
    auto data = k->pre_dump("data");
    s.eq(dir, data.subspan(4), "TM +0x320 dir");
    s.eq(dist, data.subspan(0x14), "TM +0x320 dist");
    s.eq32(data[0x19], b19, "TM +0x320 +0x19");
    s.eq32(data[0x1a], b1a, "TM +0x320 +0x1a");
    return Stream::al(k);
  }
  const st::Node* request(uint64_t cls) {
    const st::Node* k = kid("request");
    if (!k) return nullptr;
    s.equ(k->pre_regs().rdx, s.base + cls, "request class");
    nReq++;
    return k;
  }
  bool RequestJumpLand(uint32_t anim, float var, float speed) override {
    const st::Node* k = request(kJumpLandCls);
    if (!k) return false;
    auto data = k->pre_dump("data");
    s.eq32(data[0x46] & 0x40, 0x40, "jump land +0x46");
    s.eq(anim, data.subspan(0x48), "jump land anim");
    s.eq(var, data.subspan(0x4c), "jump land var");
    s.eq(speed, data.subspan(0x50), "jump land speed");
    s.eq32(data[0x58], 8, "jump land +0x58");
    return Stream::al(k);
  }
  bool RequestVault(uint32_t anim, float f, uint8_t bits, const Vec3* dir) override {
    const st::Node* k = request(kVaultCls);
    if (!k) return false;
    auto data = k->pre_dump("data");
    s.eq(anim, data.subspan(0x30), "vault anim");
    s.eq(f, data.subspan(0x34), "vault +0x34");
    s.eq32(data[0x38] & 3, bits, "vault bits");
    if (dir) s.eq(*dir, data.subspan(0x24), "vault dir");
    return Stream::al(k);
  }
};

enum Fn { kPEnter, kPEnterV, kPUpdate, kPExit, kDEnter, kDEnterV, kDUpdate, kDCheck, kDCheckV, kDExit, kDCam,
          kFnCount };
const char* const kFnHook[kFnCount] = {"sm_penter",  "sm_penterv", "sm_pupdate", "sm_pexit",
                                       "sm_denter",  "sm_denterv", "sm_dupdate", "sm_dcheck",
                                       "sm_dcheckv", "sm_dexit",   "sm_dcam"};

void replay_proc(Fn f, const st::Node& on, ts::Checker& chk, uint64_t base, int& nCalls) {
  Stream s(on, chk, base, "smp_", f == kPEnterV ? "sm_penter" : "");
  ProcCalls w(s);
  auto pre = on.pre_dump("proc");
  const uint64_t vt = st::load<uint64_t>(pre) - base;
  if (vt != kProcVt && vt != kProcVaultVt) {
    chk.eq_u32(uint32_t(vt), uint32_t(kProcVt), "processor vtable", on.frame);
    return;
  }
  const bool vault = vt == kProcVaultVt;
  SprintMountProc p{};
  std::memcpy(&p, pre.data(), pre.size());
  if (auto l = on.dump(0, "ledge")) w.ledge = st::load<LedgeRef>(*l);
  p.s.ledge = &w.ledge;
  w.p = &p;
  switch (f) {
    case kPEnter:
    case kPEnterV: {
      SprintMountData d{};
      auto data = on.pre_dump("data");
      std::memcpy(&d, data.data(), sizeof d);
      SprintMountOnEnter(p, f == kPEnterV, d, w);
      break;
    }
    case kPUpdate: SprintMountUpdate(p, vault, on.pre_regs().xmm_f(1), w); break;
    case kPExit: SprintMountOnExit(p, w); break;
    default: std::abort();
  }
  if (!s.done()) return;
  auto want = on.post_dump("proc");
  chk.eq_bytes({reinterpret_cast<const uint8_t*>(&p) + 0x108, want.size() - 0x108}, want.subspan(0x108),
               kFnHook[f], on.frame);
  nCalls += w.n;
}

void replay_drv(Fn f, const st::Node& on, ts::Checker& chk, uint64_t base, int& nCalls, int& nReq) {
  Stream s(on, chk, base, "smd_", f == kDEnterV ? "sm_denter" : "");
  DrvCalls w(s);
  auto pre = on.pre_dump("drv");
  const uint64_t vt = st::load<uint64_t>(pre) - base;
  if (vt != kDrvVt && vt != kDrvVaultVt) {
    chk.eq_u32(uint32_t(vt), uint32_t(kDrvVt), "driver vtable", on.frame);
    return;
  }
  const size_t size = vt == kDrvVaultVt ? 0x2b8 : 0x2a8;
  SprintMountDriver d{};
  std::memcpy(&d, pre.data(), size);
  w.ledgeAddr = st::load<uint64_t>(pre, 0x140);
  if (auto l = on.dump(0, "ledge")) w.ledge = st::load<LedgeRef>(*l);
  w.d = &d;
  w.drv().ledge = &w.ledge;
  const bool hasLook = f == kDUpdate || f == kDExit;
  const auto lookPre = hasLook ? on.dump(0, "look") : std::nullopt;
  if (lookPre) std::memcpy(w.look, lookPre->data(), sizeof w.look);
  bool result = false, hasResult = false;
  switch (f) {
    case kDEnter:
    case kDEnterV: {
      SprintMountData r{};
      std::memcpy(&r, on.pre_dump("data").data(), sizeof r);
      SprintMountDriverOnEnter(d, f == kDEnterV, r, w);
      break;
    }
    case kDUpdate: {
      // 0x131d2a0 gets dt already scaled; the port's update is the batch's per-driver body.
      const uint8_t flags = d.base[0x25];
      float scale;
      std::memcpy(&scale, d.base + 0x18, 4);
      d.base[0x25] = 1;
      const float one = 1.0f;
      std::memcpy(d.base + 0x18, &one, 4);
      SprintMountDriverUpdate(d, on.pre_regs().xmm_f(1), w);
      d.base[0x25] = flags;
      std::memcpy(d.base + 0x18, &scale, 4);
      break;
    }
    case kDCheck: result = SprintMountCheckTransitions(d, w), hasResult = true; break;
    case kDCheckV: result = SprintMountToVaultCheckTransitions(d, w), hasResult = true; break;
    case kDExit: SprintMountDriverOnExit(d, w); break;
    case kDCam: SprintMountCameraMotion(d, on.pre_regs().xmm_f(1), w); break;
    default: std::abort();
  }
  if (!s.done()) return;
  auto want = on.post_dump("drv");
  chk.eq_bytes({reinterpret_cast<const uint8_t*>(&d) + 0x148, size - 0x148}, want.subspan(0x148, size - 0x148),
               kFnHook[f], on.frame);
  if (hasResult) chk.eq_u32(result, uint8_t(on.post_regs().rax), "CheckTransitions result", on.frame);
  if (lookPre)
    if (const auto lookPost = on.dump(1, "look")) chk.eq_bytes({w.look, 0xd}, lookPost->subspan(0, 0xd), "look", on.frame);
  nCalls += w.n;
  nReq += w.nReq;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_sprint_mount"};
  std::set<std::string> keep;
  for (const char* h : kFnHook) keep.insert(h);
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_sprint_mount"};
    for (auto& [id, h] : rec.hooks)
      if (h.name.starts_with("smp_") || h.name.starts_with("smd_")) keep.insert(h.name);
    st::Tree tree(rec, keep);
    // The shared OnEnters under the ToVault ones are replayed as part of those.
    std::set<const st::Node*> nested;
    for (const st::Node* on : tree.calls("sm_penterv"))
      for (const st::Node* k : on->kids) nested.insert(k);
    for (const st::Node* on : tree.calls("sm_denterv"))
      for (const st::Node* k : on->kids) nested.insert(k);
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
      if (count[f]) line += " " + std::string(kFnHook[f] + 3) + " " + std::to_string(count[f]);
    std::fprintf(stderr, "%s:%s; %d callees, %d requests\n", st::session_name(dir).c_str(), line.c_str(), nCalls,
                 nReq);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
