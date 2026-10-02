// Recorded check of HeroStateWallRunCornerSling (the wrcs_/wrcsl_/wrcsx_ hooks): the processor's OnEnter 0x1341a70,
// OnExit 0x1341db0, motion batch 0x1341e40 and frame batch 0x1341eb0, the driver's OnEnter 0x13431b0,
// CheckTransitions 0x1343370, OnExit 0x1343610 and camera batch 0x13436e0. Each recorded call runs through the port
// from its entry state; the engine calls are answered from the calls the game made inside it (per hook, in call
// order) and their arguments checked, and the state at return is compared. Calls without a hook (the mover flags,
// [cache+0xa8], the mover's wall detach) are not checked.
// Usage: wallrun_cornersling_replay <recordings dir> <test set file> [session dir]
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>

#include "../ledge/common.h"
#include "msm2/wallrun_cornersling.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;
using ledgetest::opt_dump;

namespace {

constexpr uint64_t kJumpClass = 0xb245e90;
constexpr uint64_t kSoundList = 0xbb51c20;
constexpr uint64_t kHintName = 0x545bb28;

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

struct Replay final : WallRunCornerSlingCalls, WallRunCornerSlingLocalCalls {
  ts::Checker& k;
  const ts::Call& outer;
  uint64_t img;
  std::map<std::string, std::deque<const ts::Call*>> q;
  std::vector<const ts::Call*> taken;
  std::span<const uint8_t> cptrs;
  const Mat4* am = nullptr;
  Vec3 gvel{};
  uint8_t cam = 0;
  uint8_t* drv = nullptr;  // the camera batch's driver, for the scheduler fields 0x29ba130 writes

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
    if (cptrs.empty()) no("cache pointers outside the processor's OnEnter, OnExit and motion");
    return ts::at<uint64_t>(cptrs, off - 0x50);
  }

  // Both sides.
  uint32_t ResolveHandle(uint64_t ref) override {
    const ts::Call& c = take("wrcsx_resolve");
    eq(&ref, c.pre_dump("ref"), 8, "resolve ref");
    return post_at<uint32_t>(c, "h");
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* s) override {
    const ts::Call& c = take("wrcsx_ent");
    eq(&handle, c.pre_dump("h"), 4, "wall transform handle");
    if (!c.post_regs().rax) return false;
    std::span<const uint8_t> xf = opt_dump(c, 1, "xf");
    if (xf.empty()) return false;
    std::memcpy(m, xf.data(), 64);
    std::memcpy(s, xf.data() + 0x70, 12);
    return true;
  }
  Vec3 MoverVelocity() override {
    const ts::Call& c = take("wrcsx_mvel");
    eq_u32(1, uint8_t(c.pre_regs().r8), "mover velocity flag");
    return post_at<Vec3>(c, "v");
  }
  void SoundEvent(uint32_t hash) override {
    const ts::Call& c = take("wrcsx_sound");
    eq_u32(kSoundList, c.pre_regs().rcx - img, "sound list");
    eq_u32(hash, c.pre_regs().rdx, "sound hash");
  }

