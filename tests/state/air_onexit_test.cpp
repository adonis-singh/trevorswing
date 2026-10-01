// Differential test of HeroStateJumpLocal::OnExit 0x12e8050 and HeroStateFallLocal::OnExit 0x12d2f60: every
// recorded call is replayed from the driver pre-state and the pre-state of every object it writes (tracker,
// [cache+0xd0]+0x744, [cache+0xd8]+0x870, anim graph +0x48, camera manager +0x1302, transition manager +0xae0).
// Hooked callees answer from the recording in call order and their arguments are checked; the driver and those
// objects after the call must match. Fall exits run with the Jump OnExit hook dropped, so the Jump part runs inline.
#include "msm2/state_air_onexit.h"
#include "tree.h"

#include <cstring>
#include <map>
#include <vector>

using namespace msm2;
using namespace msm2::state;

namespace {

// Return addresses of the Actor_FindComponent calls (0x29bd860, 0x29bea20) per component class.
const std::map<uint32_t, std::pair<uint32_t, uint32_t>> kFindSites = {
    {kClassMoveInputLock, {0x12e80b8, 0x12e80c3}}, {0xb224850, {0x12e80f9, 0x12e8104}},
    {kClassHeroStuckFallTracker, {0x12e818d, 0x12e8198}}, {0xc22cdf0, {0x12e821f, 0x12e822a}},
    {0xb224720, {0x12e82a3, 0x12e82ae}}, {0xb1f6f00, {0x12d2fc1, 0x12d2fcc}}};

struct RecordedEnv final : AirOnExitEnv {
  const st::Node& c;
  ts::Checker& chk;
  uint64_t img, next;
  std::span<const uint8_t> cache;
  size_t cur = 0;
  bool desync = false;

  RecordedEnv(const st::Node& c, ts::Checker& chk, uint64_t img) : c(c), chk(chk), img(img) {
    next = c.pre_regs().rdx;
    cache = c.pre_dump("cache");
  }
  uint64_t ptr(size_t off) const { return st::load<uint64_t>(cache, off); }

