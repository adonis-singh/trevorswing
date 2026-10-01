// Recorded check of HeroStateWallRunToLedge (harness/hook/specs/testset/wallrun.spec): TransitionWallRunToLedge
// 0x1129840, the ledge frame 0x1431c60 and the pose 0x1431b00, the processor's OnEnter 0x1431470 and OnExit
// 0x1431710, the driver's OnEnter 0x14325b0, CheckTransitions 0x1432800, OnExit 0x1432a30, the event 0x1432ed0
// and the update 0x1432ac0. Each recorded call runs through the port from its entry state; the engine calls are
// answered from the calls the game made inside it (per hook, in call order) and their arguments checked, and the
// state at return is compared. Usage: wallrun_toledge_replay <recordings dir> <test set file> [session dir]
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>

#include "../ledge/common.h"
#include "msm2/wallrun_toledge.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;
using ledgetest::opt_dump;

namespace {

constexpr uint64_t kProcClass = 0xb25f6c0;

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

bool has_dump(const ts::Call& c, int phase, const char* label) {
  return std::any_of(c.hook->dumps.begin(), c.hook->dumps.end(),
                     [&](const ts::DumpDef& d) { return d.phase == phase && d.label == label; });
}

struct Replay final : WallRunToLedgeLocalCalls, WallRunToLedgeRemoteCalls, WallRunToLedgeEntryCalls {
  ts::Checker& k;
  const ts::Call& outer;
  uint64_t img;
  std::map<std::string, std::deque<const ts::Call*>> q;
  alignas(16) Mat4 xform{};
  bool own_xform = false, has_xform = false;
  std::deque<ledgetest::OwnedCurve> curves;
  const ts::Call* ent = nullptr;  // the last LedgeEntity
  std::deque<WallRunToLedgeRemote> procs;
  const ts::Call* query = nullptr;
  wallprobe::ContourResult rec{};
  std::span<const uint8_t> cptrs;  // driver: [cache] +0x50..
  uint8_t cam[0x60];
  std::span<const uint8_t> graph;
  bool hunter = false;
  uint32_t m154 = 0;
  bool has_m154 = false;
  std::vector<const ts::Call*> taken;

