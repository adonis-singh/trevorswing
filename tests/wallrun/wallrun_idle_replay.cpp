// Recorded check of HeroStateWallRunIdle (the wri_/wrip_/wrix_ hooks, with the wall run base's wrtlx_ and the
// re-entry's wrjx_rw_ hooks): the driver's OnEnter 0x1417f90, CheckTransitions 0x14182d0, OnExit 0x14186a0, motion
// 0x1419350 and refresh batch 0x1418800, the processor's OnEnter 0x1417a10, anim batch 0x1417c30 and frame batch
// 0x1417d00. Each recorded call runs through the port from its entry state; the engine calls are answered from the
// calls the game made inside it (per hook, in call order) and their arguments checked, and the state at return is
// compared. Calls without a hook (the mover flags and wall detach, [cache+0xa8], the ability unlock, [cache+0x2d8])
// are not checked. Usage: wallrun_idle_replay <recordings dir> <test set file> [session dir]
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <memory>

#include "../ledge/common.h"
#include "msm2/wallrun_idle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;
using ledgetest::opt_dump;

namespace {

constexpr uint64_t kContactsComponent = 0xc22b880, kPlatformComponent = 0xc22cbe0, kConfigComponent = 0xb220220,
                   kProbeComponent = 0xb1f48c0;

std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

bool inside(const ts::Call& inner, const ts::Call& outer) {
  return inner.pre > outer.pre && inner.pre < outer.post && inner.pre->tid == outer.pre->tid;
}

std::deque<const ts::Call*> within(const std::vector<ts::Call>& calls, size_t& cur, const ts::Call& outer) {
  while (cur < calls.size() && calls[cur].pre < outer.pre) cur++;
  std::deque<const ts::Call*> out;
  for (size_t i = cur; i < calls.size() && calls[i].pre < outer.post; ++i)
    if (inside(calls[i], outer)) out.push_back(&calls[i]);
  return out;
}

template <class T>
T pre_at(const ts::Call& c, const char* label, size_t off = 0) {
  return ts::at<T>(c.pre_dump(label), off);
}
template <class T>
T post_at(const ts::Call& c, const char* label, size_t off = 0) {
  return ts::at<T>(c.post_dump(label), off);
}

struct Replay final : WallRunIdleLocalCalls, WallRunIdleRemoteCalls {
  ts::Checker& k;
  const ts::Call& outer;
  uint64_t img;
  std::map<std::string, std::deque<const ts::Call*>> q;
  std::vector<const ts::Call*> taken;
  std::span<const uint8_t> cptrs, mover;
  uint64_t inobj = 0, lock = 0;
  uint8_t cam[0x60]{};
  const Mat4* am = nullptr;
  const WallRunProbe* probe = nullptr;
  uint32_t tm7d0 = 0;
  double now = 0;
  float since = 0;

  Replay(ts::Checker& k, const ts::Call& o, uint64_t img) : k(k), outer(o), img(img) {}
  [[noreturn]] static void no(const char* what) {
    std::fprintf(stderr, "not replayed: %s\n", what);
    __builtin_trap();
  }

