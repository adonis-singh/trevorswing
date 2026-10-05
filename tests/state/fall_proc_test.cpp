// Differential test of the HeroStateFall processor: batch A 0x12df410 (Fall processors only: the vtable is
// 0x5454c48), batch B 0x12df970, each processor virtual they call, OnEnter 0x12d1540 and OnExit 0x12d1740,
// replayed from their own recorded pre-state. Hooked callees answer from the recording in call order (only
// calls whose return address lies in a ported function); the processor, the mover, the vf31 globals, the
// graph flags (+0x74) and [cache+0x2d8]+0x240 after the call must match. vf30 0x12d2280, 0x12d28f0 and
// HeroStateJump_OnExit 0x12dc930 are not hooked (see the spec) and are checked through their callers.
#include "msm2/state_fall_proc.h"
#include "tree.h"

#include <cstring>
#include <deque>
#include <functional>
#include <map>

using namespace msm2;
using namespace msm2::state;

namespace {

constexpr uint64_t kFallVtable = 0x5454c48;
constexpr uint64_t kPorted[][2] = {{0x119deb0, 0x119df3b}, {0x12dc8b0, 0x12dc92d}, {0x12dfad0, 0x12dfb12}, {0x12d1540, 0x12d17c8}, {0x12d18a0, 0x12d2d80}, {0x12db620, 0x12dc5df},
                                   {0x12dc930, 0x12dcd5a}, {0x12dce10, 0x12dce40}, {0x12dd330, 0x12de0f0},
                                   {0x12de710, 0x12de765}, {0x12de780, 0x12de870}, {0x12deef0, 0x12def2e},
                                   {0x12df410, 0x12df9c0}, {0x12dfb20, 0x12dfcb0}};
const std::set<std::string> kPortedHooks = {"HeroStateJump_UpdateA", "HeroStateFall_UpdateB", "HeroStateFall_vf29",
                                            "HeroStateJump_vf31",    "HeroStateJump_vf33",    "HeroStateJump_vf34",
                                            "HeroStateJump_vf35",    "HeroStateJumpBase_vf21", "HeroStateJump_vf47",
                                            "FallProc_AnimSelect",   "HeroStateFall_OnEnter", "HeroStateJump_OnEnter",
                                            "HeroStateFall_OnExit",  "fn_12deef0",            "HeroStateJump_vf10"};
// Virtuals batch A 0x12df410 calls that are the same function in every Jump-derived processor's vtable (vf31 0x12dd330:
// their vf44 is 0x12de770 in each; vf34 0x12ddc80, vf21 0x12dfbc0). HeroStateMeleeAir's vf31 is empty and never reaches
// the hook. vf33 is shared too, but its sound ids are dumped only by the Fall batches' context.
const std::set<std::string> kShared = {"HeroStateJump_vf31", "HeroStateJump_vf34", "HeroStateJumpBase_vf21"};
const std::set<std::string> kEngine = {
    "fn_1455380",  "anim_instance", "anim_request", "anim_ltime", "anim_ldur",   "anim_nearend", "anim_setvar",
    "anim_getvar", "anim_setrate",  "anim_restart", "anim_iflag2", "anim_webline", "fn_28ce660", "fn_28ce180",
    "fn_28cc150",  "fn_28f3b50",    "fn_28d7b40",   "fn_3257000", "fn_3256bd0",  "fn_2a3eea0",   "fn_1454230",
    "fn_1135ff0",  "fn_faa920",     "fn_f2fcd0",    "fn_f2fcb0",  "fn_f2fcc0",   "fn_f30f70",    "fn_f37b80",
    "zip_trk_329f0", "fn_f2fda0",   "fn_2d38870",   "fn_b9ff30",  "fn_35139d0",  "fn_3533ce0",   "fn_3533ae0",
    "fn_10ebbc0",  "fn_10ebec0",    "fn_ab5290",    "fn_3093c20", "fn_29bd7b0",  "fd_abilitylock", "State_TimeInPhase",
    "fn_12de550", "fn_12de090", "fn_1456130", "GetHeroTraversalConfig", "fn_29d8a00", "fn_29d8ab0", "fn_29618e0",
    "fn_29b9ef0", "fn_f3c960", "fn_f3c920", "fn_10b5220", "fn_28a42c0", "fn_1133f70", "fn_1133b70",
    "HeroWeaponManager_vf25", "fn_115a8f0", "anim_iflag", "anim_setvari", "fn_28ceaf0", "fd_cfgctx", "fd_cfgf",
    "fd_cfgreswing", "fn_3256ed0", "fn_20ed710", "fn_39a2bd0", "fn_20ed2f0", "macro_clear", "fn_29ba530",
    "fn_28cc1a0", "fn_28cae60", "fn_2d38590", "fn_29ba570", "fn_10b4640", "fn_105c6b0", "fd_1089220",
    "GetHeroPointerCache", "macro_set"};

// Context of one top-level call (a batch, OnEnter or OnExit): the objects the processor reads besides itself.
struct Ctx {
  const st::Node* top = nullptr;
  Mat4 xf{};
  float scale = 0, scaleZ = 0;
  FrameClock clk{};
  std::vector<uint8_t> actor, cache;  // cache: HeroPointerCache +0..+0x330 (OnEnter, OnExit)
  uint64_t actorAddr = 0;
  std::vector<uint8_t> mover;  // FallMover
  uint64_t moverAddr = 0, trkp = 0, c320 = 0;
  FallGlobals g{};
  bool graph = false;
  uint32_t g74 = 0, c2d8 = 0;
  bool hasC2d8 = false;
  uint64_t ptr(size_t off) const { return st::load<uint64_t>(cache, off); }
};

float F(uint32_t u) { return __builtin_bit_cast(float, u); }
uint32_t U(float f) { return __builtin_bit_cast(uint32_t, f); }

struct RecordedEnv final : FallProcEnv {
  const Ctx& x;
  const st::Node& c;  // the replayed call
  std::vector<const st::Node*> kids;
  ts::Checker& chk;
  FallProc& p;
  FallMover& m;
  uint64_t img, procAddr;
  size_t cur = 0;
  bool desync = false;
  std::deque<std::vector<uint8_t>> insts, events;
  std::map<const void*, uint64_t> instAddr;
  uint32_t g74, c2d8;
  uint64_t cfgBlock = 0;
  const st::Node* cfgNode = nullptr;

