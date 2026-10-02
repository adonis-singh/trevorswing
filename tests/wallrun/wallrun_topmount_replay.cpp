// Recorded check of HeroStateWallRunTopMount (the wrtm_/wrtml_/wrtmx_ hooks): the processor's OnEnter 0x1434970,
// OnExit 0x1434c40, motion 0x14352b0 and basis batch 0x1434d30, the driver's OnEnter 0x1435dd0, CheckTransitions
// 0x1435ea0 and OnExit 0x1436000. Each recorded call runs through the port from its entry state; the engine calls
// are answered from the calls the game made inside it (per hook, in call order) and their arguments checked, and
// the state at return is compared. The LedgePath base OnEnters are answered with the state they returned. Calls
// without a hook ([cache+0xa8], the base OnExits' effects) are not checked.
// Usage: wallrun_topmount_replay <recordings dir> <test set file> [session dir]
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>

#include "../ledge/common.h"
#include "msm2/wallrun_topmount.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;
using ledgetest::opt_dump;

namespace {

constexpr uint64_t kProcClass = 0xb25fac0;
constexpr uint32_t kBone = 0xbc899af4;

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

struct Replay final : WallRunTopMountCalls, WallRunTopMountLocalCalls {
  ts::Checker& k;
  const ts::Call& outer;
  uint64_t img;
  std::map<std::string, std::deque<const ts::Call*>> q;
  std::vector<const ts::Call*> taken;
  state::LedgeRef ledge{};
  WallRunTopMountLocal* drv = nullptr;
  const Mat4* am = nullptr;
  uint32_t m154 = 0, m77c = 0;
  uint8_t cam[0x60]{};
  uint64_t campt = 0;
  std::span<const uint8_t> graph;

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
  const void* ClipFind(uint32_t anim) override {
    const ts::Call& f = take("wrtmx_clipfind");
    eq_u32(anim, f.pre_regs().r8, "clip find anim");
    eq_u32(1, f.pre_regs().r9, "clip find 4th");
    const ts::Call& c = take("wrtmx_clip");
    return c.post_regs().rax ? &c : nullptr;
  }
  void ClipDone() override { take("wrtmx_clipdone"); }
  float ConfigRange(const void* clip, uint32_t hash) override {
    const ts::Call& c = take("wrtmx_range");
    k.eq_bytes(span_of(&static_cast<const ts::Call*>(clip)->post_regs().rax, 8), span_of(&c.pre_regs().rdx, 8),
               "range clip", outer.frame);
    eq_u32(hash, c.pre_regs().r8, "range hash");
    return c.post_regs().xmm_f(0);
  }
  float LayerTime() override { return take("wrtmx_ltime").post_regs().xmm_f(0); }