  const ts::Call& take(const char* hook) {
    std::deque<const ts::Call*>& d = q[hook];
    if (d.empty()) {
      std::fprintf(stderr, "frame %llu: the port calls %s more often than the game\n",
                   (unsigned long long)outer.frame, hook);
      __builtin_trap();
    }
    const ts::Call* c = d.front();
    d.pop_front();
    taken.push_back(c);
    return *c;
  }
  // The earlier of two hooks on the same engine call.
  const ts::Call& take_first(const char* a, const char* b) {
    const std::deque<const ts::Call*>&da = q[a], &db = q[b];
    return take(!da.empty() && (db.empty() || da.front()->pre < db.front()->pre) ? a : b);
  }
  void eq(const void* got, std::span<const uint8_t> want, size_t n, const char* what) {
    k.eq_bytes(span_of(got, n), want.first(n), what, outer.frame);
  }
  void eq_u32(uint32_t got, uint64_t want, const char* what) { k.eq_u32(got, uint32_t(want), what, outer.frame); }
  void eq_f(float got, float want, const char* what) { eq(&got, span_of(&want, 4), 4, what); }
  // Calls made inside an engine call the port made are that call's.
  void unused() {
    std::sort(taken.begin(), taken.end(), [](const ts::Call* a, const ts::Call* b) { return a->pre < b->pre; });
    auto nested = [&](const ts::Call* c) {
      for (const ts::Call* t : taken)
        if (t->post && c->pre > t->pre && c->pre < t->post && c->pre->tid == t->pre->tid) return true;
      return false;
    };
    for (auto& [h, left] : q) {
      // 0x1414610 sets the request's point (0x14140a0) before it decides; the port's ReEnter builds nothing when
      // it declines, so a declined re-entry leaves its wrjx_rw_set.
      if (h == "wrjx_rw_set") continue;
      uint64_t n = std::count_if(left.begin(), left.end(), [&](const ts::Call* c) { return !nested(c); });
      k.eq_bytes(span_of(&n, 8), span_of("\0\0\0\0\0\0\0\0", 8), ("calls the port did not make: " + h).c_str(),
                 outer.frame);
    }
  }
  uint64_t cache_ptr(uint32_t off) { return ts::at<uint64_t>(cptrs, off - 0x50); }
  const ts::Call& component(uint64_t type) {
    const ts::Call& c = take_first("wrix_comp", "wrix_comp2");
    eq_u32(uint32_t(type), c.pre_regs().rdx - img, "component type");
    return c;
  }

  // Both sides.
  uint32_t ResolveHandle(uint64_t ref) override {
    const ts::Call& c = take("wrtlx_resolve");
    eq(&ref, c.pre_dump("ref"), 8, "resolve ref");
    return post_at<uint32_t>(c, "h");
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* s) override {
    const ts::Call& c = take("wrtlx_ent");
    eq(&handle, c.pre_dump("h"), 4, "wall transform handle");
    if (!c.post_regs().rax) return false;
    std::span<const uint8_t> xf = opt_dump(c, 1, "xf");
    if (xf.empty()) return false;
    std::memcpy(m, xf.data(), 64);
    std::memcpy(s, xf.data() + 0x70, 12);
    return true;
  }

  // WallRunIdleLocalCalls: the base OnEnter, input and exit.
  float TimeInState() override { return take_first("wrtlx_tis", "wrix_tis").post_regs().xmm_f(0); }
  bool CacheActionHeld(uint32_t) override {
    if (!inobj) return false;
    if (!take("wrtlx_inentry").post_regs().rax) return false;
    return uint8_t(take("wrtlx_analog").post_regs().rax);
  }
  Vec3 StickWorld(float* mag, float* angle) override {
    const ts::Call& c = take("wrtlx_stick");
    eq(mag, c.pre_dump("mag"), 4, "stick mag in");
    k.eq_bytes(span_of(&c.pre_regs().r9, 8), span_of("\0\0\0\0\0\0\0\0", 8), "stick angle pointer", outer.frame);
    if (angle) no("StickWorld angle");
    *mag = post_at<float>(c, "mag");
    return post_at<Vec3>(c, "out");
  }
  void AbilityLock() override {
    const ts::Regs& r = take("wrtlx_lock").pre_regs();
    eq_u32(1, r.rdx, "ability lock index");
    eq_u32(3, r.r8, "ability lock set");
    eq_u32(0, __builtin_bit_cast(uint32_t, r.xmm_f(3)), "ability lock time");
  }
  void CameraEnterFlags() override {
    const uint32_t one = 1, two = 2;
    std::memcpy(cam, &one, 4);
    std::memcpy(cam + 4, &two, 4);
    cam[0x50] |= 0x80;
  }
  void ProbeSetWall(const Vec3& p, const Vec3& n, const Vec3& d) override {
    if (!cache_ptr(0x290)) return;
    const ts::Call& c = take("wrtlx_probeset");
    eq(&p, c.pre_dump("p"), 12, "probe wall point");
    eq(&n, c.pre_dump("n"), 12, "probe wall normal");
    eq(&d, c.pre_dump("d"), 12, "probe wall disp");
  }
  void Cache2d8Enter() override {}
  void BaseExit() override { take("wrtlx_bexit"); }
  void AbilityUnlock() override {}
  void Cache2d8Exit() override {}

