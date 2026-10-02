// Recorded check of HeroStateWallRunAnimEntry (the wrae_/wrael_/wraex_ hooks, with the wall run base's wrtlx_ and
// the re-entry's wrjx_rw_ hooks): the processor's OnEnter 0x140e870, motion 0x140f110 and frame batch 0x140ed90,
// the driver's OnEnter 0x140f740, CheckTransitions 0x140f960, OnExit 0x140fad0, update batch 0x140fd90, refresh
// batch 0x1410030 and event 0x1410100. Each recorded call runs through the port from its entry state; the engine
// calls are answered from the calls the game made inside it (per hook, in call order) and their arguments
// checked, and the state at return is compared. Calls without a hook (the mover flags, [cache+0xa8], the ability
// unlock, [cache+0x2d8], the mover manager's exit) are not checked.
// Usage: wallrun_animentry_replay <recordings dir> <test set file> [session dir]
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <memory>

#include "../ledge/common.h"
#include "msm2/wallrun_animentry.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;
using ledgetest::opt_dump;

namespace {

constexpr uint64_t kEventCallback = 0x14100f0;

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

struct Replay final : WallRunAnimEntryCalls, WallRunAnimEntryLocalCalls {
  ts::Checker& k;
  const ts::Call& outer;
  uint64_t img;
  std::map<std::string, std::deque<const ts::Call*>> q;
  std::vector<const ts::Call*> taken;
  std::span<const uint8_t> cptrs, froot;
  uint64_t inobj = 0;
  uint8_t cam[0x60]{}, camb[0x10]{};
  const Mat4* am = nullptr;
  float scale_z = 0;
  // vf20 0x140eac0 tail-jumps to 0xf331d0, so its wall info has the return address of vf20's caller: the base
  // OnEnter's call (0x14138a7) is outside wraex_winfo's callers and not recorded.
  bool unrecorded_winfo = false;
  std::deque<WallRunAnimEntry> remotes;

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
      uint64_t n = std::count_if(left.begin(), left.end(), [&](const ts::Call* c) { return !nested(c); });
      k.eq_bytes(span_of(&n, 8), span_of("\0\0\0\0\0\0\0\0", 8), ("calls the port did not make: " + h).c_str(),
                 outer.frame);
    }
  }
  uint64_t cache_ptr(uint32_t off) { return ts::at<uint64_t>(cptrs, off - 0x50); }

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
  const Mat4* ActorMatrix() override { return am; }
  float AnimLength() override { return take("wraex_alen").post_regs().xmm_f(0); }
  float AnimTime() override { return take("wraex_atime").post_regs().xmm_f(0); }
  float ActorEvent(uint32_t hash) override {
    const ts::Call& c = take("wraex_aevent");
    eq_u32(hash, c.pre_regs().rdx, "actor event hash");
    return c.post_regs().xmm_f(0);
  }
  float HandReach() override { return take("wraex_reach").post_regs().xmm_f(0); }

  // WallRunAnimEntryCalls.
  void MoverWallAttach(uint32_t handle) override {
    eq_u32(handle, take("wrtlx_attach").pre_regs().r8, "mover wall attach handle");
  }
  void MoverFlagsSet() override {}
  void ExitA8() override {}
  void MoverWallDetach() override {}
  void MoverFlagsClear() override {}
  float ActorScaleZ() override { return scale_z; }
  void WallInfo(const Vec3& n, const Vec3& v) override {
    if (unrecorded_winfo) {
      unrecorded_winfo = false;
      return;
    }
    const ts::Call& c = take("wraex_winfo");
    eq(&n, c.pre_dump("n"), 12, "wall info normal");
    eq(&v, c.pre_dump("v"), 12, "wall info dir");
    k.eq_bytes(span_of(&c.pre_regs().r9, 8), span_of("\0\0\0\0\0\0\0\0", 8), "wall info 4th", outer.frame);
  }
  void AnimRequest(uint32_t anim) override { eq_u32(anim, take("wraex_animreq").pre_regs().r8, "anim request"); }
  launch::RootDelta FrameRoot() override {
    launch::RootDelta r;
    std::memcpy(&r, froot.data(), sizeof r);
    return r;
  }
  void PlayingClip(float* length, float* phase) override {
    std::span<const uint8_t> c = take("wraex_clip").post_dump("c");
    *phase = ts::at<float>(c, 0);
    *length = ts::at<float>(c, 0x10);
  }
  launch::RootDelta Root(float t0, float t1) override {
    const ts::Call& c = take("wraex_root");
    eq_f(t0, c.pre_regs().xmm_f(2), "root t0");
    eq_f(t1, c.pre_regs().xmm_f(3), "root t1");
    launch::RootDelta r;
    std::memcpy(&r, c.post_dump("out").data() + 4, sizeof r);
    return r;
  }
  void Move(const Vec3& disp, const Vec3& facing) override {
    const ts::Call& c = take("wraex_move");
    eq(&disp, c.pre_dump("d"), 12, "move displacement");
    eq(&facing, c.pre_dump("f"), 12, "move facing");
    eq_u32(0, uint8_t(c.pre_regs().r9), "move 4th");
  }

  // WallRunAnimEntryLocalCalls: the base OnEnter, input and exit.
  float TimeInState() override { return take("wrtlx_tis").post_regs().xmm_f(0); }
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

  // The driver's own calls.
  Vec3 CameraPoint() override { return post_at<Vec3>(take("wraex_campt"), "m", 0x30); }
  void CameraBack(const Vec3& back) override {
    std::memcpy(camb, &back, 12);
    std::memset(camb + 12, 0, 2);
  }
  float Clearance() override { return take("wrtlx_clear").post_regs().xmm_f(0); }
  void Feet(const Vec3& v) override {
    if (!cache_ptr(0xf0)) return;
    eq(&v, take("wrtlx_feet_a").pre_dump("v"), 12, "feet a");
    eq(&v, take("wrtlx_feet_b").pre_dump("v"), 12, "feet b");
    eq(&v, take("wrtlx_feet_c").pre_dump("v"), 12, "feet c");
  }
  void RegisterEvent() override {
    eq_u32(kEventCallback, pre_at<uint64_t>(take("wraex_events"), "desc") - img, "event callback");
  }
  void CameraHintClear() override {
    if (cache_ptr(0x108)) std::memset(camb, 0, 12);
  }
  void ManagerExit(float) override {}
  void CameraMove(const Vec3& target) override {
    const ts::Call& c = take("wraex_cammove");
    eq_u32(0, uint8_t(c.pre_regs().rdx), "camera move 2nd");
    eq(&target, c.pre_dump("t"), 12, "camera move target");
  }
  const WallRunAnimEntry& Remote() override {
    const ts::Call& c = take_first("wraex_comp", "wraex_comp2");
    std::memcpy(&remotes.emplace_back(), c.post_dump("proc").data(), sizeof(WallRunAnimEntry));
    return remotes.back();
  }
  float RemoteTimeInPhase() override {
    const ts::Call& c = take("wraex_tip");
    eq_u32(0, c.pre_regs().rdx, "time in phase 2nd");
    return c.post_regs().xmm_f(0);
  }
  float TmF7d4() override { return take("wraex_f7d4").post_regs().xmm_f(0); }
  bool Fall() override {
    const ts::Call& c = take("wraex_fall");
    const Vec3 zero = {0.0f, 0.0f, 0.0f};
    eq(&zero, c.pre_dump("v"), 12, "fall velocity");
    eq_u32(1, uint8_t(c.pre_regs().r8), "fall 3rd");
    eq_u32(0, uint8_t(c.pre_regs().r9), "fall 4th");
    return uint8_t(c.post_regs().rax);
  }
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
  if (!rec.hook_by_name("wrae_motion")) {
    std::printf("%s: no AnimEntry hooks\n", dir.c_str());
    return 0;
  }
  const uint64_t before = k.checked;
  const uint64_t img = rec.image_base;
  auto probe = std::make_unique<WallRunProbe>();
  auto load_probe = [&](const ts::Call& c) -> const WallRunProbe& {
    std::span<const uint8_t> w = opt_dump(c, 0, "wall");
    if (w.empty()) Replay::no("without the probe");
    std::memcpy(reinterpret_cast<uint8_t*>(probe.get()) + 0x11b0, w.data(), w.size());
    return *probe;
  };
  auto actor = [](Replay& r, const ts::Call& c, Mat4& m) {
    std::span<const uint8_t> am = opt_dump(c, 0, "am");
    if (am.empty()) return;
    std::memcpy(&m, am.data(), sizeof m);
    r.am = &m;
    if (am.size() >= 0x7c) r.scale_z = ts::at<float>(am, 0x78);
  };

  size_t enters = 0, motions = 0, frames = 0, d_enters = 0, cts = 0, ct_exits = 0, d_exits = 0, updates = 0,
         refreshes = 0, events = 0;
  {
    Inner in = inner(rec, {"wrtlx_resolve", "wrtlx_ent", "wrtlx_attach", "wraex_winfo", "wraex_animreq"});
    for (const ts::Call& c : rec.calls("wrae_enter")) {
      Replay r(k, c, img);
      in.fill(r, c);
      alignas(16) Mat4 m;
      actor(r, c, m);
      r.unrecorded_winfo = true;
      WallRunAnimEntry p = state<WallRunAnimEntry>(c.pre_dump("this"));
      AnimEntryOnEnter(p, state<WallRunAnimEntryRequest>(c.pre_dump("req")), r);
      r.eq(&p, c.post_dump("this"), sizeof p, "processor OnEnter");
      r.unused();
      enters++;
    }
  }
  {
    Inner in = inner(rec, {"wraex_alen", "wraex_aevent", "wraex_atime", "wraex_reach", "wraex_clip", "wraex_root",
                           "wraex_move"});
    for (const ts::Call& c : rec.calls("wrae_motion")) {
      Replay r(k, c, img);
      in.fill(r, c);
      alignas(16) Mat4 m;
      actor(r, c, m);
      r.froot = c.pre_dump("froot");
      WallRunAnimEntry p = state<WallRunAnimEntry>(c.pre_dump("this"));
      AnimEntryMotion(p, c.pre_regs().xmm_f(1), r);
      r.eq(&p, c.post_dump("this"), sizeof p, "processor motion");
      r.unused();
      motions++;
    }
  }
  {
    Inner in = inner(rec, {"wrtlx_ent", "wraex_winfo"});
    for (const ts::Call& c : rec.calls("wrae_frame")) {
      if (!batch_size(c)) continue;
      Replay r(k, c, img);
      in.fill(r, c);
      WallRunAnimEntry p = state<WallRunAnimEntry>(c.pre_dump("proc"));
      AnimEntryRefresh(p, r);
      r.eq(&p, c.post_dump("proc"), sizeof p, "processor frame");
      r.unused();
      frames++;
    }
  }
  {
    Inner in = inner(rec, {"wrtlx_tis", "wrtlx_inentry", "wrtlx_analog", "wrtlx_stick", "wrtlx_lock",
                           "wrtlx_resolve", "wrtlx_ent", "wrtlx_probeset", "wraex_campt", "wrtlx_clear",
                           "wrtlx_feet_a", "wrtlx_feet_b", "wrtlx_feet_c", "wraex_events"});
    for (const ts::Call& c : rec.calls("wrael_enter")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.cptrs = c.pre_dump("cptrs");
      r.inobj = pre_at<uint64_t>(c, "inobj");
      std::span<const uint8_t> cam = opt_dump(c, 0, "cam"), camb = opt_dump(c, 0, "camb");
      if (cam.empty() || camb.empty()) Replay::no("driver OnEnter without the camera");
      std::memcpy(r.cam, cam.data(), sizeof r.cam);
      std::memcpy(r.camb, camb.data(), sizeof r.camb);
      WallRunAnimEntryLocal d = state<WallRunAnimEntryLocal>(c.pre_dump("this"));
      AnimEntryDriverOnEnter(d, state<WallRunAnimEntryRequest>(c.pre_dump("req")), r);
      r.eq(&d, c.post_dump("this"), sizeof d, "driver OnEnter");
      r.eq(r.cam, c.post_dump("cam"), sizeof r.cam, "driver OnEnter camera +0x80..+0xdf");
      r.eq(r.camb, c.post_dump("camb"), sizeof r.camb, "driver OnEnter camera +0x13c..+0x14b");
      r.unused();
      d_enters++;
    }
  }
  {
    Inner in = inner(rec, {"wraex_comp", "wraex_comp2", "wraex_tip", "wraex_f7d4", "wraex_fall", "wrjx_rw_set",
                           "wrjx_rw_up", "wrjx_rw_req"});
    for (const ts::Call& c : rec.calls("wrael_ct")) {
      Replay r(k, c, img);
      in.fill(r, c);
      WallRunReentryTm tm;
      tm.dir = pre_at<Vec3>(c, "tmdir");
      tm.time = pre_at<float>(c, "tmdir", 12);
      const WallRunProbe& W = load_probe(c);
      WallRunAnimEntryLocal d = state<WallRunAnimEntryLocal>(c.pre_dump("this"));
      const bool got = AnimEntryDriverCheckTransitions(d, W, tm, r);
      r.eq_u32(got, uint8_t(c.post_regs().rax), "CheckTransitions result");
      r.eq(&d, c.post_dump("this"), sizeof d, "driver CheckTransitions");
      r.unused();
      cts++, ct_exits += got;
    }
  }
  {
    Inner in = inner(rec, {"wrtlx_bexit"});
    for (const ts::Call& c : rec.calls("wrael_exit")) {
      if (!c.post) Replay::no("driver OnExit recorded without its return");
      Replay r(k, c, img);
      in.fill(r, c);
      r.cptrs = c.pre_dump("cptrs");
      std::span<const uint8_t> camb = opt_dump(c, 0, "camb");
      if (!camb.empty()) std::memcpy(r.camb, camb.data(), sizeof r.camb);
      AnimEntryDriverOnExit(r);
      if (!camb.empty()) r.eq(r.camb, c.post_dump("camb"), sizeof r.camb, "driver OnExit camera +0x13c..+0x14b");
      r.unused();
      d_exits++;
    }
  }
  {
    Inner in = inner(rec, {"wraex_alen", "wraex_aevent"});
    for (const ts::Call& c : rec.calls("wrael_update")) {
      if (!batch_size(c)) continue;
      Replay r(k, c, img);
      in.fill(r, c);
      const WallRunProbe& W = load_probe(c);
      WallRunAnimEntryLocal d = state<WallRunAnimEntryLocal>(c.pre_dump("drv"));
      AnimEntryDriverUpdate(d, W, r);
      r.eq(&d, c.post_dump("drv"), sizeof d, "driver update");
      r.unused();
      updates++;
    }
  }
  {
    Inner in = inner(rec, {"wrtlx_ent"});
    for (const ts::Call& c : rec.calls("wrael_refresh")) {
      if (!batch_size(c)) continue;
      Replay r(k, c, img);
      in.fill(r, c);
      WallRunAnimEntryLocal d = state<WallRunAnimEntryLocal>(c.pre_dump("drv"));
      AnimEntryDriverRefresh(d, r);
      r.eq(&d, c.post_dump("drv"), sizeof d, "driver refresh");
      r.unused();
      refreshes++;
    }
  }
  {
    Inner in = inner(rec, {"wraex_alen", "wraex_atime", "wraex_reach", "wraex_cammove"});
    for (const ts::Call& c : rec.calls("wrael_event")) {
      Replay r(k, c, img);
      in.fill(r, c);
      alignas(16) Mat4 m;
      actor(r, c, m);
      WallRunAnimEntryLocal d = state<WallRunAnimEntryLocal>(c.pre_dump("this"));
      AnimEntryDriverEvent(d, c.pre_regs().xmm_f(1), r);
      r.eq(&d, c.post_dump("this"), sizeof d, "driver event");
      r.unused();
      events++;
    }
  }
  std::printf("%s: %zu processor OnEnter, %zu motions, %zu frame batches, %zu driver OnEnter, %zu CheckTransitions "
              "(%zu exit), %zu driver OnExit, %zu updates, %zu refreshes, %zu events, %llu checks\n",
              dir.c_str(), enters, motions, frames, d_enters, cts, ct_exits, d_exits, updates, refreshes, events,
              (unsigned long long)(k.checked - before));
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallrun_animentry_replay"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0;
  for (const std::string& d : dirs) n += session(k, d);
  if (!n) {
    std::printf("no AnimEntry recordings\n");
    return 1;
  }
  return k.report();
}