  // WallRunCornerSlingCalls.
  void MoverWallAttach(uint32_t handle) override {
    eq_u32(handle, take("wrcsx_attach").pre_regs().r8, "mover wall attach handle");
  }
  void ArmAngle(float a) override {
    const ts::Regs& r = take("wrcsx_arm").pre_regs();
    eq_f(a, r.xmm_f(2), "arm angle");
  }
  void AnimRequest(uint32_t anim) override {
    const ts::Regs& r = take("wrcsx_animreq").pre_regs();
    eq_u32(anim, r.r8, "anim request");
    eq_u32(0, r.r9, "anim request 4th");
  }
  void AnimRate(float rate) override {
    const ts::Regs& r = take("wrcsx_rate").pre_regs();
    eq_f(rate, r.xmm_f(1), "anim rate");
    eq_u32(0, r.r8, "anim rate 3rd");
  }
  void A8Enter() override {}
  void MoverFlagsSet() override {}
  bool HasCamera180() override { return cache_ptr(0x180); }
  float CameraFov() override { return post_at<float>(take("wrcsx_trav"), "fov"); }
  void CameraCorner(float fov) override {
    const ts::Regs& r = take("wrcsx_camc").pre_regs();
    eq_f(fov, r.xmm_f(1), "camera corner fov");
    eq_u32(0x1a, uint8_t(r.r8), "camera corner kind");
  }
  const void* PlayingClip() override {
    const ts::Call& c = take("wrcsx_clip");
    return c.post_regs().rax ? &c : nullptr;
  }
  float ClipLength(const void* clip) override {
    if (!clip) no("clip length without a clip");
    return post_at<float>(*static_cast<const ts::Call*>(clip), "len");
  }
  float ConfigRange(const void* clip, uint32_t hash) override {
    const ts::Call& c = take("wrcsx_range");
    const uint64_t want = clip ? static_cast<const ts::Call*>(clip)->post_regs().rax : 0;
    k.eq_bytes(span_of(&want, 8), span_of(&c.pre_regs().rdx, 8), "range clip", outer.frame);
    eq_u32(hash, c.pre_regs().r8, "range hash");
    return c.post_regs().xmm_f(0);
  }
  bool AnimNearEnd(float t) override {
    const ts::Call& c = take("wrcsx_nearend");
    eq_f(t, c.pre_regs().xmm_f(1), "near end time");
    eq_u32(0, uint8_t(c.pre_regs().r8), "near end 3rd");
    return uint8_t(c.post_regs().rax);
  }
  Vec3 ClipRoot() override { return post_at<Vec3>(take("wrcsx_root"), "out", 0x14); }
  Vec3 ActorPosition() override { return post_at<Vec3>(take("wrcsx_pos"), "pos"); }
  bool HasGraph() override { return cache_ptr(0x50); }
  float LayerTime() override {
    const ts::Call& c = take("wrcsx_layer");
    eq_u32(0, c.pre_regs().rdx, "layer time layer");
    return c.post_regs().xmm_f(0);
  }
  bool HasWebLines() override { return cache_ptr(0x2e8); }
  bool HasCache80() override { return cache_ptr(0x80); }
  void LineStart(uint32_t* id, bool right) override {
    const ts::Call& c = take("wrcsx_lstart");
    eq_u32(uint32_t(cache_ptr(0x2e8)), c.pre_regs().rcx, "line start lines");
    eq_u32(1, c.pre_regs().r8, "line start kind");
    eq_u32(right, uint8_t(c.pre_regs().r9), "line start side");
    *id = post_at<uint32_t>(c, "id");
  }
  void LineTarget(uint32_t id, uint32_t handle, const Vec3& p) override {
    const ts::Call& c = take("wrcsx_ltarget");
    eq_u32(uint32_t(cache_ptr(0x2e8)), c.pre_regs().rcx, "line target lines");
    eq_u32(id, c.pre_regs().rdx, "line target id");
    eq_u32(handle, c.pre_regs().r8, "line target handle");
    eq(&p, c.pre_dump("p"), 12, "line target point");
  }
  void LineRelease(uint32_t*) override {
    const ts::Call& c = take("wrcsx_lrelease");
    eq_u32(uint32_t(cache_ptr(0x2e8)), c.pre_regs().rcx, "line release lines");
    eq_u32(0, c.pre_regs().r8, "line release 3rd");
    eq_u32(0, c.pre_regs().r9, "line release 4th");
  }
  const Mat4* ActorMatrix() override { return am; }
  Vec3 GraphVelocity() override { return gvel; }
  uint8_t Facing(Vec3* facing, const FacingRequest& r) override {
    const ts::Call& c = take("wrcsx_facing");
    uint8_t req[0x1b];
    std::memcpy(req, &r.dir, 12);
    std::memcpy(req + 12, &r.max_rate, 4);
    std::memcpy(req + 16, &r.f10, 4);
    std::memcpy(req + 20, &r.f14, 4);
    req[0x18] = r.f18, req[0x19] = r.f19, req[0x1a] = r.f1a;
    eq(req, c.pre_dump("req"), sizeof req, "facing request");
    eq(facing, c.pre_dump("f"), 12, "facing in");
    *facing = post_at<Vec3>(c, "f");
    return uint8_t(c.post_regs().rax);
  }
  void Move(const Vec3& vel, const Vec3& facing, uint8_t turned) override {
    const ts::Call& c = take("wrcsx_move");
    eq(&vel, c.pre_dump("d"), 12, "move velocity");
    eq(&facing, c.pre_dump("f"), 12, "move facing");
    eq_u32(turned, uint8_t(c.pre_regs().r9), "move turned");
    eq_u32(0, pre_at<uint8_t>(c, "stk"), "move 5th");
  }
  void BaseExit() override { take("wrcsx_bexit"); }
  void A8Exit() override {}
  void MoverFlagsClear() override {}
  void MoverWallDetach() override {}
  float TimeInPhase() override {
    const ts::Call& c = take("wrcsx_tip");
    eq_u32(0, c.pre_regs().rdx, "time in phase 2nd");
    return c.post_regs().xmm_f(0);
  }