  // OnEnter and the frame.
  bool ManagerFeet(Vec3* v) override {
    if (!cache_ptr(0xf0)) return false;
    *v = post_at<Vec3>(take("wrix_mgr"), "feet");
    return true;
  }
  void WallInfo(const Vec3& n, const Vec3& v) override {
    const ts::Call& c = take("wrix_winfo");
    eq(&n, c.pre_dump("n"), 12, "wall info normal");
    eq(&v, c.pre_dump("v"), 12, "wall info vel_dir");
    k.eq_bytes(span_of(&c.pre_regs().r9, 8), span_of("\0\0\0\0\0\0\0\0", 8), "wall info 4th", outer.frame);
  }
  uint64_t MessageDesc(const char* name) override {
    const ts::Call& c = take("wrix_desc");
    eq(name, c.pre_dump("name"), std::strlen(name) + 1, "message name");
    return c.post_regs().rax;
  }

  // CheckTransitions.
  bool AssistLocked() override { return uint8_t(take("wrix_assist").post_regs().rax); }
  uint32_t Tm7d0() override { return tm7d0; }
  bool JumpButton() override { return uint8_t(take("wrix_jbtn").post_regs().rax); }
  void JumpButtonConsume() override {
    eq_u32(0, __builtin_bit_cast(uint32_t, take("wrix_jconsume").pre_regs().xmm_f(2)), "jump consume time");
  }
  bool JumpPressed(float window) override {
    const ts::Call& c = take("wrix_jpress");
    eq_u32(1, uint8_t(c.pre_regs().rdx), "jump pressed button");
    eq_f(window, c.pre_regs().xmm_f(2), "jump pressed window");
    return uint8_t(c.post_regs().rax);
  }
  bool TryFallReact(const Vec3& p, const Vec3& n) override {
    const ts::Call& c = take("wrix_fallreact");
    eq(&p, c.pre_dump("p"), 12, "fall react point");
    eq(&n, c.pre_dump("n"), 12, "fall react normal");
    return uint8_t(c.post_regs().rax);
  }
  bool TryJump(const Vec3& v, const Vec3& n, bool a, bool b) override {
    const ts::Call& c = take("wrix_jump");
    eq(&v, c.pre_dump("v"), 12, "jump vel_dir");
    eq(&n, c.pre_dump("n"), 12, "jump normal");
    eq_u32(a, uint8_t(c.pre_regs().r9), "jump 4th");
    eq_u32(b, pre_at<uint8_t>(c, "stk"), "jump 5th");
    return uint8_t(c.post_regs().rax);
  }
  bool Try7a0(const Vec3& v) override {
    const ts::Call& c = take("wrix_7a0");
    eq_u32(1, uint8_t(c.pre_regs().rdx), "7a0 flag");
    eq(&v, c.pre_dump("v"), 12, "7a0 vector");
    return uint8_t(c.post_regs().rax);
  }
  bool LedgePoint(Vec3* p) override {
    const ts::Call& c = take("wrix_ledgept");
    if (!uint8_t(c.post_regs().rax)) return false;
    *p = post_at<Vec3>(c, "p");
    return true;
  }
  bool TransitionWallCrawl(const Vec3& p, const Vec3& n, uint32_t h, const Vec3& v) override {
    const ts::Call& c = take("wrix_crawl");
    eq(&p, c.pre_dump("p"), 12, "wall crawl point");
    eq(&n, c.pre_dump("n"), 12, "wall crawl normal");
    eq_u32(h, c.pre_regs().r9, "wall crawl handle");
    eq(&v, c.pre_dump("v"), 12, "wall crawl vel_dir");
    return uint8_t(c.post_regs().rax);
  }
  bool Fall(const Vec3& v) override {
    const ts::Call& c = take("wrix_fall");
    eq(&v, c.pre_dump("v"), 12, "fall velocity");
    eq_u32(1, uint8_t(c.pre_regs().r8), "fall 3rd");
    eq_u32(0, uint8_t(c.pre_regs().r9), "fall 4th");
    return uint8_t(c.post_regs().rax);
  }
  bool TryPointLaunch() override {
    const ts::Call& c = take("wrix_launch");
    eq_u32(0x4000, c.pre_regs().rdx, "point launch flags");
    eq_u32(0, uint8_t(c.pre_regs().r8), "point launch 3rd");
    return uint8_t(c.post_regs().rax);
  }
  bool TryYankCollectible() override { return uint8_t(take("wrix_yank").post_regs().rax); }
  bool RequestWallRun(const WallRunReentry& r) override {
    const ts::Call& s = take("wrjx_rw_set");
    eq(&r.point, s.pre_dump("p"), 12, "re-entry point");
    eq(&r.normal, s.pre_dump("n"), 12, "re-entry normal");
    eq_u32(r.handle, uint32_t(s.pre_regs().r9), "re-entry handle");
    eq(&r.vel_dir, take("wrjx_rw_up").pre_dump("v"), 12, "re-entry vel_dir");
    const ts::Call& c = take("wrjx_rw_req");
    std::span<const uint8_t> d = c.pre_dump("data");
    eq(&r.speed, d.subspan(0x54), 4, "re-entry speed");
    eq(&r.min_speed, d.subspan(0x58), 4, "re-entry min_speed");
    eq(&r.anim_override, d.subspan(0x5c), 4, "re-entry anim");
    eq(&r.timer238, d.subspan(0x64), 4, "re-entry timer");
    const uint8_t b[] = {r.anim_start, r.anim_keep_clip, r.f6a};
    eq(b, d.subspan(0x68), 3, "re-entry +0x68..+0x6a");
    eq(&r.f6c, d.subspan(0x6c), 1, "re-entry +0x6c");
    const uint8_t e[] = {r.f2f2, r.flatten};
    eq(e, d.subspan(0x6e), 2, "re-entry +0x6e/+0x6f");
    return uint8_t(c.post_regs().rax);
  }

