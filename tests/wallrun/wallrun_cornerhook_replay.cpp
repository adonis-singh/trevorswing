// Recorded check of HeroStateWallRunCornerHook (the ch_/chl_/chx_ hooks): the processor's OnEnter 0x14158e0, OnExit
// 0x1415b40 and motion 0x14160a0, the driver's OnEnter 0x1416550, CheckTransitions 0x14165b0 and camera batch
// 0x1416860. Each recorded call runs through the port from its entry state; the engine calls are answered from the
// calls the game made inside it (per hook, in call order) and their arguments checked, and the state at return is
// compared. Calls without a hook (the mover flags, the base exits, [cache+0xa8], the camera's corner flag) are not
// checked. Usage: wallrun_cornerhook_replay <recordings dir> <test set file> [session dir]
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>

#include "msm2/wallrun_cornerhook.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;

namespace {

constexpr uint64_t kJumpClass = 0xb245e90;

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

struct Replay final : WallRunCornerHookCalls, WallRunCornerHookLocalCalls {
  ts::Checker& k;
  const ts::Call& outer;
  uint64_t img;
  std::map<std::string, std::deque<const ts::Call*>> q;
  std::vector<const ts::Call*> taken;
  Mat4 actor{};
  bool has_actor = false;
  uint64_t c80 = 0, lines = 0;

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

  // Both sides.
  float TimeInState() override { return take("chx_time").post_regs().xmm_f(0); }

  // WallRunCornerHookCalls.
  const Mat4* ActorMatrix() override {
    if (!has_actor) no("actor matrix outside OnEnter");
    return &actor;
  }
  const void* ClipFind(uint32_t) override {
    const ts::Call& c = take("chx_clip");
    return c.post_regs().rax ? &c : nullptr;
  }
  float ClipLength(const void* clip) override { return post_at<float>(*static_cast<const ts::Call*>(clip), "len"); }
  float ConfigRange(const void* clip, uint32_t hash) override {
    const ts::Call& c = take("chx_range");
    eq_u32(uint32_t(static_cast<const ts::Call*>(clip)->post_regs().rax), c.pre_regs().rdx, "range clip");
    eq_u32(hash, c.pre_regs().r8, "range hash");
    return c.post_regs().xmm_f(0);
  }
  void AnimRequest(uint32_t anim) override { eq_u32(anim, take("chx_anim").pre_regs().r8, "anim request"); }
  void AnimRate(float rate) override { eq_f(rate, take("chx_rate").pre_regs().xmm_f(1), "anim rate"); }
  bool HasGraph() override { return true; }
  float LayerTime() override { return take("chx_layer").post_regs().xmm_f(0); }
  void A8Enter() override {}
  void A8Exit() override {}
  void MoverFlagsSet() override {}
  void MoverFlagsClear() override {}
  void BaseExit() override {}
  void Move(const Vec3& disp, const Vec3& facing) override {
    const ts::Call& c = take("chx_move");
    eq(&disp, c.pre_dump("disp"), 12, "move displacement");
    eq(&facing, c.pre_dump("face"), 12, "move facing");
  }
  bool HasCache80() override { return c80; }
  bool HasWebLines() override { return lines; }
  void LineStart(uint32_t* id, bool right) override {
    const ts::Call& c = take("chx_lstart");
    eq_u32(uint32_t(lines), c.pre_regs().rcx, "line start lines");
    eq_u32(1, c.pre_regs().r8, "line start kind");
    eq_u32(right, uint8_t(c.pre_regs().r9), "line start side");
    *id = post_at<uint32_t>(c, "id");
  }
  void LineTarget(uint32_t id, const Vec3& p) override {
    const ts::Call& c = take("chx_ltarget");
    eq_u32(id, c.pre_regs().rdx, "line target id");
    eq(&p, c.pre_dump("p"), 12, "line target point");
  }
  void LineRelease(uint32_t*) override {
    eq_u32(uint32_t(lines), take("chx_lrelease").pre_regs().rcx, "line release lines");
  }