  // WallRunCornerSlingLocalCalls.
  void CameraCorner(bool on) override { cam = on; }
  bool TryWallRun() override {
    const ts::Call& c = take("wrcsx_wallrun");
    eq_u32(0, c.pre_regs().rdx, "wall run 2nd");
    eq_u32(0, c.pre_regs().r8, "wall run 3rd");
    eq_u32(0, c.pre_regs().r9, "wall run 4th");
    return uint8_t(c.post_regs().rax);
  }
  WallRunCornerData CornerJump() override {
    WallRunCornerData j;
    std::memcpy(&j, take("wrcsx_cfg").post_dump("corner").data(), sizeof j);
    return j;
  }
  float HeroGravity() override { return take("wrcsx_grav").post_regs().xmm_f(0); }
  bool PlatformVelocity(Vec3*) override {
    const ts::Call& c = take("wrcsx_plat");
    const bool moved = std::memcmp(c.pre_dump("hs").data(), c.post_dump("hs").data(), 4) ||
                       std::memcmp(c.post_dump("carry").data(), "\0\0\0\0\0\0\0\0\0\0\0\0", 12);
    if (moved) no("jump off a moving platform");
    return false;
  }
  bool RequestJump(const state::FallData& j) override {
    const ts::Call& c = take("wrcsx_jump");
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
  void BaseLocalExit() override { take("wrcsx_blexit"); }
  float TimeInState() override { return take("wrcsx_tis").post_regs().xmm_f(0); }
  float LayerPhase() override {
    const ts::Call& c = take("wrcsx_phase");
    eq_u32(0, c.pre_regs().rdx, "layer phase layer");
    return c.post_regs().xmm_f(0);
  }
  void CameraHint(const WallRunCornerCameraHint& h) override {
    const ts::Call& c = take("wrcsx_hint");
    eq_u32(0, c.pre_regs().r8, "camera hint 3rd");
    std::span<const uint8_t> d = c.pre_dump("hint");
    eq(&h, d, 0x38, "camera hint +0x00..+0x37");
    eq_u32(kHintName, ts::at<uint64_t>(d, 0x38) - img, "camera hint name");
    eq(&h.f40, d.subspan(0x40), 4, "camera hint +0x40");
  }
  // 0x29ba130 takes the component out of its batch: the batch slot +0x28 and the phase bits +0x40.
  void Unschedule() override {
    eq_u32(1, uint16_t(take("wrcsx_unsched").pre_regs().rdx), "unschedule");
    std::span<const uint8_t> post = outer.post_dump("drv");
    std::memcpy(drv + 0x28, post.data() + 0x28, 4);
    std::memcpy(drv + 0x40, post.data() + 0x40, 4);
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
  if (!rec.hook_by_name("wrcs_motion")) {
    std::printf("%s: no CornerSling hooks\n", dir.c_str());
    return 0;
  }
  const uint64_t before = k.checked;
  const uint64_t img = rec.image_base;
  auto actor = [](Replay& r, const ts::Call& c, Mat4& m) {
    std::span<const uint8_t> am = opt_dump(c, 0, "am");
    if (am.empty()) return;
    std::memcpy(&m, am.data(), sizeof m);
    r.am = &m;
  };

  size_t enters = 0, exits = 0, motions = 0, frames = 0, d_enters = 0, cts = 0, ct_exits = 0, d_exits = 0, cams = 0;
  {
    Inner in = inner(rec, {"wrcsx_resolve", "wrcsx_ent", "wrcsx_attach", "wrcsx_arm", "wrcsx_animreq", "wrcsx_mvel",
                           "wrcsx_rate", "wrcsx_clip", "wrcsx_range", "wrcsx_root", "wrcsx_pos", "wrcsx_trav",
                           "wrcsx_camc", "wrcsx_sound"});
    for (const ts::Call& c : rec.calls("wrcs_enter")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.cptrs = c.pre_dump("cptrs");
      alignas(16) Mat4 m;
      actor(r, c, m);
      WallRunCornerSling p = state<WallRunCornerSling>(c.pre_dump("this"));
      CornerSlingOnEnter(p, state<WallRunCornerSlingData>(c.pre_dump("req")), r);
      r.eq(&p, c.post_dump("this"), sizeof p, "processor OnEnter");
      r.unused();
      enters++;
    }
  }
  {
    Inner in = inner(rec, {"wrcsx_bexit", "wrcsx_layer", "wrcsx_lrelease", "wrcsx_pos", "wrcsx_arm"});
    for (const ts::Call& c : rec.calls("wrcs_exit")) {
      if (!c.post) Replay::no("processor OnExit recorded without its return");
      Replay r(k, c, img);
      in.fill(r, c);
      r.cptrs = c.pre_dump("cptrs");
      WallRunCornerSling p = state<WallRunCornerSling>(c.pre_dump("this"));
      CornerSlingOnExit(p, r);
      r.eq(&p, c.post_dump("this"), sizeof p, "processor OnExit");
      r.unused();
      exits++;
    }
  }
  {
    Inner in = inner(rec, {"wrcsx_facing", "wrcsx_move", "wrcsx_layer", "wrcsx_lstart", "wrcsx_ltarget",
                           "wrcsx_lrelease", "wrcsx_pos", "wrcsx_arm"});
    for (const ts::Call& c : rec.calls("wrcs_motion")) {
      if (!batch_size(c)) continue;
      Replay r(k, c, img);
      in.fill(r, c);
      r.cptrs = c.pre_dump("cptrs");
      r.gvel = pre_at<Vec3>(c, "gvel");
      alignas(16) Mat4 m;
      actor(r, c, m);
      WallRunCornerSling p = state<WallRunCornerSling>(c.pre_dump("proc"));
      CornerSlingUpdate(p, r);
      r.eq(&p, c.post_dump("proc"), sizeof p, "processor motion");
      r.unused();
      motions++;
    }
  }
  {
    Inner in = inner(rec, {"wrcsx_ent"});
    for (const ts::Call& c : rec.calls("wrcs_frame")) {
      if (!batch_size(c)) continue;
      Replay r(k, c, img);
      in.fill(r, c);
      WallRunCornerSling p = state<WallRunCornerSling>(c.pre_dump("proc"));
      CornerSlingRefresh(p, r);
      r.eq(&p, c.post_dump("proc"), sizeof p, "processor frame");
      r.unused();
      frames++;
    }
  }
  {
    Inner in = inner(rec, {"wrcsx_resolve", "wrcsx_ent", "wrcsx_mvel"});
    for (const ts::Call& c : rec.calls("wrcsl_enter")) {
      Replay r(k, c, img);
      in.fill(r, c);
      std::span<const uint8_t> cam = opt_dump(c, 0, "cam");
      if (cam.empty()) Replay::no("driver OnEnter without the camera");
      r.cam = cam[0];
      WallRunCornerSlingLocal d = state<WallRunCornerSlingLocal>(c.pre_dump("this"));
      CornerSlingLocalOnEnter(d, state<WallRunCornerSlingData>(c.pre_dump("req")), r);
      r.eq(&d, c.post_dump("this"), sizeof d, "driver OnEnter");
      r.eq(&r.cam, c.post_dump("cam"), 1, "driver OnEnter camera +0xe64");
      r.unused();
      d_enters++;
    }
  }
  {
    Inner in = inner(rec, {"wrcsx_proc", "wrcsx_nearend", "wrcsx_tip", "wrcsx_wallrun", "wrcsx_cfg", "wrcsx_grav",
                           "wrcsx_plat", "wrcsx_jump"});
    for (const ts::Call& c : rec.calls("wrcsl_ct")) {
      Replay r(k, c, img);
      in.fill(r, c);
      WallRunCornerSlingLocal d = state<WallRunCornerSlingLocal>(c.pre_dump("this"));
      const WallRunCornerSling p = state<WallRunCornerSling>(r.take("wrcsx_proc").post_dump("p"));
      const auto& jq = r.q["wrcsx_jump"];
      const uint32_t type = jq.empty() ? 0 : pre_at<uint32_t>(*jq.front(), "data");
      const bool got = CornerSlingCheckTransitions(d, p, type, r, r);
      r.eq_u32(got, uint8_t(c.post_regs().rax), "CheckTransitions result");
      r.eq(&d, c.post_dump("this"), sizeof d, "driver CheckTransitions");
      r.unused();
      cts++, ct_exits += got;
    }
  }
  {
    Inner in = inner(rec, {"wrcsx_blexit", "wrcsx_sound"});
    for (const ts::Call& c : rec.calls("wrcsl_exit")) {
      if (!c.post) Replay::no("driver OnExit recorded without its return");
      Replay r(k, c, img);
      in.fill(r, c);
      std::span<const uint8_t> cam = opt_dump(c, 0, "cam");
      if (!cam.empty()) r.cam = cam[0];
      CornerSlingLocalOnExit(r);
      if (!cam.empty()) r.eq(&r.cam, c.post_dump("cam"), 1, "driver OnExit camera +0xe64");
      r.unused();
      d_exits++;
    }
  }
  {
    Inner in = inner(rec, {"wrcsx_tis", "wrcsx_phase", "wrcsx_hint", "wrcsx_unsched"});
    for (const ts::Call& c : rec.calls("wrcsl_cam")) {
      if (!batch_size(c)) continue;
      Replay r(k, c, img);
      in.fill(r, c);
      WallRunCornerSlingLocal d = state<WallRunCornerSlingLocal>(c.pre_dump("drv"));
      r.drv = reinterpret_cast<uint8_t*>(&d);
      CornerSlingCamera(d, r);
      r.eq(&d, c.post_dump("drv"), sizeof d, "driver camera");
      r.unused();
      cams++;
    }
  }
  std::printf("%s: %zu/%zu processor OnEnter/OnExit, %zu motions, %zu frames, %zu driver OnEnter, %zu "
              "CheckTransitions (%zu exit), %zu driver OnExit, %zu camera batches, %llu checks\n",
              dir.c_str(), enters, exits, motions, frames, d_enters, cts, ct_exits, d_exits, cams,
              (unsigned long long)(k.checked - before));
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallrun_cornersling_replay"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0;
  for (const std::string& d : dirs) n += session(k, d);
  if (!n) {
    std::printf("no CornerSling recordings\n");
    return 1;
  }
  return k.report();
}