  // A callee a hooked function tail-jumps to returns into the hook stub, outside the image.
  static bool ported(uint64_t ret, uint64_t img) {
    if (ret < img || ret - img >= 0x10000000) return true;
    for (auto& r : kPorted)
      if (ret - img >= r[0] && ret - img < r[1]) return true;
    return false;
  }
  void flatten(const st::Node& n) {
    for (const st::Node* k : n.kids) {
      if (kPortedHooks.count(k->name())) {
        flatten(*k);
        continue;
      }
      if (ported(st::load<uint64_t>(k->pre_dump("ret")), img)) kids.push_back(k);
    }
  }
  RecordedEnv(const Ctx& x, const st::Node& c, ts::Checker& chk, FallProc& p, FallMover& m, uint64_t img)
      : x(x), c(c), chk(chk), p(p), m(m), img(img), g74(x.g74), c2d8(x.c2d8) {
    procAddr = c.pre_regs().rcx;
    flatten(c);
  }

  void fail(const std::string& what) {
    chk.eq_u32(1, 0, what.c_str(), c.frame);
    desync = true;
  }
  const st::Node* take(const char* name) {
    if (desync) return nullptr;
    const st::Node* k = cur < kids.size() ? kids[cur] : nullptr;
    if (!k || k->name() != name) {
      fail(std::string("port calls ") + name + ", recording calls " + (k ? k->name() : "nothing"));
      return nullptr;
    }
    cur++;
    return k;
  }
  void arg(const st::Node* k, uint64_t got, uint64_t want, const char* what) {
    chk.eq_u32((uint32_t)(got ^ want) | (uint32_t)((got ^ want) >> 32), 0, (k->name() + " " + what).c_str(), c.frame);
  }
  void argf(const st::Node* k, float got, float want, const char* what) { arg(k, U(got), U(want), what); }
  const ts::Regs& R(const st::Node* k) { return k->pre_regs(); }
  const ts::Regs& O(const st::Node* k) { return k->post_regs(); }
  uint64_t addr(const FallAnimInstance* e) { return instAddr.at(e); }