  void fail(const std::string& what) {
    chk.eq_u32(1, 0, what.c_str(), c.frame);
    desync = true;
  }
  const st::Node* take(const char* name) {
    if (desync) return nullptr;
    const st::Node* k = cur < c.kids.size() ? c.kids[cur] : nullptr;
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
  uint64_t ret(const st::Node* k) const { return st::load<uint64_t>(k->pre_dump("ret")) - img; }

  // Actor_FindComponent at the class's call site; the component (0 when absent).
  uint64_t find(uint32_t cls) {
    if (desync) return 0;
    const st::Node* k = cur < c.kids.size() ? c.kids[cur] : nullptr;
    const auto [a, b] = kFindSites.at(cls);
    const char* want = k && k->name() == "pb_comp2" ? "pb_comp2" : "pb_comp";
    k = take(want);
    if (!k) return 0;
    arg(k, ret(k), want[7] ? b : a, "call site");
    return k->post_regs().rax;
  }
  void callOn(const char* name, uint64_t obj, bool dl0) {
    auto k = take(name);
    if (!k) return;
    arg(k, k->pre_regs().rcx, obj, "rcx");
    if (dl0) arg(k, k->pre_regs().rdx & 0xff, 0, "dl");
  }

  bool NextIsA(uint32_t cls) override {
    auto k = take("fn_29ba530");
    if (!k) return false;
    arg(k, k->pre_regs().rcx, next, "rcx");
    arg(k, k->pre_regs().rdx, img + cls, "rdx");
    return (k->post_regs().rax & 0xff) != 0;
  }
  void DeactivateComponent(uint32_t cls) override {
    if (uint64_t comp = find(cls)) callOn("fn_29ba570", comp, true);
  }
  void TrickRewardExit() override {
    if (uint64_t comp = find(0xb224850)) callOn("fn_1164280", comp, false);
  }
  void Obj1b8Exit() override { callOn("fn_1156bc0", ptr(0x1b8), false); }
  double Now() override { return st::load<double>(c.pre_dump("clock")); }
  void MoverManagerExit() override {
    auto k = take("fn_350c8e0");
    if (!k) return;
    arg(k, k->pre_regs().rcx, ptr(0xf0), "rcx");
    chk.eq_f32(k->pre_regs().xmm_f(1), 0.0f, "fn_350c8e0 xmm1", c.frame);
  }
  void DeactivateHandle(uint32_t h) override {
    auto k = take("fn_29bd7b0");
    if (!k) return;
    arg(k, st::load<uint32_t>(k->pre_dump("h")), h, "handle");
    if (uint64_t obj = k->post_regs().rax) callOn("fn_29ba570", obj, true);
  }
  bool MovingSurfaceRiderExit() override {
    uint64_t comp = find(0xc22cdf0);
    if (comp) callOn("fn_3533ce0", comp, true);
    return comp != 0;
  }
  void WingsuitManagerExit() override {
    if (uint64_t comp = find(0xb224720)) callOn("fn_1162e40", comp, true);
  }
  void CameraShakerExit(bool) override { find(0xb1f6f00); }
  void CameraPitchLimits(const uint8_t block[0x38]) override {
    auto k = take("fd_campitch");
    if (!k) return;
    arg(k, k->pre_regs().rcx, ptr(0x108), "rcx");
    arg(k, k->pre_regs().r8 & 0xff, 1, "r8b");
    chk.eq_bytes({block, 0x38}, k->pre_dump("blk"), "fd_campitch block", c.frame);
  }
  bool AbilityLocked(uint32_t index) override {
    auto k = take("fd_abilitylock");
    if (!k) return false;
    arg(k, k->pre_regs().rcx, ptr(0x60), "rcx");
    arg(k, k->pre_regs().rdx & 0xffffffff, index, "edx");
    return (k->post_regs().rax & 0xff) != 0;
  }
  uint32_t Dodge1d30() override { return st::load<uint32_t>(c.pre_dump("dodge")); }
  void DodgeContinue() override { callOn("fd_1089220", ptr(0x168), false); }
  void LandingEvent(uint32_t f164, const Mat4& basis) override {
    auto k = take("fn_2a3eea0");
    if (!k) return;
    auto a = c.pre_dump("actor");
    uint32_t handle = ((st::load<uint16_t>(a, 8) & 0x7ffu) << 20) | (st::load<uint32_t>(a, 0xc) & 0xfffffu);
    arg(k, k->pre_regs().rcx, img + 0xbb51c20, "rcx");
    arg(k, k->pre_regs().rdx & 0xffffffff, 0x90f87a42, "edx");
    arg(k, k->pre_regs().r8 & 0xffffffff, handle, "r8d");
    const uint64_t ev = k->post_regs().rax;
    (void)f164;  // written into the event object, which is not recorded
    if (auto m = take("fn_2ffd240")) {
      arg(m, m->pre_regs().rcx, ev + 0x48, "rcx");
      chk.eq_bytes({(const uint8_t*)&basis, sizeof basis}, m->pre_dump("m"), "fn_2ffd240 basis", c.frame);
    }
    if (auto t = take("fn_2ffddb0")) {
      arg(t, t->pre_regs().rcx, ev + 0x68, "rcx");
      chk.eq_bytes({(const uint8_t*)&basis.r[3], 12}, t->pre_dump("v"), "fn_2ffddb0 position", c.frame);
    }
  }
  SwingDiveExitConfig DiveExitConfig() override {
    auto d = c.pre_dump(st::load<uint8_t>(c.pre_dump("swflag")) ? "swc1" : "swc0");
    return {st::load<float>(d, 0), st::load<float>(d, 0x10), st::load<float>(d, 0x14), st::load<float>(d, 0x18),
            st::load<float>(d, 0x1c)};
  }
  void ReleaseHandle(uint32_t) override {}
};

// A recorded object field block of `size` bytes; null when the dump was unreadable (null cache slot).
struct Obj {
  std::vector<uint8_t> b;
  uint8_t* get() { return b.empty() ? nullptr : b.data(); }
  void load(const st::Node& c, const char* label) {
    if (auto d = c.dump(0, label)) b.assign(d->begin(), d->end());
  }
  void check(ts::Checker& chk, const st::Node& c, const char* label, const char* what) {
    if (b.empty()) return;
    chk.eq_bytes({b.data(), b.size()}, c.post_dump(label), what, c.frame);
  }
};

int slotMoves = 0;

void replay(const st::Node& c, bool fall, uint64_t img, ts::Checker& chk, int& n) {
  FallDriver s = st::load<FallDriver>(c.pre_dump("drv"));
  Obj trk, cd0, d8, g48, cam, tm, ms, xf;
  trk.load(c, "trk");
  cd0.load(c, "cd0");
  d8.load(c, "d8");
  g48.load(c, "g48");
  cam.load(c, "cam");
  tm.load(c, "tm");
  RecordedEnv env(c, chk, img);
  AirExitObjects o{};
  o.cacheD0 = reinterpret_cast<uint32_t*>(cd0.get());
  o.weaponD8 = reinterpret_cast<uint32_t*>(d8.get());
  o.graph48 = reinterpret_cast<uint32_t*>(g48.get());
  o.cam1302 = cam.get();
  o.trk = reinterpret_cast<TraversalTrackerExit*>(trk.get());
  o.tmAe0 = tm.get();
  o.obj1b8 = env.ptr(0x1b8) != 0;
  o.moverManager = env.ptr(0xf0) != 0;
  if (fall) {
    ms.load(c, "ms");
    xf.load(c, "xform");
    o.surface = reinterpret_cast<const MoverSurface*>(ms.get());
    o.actorXf = reinterpret_cast<const Mat4*>(xf.get());
  }
  const uint32_t next = env.next ? (uint32_t)(env.next - img) : 0;
  if (fall)
    FallDriverOnExit(s, next, o, env);
  else
    JumpDriverOnExit(s, next, o, env);
  n++;
  if (env.desync) return;
  if (env.cur != c.kids.size()) {
    chk.eq_u32(1, 0, ("recording has further calls from " + c.kids[env.cur]->name()).c_str(), c.frame);
    return;
  }
  // Component header +0x34: the driver's slot in the engine's active-component list, moved when 0x29ba570
  // deactivates another component of the list.
  auto post = c.post_dump("drv");
  slotMoves += std::memcmp(reinterpret_cast<uint8_t*>(&s) + 0x34, post.data() + 0x34, 4) != 0;
  std::memcpy(reinterpret_cast<uint8_t*>(&s) + 0x34, post.data() + 0x34, 4);
  chk.eq_bytes({(const uint8_t*)&s, sizeof s}, post, "driver post-state", c.frame);
  trk.check(chk, c, "trk", "tracker post-state");
  cd0.check(chk, c, "cd0", "[cache+0xd0]+0x744");
  d8.check(chk, c, "d8", "[cache+0xd8]+0x870");
  g48.check(chk, c, "g48", "anim graph +0x48");
  cam.check(chk, c, "cam", "camera manager +0x1302");
  tm.check(chk, c, "tm", "transition manager +0xae0");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_air_onexit"};
  const std::set<std::string> callees = {"fn_29ba530", "pb_comp", "pb_comp2", "fn_29ba570", "fn_29bd7b0",
                                         "fn_3533ce0", "fn_1164280", "fn_1156bc0", "fn_350c8e0", "fn_1162e40",
                                         "fd_campitch", "fd_abilitylock", "fd_1089220", "fn_2a3eea0",
                                         "fn_2ffd240", "fn_2ffddb0"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_air_onexit"};
    auto keep = callees;
    keep.insert("HeroStateJumpLocal_OnExit");
    st::Tree jt(rec, keep);
    keep.erase("HeroStateJumpLocal_OnExit");
    keep.insert("HeroStateFallLocal_OnExit");
    st::Tree ft(rec, keep);
    int nj = 0, nf = 0;
    for (const st::Node* c : jt.calls("HeroStateJumpLocal_OnExit")) replay(*c, false, rec.image_base, chk, nj);
    for (const st::Node* c : ft.calls("HeroStateFallLocal_OnExit")) replay(*c, true, rec.image_base, chk, nf);
    std::printf("%s: %d Jump OnExit, %d Fall OnExit calls, %d component slot moves\n",
                st::session_name(dir).c_str(), nj, nf, slotMoves);
    slotMoves = 0;
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