  // OnExit.
  void TimedLock(float t) override {
    if (!lock) return;
    const ts::Regs& r = take("wrix_tlock").pre_regs();
    eq_u32(0x16, r.rdx, "timed lock index");
    eq_u32(2, r.r8, "timed lock set");
    eq_f(t, r.xmm_f(3), "timed lock time");
  }
  void ExitSound() override { eq_u32(0x9d2744ef, take("wrix_sound").pre_regs().rdx, "exit sound event"); }

  // The motion.
  bool MoverOnGround() override { return ts::at<uint8_t>(mover, 0x5d); }
  uint32_t MoverGroundEntity() override { return ts::at<uint32_t>(mover, 0); }
  float MoverGroundDist() override { return ts::at<float>(mover, 0x40); }
  int32_t ContactCount() override {
    if (!component(kContactsComponent).post_regs().rax) return 0;
    const ts::Call& c = take("wrix_contacts");
    return c.post_regs().rax ? post_at<int32_t>(c, "n") : 0;
  }
  const void* Platform(uint32_t handle) override {
    const ts::Call& e = take("wrix_pent");
    eq(&handle, e.pre_dump("h"), 4, "platform handle");
    if (!e.post_regs().rax) return nullptr;
    const ts::Call& c = component(kPlatformComponent);
    return c.post_regs().rax ? &c : nullptr;
  }
  Vec3 PlatformVelocity(const void*) override { return post_at<Vec3>(take("wrix_pvel"), "v"); }
  float Clearance() override { return take("wrix_clear").post_regs().xmm_f(0); }
  void Feet(const Vec3& v) override {
    eq(&v, take("wrix_feet_a").pre_dump("v"), 12, "feet a");
    eq(&v, take("wrix_feet_b").pre_dump("v"), 12, "feet b");
    eq(&v, take("wrix_feet_c").pre_dump("v"), 12, "feet c");
  }
  bool HeroConfigB0(float* v) override {
    if (!component(kConfigComponent).post_regs().rax) return false;
    std::span<const uint8_t> b0 = opt_dump(take("wrix_cfg"), 1, "b0");
    if (b0.empty()) return false;
    *v = ts::at<float>(b0, 0);
    return true;
  }
  const WallRunProbe* ProbeComponent() override {
    const uint64_t p = component(kProbeComponent).post_regs().rax;
    if (!p) return nullptr;
    k.eq_bytes(span_of(&p, 8), span_of(cptrs.data() + 0x290 - 0x50, 8), "probe component is [cache+0x290]",
               outer.frame);
    return probe;
  }
  const Mat4* ActorMatrix() override { return am; }
  void SendAction(const WallRunIdleMessage& m) override {
    const ts::Call& d = take("wrix_mset");
    eq(&m.disp, d.pre_dump("v"), 12, "action displacement");
    eq_u32(12, d.pre_regs().r9, "action displacement size");
    const ts::Call& f = take("wrix_mset");
    eq(&m.facing, f.pre_dump("v"), 12, "action facing");
    eq_u32(12, f.pre_regs().r9, "action facing size");
    take("wrix_send");
  }