  const Mat4& Transform() override { return x.xf; }
  float TransformScale() override { return x.scale; }
  float TransformScaleZ() override { return x.scaleZ; }
  double FrameNow() override { return x.clk.now; }
  FallMover& Mover() override { return m; }
  float TimeInState() override {
    return state::TimeInState(st::load<ActorClock>(x.actor, 0x90), x.clk.now, p.enterTime);
  }
  float TimeInPhase() override {
    auto k = take("State_TimeInPhase");
    if (!k) return 0;
    arg(k, R(k).rcx, procAddr, "rcx");
    return O(k).xmm_f(0);
  }
  double FrameDt() override { return x.clk.frameDt; }
  uint32_t ActorHandle() override {
    return ((st::load<uint16_t>(x.actor, 8) & 0x7ffu) << 20) | (st::load<uint32_t>(x.actor, 0xc) & 0xfffffu);
  }
  // 0x28d2480 is not hooked: the handle only reaches 0x28b6720, whose argument is not dumped.
  uint32_t LayerHandle() override { return 0; }
  const FallAnimInstance* Instance(uint32_t) override {
    auto k = take("anim_instance");
    if (!k) return nullptr;
    auto h = k->dump(1, "inst");
    if (!h) return nullptr;
    uint64_t a = k->dump_addr(1, "inst");
    std::vector<uint8_t> b(sizeof(FallAnimInstance));
    std::memcpy(b.data(), h->data(), h->size());
    auto t = k->post_dump("ent3f4");
    std::memcpy(b.data() + 0x3f4, t.data(), 0x10);
    // The flags the anim state setter reads (+0x36c, +0x50) come from the next 0x3257000 on this instance.
    for (size_t i = cur; i < kids.size(); i++)
      if (kids[i]->name() == "fn_3257000" && R(kids[i]).rdx == a) {
        auto e = kids[i]->pre_dump("ent");
        std::memcpy(b.data() + 0x20, e.data() + 0x20, 0x3f4 - 0x20);
        break;
      }
    insts.push_back(std::move(b));
    auto* e = (const FallAnimInstance*)insts.back().data();
    instAddr[e] = a;
    return e;
  }
  uint32_t AnimRequest(uint32_t hash, float t) override {
    auto k = take("anim_request");
    if (!k) return 0;
    arg(k, R(k).r8 & 0xffffffff, hash, "hash");
    arg(k, st::load<uint32_t>(k->pre_dump("stk"), 0), U(t), "time");
    graphEffect(k);
    return st::load<uint32_t>(k->post_dump("out"));
  }
  float AnimLocalTime() override {
    auto k = take("anim_ltime");
    return k ? O(k).xmm_f(0) : 0;
  }
  float AnimLocalDuration() override {
    auto k = take("anim_ldur");
    return k ? O(k).xmm_f(0) : 0;
  }
  bool AnimNearEnd(float t) override {
    auto k = take("anim_nearend");
    if (!k) return false;
    argf(k, R(k).xmm_f(1), t, "t");
    return O(k).rax & 0xff;
  }
  void AnimSetVar(uint32_t hash, float v) override {
    auto k = take("anim_setvar");
    if (!k) return;
    arg(k, R(k).rdx & 0xffffffff, hash, "hash");
    argf(k, R(k).xmm_f(2), v, "value");
    graphEffect(k);
  }
  float AnimGetVar(uint32_t hash) override {
    auto k = take("anim_getvar");
    if (!k) return 0;
    arg(k, R(k).r8 & 0xffffffff, hash, "hash");
    return st::load<float>(k->post_dump("val"));
  }
  void AnimSetRate(float r) override {
    auto k = take("anim_setrate");
    if (k) argf(k, R(k).xmm_f(1), r, "rate");
  }
  void AnimRestart(uint8_t slot) override {
    auto k = take("anim_restart");
    if (!k) return;
    arg(k, R(k).rdx & 0xff, slot, "slot");
    graphEffect(k);
  }
  void AnimIflag2(const FallAnimInstance* e, uint32_t hash) override {
    auto k = take("anim_iflag2");
    if (!k) return;
    arg(k, R(k).rcx, addr(e), "rcx");
    arg(k, R(k).rdx & 0xffffffff, hash, "hash");
    arg(k, R(k).r8 & 0xff, 1, "r8b");
  }
  void Anim28ce660(float t) override {
    auto k = take("fn_28ce660");
    if (!k) return;
    argf(k, R(k).xmm_f(1), t, "time");
    arg(k, R(k).r8 & 0xffffffff, 0, "r8d");
  }
  uint32_t Anim28ce180(uint32_t hash, bool r9) override {
    auto k = take("fn_28ce180");
    if (!k) return 0;
    arg(k, R(k).r8 & 0xffffffff, hash, "hash");
    arg(k, R(k).r9 & 0xff, r9, "r9b");
    return st::load<uint32_t>(k->post_dump("out"));
  }
  void Anim28cc150(uint32_t h) override {
    auto k = take("fn_28cc150");
    if (k) arg(k, R(k).rdx & 0xffffffff, h, "handle");
  }
  float Anim3257000(const FallAnimInstance* e, uint32_t hash) override {
    auto k = take("fn_3257000");
    if (!k) return 0;
    arg(k, R(k).rdx, addr(e), "rdx");
    arg(k, R(k).r8 & 0xffffffff, hash, "hash");
    return O(k).xmm_f(0);
  }
  uint32_t Anim3256bd0(const FallAnimInstance* e, uint32_t hash, uint32_t out[3]) override {
    auto k = take("fn_3256bd0");
    if (!k) return 0;
    arg(k, R(k).rdx, addr(e), "rdx");
    arg(k, R(k).r8 & 0xffffffff, hash, "hash");
    std::memcpy(out, k->post_dump("out").data(), 12);
    return (uint32_t)O(k).rax;
  }
  void AnimSetState(const FallAnimInstance* e, bool local, uint32_t hash, uint32_t v) override {
    auto k = take("fn_28f3b50");
    if (!k) return;
    arg(k, R(k).rcx, local ? addr(e) + 0x58 : e->f50, "rcx");
    arg(k, R(k).rdx & 0xffffffff, hash, "hash");
    arg(k, R(k).r8 & 0xffffffff, v, "value");
    if (auto k2 = take("fn_28d7b40")) arg(k2, R(k2).rcx, addr(e), "rcx");
  }
  uint64_t Lookup(uint32_t handle) override {
    auto k = take("fn_29bd7b0");
    if (!k) return 0;
    arg(k, st::load<uint32_t>(k->pre_dump("h")), handle, "handle");
    return O(k).rax;
  }
  uint64_t CacheTracker() override { return x.trkp; }
  uint32_t TrackerState(uint64_t) override {
    auto k = take("fn_f2fcd0");
    return k ? (uint32_t)O(k).rax : 0;
  }
  uint8_t TrackerFlag(uint64_t) override {
    auto k = take("fn_f2fcb0");
    return k ? O(k).rax & 0xff : 0;
  }
  uint8_t TrackerByte76c(uint64_t trk) override {
    chk.eq_u32(trk == CacheTracker(), 1, "tracker is cache+0x250", c.frame);
    return st::load<uint8_t>(x.top->pre_dump("trk76c"));
  }
  bool TrackerFcc0(uint64_t) override {
    auto k = take("fn_f2fcc0");
    return k && (O(k).rax & 0xff);
  }
  bool TrackerF70(uint64_t) override {
    auto k = take("fn_f30f70");
    return k && (O(k).rax & 0xff);
  }
  bool TrackerB80(uint64_t) override {
    auto k = take("fn_f37b80");
    return k && (O(k).rax & 0xff);
  }
  uint32_t TrackerFda0(uint64_t trk, uint32_t state) override {
    auto k = take("fn_f2fda0");
    if (!k) return 0;
    arg(k, R(k).rcx, trk, "rcx");
    arg(k, R(k).rdx & 0xffffffff, state, "state");
    return (uint32_t)O(k).rax;
  }
  void TrackerSetState(uint64_t trk, int32_t state, int32_t a, bool flag) override {
    auto k = take("zip_trk_329f0");
    if (!k) return;
    arg(k, R(k).rcx, trk, "rcx");
    arg(k, R(k).rdx & 0xffffffff, (uint32_t)state, "state");
    arg(k, R(k).r8 & 0xffffffff, (uint32_t)a, "r8d");
    arg(k, R(k).r9 & 0xff, flag, "r9b");
  }
  bool Landing() override {
    auto k = take("fn_1454230");
    return k && (O(k).rax & 0xff);
  }
  bool TmLandCheck() override {
    auto k = take("fn_1135ff0");
    return k && (O(k).rax & 0xff);
  }
  float Faa920(uint64_t obj) override {
    auto k = take("fn_faa920");
    if (!k) return 0;
    arg(k, R(k).rcx, obj, "rcx");
    return O(k).xmm_f(0);
  }
  bool AbilityLocked(uint32_t id) override {
    auto k = take("fd_abilitylock");
    if (!k) return false;
    arg(k, R(k).rdx & 0xffffffff, id, "id");
    return O(k).rax & 0xff;
  }
  uint8_t* Event(const FallEvent& e, uint32_t handle) override {
    auto k = take("fn_2a3eea0");
    if (!k) return nullptr;
    arg(k, R(k).rcx, img + 0xbb51c20, "rcx");
    arg(k, R(k).rdx & 0xffffffff, e.hash, "hash");
    arg(k, R(k).r8 & 0xffffffff, handle, "handle");
    auto s = k->pre_dump("stk");
    arg(k, st::load<uint32_t>(s, 8), e.a20, "[rsp+0x20]");
    arg(k, st::load<uint8_t>(s, 0x28), e.b40, "[rsp+0x40]");
    arg(k, st::load<uint32_t>(s, 0x30), U(e.f48), "[rsp+0x48]");
    arg(k, st::load<uint32_t>(s, 0x38), U(e.f50), "[rsp+0x50]");
    if (!O(k).rax) return nullptr;
    events.emplace_back(0x140);
    return events.back().data();
  }
  void PredictLanding(FallProc& q, const Vec3& pos, const Vec3& vel, float negF3b8, float remaining) override {
    auto k = take("fn_1455380");
    if (!k) return;
    arg(k, R(k).rdx, procAddr + 0x108, "rdx");
    chk.eq_bytes({(const uint8_t*)&pos, 12}, k->pre_dump("p"), "fn_1455380 position", c.frame);
    chk.eq_bytes({(const uint8_t*)&vel, 12}, k->pre_dump("v"), "fn_1455380 velocity", c.frame);
    auto s = k->pre_dump("stk");
    arg(k, st::load<uint32_t>(s, 8), U(negF3b8), "[rsp+0x20]");
    arg(k, st::load<uint32_t>(s, 0x10), U(remaining), "[rsp+0x28]");
    auto pp = k->post_dump("proc");
    std::memcpy((uint8_t*)&q + 0x108, pp.data() + 0x108, 0x3b8 - 0x108);
    uint32_t f = m.flags77c;
    auto mm = k->post_dump("mover");
    std::memcpy(&m, mm.data(), mm.size());
    m.flags77c = f;
  }
  // Actor_FindComponent 0x29bd860 on [actor+0x80]: probe from the home slot +0x3720 until an empty key.
  uint64_t SoundSource() override {
    uint64_t key = img + 0xc0db720;
    uint16_t n = st::load<uint16_t>(x.actor, 0x88);
    if (((key >> 4) & (n - 1u)) * 16 != 0x3720) {
      std::fprintf(stderr, "component 0xc0db720 home slot is not +0x3720 at frame %llu\n", (unsigned long long)c.frame);
      std::abort();
    }
    auto s = x.top->pre_dump("sslot");
    for (uint32_t i = 0; i < 4; i++) {
      uint64_t k = st::load<uint64_t>(s, i * 16);
      if (k == key) return st::load<uint64_t>(s, i * 16 + 8);
      if (k == 0) return 0;
    }
    std::fprintf(stderr, "component probe beyond the dumped slots at frame %llu\n", (unsigned long long)c.frame);
    std::abort();
  }
  void SoundParam(uint64_t comp, uint32_t hash, float v) override {
    auto k = take("fn_2d38870");
    if (!k) return;
    arg(k, R(k).rcx, comp, "rcx");
    arg(k, R(k).rdx & 0xffffffff, hash, "hash");
    argf(k, R(k).xmm_f(2), v, "value");
  }
  const float* Cfg478() override { return (const float*)x.top->pre_dump("c478").data(); }
  uint64_t Cache320() override { return x.c320; }
  void LandType(uint64_t obj, uint32_t type, uint32_t surface) override {
    auto k = take("fn_b9ff30");
    if (!k) return;
    arg(k, R(k).rcx, obj, "rcx");
    arg(k, R(k).rdx & 0xffffffff, type, "type");
    arg(k, R(k).r8 & 0xffffffff, surface, "surface");
  }
  uint64_t Platform() override {
    auto k = take("fn_35139d0");
    if (!k) return 0;
    arg(k, R(k).rcx, x.moverAddr, "rcx");
    return O(k).rax;
  }
  void PlatformRelease(uint64_t plat) override {
    auto k = take("fn_3533ce0");
    if (!k) return;
    arg(k, R(k).rcx, plat, "rcx");
    arg(k, R(k).rdx & 0xff, 1, "dl");
  }
  Vec3 PlatformDir(uint64_t plat, const Vec3& pos, const Vec3& dir) override {
    auto k = take("fn_3533ae0");
    if (!k) return {};
    arg(k, R(k).rcx, plat, "rcx");
    chk.eq_bytes({(const uint8_t*)&pos, 12}, k->pre_dump("p"), "fn_3533ae0 position", c.frame);
    chk.eq_bytes({(const uint8_t*)&dir, 12}, k->pre_dump("d"), "fn_3533ae0 direction", c.frame);
    return st::load<Vec3>(k->post_dump("out"));
  }
  // Of the rope manager's calls only 0x10ebec0 (OnExit) is recorded.
  struct RecordedLines final : webline::StateLineCalls {
    RecordedEnv& e;
    explicit RecordedLines(RecordedEnv& e) : e(e) {}
    bool Entity(uint32_t) override { return e.fail("web line entity is not recorded"), false; }
    uint64_t RopeAsset(uint64_t) override { return e.fail("web line config lookup is not recorded"), 0; }
    bool Acquire(uint32_t*, int32_t, int32_t, uint64_t, uint32_t, uint32_t) override {
      return e.fail("web line request is not recorded"), false;
    }
    void FarJoint(uint32_t, uint32_t, uint32_t) override { e.fail("web line far joint is not recorded"); }
    void FarEntity(uint32_t, uint32_t, const Vec3&, bool) override { e.fail("web line far end is not recorded"); }
    void FarPoint(uint32_t, const Vec3&) override { e.fail("web line far point is not recorded"); }
    void Release(uint32_t*) override { e.fail("web line release is not recorded"); }
    void DropTogether(uint32_t, uint32_t, float) override { e.fail("web line drop is not recorded"); }
    void TakeDelayed(uint32_t*, uint32_t*) override { e.fail("web line take is not recorded"); }
    void ReleaseDelayed() override {
      auto k = e.take("fn_10ebec0");
      if (k && !e.x.cache.empty()) e.arg(k, e.R(k).rcx, e.x.ptr(0x2e8), "rcx");
    }
  } lines{*this};
  webline::StateLineCalls& Lines() override { return lines; }
  void FarEnd(Vec3*, uint32_t*) override { fail("web line far end is not recorded"); }

