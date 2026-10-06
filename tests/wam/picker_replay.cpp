// Replay of the WAM attack picker port (port/wam/picker.cpp, moves.cpp; msm2/wam_picker.h) on recorded sessions
// (sessions file; spec data/scratch/claude-wam-picker/take/wampick1.spec): every update 0xfcb280, query 0xfc7740 and move
// start 0xfca200 runs on the recorded picker before it; every engine call the port makes is answered from the recorded
// call of that function inside the same parent call (in record order, its arguments checked); graph runs go through the
// port's graph runtime (msm2/wam_graph.h) with Peter's snapshot. Checked: the picker after, the query result and its
// return, the moves built (0xfbdc20's post dumps), the hunter's aim (0xf3d860), the pool's handles, and that every
// recorded engine call was asked for. The move pool runs on from the session's first allocation; its handles, holders,
// cursor, random words and variety cooldowns are taken from each recorded allocation (0xfda130's dumps) after checking
// the handles and the cursor.
// Usage: wam_picker_replay <recordings> <sessions file> <graph .twam>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "../common/recording.h"
#include "msm2/wam_picker.h"

using namespace msm2;
using namespace msm2::wam;
using msm2::state::WamPicker;

namespace {

template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

constexpr uint64_t kPeterGraph = 0x8e4a3f4bea4223ddull;
constexpr uint64_t kSystemVa = 0x1499c9ba0ull;  // WAMGraphSystem in the game (image base 0x140000000 in the recording's
                                                 // addresses is replaced by the session's image base below)

std::span<const uint8_t> Opt(const ts::Call& c, int phase, const char* label) {
  const ts::CallRecord* cr = phase == 0 ? c.pre : c.post;
  if (!cr) return {};
  for (const ts::DumpDef& d : c.hook->dumps)
    if (d.phase == phase && d.label == label)
      for (const ts::Dump& x : cr->dumps)
        if (x.id == d.id) return x.ok ? x.data : std::span<const uint8_t>{};
  return {};
}

std::vector<uint8_t> ReadFile(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) throw std::runtime_error("cannot read " + p);
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

uint32_t ActorHandle(std::span<const uint8_t> actor) {
  return (ts::at<uint16_t>(actor, 8) & 0x7ffu) << 20 | (ts::at<uint32_t>(actor, 0xc) & 0xfffffu);
}

std::string Hex(uint64_t v) {
  char b[24];
  std::snprintf(b, sizeof b, "%llx", (unsigned long long)v);
  return b;
}

struct Mismatch : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// The child calls of one parent call, by hook, in record order.
struct Children {
  std::map<std::string, std::vector<const ts::Call*>> q;
  std::map<std::string, size_t> pos;
  const ts::Call* peek(const std::string& h) {
    auto& v = q[h];
    return pos[h] < v.size() ? v[pos[h]] : nullptr;
  }
  const ts::Call* next(const std::string& h) {
    const ts::Call* c = peek(h);
    if (!c) throw Mismatch("the port asked " + h + " beyond the recorded calls");
    ++pos[h];
    // Calls recorded inside an engine call are the engine's own (0xfc9460 runs 0xfc9d90, for one): skipped.
    if (c->post)
      for (auto& [name, v] : q)
        while (pos[name] < v.size() && v[pos[name]]->pre > c->pre && v[pos[name]]->pre < c->post) ++pos[name];
    return c;
  }
  // Engine calls recorded and not asked (the picker's own functions' hooks are checks, not answers).
  std::vector<std::string> leftovers() {
    static const std::set<std::string> own = {"wp_alloc", "wp_mkmove", "wp_variety", "wp_eval", "wp_cands", "wp_follow",
                                              "wp_valid", "wp_result", "wp_next", "wp_pick", "wp_tbec00", "wp_fab200",
                                              "wp_aim", "wp_runk", "wp_runn", "wp_runt"};
    std::vector<std::string> r;
    for (auto& [h, v] : q)
      if (!own.count(h) && pos[h] < v.size()) r.push_back(h + " x" + std::to_string(v.size() - pos[h]));
    return r;
  }
};

// The graph's world inside the port's runs: the context's hero and target actors (as recorded pointers) and the pool.
struct GraphWorld final : World {
  WamSystem* sys = nullptr;
  std::map<uint64_t, uint32_t> handles;  // actor pointer -> handle
  uint64_t ActorOf(uint32_t h) override {
    for (auto& [a, x] : handles)
      if (x == h && h) return a;
    return 0;
  }
  uint32_t HandleOf(uint64_t a) override {
    auto it = handles.find(a);
    if (it == handles.end()) throw Mismatch("graph: the handle of an unrecorded actor");
    return it->second;
  }
  bool ActorPosition(uint64_t, float[3]) override { throw Mismatch("graph: actor positions are not recorded"); }
  const uint8_t* Move(uint32_t h) override { return reinterpret_cast<const uint8_t*>(MoveOf(*sys, h)); }
  std::function<bool(uint64_t, float)> near;  // the engine answers 0xfb5510 from the query being replayed
  bool TargetNearGround(uint64_t a, float x) override { return near(a, x); }
  std::function<int32_t()> kind;
  int32_t CharacterKind() override { return kind(); }
  bool HasItem(int64_t) override { throw std::runtime_error("replay: the inventory (0xfd8050) is not recorded"); }
  bool DriverExists(uint64_t, uint32_t) override { throw std::runtime_error("replay: the anim drivers (0x3258070) are not recorded"); }
};

struct ReplayEngine final : WamPickerEngine {
  WamSystem sys;
  Children* ch = nullptr;
  const ts::Recording* rec = nullptr;
  uint64_t base = 0;
  uint64_t picker = 0;  // the recorded picker's address
  std::vector<uint8_t> buttons, actor, matrix, c148, user, hunterBuf, comp;
  std::map<uint64_t, uint32_t>* handles = nullptr;
  Instance* inst = nullptr;
  uint64_t heroActor = 0;
  std::vector<uint8_t> cfg;  // the melee config image for the context (+0x18)
  std::vector<uint8_t> ae905;
  std::vector<uint32_t> pendingRandom;
  hunter::HunterEngine* hunterEngine = nullptr;