  // WallRunTopMountCalls.
  void LedgePathOnEnter(WallRunTopMount& p, const WallRunTopMountData&) override {
    const ts::Call& c = take("wrtmx_lpenter");
    k.eq_bytes(span_of(&c.pre_regs().rdx, 8), span_of(&outer.pre_regs().rdx, 8), "ledge path request", outer.frame);
    std::memcpy(&p, c.post_dump("proc").data(), sizeof p);
    p.ledge = &ledge;
  }
  void LedgePathOnExit() override { take(drv ? "wrtmx_lpdexit" : "wrtmx_lpexit"); }
  void A8Enter() override {}
  void A8Exit() override {}
  void ProcFlags() override { eq_u32(1, uint8_t(take("wrtmx_procflags").pre_regs().rdx), "proc flags"); }
  float ClipLength(const void* clip) override { return post_at<float>(*static_cast<const ts::Call*>(clip), "len"); }
  Mat4 SampleBone(const void* clip, float t) override {
    const ts::Call& c = take("wrtmx_bone");
    k.eq_bytes(span_of(&static_cast<const ts::Call*>(clip)->post_regs().rax, 8), span_of(&c.pre_regs().rcx, 8),
               "bone clip", outer.frame);
    eq_f(t, c.pre_regs().xmm_f(3), "bone t");
    eq_u32(kBone, pre_at<uint32_t>(c, "stk", 0x28), "bone hash");
    return post_at<Mat4>(c, "out");
  }
  void GraphReset() override { eq_u32(0, uint8_t(take("wrtmx_greset").pre_regs().rdx), "graph reset 2nd"); }
  void GraphTag() override {
    const ts::Regs& r = take("wrtmx_gtag").pre_regs();
    eq_u32(0xe2e03384, r.rdx, "graph tag");
    eq_u32(0x25270fc4, r.r8, "graph tag value");
  }
  void AnimRequest(uint32_t anim) override { eq_u32(anim, take("wrtmx_animreq").pre_regs().r8, "anim request"); }
  void Advance(float dt) override {
    const ts::Regs& r = take("wrtmx_adv").pre_regs();
    eq_u32(kProcClass, r.rdx - img, "advance class");
    eq_f(dt, r.xmm_f(3), "advance dt");
  }
  bool SweepReady(uint32_t h) override {
    const ts::Call& c = take("wrtmx_sready");
    eq(&h, c.pre_dump("h"), 4, "sweep ready handle");
    return uint8_t(c.post_regs().rax);
  }
  uint64_t SweepResult(uint32_t* h) override {
    const ts::Call& c = take("wrtmx_sres");
    eq(h, c.pre_dump("h"), 4, "sweep result handle");
    *h = 0xffff;
    return c.post_regs().rax;
  }
  Vec3 SweepHitPosition(uint64_t) override { return post_at<Vec3>(take("wrtmx_shit"), "p"); }
  uint32_t Sweep(const Vec3& from, const Vec3& to) override {
    const ts::Call& c = take("wrtmx_sweep");
    eq(&from, c.pre_dump("from"), 12, "sweep from");
    eq(&to, c.pre_dump("to"), 12, "sweep to");
    return post_at<uint32_t>(c, "h");
  }
  const Mat4* ActorMatrix() override { return am; }
  Vec3 ActorPosition() override { return post_at<Vec3>(take("wrtmx_pos"), "pos"); }
  Vec3 RootStep() override { return post_at<Vec3>(take("wrtmx_rstep"), "out", 0x14); }
  launch::RootDelta Root(float t0, float t1) override {
    const ts::Call& c = take("wrtmx_root");
    eq_f(t0, c.pre_regs().xmm_f(2), "root t0");
    eq_f(t1, c.pre_regs().xmm_f(3), "root t1");
    launch::RootDelta r;
    std::memcpy(&r, c.post_dump("out").data() + 4, sizeof r);
    return r;
  }
  void MoverRelease() override { m77c &= 0xffffff5f, m154 &= ~1u; }
  void Move(const Vec3& step, const Vec3& facing) override {
    const ts::Call& c = take("wrtmx_move");
    eq(&step, c.pre_dump("d"), 12, "move step");
    eq(&facing, c.pre_dump("f"), 12, "move facing");
  }