  // WallRunCornerHookLocalCalls.
  bool TryWallRun() override {
    const ts::Call& c = take("chx_wallrun");
    eq_u32(0, c.pre_regs().rdx, "wall run flags");
    eq_u32(0, c.pre_regs().r8, "wall run direction");
    eq_u32(0, c.pre_regs().r9, "wall run anim");
    return uint8_t(c.post_regs().rax);
  }
  WallRunCornerData CornerJump() override {
    WallRunCornerData j{};
    std::span<const uint8_t> d = take("chx_cfg").post_dump("jump");
    j.time_to_peak = ts::at<float>(d, 0), j.jump_height = ts::at<float>(d, 4);
    return j;
  }
  float HeroGravity() override { return take("chx_grav").post_regs().xmm_f(0); }
  bool RequestJump(const state::FallData& j) override {
    const ts::Call& c = take("chx_jump");
    eq_u32(kJumpClass, c.pre_regs().rdx - img, "jump class");
    std::span<const uint8_t> d = c.pre_dump("data");
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&j);
    eq(p, d, 0x1d, "jump +0x00..+0x1c");
    eq(p + 0x21, d.subspan(0x21), 2, "jump +0x21..+0x22");
    eq(p + 0x24, d.subspan(0x24), 0x93 - 0x24, "jump +0x24..+0x92");
    eq(p + 0x94, d.subspan(0x94), 0x9a - 0x94, "jump +0x94..+0x99");
    eq_u32(p[0x9a] & 3, d[0x9a] & 3, "jump +0x9a bits 0..1");
    return uint8_t(c.post_regs().rax);
  }
  void BaseLocalExit() override {}
  void CameraCorner(bool) override {}
  Mat4 CameraMatrix() override { return post_at<Mat4>(take("chx_cammat"), "m"); }
  void CameraHint(const WallRunCornerCameraHint& h) override {
    const ts::Call& c = take("chx_cam");
    std::span<const uint8_t> d = c.pre_dump("hint");
    eq(&h, d, 0x38, "camera hint +0x00..+0x37");
    eq(&h.f40, d.subspan(0x40), 4, "camera hint +0x40");
  }
  void Unschedule() override { eq_u32(1, uint8_t(take("chx_unsched").pre_regs().rdx), "unschedule"); }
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

uint64_t session(ts::Checker& k, const std::string& dir) {
  ts::Recording rec = ts::Recording::load(dir);
  if (!rec.hook_by_name("ch_motion")) {
    std::printf("%s: no CornerHook hooks\n", dir.c_str());
    return 0;
  }
  const uint64_t before = k.checked;
  const uint64_t img = rec.image_base;

  size_t enters = 0, exits = 0, motions = 0, d_enters = 0, cts = 0, ct_exits = 0, cams = 0;
  {
    Inner in = inner(rec, {"chx_clip", "chx_range", "chx_anim", "chx_rate"});
    for (const ts::Call& c : rec.calls("ch_enter")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.actor = pre_at<Mat4>(c, "mat");
      r.has_actor = true;
      WallRunCornerHook p = state<WallRunCornerHook>(c.pre_dump("this"));
      const WallRunCornerHookData q = state<WallRunCornerHookData>(c.pre_dump("req"));
      CornerHookOnEnter(p, q, r);
      r.eq(&p, c.post_dump("this"), sizeof p, "OnEnter processor");
      r.unused();
      enters++;
    }
  }
  {
    Inner in = inner(rec, {"chx_layer", "chx_lrelease"});
    for (const ts::Call& c : rec.calls("ch_exit")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.lines = pre_at<uint64_t>(c, "lines");
      WallRunCornerHook p = state<WallRunCornerHook>(c.pre_dump("this"));
      CornerHookOnExit(p, r);
      r.eq(&p, c.post_dump("this"), sizeof p, "OnExit processor");
      r.unused();
      exits++;
    }
  }
  {
    Inner in = inner(rec, {"chx_time", "chx_move", "chx_layer", "chx_lstart", "chx_ltarget", "chx_lrelease"});
    for (const ts::Call& c : rec.calls("ch_motion")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.c80 = pre_at<uint64_t>(c, "c80");
      r.lines = pre_at<uint64_t>(c, "lines");
      WallRunCornerHook p = state<WallRunCornerHook>(c.pre_dump("this"));
      CornerHookMotion(p, c.pre_regs().xmm_f(1), r);
      r.eq(&p, c.post_dump("this"), sizeof p, "motion processor");
      r.unused();
      motions++;
    }
  }
  for (const ts::Call& c : rec.calls("chl_enter")) {
    Replay r(k, c, img);
    WallRunCornerHookLocal d = state<WallRunCornerHookLocal>(c.pre_dump("this"));
    CornerHookLocalOnEnter(d, state<WallRunCornerHookData>(c.pre_dump("req")), r);
    r.eq(&d, c.post_dump("this"), sizeof d, "driver OnEnter");
    d_enters++;
  }
  {
    Inner in = inner(rec, {"chx_proc", "chx_time", "chx_layer", "chx_wallrun", "chx_cfg", "chx_grav", "chx_jump"});
    for (const ts::Call& c : rec.calls("chl_ct")) {
      Replay r(k, c, img);
      in.fill(r, c);
      const WallRunCornerHookLocal d = state<WallRunCornerHookLocal>(c.pre_dump("this"));
      const WallRunCornerHook p = state<WallRunCornerHook>(r.take("chx_proc").post_dump("p"));
      const auto& jq = r.q["chx_jump"];
      const uint32_t type = jq.empty() ? 0 : pre_at<uint32_t>(*jq.front(), "data");
      const bool got = CornerHookCheckTransitions(d, p, type, r, r);
      r.eq_u32(got, uint8_t(c.post_regs().rax), "CheckTransitions result");
      r.unused();
      cts++, ct_exits += got;
    }
  }
  {
    Inner in = inner(rec, {"chx_time", "chx_cammat", "chx_cam", "chx_unsched"});
    for (const ts::Call& c : rec.calls("chl_batch")) {
      if (!c.post) Replay::no("camera batch recorded without its return (chl_batch post regs)");
      Replay r(k, c, img);
      in.fill(r, c);
      const uint32_t n = uint32_t(c.pre_regs().rdx);
      if (n > 1) Replay::no("camera batch over several drivers (the hook dumps the first)");
      if (n) {
        WallRunCornerHookLocal d = state<WallRunCornerHookLocal>(c.pre_dump("drv"));
        CornerHookCamera(d, r);
      }
      r.unused();
      cams++;
    }
  }
  std::printf("%s: %zu/%zu OnEnter/OnExit, %zu motions, %zu driver OnEnter, %zu CheckTransitions (%zu exit), "
              "%zu camera batches, %llu checks\n",
              dir.c_str(), enters, exits, motions, d_enters, cts, ct_exits, cams,
              (unsigned long long)(k.checked - before));
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallrun_cornerhook_replay"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0;
  for (const std::string& d : dirs) n += session(k, d);
  if (!n) {
    std::printf("no CornerHook recordings\n");
    return 1;
  }
  return k.report();
}