  const ts::Call& Next(const char* h) { return *ch->next(h); }
  void Expect(bool ok, const std::string& what) {
    if (!ok) throw Mismatch(what);
  }
  // A 0x29bd7b0 call on the picker's handle at +off.
  uint64_t Resolve(uint32_t off) {
    const ts::Call& c = Next("wp_comp");
    Expect(c.pre_regs().rcx == picker + off, "0x29bd7b0 of picker +" + std::to_string(c.pre_regs().rcx - picker) +
                                                 ", the port +" + std::to_string(off));
    return c.post_regs().rax;
  }

  WamSystem& System() override { return sys; }
  input::ButtonCache& Buttons() override { return *reinterpret_cast<input::ButtonCache*>(buttons.data()); }
  float StickAmount() override { return Next("wp_stickamt").post_regs().xmm_f(0); }
  Vec3 StickDirection() override { return ts::at<Vec3>(Opt(Next("wp_stickdir"), 1, "v"), 0); }
  void StickAdjust(Vec3* d, float* a) override {
    const ts::Call& c = Next("wp_stickadj");
    Expect(std::memcmp(d, Opt(c, 0, "v").data(), 12) == 0 && std::memcmp(a, Opt(c, 0, "a").data(), 4) == 0,
           "0xf31670 arguments");
    std::memcpy(d, Opt(c, 1, "v").data(), 12);
    std::memcpy(a, Opt(c, 1, "a").data(), 4);
  }
  float InputWindow() override {
    const ts::Call& c = Next("wp_inwin");
    Expect(uint32_t(c.pre_regs().rdx) == 0 && c.pre_regs().xmm_f(2) == -1.0f, "0x1137d30 arguments");
    return c.post_regs().xmm_f(0);
  }
  float AnimTime() override { return Next("wp_animt").post_regs().xmm_f(0); }
  uint32_t InputAction(uint32_t input) override {
    const ts::Call& c = Next("wp_inmap");
    Expect(uint32_t(c.pre_regs().rdx) == input, "0x381260 input");
    return uint32_t(c.post_regs().rax);
  }
  bool AbilityLocked(uint32_t lock) override {
    const ts::Call& c = Next("wp_lockq");
    Expect(uint32_t(c.pre_regs().rdx) == lock, "HeroAbilityLock vf14 argument");
    return uint8_t(c.post_regs().rax) != 0;
  }
  const uint8_t* HeroMatrix() override { return Get<uint64_t>(actor.data(), 0) ? matrix.data() : nullptr; }
  uint32_t HeroHandle() override { return ActorHandle(actor); }
  Vec3 HeroPosition() override { return ts::at<Vec3>(Opt(Next("wp_pos"), 1, "v"), 0); }
  uint8_t TraversalMode() override {
    Expect(c148.size() > 0x48, "[cache+0x148] not recorded");
    return c148[0x48];
  }
  const Vec3* HeroMotion() override {
    const ts::Call& c = Next("wp_c240");
    if (!c.post_regs().rax) return nullptr;
    static Vec3 v;
    v = ts::at<Vec3>(Opt(c, 1, "v"), 0);
    return &v;
  }
  // Actor_FindComponent through either entry (0x29bd860 / 0x29bea20), whichever was recorded next.
  const ts::Call& Find(uint64_t cls) {
    const ts::Call* a = ch->peek("wp_findc");
    const ts::Call* b = ch->peek("wp_findc2");
    const ts::Call& c = (a && (!b || a->pre < b->pre)) ? *ch->next("wp_findc") : *ch->next("wp_findc2");
    Expect(c.pre_regs().rdx == base + cls, "Actor_FindComponent class: recorded 0x" + Hex(c.pre_regs().rdx - base) +
                                               ", the port 0x" + Hex(cls));
    return c;
  }
  bool HeroZipLaunching() override { return Find(0xb255bb0).post_regs().rax != 0; }
  uint32_t HeroCacheHandle() override {
    const ts::Call& c = Find(0xb1f26d0);
    Expect(c.post_regs().rax != 0, "HeroPointerCache not found");
    return ts::at<uint32_t>(Opt(c, 1, "a"), 0x1c);
  }
  const uint8_t* HeroComponentAe905c0() override {
    const ts::Call& c = Find(0xae905c0);
    if (!c.post_regs().rax) return nullptr;
    const auto b = Opt(c, 1, "b");
    ae905.assign(0x1180, 0);
    std::memcpy(ae905.data() + 0x1060, b.data(), 0x120);
    return ae905.data();
  }
  double ActorClock() override {
    double d;
    std::memcpy(&d, Next("wp_clock").post_regs().xmm[0], 8);
    return d;
  }
  float ComboResetTime() override { return ts::at<float>(Opt(Next("wp_cfg"), 1, "v"), 0x10); }
  uint32_t Random() override {
    if (pendingRandom.empty()) throw Mismatch("Xorshift128: no recorded words");
    const uint32_t r = pendingRandom.front();
    pendingRandom.erase(pendingRandom.begin());
    return r;
  }
  uint8_t* LockComponent() override {
    if (!Resolve(0x5c)) return nullptr;
    throw Mismatch("the lock-on component (picker +0x5c) is not recorded");
  }
  void LockComponentUpdate(uint8_t*) override { throw Mismatch("0xfab2f0 is not recorded"); }
  hunter::Hunter* SwingHunter() override {
    Expect(Resolve(0x54) != 0, "no swing hunter");
    // The next hunter use: the aim (its pre bytes) or HasResult (its answer).
    const ts::Call* a = ch->peek("wp_aim");
    const ts::Call* h = ch->peek("wp_hasres");
    hunterBuf.assign(sizeof(hunter::Hunter), 0);
    if (a && (!h || a->pre < h->pre)) {
      std::memcpy(hunterBuf.data(), Opt(*a, 0, "h").data(), sizeof(hunter::Hunter));
    } else {
      const ts::Call& c = Next("wp_hasres");
      Expect(uint32_t(c.pre_regs().rdx) == 0, "0xf3d9b0 argument");
      Put<uint64_t>(hunterBuf.data(), 0x48, 1);
      Put<uint64_t>(hunterBuf.data(), 0x50, uint8_t(c.post_regs().rax) ? 1 : 0);
    }
    return reinterpret_cast<hunter::Hunter*>(hunterBuf.data());
  }
  hunter::HunterEngine& HunterEngine() override { return *hunterEngine; }
  bool SwingAttachPoint(const Vec3&) override { return uint8_t(Next("wp_sph").post_regs().rax) != 0; }
  void TargetPickerUpdate() override { Next("wp_tupd"); }
  void TargetPickerPost() override { Next("wp_tupd2"); }
  // The target picker's bytes where 0xfbec00 was recorded; else a scratch copy that must stay untouched (checked after
  // the call).
  uint8_t* TargetPickerComponent() override {
    Expect(Resolve(0x50) != 0, "no target picker");
    if (const ts::Call* c = ch->peek("wp_tbec00")) {
      comp.assign(Opt(*c, 0, "comp").begin(), Opt(*c, 0, "comp").end());
      return comp.data();
    }
    comp.assign(0xdd0, 0);
    return comp.data();
  }
  uint32_t GraphInstanceHandle(const Instance&) override {
    const ts::Call* m = ch->peek("wp_mkmove");
    if (!m) throw Mismatch("a move built where none was recorded");
    return ts::at<uint32_t>(Opt(*m, 1, "move"), 0xc);
  }
  uint32_t* TargetPick(WamPicker* p, uint32_t* out, const uint8_t* dir, uint32_t* o4, uint8_t* o5, uint8_t* o6,
                       uint64_t* o7, uint64_t a8) override {
    const ts::Call& c = Next("wp_tpick");
    const auto& r = c.pre_regs();
    (void)p;
    Expect(std::memcmp(dir, Opt(c, 0, "dir").data(), 0x14) == 0, "0xfc8320 direction block");
    Expect((r.r9 != 0) == (o4 != nullptr), "0xfc8320 arg 4");
    const auto stk = Opt(c, 0, "stk");
    Expect((ts::at<uint64_t>(stk, 0x28) != 0) == (o5 != nullptr) && (ts::at<uint64_t>(stk, 0x38) != 0) == (o7 != nullptr) &&
               ts::at<uint64_t>(stk, 0x40) == a8,
           "0xfc8320 args 5 / 7 / 8");
    *out = ts::at<uint32_t>(Opt(c, 1, "o2"), 0);
    if (o4) *o4 = ts::at<uint32_t>(Opt(c, 1, "o4"), 0);
    if (o5) *o5 = Opt(c, 1, "o5")[0];
    std::memcpy(o6, Opt(c, 1, "o6").data(), 0x50);
    if (o7) *o7 = ts::at<uint64_t>(Opt(c, 1, "o7"), 0);
    return out;
  }
  void TargetContext(WamPicker*, uint8_t* tctx, const uint8_t* block) override {
    const ts::Call& c = Next("wp_ctxt");
    Expect(std::memcmp(block, Opt(c, 0, "src").data(), 0x40) == 0 && block[0x48] == Opt(c, 0, "src")[0x48], "0xfc97e0 block");
    std::memcpy(tctx, Opt(c, 1, "out").data(), 0x80);
    if (const uint64_t a = Get<uint64_t>(tctx, 8)) (*handles)[a] = Get<uint32_t>(tctx, 0);
  }
  void TargetList1(uint8_t* l, uint32_t) override { std::memcpy(l, Opt(Next("wp_tlist1"), 1, "out").data(), 0xc); }
  void TargetList2(uint8_t* l, uint32_t) override { std::memcpy(l, Opt(Next("wp_tlist2"), 1, "out").data(), 0xc); }
  void TargetList3(uint8_t* l, uint32_t) override { std::memcpy(l, Opt(Next("wp_tlist3"), 1, "out").data(), 0xc); }
  uint64_t TargetGraph(const uint8_t*) override { return ts::at<uint64_t>(Opt(Next("wp_tgtgraph"), 1, "v"), 0); }
  bool HasTargetRecords() override { throw Mismatch("[cache+0x210] is not recorded"); }
  const float* TargetRecord190(uint32_t) override { throw Mismatch("0xfbe9c0 is not recorded"); }
  bool TargetReachable(uint32_t, uint64_t) override { return uint8_t(Next("wp_reach").post_regs().rax) != 0; }
  bool MoveTargetCallback(const WamMove&, uint8_t*) override { throw Mismatch("a move's target callback is not recorded"); }
  void UserContext(WamPicker*, uint8_t* ctx, const uint8_t* block) override {
    const ts::Call& c = Next("wp_ctxu");
    Expect(std::memcmp(block, Opt(c, 0, "src").data(), 0x40) == 0 && block[0x48] == Opt(c, 0, "src")[0x48], "0xfc9460 block");
    std::memcpy(ctx, Opt(c, 1, "out").data(), 0x70);
    Put<const uint8_t*>(ctx, 0x10, user.data());
    Put<const uint8_t*>(ctx, 0x18, cfg.data());
  }
  bool UserState(uint32_t mask) override {
    const ts::Call& c = Next("wp_ust");
    Expect(uint32_t(c.pre_regs().rdx) == mask, "0xfb94e0 mask");
    return uint8_t(c.post_regs().rax) != 0;
  }
  bool UserFba430() override { return uint8_t(Next("wp_u430").post_regs().rax) != 0; }
  bool UserFba480() override { return uint8_t(Next("wp_u480").post_regs().rax) != 0; }
  uint64_t UserGraph() override { return ts::at<uint64_t>(Opt(Next("wp_u9cb0"), 1, "v"), 0); }
  bool UserKillingBlow(uint32_t m, uint64_t) override {
    const ts::Call& c = Next("wp_ucc30");
    Expect(uint32_t(c.pre_regs().rdx) == m, "0xfbcc30 move");
    return uint8_t(c.post_regs().rax) != 0;
  }
  void ComboTagsAdd(const uint64_t* t) override {
    Expect(ts::at<uint64_t>(Opt(Next("wp_tags"), 0, "t"), 0) == *t, "0xfc30f0 tags");
  }
  void ComboTagsRemove(const uint64_t* t) override {
    Expect(ts::at<uint64_t>(Opt(Next("wp_untags"), 0, "t"), 0) == *t, "0xfc37c0 tags");
  }
  // The target's WAMTarget (Actor_FindComponent), its WAMComboTagTracker (+0x68 handle, 0x29bd7b0), then 0xfc30f0 on it.
  void TargetComboTagsAdd(uint64_t, const uint64_t* t) override {
    if (!Find(0xb2173d0).post_regs().rax) return;  // its WAMTarget
    if (!Next("wp_comp").post_regs().rax) return;
    Expect(ts::at<uint64_t>(Opt(Next("wp_tags"), 0, "t"), 0) == *t, "0xfc30f0 target tags");
  }
  // The target's WAMTarget (Actor_FindComponent), its WAMComboTagTracker (+0x68 handle, 0x29bd7b0), then 0xfc37c0 on it.
  void TargetComboTagsRemove(uint64_t, const uint64_t* t) override {
    if (!Find(0xb2173d0).post_regs().rax) return;  // its WAMTarget
    if (!Next("wp_comp").post_regs().rax) return;
    Expect(ts::at<uint64_t>(Opt(Next("wp_untags"), 0, "t"), 0) == *t, "0xfc37c0 target tags");
  }
  uint64_t GraphManager() override { return Resolve(0x58); }
  Instance* GraphInstance(uint64_t id) override {
    Resolve(0x58);
    const ts::Call& c = Next("wp_inst");
    Expect(c.pre_regs().rdx == id, "0xfcd320 graph id");
    if (!c.post_regs().rax) return nullptr;
    Expect(id == kPeterGraph, "a graph other than Peter's");
    return inst;
  }
  bool Comp60HasGraph(uint32_t) override {
    if (!Resolve(0x60)) return false;
    // vf 0x4b0 is not hooked: it answered true when 0x8b45b0 follows before the next 0xfb9cb0.
    const ts::Call* g = ch->peek("wp_smgraph");
    const ts::Call* u = ch->peek("wp_u9cb0");
    return g && (!u || g->pre < u->pre);
  }
  uint64_t Comp60Graph() override { return ts::at<uint64_t>(Opt(Next("wp_smgraph"), 1, "v"), 0); }
  const uint8_t* WamTargetOf(uint64_t) override { throw Mismatch("WAMTarget components are not recorded"); }
  const uint8_t* MoverOf(uint64_t) override { throw Mismatch("MoverStandard components are not recorded"); }
  const uint8_t* MatrixOf(uint64_t) override { throw Mismatch("actor matrices are not recorded"); }
  bool DriverCheck(uint64_t, uint32_t h) override {
    const ts::Call& c = Next("wp_drv");
    Expect(uint32_t(c.pre_regs().rdx) == h, "0x3258070 hash");
    return uint8_t(c.post_regs().rax) != 0;
  }
  bool Setting6c2978() override { return uint8_t(Next("wp_set").post_regs().rax) != 0; }
  int32_t Web1069210() override { return int32_t(Next("wp_web1").post_regs().rax); }
  bool Web10699a0() override { return uint8_t(Next("wp_web3").post_regs().rax) != 0; }
  bool HasWeb78() override { throw Mismatch("[cache+0x78] is not recorded"); }
  bool Web10ede10(uint32_t) override { throw Mismatch("[cache+0x180] is not recorded"); }
  bool HasEf70() override { throw Mismatch("[cache+0x70] is not recorded"); }
  bool Ef6830() override { return uint8_t(Next("wp_ef6830").post_regs().rax) != 0; }
  bool Ef6860() override { return uint8_t(Next("wp_ef6860").post_regs().rax) != 0; }
  // 0xfc5e30 finds the hero's anim component (0xba9e3a0) first; 0xfc5a00 takes [cache+0x50].
  void AnimComponent(const char* use) {
    const ts::Call* a = ch->peek("wp_findc");
    const ts::Call* b = ch->peek("wp_findc2");
    const ts::Call* f = (a && (!b || a->pre < b->pre)) ? a : b;
    const ts::Call* u = ch->peek(use);
    if (f && u && f->pre < u->pre && f->pre_regs().rdx == base + 0xba9e3a0) Find(0xba9e3a0);
  }
  uint32_t CurrentAnim() override {
    AnimComponent("wp_hget");
    return ts::at<uint32_t>(Opt(Next("wp_hget"), 1, "v"), 0);
  }
  uint32_t AcquireAnim(uint32_t a) override {
    AnimComponent("wp_hanim");
    const ts::Call& c = Next("wp_hanim");
    Expect(uint32_t(c.pre_regs().r8) == a, "0x28ce180 anim");
    return ts::at<uint32_t>(Opt(c, 1, "v"), 0);
  }
  void ReleaseAnim(uint32_t h) override { Expect(uint32_t(Next("wp_hrel").pre_regs().rdx) == h, "0x28cc150 handle"); }
  uint64_t AnimAsset(uint32_t h) override {
    const ts::Call& c = Next("wp_asset");
    Expect(uint32_t(c.pre_regs().rdx) == h, "0x28b6720 handle");
    return c.post_regs().rax;
  }
  float AnimLength(uint64_t asset) override {
    for (const ts::Call* c : ch->q["wp_asset"])
      if (c->post_regs().rax == asset) return ts::at<float>(Opt(*c, 1, "len"), 0);
    throw Mismatch("the anim asset's +0x400 is not recorded");
  }
  void AnimConfigBegin(uint64_t asset) override { Expect(Next("wp_ecbeg").pre_regs().r8 == asset, "EntityConfig_Begin asset"); }
  float AnimConfigFloat(uint32_t h) override {
    const ts::Call& c = Next("wp_ecf");
    Expect(uint32_t(c.pre_regs().rdx) == h, "EntityConfig_Float hash");
    return c.post_regs().xmm_f(0);
  }
  float AnimConfigRange(uint64_t asset, uint32_t h) override {
    const ts::Call& c = Next("wp_ecr");
    Expect(c.pre_regs().rdx == asset && uint32_t(c.pre_regs().r8) == h, "EntityConfig_Range arguments");
    return c.post_regs().xmm_f(0);
  }
  void AnimRequest(const uint8_t* req) override {
    // Sections' +5..+7: the original's stack leftovers (0xfc5430 leaves them).
    const auto r = Opt(Next("wp_animreq"), 0, "req");
    std::vector<uint8_t> want(r.begin(), r.begin() + 0x108);
    for (int k = 0; k < 8; ++k) std::memcpy(want.data() + 8 + 0x20 * k + 5, req + 8 + 0x20 * k + 5, 3);
    Expect(std::memcmp(req, want.data(), 0x108) == 0, "0x3b5da0 request");
  }
  float AnimParam(uint64_t, uint32_t hash) override {
    const ts::Call& c = Next("wp_aparam");
    Expect(uint32_t(c.pre_regs().r8) == hash && uint8_t(c.pre_regs().r9) == 1, "0x28d2a10 arguments");
    return ts::at<float>(Opt(c, 1, "v"), 0);
  }
  void AnimPlay(uint32_t a) override { Expect(uint32_t(Next("wp_animplay").pre_regs().rdx) == a, "0x3b5ec0 anim"); }
  uint64_t ActorOf(uint32_t h) override {
    const ts::Call& c = Next("wp_actor");
    Expect(ts::at<uint32_t>(Opt(c, 0, "h"), 0) == h, "0x28a8970 handle");
    const uint64_t a = c.post_regs().rax;
    if (a) (*handles)[a] = h;
    return a;
  }
  uint32_t HandleOf(uint64_t a) override {
    if (a == heroActor) return ActorHandle(actor);
    auto it = handles->find(a);
    if (it == handles->end()) throw Mismatch("the handle of an unrecorded actor");
    return it->second;
  }
  bool ActorPosition(uint64_t, float out[3]) override {
    const Vec3 v = ts::at<Vec3>(Opt(Next("wp_apos"), 1, "v"), 0);
    out[0] = v.x;
    out[1] = v.y;
    out[2] = v.z;
    return true;
  }
  const uint8_t* Move(uint32_t h) override { return reinterpret_cast<const uint8_t*>(MoveOf(sys, h)); }
  bool TargetNearGround(uint64_t a, float x) override {  // 0xfb5510 (spec data/scratch/claude-wam/take/wamnode.spec)
    const ts::Call& c = Next("wn_near");
    Expect(c.pre_regs().rcx == a && c.pre_regs().xmm_f(1) == x, "0xfb5510 arguments");
    return uint8_t(c.post_regs().rax) != 0;
  }
  // 0x1069280([cache+0x78]) (spec data/scratch/claude-wam/take/wamnode.spec): [cache+0x78] is set on the hero.
  int32_t CharacterKind() override { return int32_t(Next("wn_char").post_regs().rax); }
  bool HasItem(int64_t) override { throw std::runtime_error("replay: the inventory (0xfd8050) is not recorded"); }
  bool DriverExists(uint64_t, uint32_t) override { throw std::runtime_error("replay: the anim drivers (0x3258070) are not recorded"); }
};

struct NoHunterEngine final : hunter::HunterEngine {
  Mat4 HeroMatrix() override { throw Mismatch("hunter: HeroMatrix"); }
  bool EntityPos(uint32_t, Vec3*) override { throw Mismatch("hunter: EntityPos"); }
  uint32_t IssueRay(const Vec3&, const Vec3&) override { throw Mismatch("hunter: IssueRay"); }
  bool RayHit(uint32_t, Vec3*) override { throw Mismatch("hunter: RayHit"); }
  void SetBatchFlags(uint16_t) override {}
  void ClearBatchFlags(uint16_t) override {}
};

// The pool's handles, holders, cursor, random words, cooldowns and categories from a recorded allocation; the moves'
// contents stay the port's.
void SyncSystem(WamSystem& s, const ts::Call& alloc, uint64_t base, ts::Checker& k, uint64_t frame, bool check) {
  const auto d = Opt(alloc, 0, "sys");
  const uint64_t g = alloc.pre_regs().rcx;
  if (g != base + (kSystemVa - 0x140000000ull)) throw Mismatch("0xfda130 on another system");
  for (uint32_t i = 0; i < 256; ++i) {
    const size_t e = 0x10 + 0x10 * i;
    if (check) {
      k.eq_u32(s.entry[i].generation, ts::at<uint32_t>(d, e + 8), "pool generation", frame);
      k.eq_u32(s.entry[i].live, d[e + 0xe], "pool live", frame);
    }
    s.entry[i].generation = ts::at<uint32_t>(d, e + 8);
    s.entry[i].index = ts::at<uint16_t>(d, e + 0xc);
    s.entry[i].live = d[e + 0xe];
    s.moves[i].refs = ts::at<uint32_t>(d, 0x1010 + 0x1c0 * i + 0x78);
    s.moves[i].flags = d[0x1010 + 0x1c0 * i + 0x1b8];
  }
  if (check) k.eq_u32(s.cursor, ts::at<uint32_t>(d, 0x1d010), "pool cursor", frame);
  s.cursor = ts::at<uint32_t>(d, 0x1d010);
  s.random[0] = ts::at<uint32_t>(d, 0x1d060);
  s.random[1] = ts::at<uint32_t>(d, 0x1d064);
  const auto keys = Opt(alloc, 0, "mapk"), vals = Opt(alloc, 0, "mapv");
  if (ts::at<uint32_t>(d, 0x1d068 + 0x14) != 512) throw Mismatch("the cooldown map's capacity is not 512");
  s.cooldownCount = ts::at<int32_t>(d, 0x1d068 + 0x10);
  for (uint32_t i = 0; i < 512; ++i) {
    s.cooldown[i].key = ts::at<uint32_t>(keys, 4 * i);
    s.cooldown[i].time = ts::at<double>(vals, 8 * i);
  }
  std::memcpy(s.category, d.data() + 0x1d098, sizeof s.category);
}

// A built move against 0xfbdc20's post dump: pointers by what they name (the def's id, the node's def id, the variety's
// anim id), the query block's and 0xfbdc20's stack leftovers (+0x39..+0x3b, +0x4c..+0x4f, +0x59..+0x5f, +0x104) left out.
void CheckMove(ts::Checker& k, const WamMove& m, std::span<const uint8_t> want, uint64_t frame) {
  std::vector<uint8_t> got(reinterpret_cast<const uint8_t*>(&m), reinterpret_cast<const uint8_t*>(&m) + 0x1c0);
  std::vector<uint8_t> w(want.begin(), want.end());
  for (auto [o, n] : {std::pair<size_t, size_t>{0x39, 3}, {0x4c, 4}, {0x59, 7}, {0x104, 4}, {0x80, 8}, {0x90, 8}, {0x98, 8},
                      {0x138, 0x80}, {0x78, 4}})
    std::memcpy(got.data() + o, w.data() + o, n);
  k.eq_bytes(got, w, "move", frame);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc != 4) {
    std::fprintf(stderr, "usage: wam_picker_replay <recordings> <sessions> <graph>\n");
    return 2;
  }
  ts::Checker k{"wam_picker_replay"};
  const Graph g(ReadFile(argv[3]), kPeterGraph);
  uint64_t updates = 0, queries = 0, starts = 0, picked = 0, thrown = 0;
  std::map<std::string, uint64_t> notPorted;
  for (const std::string& dir : ts::testset(argv[1], argv[2])) {
    const ts::Recording rec = ts::Recording::load(dir);
    std::vector<ts::Call> all;
    std::set<std::string> parents = {"wp_upd", "wp_query", "wp_start"};
    std::map<std::string, std::vector<ts::Call>> calls;
    for (auto& [id, h] : rec.hooks)
      if (h.name.rfind("wp_", 0) == 0 || h.name.rfind("wn_", 0) == 0) calls[h.name] = rec.calls(h.name);
    std::vector<const ts::Call*> order;
    for (const std::string& p : parents)
      for (const ts::Call& c : calls[p]) order.push_back(&c);
    std::sort(order.begin(), order.end(), [](const ts::Call* a, const ts::Call* b) { return a->pre < b->pre; });
    GraphWorld gw;
    ReplayEngine e;
    NoHunterEngine he;
    e.hunterEngine = &he;
    e.rec = &rec;
    e.base = rec.image_base;
    e.handles = &gw.handles;
    gw.sys = &e.sys;
    gw.near = [&](uint64_t a, float x) { return e.TargetNearGround(a, x); };
    gw.kind = [&] { return e.CharacterKind(); };
    // The graph runtime is not exception safe (a run stopped by a throw leaves its queue): a call that stops gets a
    // fresh instance after it.
    auto in = std::make_unique<Instance>(g, gw);
    e.inst = in.get();
    e.sys.Init(0, 0);
    bool synced = false;
    // A cursor per child hook over its calls sorted by pre record.
    std::map<std::string, size_t> cur;
    for (const ts::Call* pc : order) {
      const ts::Call& P = *pc;
      Children ch;
      for (auto& [name, v] : calls) {
        if (parents.count(name)) continue;
        size_t& i = cur[name];
        while (i < v.size() && v[i].pre < P.pre) ++i;
        while (i < v.size() && v[i].pre < P.post) ch.q[name].push_back(&v[i++]);
      }
      e.ch = &ch;
      e.picker = P.pre_regs().rcx;
      WamPicker p;
      std::memcpy(&p, P.pre_dump("picker").data(), sizeof p);
      e.actor.assign(P.pre_dump("actor").begin(), P.pre_dump("actor").end());
      e.heroActor = Get<uint64_t>(P.pre_dump("picker").data(), 0x10);
      gw.handles[e.heroActor] = ActorHandle(e.actor);
      const auto mat = Opt(P, 0, "mat");
      e.matrix.assign(mat.begin(), mat.end());
      e.now = ts::at<double>(P.pre_dump("now"), 0);
      // The pool from the first allocation of this call (before any of its changes); random words a start redraws come
      // from the next recorded system state.
      if (const ts::Call* a = ch.peek("wp_alloc")) {
        SyncSystem(e.sys, *a, e.base, k, P.frame, synced);
        synced = true;
      }
      try {
        if (P.hook->name == "wp_upd") {
          ++updates;
          e.buttons.assign(P.pre_dump("btn").begin(), P.pre_dump("btn").end());
          e.rate = ts::at<double>(P.pre_dump("t6a0"), 0);
          e.dt = ts::at<double>(P.pre_dump("t6e8"), 0);
          e.holdLimit = ts::at<float>(P.pre_dump("g9b84"), 0);
          e.gameMode = ts::at<int32_t>(P.pre_dump("gfc0e4"), 0);
          e.recordsOff = P.pre_dump("gd9b0")[0];
          const auto c148 = Opt(P, 0, "c148");
          e.c148.assign(c148.begin(), c148.end());
          PickerUpdate(p, e);
          if (const ts::Call* a = ch.q["wp_aim"].empty() ? nullptr : ch.q["wp_aim"].back())
            // From +0x48: before it the component base, whose batch words 0x29ba9f0 (HunterEngine) keeps.
            k.eq_bytes({e.hunterBuf.data() + 0x48, sizeof(hunter::Hunter) - 0x48}, Opt(*a, 1, "h").subspan(0x48),
                       "0xf3d860 hunter", P.frame);
        } else if (P.hook->name == "wp_query") {
          ++queries;
          e.gameTime = ts::at<double>(P.pre_dump("t6e0"), 0);
          e.facingLimit = ts::at<float>(P.pre_dump("g9b90"), 0);
          e.holdLimit = ts::at<float>(P.pre_dump("g9b84"), 0);
          e.gameMode = ts::at<int32_t>(P.pre_dump("gfc0e4"), 0);
          e.recordsOff = P.pre_dump("gd9b0")[0];
          e.forcedVariety = ts::at<int32_t>(P.pre_dump("gba1c"), 0);
          e.user.assign(P.pre_dump("user").begin(), P.pre_dump("user").end());
          e.cfg.assign(0x720, 0);
          if (const ts::Call* ev = ch.peek("wp_eval")) {
            const auto c = Opt(*ev, 0, "cfg");
            e.cfg.assign(c.begin(), c.end());
          }
          const auto& r = P.pre_regs();
          const auto stk = P.pre_dump("stk");
          WamQuery q;
          std::memcpy(&q, P.pre_dump("q").data(), sizeof q);
          const uint64_t graphPtr = ts::at<uint64_t>(stk, 0x38);
          if (graphPtr) throw Mismatch("a query with a graph override (not recorded)");
          std::vector<Instance::Step> steps;
          const bool trace = std::getenv("WAM_REPLAY_TRACE") != nullptr;
          if (trace) e.inst->trace = &steps;
          const bool got = PickerQuery(p, q, int32_t(r.r8), int32_t(r.r9), ts::at<uint64_t>(stk, 0x28),
                                       ts::at<uint32_t>(stk, 0x30), nullptr, e);
          e.inst->trace = nullptr;
          if (trace && got) {
            std::printf("frame %llu pick %x kind %d:", (unsigned long long)P.frame, q.move, p.kind);
            for (const Instance::Step& st : steps) std::printf(" %d:%x", st.node, st.fn);
            std::printf("\n");
          }
          k.eq_u32(got, uint8_t(P.post_regs().rax), "query result", P.frame);
          k.eq_bytes({reinterpret_cast<uint8_t*>(&q), sizeof q}, P.post_dump("q"), "query", P.frame);
          picked += got;
          // The moves this query built.
          for (const ts::Call* m : ch.q["wp_mkmove"]) {
            const uint64_t addr = m->pre_regs().rcx;
            const uint64_t first = e.base + (kSystemVa - 0x140000000ull) + 0x1010;
            const size_t i = size_t((addr - first) / 0x1c0);
            CheckMove(k, e.sys.moves[i], Opt(*m, 1, "move"), P.frame);
          }
        } else {
          ++starts;
          e.gameTime = ts::at<double>(P.pre_dump("t6e0"), 0);
          e.noAttackTiming = P.pre_dump("g6100")[0];
          // The words 0xfdba60 draws: the next recorded system state's.
          e.pendingRandom.clear();
          for (const ts::Call& c : calls["wp_alloc"])
            if (c.pre > P.post) {
              const auto d = Opt(c, 0, "sys");
              e.pendingRandom = {ts::at<uint32_t>(d, 0x1d060), ts::at<uint32_t>(d, 0x1d064)};
              break;
            }
          PickerStart(p, uint32_t(P.pre_regs().rdx), e);
        }
        k.eq_bytes({reinterpret_cast<uint8_t*>(&p), sizeof p}, P.post_dump("picker"), "picker", P.frame);
        if (ch.q["wp_tbec00"].empty()) {
          bool zero = true;
          for (uint8_t b : e.comp) zero &= b == 0;
          k.eq_u32(zero, 1, "target records written where none were recorded", P.frame);
        } else {
          // 0xfbec00 as recorded: the last record's post bytes (the aim words' stack leftovers +0x1ac..+0x1af taken).
          const auto want = Opt(*ch.q["wp_tbec00"].back(), 1, "comp");
          std::vector<uint8_t> got = e.comp;
          for (uint32_t r = 0; r < 8; ++r) {
            const size_t o = 0x50 + 0x1b0 * r + 0x1ac;
            got[o] = uint8_t((got[o] & 0x0f) | (want[o] & 0xf0));
            for (size_t j = 1; j < 4; ++j) got[o + j] = want[o + j];
          }
          k.eq_bytes(got, want, "target records", P.frame);
        }
        e.comp.clear();
        const auto left = ch.leftovers();
        for (const std::string& l : left) k.eq_u32(0, 1, ("recorded call not asked: " + l).c_str(), P.frame);
      } catch (const Mismatch& x) {
        k.eq_u32(0, 1, (std::string(P.hook->name) + ": " + x.what()).c_str(), P.frame);
        in = std::make_unique<Instance>(g, gw);
        e.inst = in.get();
      } catch (const std::logic_error& x) {
        ++thrown;
        if (std::getenv("WAM_REPLAY_STOPS")) std::printf("frame %llu %s stopped: %s\n", (unsigned long long)P.frame, P.hook->name.c_str(), x.what());
        ++notPorted[x.what()];
        in = std::make_unique<Instance>(g, gw);
        e.inst = in.get();
      }
    }
  }
  for (auto& [w, n] : notPorted) std::printf("not ported (%llu): %s\n", (unsigned long long)n, w.c_str());
  std::printf("wam_picker_replay: %llu updates, %llu queries (%llu picked), %llu starts, %llu stopped at a path not ported\n",
              (unsigned long long)updates, (unsigned long long)queries, (unsigned long long)picked,
              (unsigned long long)starts, (unsigned long long)thrown);
  return k.report() | (thrown ? 1 : 0);
}