  Replay(ts::Checker& k, const ts::Call& o, uint64_t img) : k(k), outer(o), img(img) {
    own_xform = has_dump(o, 0, "xform");
    if (!own_xform) return;
    std::span<const uint8_t> x = opt_dump(o, 0, "xform");
    has_xform = !x.empty();
    if (has_xform) std::memcpy(&xform, x.data(), sizeof xform);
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
  uint64_t cache_ptr(uint32_t off) { return ts::at<uint64_t>(cptrs, off - 0x50); }
  WallRunToLedgeRemote& proc_from(const ts::Call& c) {
    WallRunToLedgeRemote& p = procs.emplace_back();
    std::memcpy(&p, c.post_dump("proc").data(), sizeof p);
    return p;
  }
  [[noreturn]] static void no(const char* what) {
    std::fprintf(stderr, "not replayed: %s\n", what);
    __builtin_trap();
  }

  // WallRunToLedgeFrameCalls.
  uint64_t LedgeEntity(uint32_t handle) override {
    ent = &take("wrtlx_f_ent");
    eq(&handle, ent->pre_dump("h"), 4, "ledge entity handle");
    return ent->post_regs().rax;
  }
  bool LedgePathComponent(uint64_t) override { return take("comp").post_regs().rax; }
  const ledge::CurveXform* EntityXform(uint64_t) override {
    if (opt_dump(*ent, 1, "R").empty()) return nullptr;
    ledgetest::OwnedCurve& o = curves.emplace_back();
    ledgetest::curve_from(o, *ent, 1);
    if ((o.x.f5c >> 24) == 4 && !o.fits()) {
      std::fprintf(stderr, "curve: %u points, %u spline segments\n", o.x.curve.npts, o.x.curve.spline ? o.s.n : 0u);
      no("ledge curve longer than its dumps");
    }
    return &o.x;
  }
  // The actor does not move inside these calls: the outer call's transform, else the next ledge frame's.
  const Mat4* ActorMatrix() override {
    if (!own_xform) {
      std::span<const uint8_t> x = opt_dump(take("wrtl_frame"), 0, "xform");
      has_xform = !x.empty();
      if (has_xform) std::memcpy(&xform, x.data(), sizeof xform);
    }
    return has_xform ? &xform : nullptr;
  }
  launch::RootDelta GraphRoot(float t0, float t1) override {
    const ts::Call& c = take("wrtlx_groot");
    eq_f(t0, c.pre_regs().xmm_f(2), "graph root t0");
    eq_f(t1, c.pre_regs().xmm_f(3), "graph root t1");
    launch::RootDelta r;
    std::memcpy(&r, c.post_dump("out").data() + 4, sizeof r);
    return r;
  }

  // WallRunToLedgeRemoteCalls and the base calls both sides share.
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
  void MoverWallAttach(uint32_t handle) override {
    eq_u32(handle, take("wrtlx_attach").pre_regs().r8, "mover wall attach handle");
  }
  void MoverFlagsSet() override {}
  void MoverFlagsClear() override {}
  void MoverWallDetach() override {}
  void ExitA8() override {}
  void AnimRequest(uint32_t anim) override { eq_u32(anim, take("wrtlx_animreq").pre_regs().r8, "anim request"); }
  void WallInfo(const Vec3& n, const Vec3& v) override {
    const ts::Call& c = take("wrtlx_winfo");
    eq(&n, c.pre_dump("n"), 12, "wall info normal");
    eq(&v, c.pre_dump("v"), 12, "wall info vel_dir");
    k.eq_bytes(span_of(&c.pre_regs().r9, 8), span_of("\0\0\0\0\0\0\0\0", 8), "wall info 4th", outer.frame);
  }
  void MoverAnimFlag(bool on) override {
    if (!has_m154) return;
    m154 = on ? m154 | 1 : m154 & ~1u;
  }
  uint64_t CurrentClip() override { return take("wrtlx_clip").post_regs().rax; }
  float ClipRange(uint64_t clip, uint32_t hash) override {
    const ts::Call& c = take("wrtlx_range");
    k.eq_bytes(span_of(&clip, 8), span_of(&c.pre_regs().rdx, 8), "clip range clip", outer.frame);
    eq_u32(hash, c.pre_regs().r8, "clip range hash");
    return c.post_regs().xmm_f(0);
  }
  Mat4 SampleBone(uint64_t clip, float t) override {
    const ts::Call& c = take("wrtlx_bone");
    k.eq_bytes(span_of(&clip, 8), span_of(&c.pre_regs().rcx, 8), "bone clip", outer.frame);
    eq_f(t, c.pre_regs().xmm_f(3), "bone t");
    eq_u32(0xbc899af4, pre_at<uint32_t>(c, "stk", 0x28), "bone hash");
    Mat4 m;
    std::memcpy(&m, c.post_dump("out").data(), sizeof m);
    return m;
  }
  launch::RootDelta Root(uint64_t clip, float t0, float t1) override {
    const ts::Call& c = take("wrtlx_root");
    k.eq_bytes(span_of(&clip, 8), span_of(&c.pre_regs().rdx, 8), "root clip", outer.frame);
    eq_f(t0, c.pre_regs().xmm_f(3), "root t0");
    eq(&t1, c.pre_dump("stk").subspan(0x28), 4, "root t1");
    launch::RootDelta r;
    std::memcpy(&r, c.post_dump("out").data() + 4, sizeof r);
    return r;
  }
  Vec3 ActorPosition() override { return post_at<Vec3>(take("wrtlx_pos"), "pos"); }
  void SetAnimRate(float rate) override { eq_f(rate, take("wrtlx_rate").pre_regs().xmm_f(1), "anim rate"); }

  // WallRunToLedgeLocalCalls.
  WallRunToLedgeRemote& Remote() override { return proc_from(take("wrtlx_remote")); }
  WallRunToLedgeRemote& RemoteComponent() override { return proc_from(take("comp")); }
  Vec3 Position() override { return post_at<Vec3>(take("wrtlx_pos"), "pos"); }
  float TimeInState() override { return take("wrtlx_tis").post_regs().xmm_f(0); }
  bool CacheActionHeld(uint32_t) override {
    if (!pre_at<uint64_t>(outer, "inobj")) return false;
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
  Vec3 CameraPoint() override { return post_at<Vec3>(take("wrtlx_campt"), "m", 0x30); }
  float Clearance() override { return take("wrtlx_clear").post_regs().xmm_f(0); }
  void Feet(const Vec3& v) override {
    if (!cache_ptr(0xf0)) return;
    eq(&v, take("wrtlx_feet_a").pre_dump("v"), 12, "feet a");
    eq(&v, take("wrtlx_feet_b").pre_dump("v"), 12, "feet b");
    eq(&v, take("wrtlx_feet_c").pre_dump("v"), 12, "feet c");
  }
  void RegisterEvent() override {
    eq_u32(0x1432ec0, pre_at<uint64_t>(take("wrtlx_events"), "desc") - img, "event callback");
  }
  bool ClipPlaying() override { return (graph[0] & 1) && !(graph[8] & 1); }
  float AnimTime() override { return take("wrtlx_atime").post_regs().xmm_f(0); }
  float AnimLength() override { return take("wrtlx_alen").post_regs().xmm_f(0); }
  bool TryAnimToVaultable(const Vec3& p, const Vec3& d, const uint32_t& h, const Vec3& up) override {
    const ts::Call& c = take("wrtlx_vault");
    eq(&p, c.pre_dump("p"), 12, "vault point");
    eq(&d, c.pre_dump("d"), 12, "vault dir");
    eq(&h, c.pre_dump("h"), 4, "vault handle");
    eq_u32(0x140, c.pre_regs().r9 - outer.pre_regs().rcx, "vault handle field");
    eq(&up, c.pre_dump("up"), 12, "vault up");
    return uint8_t(c.post_regs().rax);
  }
  bool RequestAnimEntry(const Vec3& p, const Vec3& n, uint32_t h) override {
    const ts::Call& s = take("wrtlx_setpn");
    eq(&p, s.pre_dump("p"), 12, "anim entry point");
    eq(&n, s.pre_dump("n"), 12, "anim entry normal");
    eq_u32(h, s.pre_regs().r9, "anim entry handle");
    const ts::Call& c = take("wrtlx_aereq");
    eq_u32(0xb25d0a0, c.pre_regs().rdx - img, "anim entry class");
    eq_u32(0x2b2ad57, pre_at<uint32_t>(c, "data", 0x44), "anim entry anim");
    return uint8_t(c.post_regs().rax);
  }
  bool TryJumpOverLedge(float speed, uint32_t handle, float t, uint8_t flag, uint32_t anim) override {
    const ts::Call& c = take("wrtlx_jumpover");
    eq_f(speed, c.pre_regs().xmm_f(1), "jump over speed");
    eq_u32(handle, c.pre_regs().r8, "jump over handle");
    eq_f(t, c.pre_regs().xmm_f(3), "jump over t");
    eq(&flag, c.pre_dump("stk").subspan(0x28), 1, "jump over flag");
    eq(&anim, c.pre_dump("stk").subspan(0x30), 4, "jump over anim");
    return uint8_t(c.post_regs().rax);
  }
  bool Fall() override {
    const ts::Call& c = take("wrtlx_fall");
    const Vec3 zero{};
    eq(&zero, c.pre_dump("a"), 12, "fall vector");
    eq_u32(1, uint8_t(c.pre_regs().r8), "fall 3rd");
    eq_u32(0, uint32_t(c.pre_regs().r9), "fall 4th");
    return uint8_t(c.post_regs().rax);
  }
  void CameraHint(const Vec3& target, const Vec3& back) override {
    std::span<const uint8_t> after = opt_dump(outer, 1, "cam");
    if (after.empty()) return;
    eq(&target, take("wrtlx_camhint").pre_dump("t"), 12, "camera hint target");
    uint8_t b[14] = {};
    std::memcpy(b, &back, 12);
    eq(b, after, 14, "camera hint back, +0x148");
  }
  void CameraHintClear() override {
    std::span<const uint8_t> after = opt_dump(outer, 1, "cam");
    if (!after.empty()) eq("\0\0\0\0\0\0\0\0\0\0\0\0", after, 12, "camera hint cleared");
  }
  void ManagerExit(float) override {}
  float ActorEvent(uint32_t hash) override {
    const ts::Call& c = take("wrtlx_event");
    eq_u32(hash, c.pre_regs().rdx, "actor event hash");
    eq_u32(0, c.pre_regs().r8, "actor event 3rd");
    return c.post_regs().xmm_f(0);
  }
  const void* CollResult(const uint32_t* handle) override {
    const ts::Call& c = take("wrtlx_cres");
    eq(handle, c.pre_dump("h"), 4, "collision result handle");
    return c.post_regs().rax ? &c : nullptr;
  }
  bool CollHit(const void*) override { return take("wrtlx_cflags").post_regs().rax & 0x80; }
  Vec3 CollPosition(const void*) override { return post_at<Vec3>(take("wrtlx_cpos"), "p"); }
  Vec3 CollNormal(const void*) override { return post_at<Vec3>(take("wrtlx_cnormal"), "n"); }
  uint32_t CollEntity(const void*) override { return post_at<uint32_t>(take("wrtlx_cent"), "id"); }
  uint32_t IssueRay(const Vec3& from, const Vec3& to) override {
    const ts::Call& c = take("wrtlx_ray");
    eq(&from, c.pre_dump("from"), 12, "ray from");
    eq(&to, c.pre_dump("to"), 12, "ray to");
    return post_at<uint32_t>(c, "h");
  }
  bool HasHunter() override { return hunter; }
  bool LedgeQuery(const wallprobe::LedgeQuery& lq, wallprobe::LedgeHit* out) override {
    query = &take("wrtlx_query");
    uint8_t a[0xa4], b[0xa4];
    std::memcpy(a, &lq, sizeof a);
    std::memcpy(b, query->pre_dump("q").data(), sizeof b);
    std::memset(a + 0x65, 0, 3), std::memset(b + 0x65, 0, 3);
    eq(a, span_of(b, sizeof b), sizeof a, "ledge query");
    if (!uint8_t(query->post_regs().rax)) return false;
    std::memcpy(out, query->post_dump("hit").data(), sizeof *out);
    return true;
  }
  uint32_t EntityHandle(uint64_t) override {
    std::span<const uint8_t> e = query->post_dump("ent");
    return (uint32_t(ts::at<uint16_t>(e, 8)) & 0x7ff) << 20 | (ts::at<uint32_t>(e, 0xc) & 0xfffff);
  }

  // WallRunToLedgeEntryCalls.
  const wallprobe::ContourResult& ProbeLedge() override {
    std::memcpy(&rec, take("wrtlx_tr_rec").post_dump("rec").data(), sizeof rec);
    return rec;
  }
  uint64_t LedgeRef(uint32_t id) override {
    eq(&id, take("wrtlx_ent").pre_dump("h"), 4, "ledge ref entity id");
    return post_at<uint64_t>(take("wrtlx_tr_href"), "out");
  }
  bool Request(const WallRunToLedgeRequest& r) override {
    const ts::Call& c = take("wrtlx_tr_req");
    eq_u32(kProcClass, c.pre_regs().rdx - img, "request class");
    std::span<const uint8_t> d = c.pre_dump("data");
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&r);
    eq(p, d, 0x1d, "request +0x00..+0x1c");
    eq(p + 0x21, d.subspan(0x21), 2, "request +0x21..+0x22");
    eq(p + 0x24, d.subspan(0x24), 0x31, "request +0x24..+0x54");
    return uint8_t(c.post_regs().rax);
  }
};

// The calls of `hooks` inside each call of `outer`, in order, with one cursor per hook. The component lookups
// 0x29bd860 and 0x29bea20 form one queue "comp" in call order.
struct Inner {
  std::map<std::string, std::vector<ts::Call>> calls;
  std::map<std::string, size_t> cur;
  void fill(Replay& r, const ts::Call& o) {
    for (auto& [h, v] : calls) r.q[h] = within(v, cur[h], o);
    if (!calls.count("wrtlx_comp")) return;
    std::deque<const ts::Call*>& c = r.q["comp"];
    for (const char* h : {"wrtlx_comp", "wrtlx_comp2"}) {
      c.insert(c.end(), r.q[h].begin(), r.q[h].end());
      r.q.erase(h);
    }
    std::sort(c.begin(), c.end(), [](const ts::Call* a, const ts::Call* b) { return a->pre < b->pre; });
  }
};
Inner inner(ts::Recording& rec, std::initializer_list<const char*> hooks) {
  Inner in;
  for (const char* h : hooks) in.calls[h] = rec.calls(h);
  return in;
}

// The ledge frame's own engine calls.
#define FRAME_HOOKS "wrtlx_f_ent", "wrtlx_comp", "wrtlx_comp2"

uint64_t session(ts::Checker& k, const std::string& dir) {
  ts::Recording rec = ts::Recording::load(dir);
  if (!rec.hook_by_name("wrtl_upd")) {
    std::printf("%s: no wall run to ledge hooks\n", dir.c_str());
    return 0;
  }
  const uint64_t before = k.checked;
  const uint64_t img = rec.image_base;

  size_t tr = 0, tr_ok = 0;
  {
    Inner in = inner(rec, {"wrtlx_tr_rec", "wrtlx_ent", "wrtlx_tr_href", "wrtlx_tr_req"});
    for (const ts::Call& t : rec.calls("wrtl_tr")) {
      Replay r(k, t, img);
      in.fill(r, t);
      const auto& req = r.q["wrtlx_tr_req"];
      const uint32_t type = req.empty() ? 0 : pre_at<uint32_t>(*req.front(), "data");
      const bool got = TransitionWallRunToLedge(pre_at<Vec3>(t, "n"), pre_at<Vec3>(t, "v"), type, r);
      r.eq_u32(got, uint8_t(t.post_regs().rax), "TransitionWallRunToLedge result");
      r.unused();
      tr++, tr_ok += got;
    }
  }

  size_t frames = 0, poses = 0;
  {
    Inner in = inner(rec, {FRAME_HOOKS});
    for (const ts::Call& f : rec.calls("wrtl_frame")) {
      Replay r(k, f, img);
      in.fill(r, f);
      alignas(16) WallRunToLedgeRemote p;
      std::memcpy(&p, f.pre_dump("this").data(), sizeof p);
      const Mat4 m = ToLedgeFrame(p, static_cast<WallRunToLedgeRemoteCalls&>(r));
      r.eq(&m, f.post_dump("out"), 64, "ledge frame");
      r.unused();
      frames++;
    }
  }
  {
    Inner in = inner(rec, {"wrtl_frame", FRAME_HOOKS, "wrtlx_groot"});
    for (const ts::Call& c : rec.calls("wrtl_pose")) {
      Replay r(k, c, img);
      in.fill(r, c);
      alignas(16) WallRunToLedgeRemote p;
      std::memcpy(&p, c.pre_dump("this").data(), sizeof p);
      const Mat4 m = ToLedgePose(p, c.pre_regs().xmm_f(2), static_cast<WallRunToLedgeRemoteCalls&>(r));
      r.eq(&m, c.post_dump("out"), 64, "pose");
      r.unused();
      poses++;
    }
  }

  // Processor.
  size_t p_enters = 0, p_exits = 0;
  {
    Inner in = inner(rec, {FRAME_HOOKS, "wrtlx_resolve", "wrtlx_ent", "wrtlx_attach", "wrtlx_animreq",
                           "wrtlx_winfo", "wrtlx_clip", "wrtlx_range", "wrtlx_bone", "wrtlx_root", "wrtlx_pos",
                           "wrtlx_rate"});
    for (const ts::Call& c : rec.calls("wrtl_p_enter")) {
      Replay r(k, c, img);
      in.fill(r, c);
      std::span<const uint8_t> m = opt_dump(c, 0, "m154");
      r.has_m154 = !m.empty();
      if (r.has_m154) r.m154 = ts::at<uint32_t>(m, 0);
      alignas(16) WallRunToLedgeRemote p;
      std::memcpy(&p, c.pre_dump("this").data(), sizeof p);
      WallRunToLedgeRequest q;
      std::memcpy(&q, c.pre_dump("req").data(), sizeof q);
      ToLedgeProcEnter(p, q, static_cast<WallRunToLedgeRemoteCalls&>(r));
      r.eq(&p, c.post_dump("this"), sizeof p, "processor OnEnter");
      if (r.has_m154) r.eq(&r.m154, c.post_dump("m154"), 4, "processor OnEnter mover +0x154");
      r.unused();
      p_enters++;
    }
  }
  for (const ts::Call& c : rec.calls("wrtl_p_exit")) {
    Replay r(k, c, img);
    std::span<const uint8_t> m = opt_dump(c, 0, "m154");
    r.has_m154 = !m.empty();
    if (r.has_m154) r.m154 = ts::at<uint32_t>(m, 0);
    ToLedgeProcExit(static_cast<WallRunToLedgeRemoteCalls&>(r));
    r.eq(c.pre_dump("this").data(), c.post_dump("this"), 0x1d8, "processor OnExit");
    if (r.has_m154) r.eq(&r.m154, c.post_dump("m154"), 4, "processor OnExit mover +0x154");
    p_exits++;
  }

  // Driver.
  size_t d_enters = 0, cts = 0, ct_exits = 0, d_exits = 0, events = 0, updates = 0;
  {
    Inner in = inner(rec, {"wrtlx_tis", "wrtlx_inentry", "wrtlx_analog", "wrtlx_stick", "wrtlx_lock",
                           "wrtlx_resolve", "wrtlx_ent", "wrtlx_probeset", "wrtlx_campt", "wrtlx_clear",
                           "wrtlx_feet_a", "wrtlx_feet_b", "wrtlx_feet_c", "wrtlx_events"});
    for (const ts::Call& c : rec.calls("wrtl_d_enter")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.cptrs = c.pre_dump("cptrs");
      std::span<const uint8_t> cam = opt_dump(c, 0, "cam");
      if (!cam.empty()) std::memcpy(r.cam, cam.data(), sizeof r.cam);
      alignas(16) WallRunToLedgeLocal d;
      std::memcpy(&d, c.pre_dump("this").data(), sizeof d);
      WallRunToLedgeRequest q;
      std::memcpy(&q, c.pre_dump("req").data(), sizeof q);
      ToLedgeOnEnter(d, q, static_cast<WallRunToLedgeLocalCalls&>(r));
      r.eq(&d, c.post_dump("this"), sizeof d, "driver OnEnter");
      if (!cam.empty()) r.eq(r.cam, c.post_dump("cam"), sizeof r.cam, "driver OnEnter camera +0x80..+0xdf");
      r.unused();
      d_enters++;
    }
  }
  {
    Inner in = inner(rec, {"wrtlx_remote", "wrtl_frame", FRAME_HOOKS, "wrtlx_atime", "wrtlx_pos", "wrtlx_vault",
                           "wrtlx_setpn", "wrtlx_aereq", "wrtlx_jumpover", "wrtlx_fall"});
    for (const ts::Call& c : rec.calls("wrtl_ct")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.graph = c.pre_dump("graph");
      alignas(16) WallRunToLedgeLocal d;
      std::memcpy(&d, c.pre_dump("this").data(), sizeof d);
      const bool got = ToLedgeCheckTransitions(d, static_cast<WallRunToLedgeLocalCalls&>(r));
      r.eq_u32(got, uint8_t(c.post_regs().rax), "CheckTransitions result");
      r.eq(&d, c.post_dump("this"), sizeof d, "CheckTransitions driver");
      r.unused();
      cts++, ct_exits += got;
    }
  }
  {
    Inner in = inner(rec, {"wrtlx_bexit"});
    for (const ts::Call& c : rec.calls("wrtl_d_exit")) {
      Replay r(k, c, img);
      in.fill(r, c);
      ToLedgeOnExit(static_cast<WallRunToLedgeLocalCalls&>(r));
      r.eq(c.pre_dump("this").data(), c.post_dump("this"), 0x240, "driver OnExit");
      r.unused();
      d_exits++;
    }
  }
  {
    Inner in = inner(rec, {"wrtlx_alen", "wrtlx_atime", FRAME_HOOKS, "wrtlx_groot", "wrtlx_camhint"});
    for (const ts::Call& c : rec.calls("wrtl_ev")) {
      Replay r(k, c, img);
      in.fill(r, c);
      alignas(16) WallRunToLedgeLocal d;
      std::memcpy(&d, c.pre_dump("this").data(), sizeof d);
      ToLedgeEvent(d, c.pre_regs().xmm_f(1), static_cast<WallRunToLedgeLocalCalls&>(r));
      r.eq(&d, c.post_dump("this"), sizeof d, "event driver");
      r.unused();
      events++;
    }
  }
  {
    Inner in = inner(rec, {"wrtlx_event", "wrtl_frame", FRAME_HOOKS, "wrtlx_cres", "wrtlx_cflags", "wrtlx_cpos",
                           "wrtlx_cnormal", "wrtlx_cent", "wrtlx_ray", "wrtlx_query"});
    for (const ts::Call& c : rec.calls("wrtl_upd")) {
      if (uint32_t(c.pre_regs().rdx) != 1) Replay::no("update batch of more than one driver");
      Replay r(k, c, img);
      in.fill(r, c);
      r.hunter = pre_at<uint64_t>(c, "hunter");
      alignas(16) WallRunToLedgeLocal d;
      std::memcpy(&d, c.pre_dump("d").data(), sizeof d);
      ToLedgeUpdate(d, static_cast<WallRunToLedgeLocalCalls&>(r));
      r.eq(&d, c.post_dump("d"), sizeof d, "update driver");
      r.unused();
      updates++;
    }
  }
  std::printf("%s: %zu TransitionWallRunToLedge (%zu requests), %zu ledge frames, %zu poses, %zu/%zu processor "
              "OnEnter/OnExit, %zu driver OnEnter, %zu CheckTransitions (%zu exit), %zu OnExit, %zu events, "
              "%zu updates, %llu checks\n",
              dir.c_str(), tr, tr_ok, frames, poses, p_enters, p_exits, d_enters, cts, ct_exits, d_exits, events,
              updates, (unsigned long long)(k.checked - before));
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallrun_toledge_replay"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0;
  for (const std::string& d : dirs) n += session(k, d);
  if (!n) {
    std::printf("no wall run to ledge recordings\n");
    return 1;
  }
  return k.report();
}
