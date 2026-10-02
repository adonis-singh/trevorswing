// Recorded check of HeroStateWallRunRangedEntry (the wrre_/wrrel_/wrrex_ hooks): the processor's OnEnter 0x1346820,
// OnExit 0x1346b90, batch 1 0x1346c10, batch 2 0x1346d30 and events 0x1347190 / 0x13471c0, the driver's OnEnter
// 0x1348100, CheckTransitions 0x13481a0, OnExit 0x1348260 and batch 0x1348300. Each recorded call runs through the
// port from its entry state; the engine calls are answered from the calls the game made inside it (per hook, in call
// order) and their arguments checked, and the state at return is compared. Calls without a hook (the mover flags
// and wall detach, the clip release 0x28cc150, the WallHunter's exit) are not checked.
// Usage: wallrun_rangedentry_replay <recordings dir> <test set file> [session dir]
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>

#include "../ledge/common.h"
#include "msm2/wallrun_rangedentry.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;
using ledgetest::opt_dump;

namespace {

constexpr uint64_t kEventCallbacks[] = {0x1347190, 0x13471c0};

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

struct Replay final : WallRunRangedEntryCalls, WallRunRangedEntryLocalCalls {
  ts::Checker& k;
  const ts::Call& outer;
  uint64_t img;
  std::map<std::string, std::deque<const ts::Call*>> q;
  std::vector<const ts::Call*> taken;
  std::span<const uint8_t> cptrs, gbits, groot;
  uint64_t clip = 0, hunter = 0;
  uint8_t cam[8]{};
  // A request restarts the layer: its root position (graph +0x5c4) reads 0 until the next graph update
  // (swing_hang 10440: the clip 2 motion's scale is 0 on the request frame).
  bool requested = false;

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
  uint64_t cache_ptr(uint32_t off) {
    if (cptrs.empty()) no("cache pointers in a call whose hook does not dump them");
    return ts::at<uint64_t>(cptrs, off - 0x50);
  }

  // Both sides.
  uint32_t ResolveHandle(uint64_t ref) override {
    const ts::Call& c = take("wrrex_resolve");
    eq(&ref, c.pre_dump("ref"), 8, "resolve ref");
    return post_at<uint32_t>(c, "h");
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* s) override {
    const ts::Call& c = take("wrrex_ent");
    eq(&handle, c.pre_dump("h"), 4, "wall transform handle");
    if (!c.post_regs().rax) return false;
    std::span<const uint8_t> xf = opt_dump(c, 1, "xf");
    if (xf.empty()) return false;
    std::memcpy(m, xf.data(), 64);
    std::memcpy(s, xf.data() + 0x70, 12);
    return true;
  }