  // Actor_FindComponent 0x29bd860 on the dumped table [actor+0x80] (u16 size at actor+0x88): linear probe
  // from the home slot until the key or an empty slot.
  uint64_t FindComponent(uint32_t cls) override {
    uint64_t key = img + cls;
    uint16_t n = st::load<uint16_t>(x.actor, 0x88);
    auto t = x.top->pre_dump("ctab");
    for (uint32_t i = (key >> 4) & (n - 1u);; i = (i + 1) & (n - 1u)) {
      uint64_t k = st::load<uint64_t>(t, i * 16);
      if (k == key) return st::load<uint64_t>(t, i * 16 + 8);
      if (k == 0) return 0;
    }
  }
  // The spec dumps +0x1c of the components in the home slot +0x1ce0 (comp1c) and in probe slot 1 (comp1c1).
  uint32_t ComponentHandle(uint64_t comp) override {
    auto t = x.top->pre_dump("ctab");
    if (comp == st::load<uint64_t>(t, 0x1ce8)) return st::load<uint32_t>(x.top->pre_dump("comp1c"));
    if (comp == st::load<uint64_t>(t, 0x1cf8)) return st::load<uint32_t>(x.top->pre_dump("comp1c1"));
    std::fprintf(stderr, "component 0xb215ce0 is beyond probe slot 1 at frame %llu\n", (unsigned long long)c.frame);
    std::abort();
  }
  float ComponentF60(uint64_t) override { std::abort(); }  // HeroStateJump vf40 only
  uint64_t ClassInfo(uint32_t rva) override { return img + rva; }
  uint32_t TrackerHandle(uint64_t trk) override {
    chk.eq_u32(trk == x.trkp, 1, "tracker is cache+0x250", c.frame);
    return st::load<uint32_t>(x.top->pre_dump("trk1c"));
  }
  void CreateStatsComponent(uint8_t) override {
    auto k = take("fn_28a42c0");
    if (!k) return;
    arg(k, R(k).rcx, x.actorAddr, "rcx");
    arg(k, R(k).rdx, img + 0xb1f3cd0, "rdx");
  }
  bool TypeF3c960(uint32_t type) override {
    auto k = take("fn_f3c960");
    if (!k) return false;
    arg(k, R(k).rcx & 0xffffffff, type, "ecx");
    return O(k).rax & 0xff;
  }
  bool TypeF3c920(uint32_t type) override {
    auto k = take("fn_f3c920");
    if (!k) return false;
    arg(k, R(k).rcx & 0xffffffff, type, "ecx");
    return O(k).rax & 0xff;
  }
  uint64_t Cache1d8() override { return x.ptr(0x1d8); }
  bool Obj10b5220(uint64_t o) override {
    auto k = take("fn_10b5220");
    if (!k) return false;
    arg(k, R(k).rcx, o, "rcx");
    return O(k).rax & 0xff;
  }
  void Obj10b46e0(uint64_t) override {}
  void Obj10b4640(uint64_t o) override {
    auto k = take("fn_10b4640");
    if (!k) return;
    arg(k, R(k).rcx, o, "rcx");
    arg(k, R(k).rdx & 0xff, 1, "dl");
    arg(k, R(k).r8 & 0xff, 0, "r8b");
  }
  // 0x29b9ef0 adds a subscription record to the processor; the port's processor must equal the recorded one
  // outside the records, which are then taken from the recording.
  void Subscribe(FallProc& q, uint32_t keyRva, uint32_t flags) override {
    auto k = take("fn_29b9ef0");
    if (!k) return;
    arg(k, R(k).rcx, procAddr, "rcx");
    arg(k, st::load<uint32_t>(k->pre_dump("desc"), 0x28), flags, "desc flags");
    (void)keyRva;
    (void)q;
  }
  void TmF828() override {
    if (auto k = take("fn_1133f70")) arg(k, R(k).rcx, x.ptr(0xb8), "rcx");
  }
  bool TmF810() override {
    auto k = take("fn_1133b70");
    if (!k) return false;
    arg(k, R(k).rcx, x.ptr(0xb8), "rcx");
    return O(k).rax & 0xff;
  }
  void WeaponC8() override {
    if (auto k = take("HeroWeaponManager_vf25")) arg(k, R(k).rcx, x.ptr(0xd0), "rcx");
  }
  void WeaponD8() override {
    if (auto k = take("fn_115a8f0")) arg(k, R(k).rcx, x.ptr(0xd0), "rcx");
  }
  void AnimIflag(const FallAnimInstance* e, uint32_t hash) override {
    auto k = take("anim_iflag");
    if (!k) return;
    arg(k, R(k).rcx, addr(e), "rcx");
    arg(k, R(k).rdx & 0xffffffff, hash, "hash");
    arg(k, R(k).r8 & 0xff, 1, "r8b");
  }
  uint64_t HeroPointerCache() override {
    auto k = take("GetHeroPointerCache");
    if (!k) return 0;
    arg(k, R(k).rcx, p.actor, "rcx");
    return O(k).rax;
  }
  void MacroSet(uint32_t bits) override {
    auto k = take("macro_set");
    if (k) arg(k, R(k).rdx & 0xffffffff, bits, "edx");
  }
  void AnimSetVarI(uint32_t hash, uint32_t v) override {
    auto k = take("anim_setvari");
    if (!k) return;
    arg(k, R(k).rdx & 0xffffffff, hash, "hash");
    arg(k, R(k).r8 & 0xffffffff, v, "value");
    graphEffect(k);
  }
  void AnimSetBool(uint32_t hash, bool v) override {
    auto k = take("fn_28ceaf0");
    if (!k) return;
    arg(k, R(k).rdx & 0xffffffff, hash, "hash");
    arg(k, R(k).r8 & 0xff, v, "value");
    graphEffect(k);
  }
  uint32_t AnimVarTable(int8_t i) override {
    if (i < 0) {
      std::fprintf(stderr, "anim variable table index %d below the dump at frame %llu\n", i, (unsigned long long)c.frame);
      std::abort();
    }
    return st::load<uint32_t>(x.top->pre_dump("vtbl"), 4 * i);
  }
  uint32_t* GraphFlags() override { return x.graph ? &g74 : nullptr; }
  uint32_t* Cache2d8() override { return x.hasC2d8 ? &c2d8 : nullptr; }
  void CfgBegin(const FallAnimInstance* e) override {
    auto k = take("fd_cfgctx");
    if (!k) return;
    arg(k, R(k).rdx, x.actorAddr, "rdx");
    arg(k, R(k).r8, e ? addr(e) : 0, "r8");
    arg(k, R(k).xmm_u(3), 0, "xmm3");
  }
  float CfgFloat(uint32_t hash) override {
    auto k = take("fd_cfgf");
    if (!k) return 0;
    arg(k, R(k).rdx & 0xffffffff, hash, "hash");
    return O(k).xmm_f(0);
  }
  const float* CfgEvent(uint32_t hash) override {
    auto k = take("fd_cfgreswing");
    if (!k) return nullptr;
    arg(k, R(k).rdx & 0xffffffff, hash, "hash");
    if (!O(k).rax) return nullptr;
    return (const float*)k->post_dump("r").data();
  }
  float CfgActor(uint32_t hash) override {
    auto k = take("fn_3256ed0");
    if (!k) return 0;
    arg(k, R(k).rcx, x.actorAddr, "rcx");
    arg(k, R(k).rdx & 0xffffffff, hash, "hash");
    arg(k, R(k).r8 & 0xff, 0, "r8b");
    return O(k).xmm_f(0);
  }
  uint64_t StartWebLineCfg() override {
    auto k = take("fn_20ed710");
    return k ? st::load<uint64_t>(k->pre_dump("ev"), 0x164) : 0;
  }
  bool JumpPeakFlag() override {
    auto k = take("fn_39a2bd0");
    return k && k->pre_dump("ev")[0x138];
  }
  float StartLeansTime() override {
    auto k = take("fn_20ed2f0");
    return k ? st::load<float>(k->pre_dump("ev"), 0x138) : 0;
  }
  void JumpVf37() override {
    if (auto k = take("fn_12de090")) arg(k, R(k).rcx, procAddr, "rcx");
  }
  void JumpVf42(FallProc& q) override {
    auto k = take("fn_12de550");
    if (!k) return;
    arg(k, R(k).rcx, procAddr, "rcx");
    q.f468 = st::load<uint32_t>(k->post_dump("proc"), 0x468);
  }
  void ResetPredictor(FallProc& q) override {
    auto k = take("fn_1456130");
    if (!k) return;
    arg(k, R(k).rcx, procAddr + 0x108, "rcx");
    arg(k, R(k).rdx & 0xff, 1, "dl");
    auto pp = k->post_dump("proc");
    std::memcpy((uint8_t*)&q + 0x108, pp.data() + 0x108, 0x3b8 - 0x108);
  }
  uint64_t TraversalConfig() override {
    auto k = take("GetHeroTraversalConfig");
    if (!k) return 0;
    arg(k, R(k).rcx, x.ptr(0x80), "rcx");
    cfgNode = k;
    return O(k).rax + 0x1e28;
  }
  uint64_t ConfigHandle(uint64_t cfg) override {
    if (!cfgNode) return 0;
    arg(cfgNode, cfg, O(cfgNode).rax + 0x1e28, "config block");
    return st::load<uint64_t>(cfgNode->post_dump("c1e28"), 8);
  }
  uint64_t ConfigLookup(uint64_t h) override {
    auto k = take("fn_3093c20");
    if (!k) return 0;
    arg(k, R(k).rdx, h, "rdx");
    return O(k).rax;
  }
  uint64_t CacheA8() override { return x.ptr(0xa8); }
  void MacroClear() override {
    auto k = take("macro_clear");
    if (!k) return;
    arg(k, R(k).rcx, x.ptr(0xa8), "rcx");
    arg(k, R(k).rdx & 0xffffffff, 0x20, "edx");
  }
  bool IsA(uint64_t cls, uint32_t base) override {
    auto k = take("fn_29ba530");
    if (!k) return false;
    arg(k, R(k).rcx, cls, "rcx");
    arg(k, R(k).rdx, img + base, "rdx");
    return O(k).rax & 0xff;
  }
  const FallAnimInstance* AnimFindLayer(uint32_t hash) override {
    auto k = take("fn_28cc1a0");
    if (!k) return nullptr;
    arg(k, R(k).rdx & 0xffffffff, hash, "hash");
    if (!O(k).rax) return nullptr;
    std::vector<uint8_t> b(sizeof(FallAnimInstance));
    auto e = k->post_dump("e");
    std::memcpy(b.data(), e.data(), e.size());
    insts.push_back(std::move(b));
    auto* r = (const FallAnimInstance*)insts.back().data();
    instAddr[r] = O(k).rax;
    return r;
  }
  void AnimRemove(uint32_t hash) override {
    auto k = take("fn_28cae60");
    if (!k) return;
    arg(k, R(k).rdx & 0xffffffff, hash, "hash");
    graphEffect(k);
  }
  void graphEffect(const st::Node* k) {
    if (!x.graph) return;
    chk.eq_u32(g74, st::load<uint32_t>(k->pre_dump("g74")), (k->name() + " graph +0x74").c_str(), k->frame);
    g74 = st::load<uint32_t>(k->post_dump("g74"));
  }
  void SoundDeinit(uint64_t comp, uint32_t hash) override {
    auto k = take("fn_2d38590");
    if (!k) return;
    arg(k, R(k).rcx, comp, "rcx");
    arg(k, R(k).rdx & 0xffffffff, hash, "hash");
  }
  void Component29ba570(uint64_t comp) override {
    auto k = take("fn_29ba570");
    if (!k) return;
    arg(k, R(k).rcx, comp, "rcx");
    arg(k, R(k).rdx & 0xff, 0, "dl");
  }
  uint64_t Cache2e8() override { return x.ptr(0x2e8); }
  uint64_t Cache108() override { return x.ptr(0x108); }
  void Camera105c6b0(uint64_t cam, uint32_t h) override {
    auto k = take("fn_105c6b0");
    if (!k) return;
    arg(k, R(k).rcx, cam, "rcx");
    arg(k, R(k).rdx & 0xffffffff, h, "edx");
    argf(k, R(k).xmm_f(2), 0.4f, "xmm2");
    arg(k, R(k).r9 & 0xffffffff, 3, "r9d");
  }
  uint64_t Cache168() override { return x.ptr(0x168); }
  void DodgeEnd() override {
    if (auto k = take("fd_1089220")) arg(k, R(k).rcx, x.ptr(0x168), "rcx");
  }
};

Ctx context(const st::Node& top) {
  Ctx x;
  x.top = &top;
  const std::string& n = top.name();
  bool a = n == "HeroStateJump_UpdateA", en = n == "HeroStateFall_OnEnter", ex = n == "HeroStateFall_OnExit";
  if (a || en || n == "HeroStateFall_UpdateB") {
    auto xf = top.pre_dump("xform");
    x.xf = st::load<Mat4>(xf);
    x.scale = st::load<float>(xf, 0x70);
    x.scaleZ = st::load<float>(xf, 0x78);
  }
  x.mover.resize(sizeof(FallMover));
  if (a || en || ex) {
    auto ac = top.pre_dump("actor");
    x.actor.assign(ac.begin(), ac.end());
    x.actorAddr = top.dump_addr(0, "actor");
    x.clk = st::load<FrameClock>(top.pre_dump("clock"));
    auto mv = top.pre_dump("mover");
    std::memcpy(x.mover.data(), mv.data(), mv.size());
    x.moverAddr = top.dump_addr(0, "mover");
    if (!ex) {
      auto g = top.pre_dump("g5df8");
      x.g.leanVel = st::load<float>(g, 0);
      x.g.noLean = g[4];
      x.g.headAim = g[5];
    }
    x.g.groundEps = st::load<float>(top.pre_dump("g3a5ec"));
  } else if (n == "HeroStateFall_UpdateB") {
    x.moverAddr = st::load<uint64_t>(top.pre_dump("moverp"));
  } else {
    for (const st::Node* k : top.kids)
      if (k->name() == "GetHeroPointerCache") {
        auto mv = k->post_dump("mover");
        std::memcpy(x.mover.data(), mv.data(), mv.size());
        break;
      }
  }
  if (a) {
    x.trkp = st::load<uint64_t>(top.pre_dump("trkp"));
    x.c320 = st::load<uint64_t>(top.pre_dump("c320"));
    auto s = top.pre_dump("g5f80");
    for (int i = 0; i < 4; i++) x.g.soundId[i] = st::load<uint32_t>(s, i * 8);
  }
  if (en || ex) {
    auto c = top.pre_dump("cache");
    x.cache.assign(c.begin(), c.end());
    x.trkp = x.ptr(0x250);
    x.c320 = x.ptr(0x320);
    if (auto g = top.dump(0, "g74")) {
      x.graph = true;
      x.g74 = st::load<uint32_t>(*g);
    }
  }
  if (en) {
    if (auto c = top.dump(0, "c2d8")) {
      x.hasC2d8 = true;
      x.c2d8 = st::load<uint32_t>(*c);
    }
  }
  if (ex) x.g.soundId[0] = st::load<uint32_t>(top.pre_dump("g5f80"));
  return x;
}

struct Suite {
  const char* hook;
  std::function<void(FallProc&, FallGlobals&, RecordedEnv&, const st::Node&)> run;
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  const std::vector<Suite> suites = {
      {"HeroStateJump_UpdateA", [](FallProc& p, FallGlobals& g, RecordedEnv& e, const st::Node& c) {
         FallUpdateA(p, c.pre_regs().xmm_f(1), g, e);
       }},
      {"HeroStateFall_UpdateB", [](FallProc& p, FallGlobals&, RecordedEnv& e, const st::Node&) { FallUpdateB(p, e); }},
      {"HeroStateFall_vf29", [](FallProc& p, FallGlobals&, RecordedEnv& e, const st::Node& c) {
         FallVf29(p, c.pre_regs().xmm_f(1), e);
       }},
      {"HeroStateJump_vf31", [](FallProc& p, FallGlobals& g, RecordedEnv& e, const st::Node& c) {
         JumpVf31(p, c.pre_regs().xmm_f(1), g, e);
       }},
      {"HeroStateJump_vf33", [](FallProc& p, FallGlobals& g, RecordedEnv& e, const st::Node&) { JumpVf33(p, g, e); }},
      {"HeroStateJump_vf34", [](FallProc& p, FallGlobals&, RecordedEnv& e, const st::Node&) { JumpVf34(p, e); }},
      {"HeroStateJump_vf35", [](FallProc& p, FallGlobals&, RecordedEnv& e, const st::Node&) {
         JumpVf35(p, e.TimeInPhase(), e.Lines(), e);
       }},
      {"HeroStateJumpBase_vf21", [](FallProc& p, FallGlobals& g, RecordedEnv& e, const st::Node& c) {
         JumpBaseVf21(p, c.pre_regs().xmm_f(1), c.pre_regs().r8 & 0xff, g, e);
       }},
      {"HeroStateJump_vf47", [](FallProc& p, FallGlobals&, RecordedEnv& e, const st::Node&) { JumpVf47(p, e); }},
      {"FallProc_AnimSelect", [](FallProc& p, FallGlobals&, RecordedEnv& e, const st::Node& c) {
         FallAnimSelect(p, c.pre_regs().rdx & 0xff, (int32_t)c.pre_regs().r8, e);
       }},
      {"HeroStateJump_vf10", [](FallProc& p, FallGlobals&, RecordedEnv& e, const st::Node&) { FallActivate(p, e); }},
      {"HeroStateFall_OnEnter", [](FallProc& p, FallGlobals& g, RecordedEnv& e, const st::Node& c) {
         FallOnEnter(p, st::load<FallEnterData>(c.pre_dump("data")), g, e);
       }},
      {"HeroStateFall_OnExit", [](FallProc& p, FallGlobals& g, RecordedEnv& e, const st::Node& c) {
         auto nd = c.dump(0, "ndata");
         FallOnExit(p, c.pre_regs().rdx, nd ? nd->data() : nullptr, g, e);
       }},
  };
  std::set<std::string> keep = kEngine;
  keep.insert(kPortedHooks.begin(), kPortedHooks.end());
  std::map<std::string, st::SessionChecks> all;
  for (auto& s : suites) all.emplace(s.hook, st::SessionChecks{std::string("state_fall_proc ") + s.hook});
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    st::Tree tree(rec, keep);
    // Batch call enclosing each processor virtual call.
    std::map<const st::Node*, const st::Node*> batch;
    std::function<void(const st::Node*, const st::Node*)> mark = [&](const st::Node* top, const st::Node* n) {
      for (const st::Node* k : n->kids)
        if (kPortedHooks.count(k->name())) {
          batch[k] = top;
          mark(top, k);
        }
    };
    // Batches of the other Jump-derived processors (Jump, SwingJump, JumpOverLedge, AirTrick2, ...): only their
    // calls of the virtuals every such class shares (kShared) are checked.
    std::set<const st::Node*> other;
    for (const char* b : {"HeroStateJump_UpdateA", "HeroStateFall_UpdateB", "HeroStateJump_vf10", "HeroStateFall_OnEnter",
                          "HeroStateFall_OnExit"})
      for (const st::Node* c : tree.calls(b)) {
        if (st::load<uint64_t>(c->pre_dump("proc")) != rec.image_base + kFallVtable) {
          if (std::string(b) != "HeroStateJump_UpdateA") continue;
          other.insert(c);
        }
        batch[c] = c;
        mark(c, c);
      }
    for (auto& s : suites) {
      ts::Checker chk{std::string("state_fall_proc ") + s.hook};
      for (const st::Node* c : tree.calls(s.hook)) {
        auto it = batch.find(c);
        if (it == batch.end()) continue;
        if (other.count(it->second) && !kShared.count(s.hook)) continue;
        const st::Node& top = *it->second;
        Ctx x = context(top);
        FallProc p = st::load<FallProc>(c->pre_dump("proc"));
        std::vector<uint8_t> mv = x.mover;
        FallMover& m = *(FallMover*)mv.data();
        FallGlobals g = x.g;
        RecordedEnv env(x, *c, chk, p, m, rec.image_base);
        s.run(p, g, env, *c);
        if (env.desync) continue;
        if (env.cur != env.kids.size()) {
          chk.eq_u32(1, 0, ("recording has further calls from " + env.kids[env.cur]->name()).c_str(), c->frame);
          continue;
        }
        chk.eq_bytes({(const uint8_t*)&p, sizeof p}, c->post_dump("proc"), "processor post-state", c->frame);
        if (c != &top) continue;
        const std::string& n = top.name();
        if (n != "HeroStateFall_UpdateB") chk.eq_bytes(mv, top.post_dump("mover"), "mover post-state", c->frame);
        if (n == "HeroStateJump_UpdateA")
          chk.eq_u32(U(g.leanVel), st::load<uint32_t>(top.post_dump("g5df8"), 0), "global 0xb245df8", c->frame);
        if (x.graph) chk.eq_u32(env.g74, st::load<uint32_t>(top.post_dump("g74")), "graph +0x74", c->frame);
        if (x.hasC2d8) chk.eq_u32(env.c2d8, st::load<uint32_t>(top.post_dump("c2d8")), "[cache+0x2d8]+0x240", c->frame);
      }
      all.at(s.hook).add(chk, st::session_name(dir));
    }
  }
  int r = 0;
  for (auto& s : suites) r |= all.at(s.hook).report();
  return r;
}