  // WallRunTopMountLocalCalls.
  void LedgePathOnEnter(const WallRunTopMountData&) override {
    const ts::Call& c = take("wrtmx_lpdenter");
    k.eq_bytes(span_of(&c.pre_regs().rdx, 8), span_of(&outer.pre_regs().rdx, 8), "ledge path request", outer.frame);
    std::memcpy(drv, c.post_dump("drv").data(), sizeof *drv);
  }
  void CameraEnter() override {
    const uint32_t one = 1, two = 2;
    std::memcpy(cam, &one, 4);
    std::memcpy(cam + 4, &two, 4);
    cam[0x50] |= 0xa0;
  }
  void CameraExit() override {
    if (campt) cam[0] &= 0x5f;
  }
  bool LayerPlaying() override { return (graph[0] & 1) && !(graph[8] & 1); }
  bool GroundJump() override {
    const ts::Call& c = take("wrtmx_gjump");
    eq_u32(0, uint8_t(c.pre_regs().rdx), "ground jump 2nd");
    return uint8_t(c.post_regs().rax);
  }
  bool Run() override {
    const ts::Call& c = take("wrtmx_run");
    eq_u32(1, uint8_t(c.pre_regs().rdx), "run 2nd");
    return uint8_t(c.post_regs().rax);
  }
  bool Idle() override {
    const ts::Call& c = take("wrtmx_idle");
    eq_u32(1, uint8_t(c.pre_regs().rdx), "idle 2nd");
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

uint64_t session(ts::Checker& k, const std::string& dir) {
  ts::Recording rec = ts::Recording::load(dir);
  if (!rec.hook_by_name("wrtm_motion")) {
    std::printf("%s: no TopMount hooks\n", dir.c_str());
    return 0;
  }
  const uint64_t before = k.checked;
  const uint64_t img = rec.image_base;
  // The ledge pointer is the game's; the port's copy points at the replay's dump of it.
  auto ledge_eq = [](Replay& r, WallRunTopMount& p, std::span<const uint8_t> want, const char* what) {
    const uint64_t game = ts::at<uint64_t>(want, 0x100);
    std::memcpy(reinterpret_cast<uint8_t*>(&p) + 0x100, &game, 8);
    r.eq(&p, want, sizeof p, what);
  };

  size_t enters = 0, exits = 0, motions = 0, bases = 0, d_enters = 0, cts = 0, ct_exits = 0, d_exits = 0;
  {
    Inner in = inner(rec, {"wrtmx_lpenter", "wrtmx_procflags", "wrtmx_clipfind", "wrtmx_clip", "wrtmx_clipdone",
                           "wrtmx_range", "wrtmx_bone", "wrtmx_greset", "wrtmx_gtag", "wrtmx_animreq"});
    for (const ts::Call& c : rec.calls("wrtm_enter")) {
      Replay r(k, c, img);
      in.fill(r, c);
      std::memcpy(&r.ledge, c.post_dump("ledge").data(), sizeof r.ledge);
      WallRunTopMount p = state<WallRunTopMount>(c.pre_dump("this"));
      TopMountOnEnter(p, state<WallRunTopMountData>(c.pre_dump("req")), r);
      ledge_eq(r, p, c.post_dump("this"), "processor OnEnter");
      r.unused();
      enters++;
    }
  }
  {
    Inner in = inner(rec, {"wrtmx_lpexit"});
    for (const ts::Call& c : rec.calls("wrtm_exit")) {
      if (!c.post) Replay::no("OnExit recorded without its return");
      Replay r(k, c, img);
      in.fill(r, c);
      WallRunTopMount p = state<WallRunTopMount>(c.pre_dump("this"));
      TopMountOnExit(p, r);
      r.unused();
      exits++;
    }
  }
  {
    Inner in = inner(rec, {"wrtmx_adv", "wrtmx_sready", "wrtmx_sres", "wrtmx_shit", "wrtmx_sweep", "wrtmx_ltime",
                           "wrtmx_rstep", "wrtmx_root", "wrtmx_pos", "wrtmx_move"});
    for (const ts::Call& c : rec.calls("wrtm_motion")) {
      Replay r(k, c, img);
      in.fill(r, c);
      std::span<const uint8_t> am = opt_dump(c, 0, "am");
      alignas(16) Mat4 actor;
      if (!am.empty()) std::memcpy(&actor, am.data(), sizeof actor), r.am = &actor;
      r.m154 = pre_at<uint32_t>(c, "m154");
      r.m77c = pre_at<uint32_t>(c, "m77c");
      WallRunTopMount p = state<WallRunTopMount>(c.pre_dump("this"));
      TopMountMotion(p, c.pre_regs().xmm_f(1), r);
      r.eq(&p, c.post_dump("this"), sizeof p, "processor motion");
      r.eq(&r.m154, c.post_dump("m154"), 4, "motion mover +0x154");
      r.eq(&r.m77c, c.post_dump("m77c"), 4, "motion mover +0x77c");
      r.unused();
      motions++;
    }
  }
  for (const ts::Call& c : rec.calls("wrtm_basis")) {
    if (!c.post) Replay::no("basis batch recorded without its return");
    const uint32_t n = uint32_t(c.pre_regs().rdx);
    if (n > 1) Replay::no("basis batch over several processors (the hook dumps the first)");
    if (!n) continue;
    Replay r(k, c, img);
    std::memcpy(&r.ledge, c.pre_dump("ledge").data(), sizeof r.ledge);
    WallRunTopMount p = state<WallRunTopMount>(c.pre_dump("proc"));
    p.ledge = &r.ledge;
    TopMountBasisUpdate(p);
    ledge_eq(r, p, c.post_dump("proc"), "processor basis");
    bases++;
  }
  {
    Inner in = inner(rec, {"wrtmx_lpdenter", "wrtmx_clipfind", "wrtmx_clip", "wrtmx_clipdone", "wrtmx_range"});
    for (const ts::Call& c : rec.calls("wrtml_enter")) {
      Replay r(k, c, img);
      in.fill(r, c);
      std::span<const uint8_t> cam = opt_dump(c, 0, "cam");
      if (cam.empty()) Replay::no("driver OnEnter without the camera");
      std::memcpy(r.cam, cam.data(), sizeof r.cam);
      WallRunTopMountLocal d = state<WallRunTopMountLocal>(c.pre_dump("this"));
      r.drv = &d;
      TopMountLocalOnEnter(d, state<WallRunTopMountData>(c.pre_dump("req")), r);
      r.eq(&d, c.post_dump("this"), sizeof d, "driver OnEnter");
      r.eq(r.cam, c.post_dump("cam"), sizeof r.cam, "driver OnEnter camera +0x80..+0xdf");
      r.unused();
      d_enters++;
    }
  }
  {
    Inner in = inner(rec, {"wrtmx_ltime", "wrtmx_gjump", "wrtmx_run", "wrtmx_idle"});
    for (const ts::Call& c : rec.calls("wrtml_ct")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.graph = c.pre_dump("graph");
      const bool got = TopMountCheckTransitions(state<WallRunTopMountLocal>(c.pre_dump("this")), r);
      r.eq_u32(got, uint8_t(c.post_regs().rax), "CheckTransitions result");
      r.unused();
      cts++, ct_exits += got;
    }
  }
  {
    Inner in = inner(rec, {"wrtmx_lpdexit"});
    for (const ts::Call& c : rec.calls("wrtml_exit")) {
      if (!c.post) Replay::no("driver OnExit recorded without its return");
      Replay r(k, c, img);
      in.fill(r, c);
      r.campt = pre_at<uint64_t>(c, "campt");
      std::span<const uint8_t> cam = opt_dump(c, 0, "cam");
      if (!cam.empty()) r.cam[0] = cam[0];
      WallRunTopMountLocal d = state<WallRunTopMountLocal>(c.pre_dump("this"));
      r.drv = &d;
      TopMountLocalOnExit(d, r);
      if (!cam.empty()) r.eq(r.cam, c.post_dump("cam"), 1, "driver OnExit camera +0xd0");
      r.unused();
      d_exits++;
    }
  }
  std::printf("%s: %zu/%zu processor OnEnter/OnExit, %zu motions, %zu basis batches, %zu driver OnEnter, "
              "%zu CheckTransitions (%zu exit), %zu driver OnExit, %llu checks\n",
              dir.c_str(), enters, exits, motions, bases, d_enters, cts, ct_exits, d_exits,
              (unsigned long long)(k.checked - before));
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallrun_topmount_replay"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0;
  for (const std::string& d : dirs) n += session(k, d);
  if (!n) {
    std::printf("no TopMount recordings\n");
    return 1;
  }
  return k.report();
}