  // WallRunRangedEntryCalls.
  void MoverFlagsSet() override {}
  void MoverFlagsClear() override {}
  void MoverWallAttach(uint32_t handle) override {
    eq_u32(handle, take("wrrex_attach").pre_regs().r8, "mover wall attach handle");
  }
  void MoverWallDetach() override {}
  void BaseExit() override { take("wrrex_bexit"); }
  bool ClipLength(uint32_t anim, float* length) override {
    const ts::Regs& b = take("wrrex_bind").pre_regs();
    eq_u32(anim, b.r8, "clip bind anim");
    eq_u32(0, b.r9, "clip bind 4th");
    const ts::Call& c = take("wrrex_clip");
    clip = c.post_regs().rax;
    if (!clip) return false;
    *length = post_at<float>(c, "len");
    return true;
  }
  float ConfigRange(uint32_t, uint32_t hash) override {
    const ts::Call& c = take("wrrex_range");
    k.eq_bytes(span_of(&clip, 8), span_of(&c.pre_regs().rdx, 8), "range clip", outer.frame);
    eq_u32(hash, c.pre_regs().r8, "range hash");
    return c.post_regs().xmm_f(0);
  }
  void AnimRequest(uint32_t anim) override {
    const ts::Regs& r = take("wrrex_animreq").pre_regs();
    eq_u32(anim, r.r8, "anim request");
    eq_u32(0, r.r9, "anim request 4th");
    requested = true;
  }
  void AnimRate(float rate) override {
    const ts::Regs& r = take("wrrex_rate").pre_regs();
    eq_f(rate, r.xmm_f(1), "anim rate");
    eq_u32(0, r.r8, "anim rate 3rd");
  }
  void RegisterEvents() override {
    for (const uint64_t fn : kEventCallbacks) {
      std::span<const uint8_t> d = take("wrrex_events").pre_dump("desc");
      eq_u32(fn, ts::at<uint64_t>(d, 0) - img, "event callback");
      eq_u32(0x10101, ts::at<uint32_t>(d, 0x28), "event flags");
    }
  }
  Vec3 ActorPosition() override { return post_at<Vec3>(take("wrrex_pos"), "pos"); }
  float LayerTime() override {
    const ts::Call& c = take("wrrex_layer");
    eq_u32(0, c.pre_regs().rdx, "layer time layer");
    return c.post_regs().xmm_f(0);
  }
  bool GraphA0Bit() override { return ts::at<uint8_t>(gbits, 0) & 1; }
  bool GraphA8Bit() override { return ts::at<uint8_t>(gbits, 8) & 1; }
  bool Warp(const anim::WarpRequest& r, Vec3* disp, Vec3* facing) override {
    const ts::Call& c = take("wrrex_warp");
    k.eq_bytes(span_of("\0\0\0\0\0\0\0\0", 8), span_of(&c.pre_regs().r9, 8), "warp ratio", outer.frame);
    eq(&r, c.pre_dump("req"), sizeof r, "warp request");
    *disp = post_at<Vec3>(c, "disp");
    *facing = post_at<Vec3>(c, "dir");
    return uint8_t(c.post_regs().rax);
  }
  Vec3 LayerRoot(float t0, float t1) override {
    const ts::Call& c = take("wrrex_root");
    eq_f(t0, c.pre_regs().xmm_f(2), "root t0");
    eq_f(t1, c.pre_regs().xmm_f(3), "root t1");
    return post_at<Vec3>(c, "out", 0x14);
  }
  Vec3 LayerRootPosition() override { return requested ? Vec3{} : ts::at<Vec3>(groot, 0x5c4 - 0x54c); }
  Vec3 FrameRootTranslation() override { return ts::at<Vec3>(groot, 0); }
  void Move(const Vec3& disp, const Vec3& facing, bool warped) override {
    const ts::Call& c = take("wrrex_move");
    eq(&disp, c.pre_dump("d"), 12, "move displacement");
    eq(&facing, c.pre_dump("f"), 12, "move facing");
    eq_u32(warped, uint8_t(c.pre_regs().r9), "move warped");
    eq_u32(0, pre_at<uint8_t>(c, "stk"), "move 5th");
  }
  // 0x1347f40 also reads the layer time and drops it.
  bool WebLines() override {
    if (!cache_ptr(0x50) || !cache_ptr(0x2e8)) return false;
    take("wrrex_layer");
    return true;
  }
  void StartLine(uint32_t* line, int hand) override {
    const ts::Call& c = take("wrrex_lstart");
    eq_u32(uint32_t(cache_ptr(0x2e8)), c.pre_regs().rcx, "line start lines");
    eq_u32(3, c.pre_regs().r8, "line start kind");
    eq_u32(hand, c.pre_regs().r9, "line start hand");
    const uint8_t zero[0x18]{};
    eq(zero, c.pre_dump("stk"), sizeof zero, "line start 5th..7th");
    *line = post_at<uint32_t>(c, "id");
  }
  void AimLine(uint32_t line, uint32_t entity, const Vec3& point) override {
    const ts::Call& c = take("wrrex_ltarget");
    eq_u32(uint32_t(cache_ptr(0x2e8)), c.pre_regs().rcx, "line target lines");
    eq_u32(line, c.pre_regs().rdx, "line target id");
    eq_u32(entity, c.pre_regs().r8, "line target entity");
    eq(&point, c.pre_dump("p"), 12, "line target point");
    eq_u32(0, pre_at<uint8_t>(c, "stk"), "line target 5th");
  }
  void ReleaseLine(uint32_t* line) override {
    const ts::Call& c = take("wrrex_lrelease");
    eq_u32(uint32_t(cache_ptr(0x2e8)), c.pre_regs().rcx, "line release lines");
    eq_u32(0, c.pre_regs().r8, "line release 3rd");
    eq_u32(0, c.pre_regs().r9, "line release 4th");
    *line = 0;  // 0xab25e0 with its 4th argument 0 clears the id
  }