  // The refresh.
  double Now() override {
    since = take("wrix_since").post_regs().xmm_f(0);
    return now;
  }
  void SendUpdate(float s) override {
    eq_f(s, since > 100.0f ? 0.05f : since, "update time since the last message");
    eq_f(0.05f, take("wrix_upd").pre_regs().xmm_f(2), "update default");
    take("wrix_usend");
  }

  // WallRunIdleRemoteCalls.
  void MoverWallAttach(uint32_t handle) override {
    eq_u32(handle, take("wrtlx_attach").pre_regs().r8, "mover wall attach handle");
  }
  void MoverFlagsSet() override {}
  void MoverFlagsClear() override {}
  void MoverWallDetach() override {}
  void ExitA8() override {}
  void AnimRequest(uint32_t anim) override {
    const ts::Call& c = take("wrix_panim");
    eq_u32(anim, c.pre_regs().rdx, "anim request");
    eq_f(-1.0f, c.pre_regs().xmm_f(2), "anim request blend");
  }
  bool AnimNearEnd(float t) override {
    const ts::Call& c = take("wrix_nearend");
    eq_f(t, c.pre_regs().xmm_f(1), "anim near end time");
    return uint8_t(c.post_regs().rax);
  }
  void Move(const Vec3&, const Vec3&) override { no("processor Move (the receive is not hooked)"); }
};

struct Inner {
  std::map<std::string, std::vector<ts::Call>> calls;
  std::map<std::string, size_t> cur;
  void fill(Replay& r, const ts::Call& o) {
    for (auto& [h, v] : calls) r.q[h] = within(v, cur[h], o);
  }
};
Inner inner(ts::Recording& rec, std::initializer_list<const char*> hooks) {
  Inner in;
  for (const char* h : hooks) in.calls[h] = rec.calls(h);
  return in;
}

template <class T>
T state(std::span<const uint8_t> b) {
  alignas(16) T s;
  std::memcpy(&s, b.data(), sizeof s);
  return s;
}

// A batch hook dumps the first entry of its array; the replay takes batches of at most one.
uint32_t batch_size(const ts::Call& c) {
  if (!c.post) Replay::no("batch recorded without its return (post regs)");
  const uint32_t n = uint32_t(c.pre_regs().rdx);
  if (n > 1) Replay::no("batch over several states (the hook dumps the first)");
  return n;
}

uint64_t session(ts::Checker& k, const std::string& dir) {
  ts::Recording rec = ts::Recording::load(dir);
  if (!rec.hook_by_name("wri_motion")) {
    std::printf("%s: no wall run Idle hooks\n", dir.c_str());
    return 0;
  }
  const uint64_t before = k.checked;
  const uint64_t img = rec.image_base;
  auto probe = std::make_unique<WallRunProbe>();
  auto load_probe = [&](const ts::Call& c) {
    std::span<const uint8_t> w = opt_dump(c, 0, "wall");
    if (w.empty()) return (const WallRunProbe*)nullptr;
    std::memcpy(reinterpret_cast<uint8_t*>(probe.get()) + 0x11b0, w.data(), w.size());
    return (const WallRunProbe*)probe.get();
  };

  size_t enters = 0, cts = 0, ct_exits = 0, exits = 0, motions = 0, refreshes = 0, p_enters = 0, anims = 0,
         frames = 0;
  {
    Inner in = inner(rec, {"wrtlx_tis", "wrtlx_inentry", "wrtlx_analog", "wrtlx_stick", "wrtlx_lock",
                           "wrtlx_resolve", "wrtlx_ent", "wrtlx_probeset", "wrix_mgr", "wrix_desc", "wrix_winfo"});
    for (const ts::Call& c : rec.calls("wri_enter")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.cptrs = c.pre_dump("cptrs");
      r.inobj = pre_at<uint64_t>(c, "inobj");
      std::span<const uint8_t> cam = opt_dump(c, 0, "cam");
      if (!cam.empty()) std::memcpy(r.cam, cam.data(), sizeof r.cam);
      WallRunIdleLocal d = state<WallRunIdleLocal>(c.pre_dump("this"));
      IdleOnEnter(d, state<WallRunIdleRequest>(c.pre_dump("req")), r);
      r.eq(&d, c.post_dump("this"), sizeof d, "driver OnEnter");
      if (!cam.empty()) r.eq(r.cam, c.post_dump("cam"), sizeof r.cam, "driver OnEnter camera +0x80..+0xdf");
      r.unused();
      enters++;
    }
  }
  {
    Inner in = inner(rec, {"wrix_assist", "wrix_jbtn", "wrix_fallreact", "wrix_jump", "wrix_7a0", "wrix_ledgept",
                           "wrix_crawl", "wrix_fall", "wrix_jconsume", "wrix_launch", "wrix_yank", "wrix_jpress",
                           "wrjx_rw_set", "wrjx_rw_up", "wrjx_rw_req"});
    for (const ts::Call& c : rec.calls("wri_ct")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.tm7d0 = pre_at<uint32_t>(c, "tm7d0");
      WallRunReentryTm tm;
      tm.dir = pre_at<Vec3>(c, "tmdir");
      tm.time = pre_at<float>(c, "tmdir", 12);
      const WallRunProbe* W = load_probe(c);
      if (!W) Replay::no("CheckTransitions without the probe");
      WallRunIdleLocal d = state<WallRunIdleLocal>(c.pre_dump("this"));
      const bool got = IdleCheckTransitions(d, *W, tm, r);
      r.eq_u32(got, uint8_t(c.post_regs().rax), "CheckTransitions result");
      r.eq(&d, c.post_dump("this"), sizeof d, "driver CheckTransitions");
      r.unused();
      cts++, ct_exits += got;
    }
  }
  {
    Inner in = inner(rec, {"wrtlx_bexit", "wrix_tlock", "wrix_sound"});
    for (const ts::Call& c : rec.calls("wri_exit")) {
      if (!c.post) Replay::no("OnExit recorded without its return");
      Replay r(k, c, img);
      in.fill(r, c);
      r.lock = pre_at<uint64_t>(c, "lock");
      IdleOnExit(state<WallRunIdleLocal>(c.pre_dump("this")), r);
      r.unused();
      exits++;
    }
  }
  {
    Inner in = inner(rec, {"wrix_winfo", "wrtlx_tis", "wrtlx_inentry", "wrtlx_analog", "wrtlx_stick", "wrix_tis",
                           "wrix_comp", "wrix_comp2", "wrix_contacts", "wrix_pent", "wrix_pvel", "wrix_clear",
                           "wrix_feet_a", "wrix_feet_b", "wrix_feet_c", "wrix_cfg", "wrix_mset", "wrix_send"});
    for (const ts::Call& c : rec.calls("wri_motion")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.cptrs = c.pre_dump("cptrs");
      r.inobj = pre_at<uint64_t>(c, "inobj");
      r.mover = c.pre_dump("mover");
      std::span<const uint8_t> am = opt_dump(c, 0, "am");
      alignas(16) Mat4 actor;
      if (!am.empty()) std::memcpy(&actor, am.data(), sizeof actor), r.am = &actor;
      r.probe = load_probe(c);
      WallRunIdleLocal d = state<WallRunIdleLocal>(c.pre_dump("this"));
      IdleMotion(d, c.pre_regs().xmm_f(1), r);
      r.eq(&d, c.post_dump("this"), sizeof d, "driver motion");
      r.unused();
      motions++;
    }
  }
  {
    Inner in = inner(rec, {"wrtlx_ent", "wrix_winfo", "wrix_tis", "wrix_since", "wrix_upd", "wrix_usend"});
    for (const ts::Call& c : rec.calls("wri_refresh")) {
      if (!batch_size(c)) continue;
      Replay r(k, c, img);
      in.fill(r, c);
      r.now = pre_at<double>(c, "now");
      WallRunIdleLocal d = state<WallRunIdleLocal>(c.pre_dump("drv"));
      IdleRefresh(d, r);
      r.eq(&d, c.post_dump("drv"), sizeof d, "driver refresh");
      r.unused();
      refreshes++;
    }
  }
  {
    Inner in = inner(rec, {"wrtlx_resolve", "wrtlx_ent", "wrtlx_attach", "wrix_panim"});
    for (const ts::Call& c : rec.calls("wrip_enter")) {
      Replay r(k, c, img);
      in.fill(r, c);
      WallRunIdleRemote p = state<WallRunIdleRemote>(c.pre_dump("this"));
      IdleProcEnter(p, state<WallRunIdleRequest>(c.pre_dump("req")), r);
      r.eq(&p, c.post_dump("this"), sizeof p, "processor OnEnter");
      r.unused();
      p_enters++;
    }
  }
  {
    Inner in = inner(rec, {"wrix_nearend", "wrix_panim"});
    for (const ts::Call& c : rec.calls("wrip_anim")) {
      if (!batch_size(c)) continue;
      Replay r(k, c, img);
      in.fill(r, c);
      WallRunIdleRemote p = state<WallRunIdleRemote>(c.pre_dump("proc"));
      IdleProcAnim(p, r);
      r.eq(&p, c.post_dump("proc"), sizeof p, "processor anim");
      r.unused();
      anims++;
    }
  }
  {
    Inner in = inner(rec, {"wrtlx_ent"});
    for (const ts::Call& c : rec.calls("wrip_frame")) {
      if (!batch_size(c)) continue;
      Replay r(k, c, img);
      in.fill(r, c);
      WallRunIdleRemote p = state<WallRunIdleRemote>(c.pre_dump("proc"));
      IdleProcFrame(p, r);
      r.eq(&p, c.post_dump("proc"), sizeof p, "processor frame");
      r.unused();
      frames++;
    }
  }
  std::printf("%s: %zu driver OnEnter, %zu CheckTransitions (%zu exit), %zu OnExit, %zu motions, %zu refreshes, "
              "%zu processor OnEnter, %zu anim, %zu frame batches, %llu checks\n",
              dir.c_str(), enters, cts, ct_exits, exits, motions, refreshes, p_enters, anims, frames,
              (unsigned long long)(k.checked - before));
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallrun_idle_replay"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0;
  for (const std::string& d : dirs) n += session(k, d);
  if (!n) {
    std::printf("no wall run Idle recordings\n");
    return 1;
  }
  return k.report();
}