  // WallRunRangedEntryLocalCalls.
  void CameraEnter() override {
    const uint32_t one = 1, two = 2;
    std::memcpy(cam, &one, 4);
    std::memcpy(cam + 4, &two, 4);
  }
  bool TryWallRun(uint32_t flags) override {
    const ts::Call& c = take("wrrex_wallrun");
    eq_u32(flags, c.pre_regs().rdx, "wall run flags");
    eq_u32(0, c.pre_regs().r8, "wall run 3rd");
    eq_u32(0, c.pre_regs().r9, "wall run 4th");
    eq_u32(0, pre_at<uint32_t>(c, "stk"), "wall run 5th");
    return uint8_t(c.post_regs().rax);
  }
  bool TryFall() override {
    const ts::Call& c = take("wrrex_fall");
    const Vec3 zero = {0.0f, 0.0f, 0.0f};
    eq(&zero, c.pre_dump("v"), 12, "fall velocity");
    eq_u32(1, uint8_t(c.pre_regs().r8), "fall 3rd");
    eq_u32(0, uint8_t(c.pre_regs().r9), "fall 4th");
    return uint8_t(c.post_regs().rax);
  }
  void BaseLocalExit() override { take("wrrex_blexit"); }
  void CameraExit() override {
    const uint64_t cm = cache_ptr(0x108);
    if (!cm) return;
    const ts::Regs& r = take("wrrex_camexit").pre_regs();
    const uint64_t obj = cm + 0x3a8;
    k.eq_bytes(span_of(&obj, 8), span_of(&r.rcx, 8), "camera exit object", outer.frame);
    eq_u32(1, uint8_t(r.rdx), "camera exit flag");
  }
  void HunterExit() override {}
  void WallInfo(const Vec3& n, const Vec3& up) override {
    const ts::Call& c = take("wrrex_winfo");
    eq(&n, c.pre_dump("n"), 12, "wall info normal");
    eq(&up, c.pre_dump("up"), 12, "wall info up");
    k.eq_bytes(span_of("\0\0\0\0\0\0\0\0", 8), span_of(&c.pre_regs().r9, 8), "wall info 4th", outer.frame);
  }
  void HunterNormal(const Vec3& n) override {
    if (!hunter) return;
    const ts::Call& c = take("wrrex_hunter");
    k.eq_bytes(span_of(&hunter, 8), span_of(&c.pre_regs().rcx, 8), "hunter object", outer.frame);
    eq(&n, c.pre_dump("n"), 12, "hunter normal");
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
  if (!rec.hook_by_name("wrre_update")) {
    std::printf("%s: no RangedEntry hooks\n", dir.c_str());
    return 0;
  }
  const uint64_t before = k.checked;
  const uint64_t img = rec.image_base;

  size_t enters = 0, exits = 0, updates = 0, refreshes = 0, events = 0, d_enters = 0, cts = 0, ct_exits = 0,
         d_exits = 0, d_frames = 0;
  {
    Inner in = inner(rec, {"wrrex_resolve", "wrrex_ent", "wrrex_attach", "wrrex_bind", "wrrex_clip", "wrrex_range",
                           "wrrex_pos", "wrrex_animreq", "wrrex_rate", "wrrex_events"});
    for (const ts::Call& c : rec.calls("wrre_enter")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.cptrs = c.pre_dump("cptrs");
      WallRunRangedEntry p = state<WallRunRangedEntry>(c.pre_dump("this"));
      RangedEntryOnEnter(p, state<WallRunRangedEntryData>(c.pre_dump("req")), r);
      r.eq(&p, c.post_dump("this"), sizeof p, "processor OnEnter");
      r.unused();
      enters++;
    }
  }
  {
    Inner in = inner(rec, {"wrrex_bexit", "wrrex_layer", "wrrex_lrelease"});
    for (const ts::Call& c : rec.calls("wrre_exit")) {
      if (!c.post) Replay::no("processor OnExit recorded without its return");
      Replay r(k, c, img);
      in.fill(r, c);
      r.cptrs = c.pre_dump("cptrs");
      WallRunRangedEntry p = state<WallRunRangedEntry>(c.pre_dump("this"));
      RangedEntryOnExit(p, r);
      r.eq(&p, c.post_dump("this"), sizeof p, "processor OnExit");
      r.unused();
      exits++;
    }
  }
  {
    Inner in = inner(rec, {"wrrex_animreq", "wrrex_layer", "wrrex_warp", "wrrex_root", "wrrex_pos", "wrrex_move",
                           "wrrex_lstart", "wrrex_ltarget", "wrrex_lrelease"});
    for (const ts::Call& c : rec.calls("wrre_update")) {
      if (!batch_size(c)) continue;
      Replay r(k, c, img);
      in.fill(r, c);
      r.cptrs = c.pre_dump("cptrs");
      r.gbits = c.pre_dump("gbits");
      r.groot = c.pre_dump("groot");
      WallRunRangedEntry p = state<WallRunRangedEntry>(c.pre_dump("proc"));
      RangedEntryUpdate(p, r);
      r.eq(&p, c.post_dump("proc"), sizeof p, "processor batch 1");
      r.unused();
      updates++;
    }
  }
  {
    Inner in = inner(rec, {"wrrex_ent"});
    for (const ts::Call& c : rec.calls("wrre_refresh")) {
      if (!batch_size(c)) continue;
      Replay r(k, c, img);
      in.fill(r, c);
      WallRunRangedEntry p = state<WallRunRangedEntry>(c.pre_dump("proc"));
      RangedEntryRefresh(p, r);
      r.eq(&p, c.post_dump("proc"), sizeof p, "processor batch 2");
      r.unused();
      refreshes++;
    }
  }
  for (const ts::Call& c : rec.calls("wrre_ev")) {
    Replay r(k, c, img);
    WallRunRangedEntry p = state<WallRunRangedEntry>(c.pre_dump("this"));
    RangedEntryLineEvent(p, pre_at<int>(c, "value"));
    r.eq(&p, c.post_dump("this"), sizeof p, "processor line event");
    events++;
  }
  for (const ts::Call& c : rec.calls("wrre_evend")) {
    Replay r(k, c, img);
    WallRunRangedEntry p = state<WallRunRangedEntry>(c.pre_dump("this"));
    RangedEntryLineEventEnd(p);
    r.eq(&p, c.post_dump("this"), sizeof p, "processor line event end");
    events++;
  }
  {
    Inner in = inner(rec, {"wrrex_resolve"});
    for (const ts::Call& c : rec.calls("wrrel_enter")) {
      Replay r(k, c, img);
      in.fill(r, c);
      std::span<const uint8_t> cam = opt_dump(c, 0, "cam");
      if (cam.empty()) Replay::no("driver OnEnter without the camera");
      std::memcpy(r.cam, cam.data(), sizeof r.cam);
      WallRunRangedEntryLocal d = state<WallRunRangedEntryLocal>(c.pre_dump("this"));
      RangedEntryLocalOnEnter(d, state<WallRunRangedEntryData>(c.pre_dump("req")), r);
      r.eq(&d, c.post_dump("this"), sizeof d, "driver OnEnter");
      r.eq(r.cam, c.post_dump("cam"), sizeof r.cam, "driver OnEnter camera +0x80..+0x87");
      r.unused();
      d_enters++;
    }
  }
  {
    Inner in = inner(rec, {"wrrex_proc", "wrrex_layer", "wrrex_wallrun", "wrrex_fall"});
    for (const ts::Call& c : rec.calls("wrrel_ct")) {
      Replay r(k, c, img);
      in.fill(r, c);
      const WallRunRangedEntryLocal d = state<WallRunRangedEntryLocal>(c.pre_dump("this"));
      const WallRunRangedEntry p = state<WallRunRangedEntry>(r.take("wrrex_proc").post_dump("p"));
      const bool got = RangedEntryCheckTransitions(d, p, r, r);
      r.eq_u32(got, uint8_t(c.post_regs().rax), "CheckTransitions result");
      r.unused();
      cts++, ct_exits += got;
    }
  }
  {
    Inner in = inner(rec, {"wrrex_blexit", "wrrex_camexit"});
    for (const ts::Call& c : rec.calls("wrrel_exit")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.cptrs = c.pre_dump("cptrs");
      RangedEntryLocalOnExit(r);
      r.unused();
      d_exits++;
    }
  }
  {
    Inner in = inner(rec, {"wrrex_ent", "wrrex_winfo", "wrrex_hunter"});
    for (const ts::Call& c : rec.calls("wrrel_frame")) {
      if (!batch_size(c)) continue;
      Replay r(k, c, img);
      in.fill(r, c);
      r.hunter = pre_at<uint64_t>(c, "hunter");
      const WallRunRangedEntryLocal d = state<WallRunRangedEntryLocal>(c.pre_dump("drv"));
      RangedEntryDriverFrame(d, r);
      r.eq(&d, c.post_dump("drv"), sizeof d, "driver batch");
      r.unused();
      d_frames++;
    }
  }
  std::printf("%s: %zu/%zu processor OnEnter/OnExit, %zu batch 1, %zu batch 2, %zu events, %zu driver OnEnter, %zu "
              "CheckTransitions (%zu exit), %zu driver OnExit, %zu driver batches, %llu checks\n",
              dir.c_str(), enters, exits, updates, refreshes, events, d_enters, cts, ct_exits, d_exits, d_frames,
              (unsigned long long)(k.checked - before));
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallrun_rangedentry_replay"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0;
  for (const std::string& d : dirs) n += session(k, d);
  if (!n) {
    std::printf("no RangedEntry recordings\n");
    return 1;
  }
  return k.report();
}
