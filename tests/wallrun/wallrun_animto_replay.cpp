// Recorded check of HeroStateWallRunAnimToWallRun (the a2w_* hooks): TransitionAnimToWallRun 0x112b2b0, the
// processor's OnEnter 0x14125e0, OnExit 0x1412750, step 0x142c730, rays 0x1412c50 and frames 0x14127b0. Each recorded
// call runs through the port from its entry state; the engine calls are answered from the calls the game made inside
// it (per hook, in call order) and their arguments checked, and the state at return is compared.
// Usage: wallrun_animto_replay <recordings dir> <test set file> [session dir]
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>

#include "../ledge/common.h"
#include "msm2/wallrun_animto.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;
using ledgetest::opt_dump;

namespace {

constexpr uint64_t kProcClass = 0xb25d4a0;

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

bool transform(const ts::Call& c, Mat4* m, Vec3* scale) {
  std::span<const uint8_t> x = opt_dump(c, 1, "xf");
  if (!c.post_regs().rax || x.empty()) return false;
  std::memcpy(m, x.data(), sizeof *m);
  std::memcpy(scale, x.data() + 0x70, sizeof *scale);
  return true;
}

struct Replay final : WallRunAnimToTransitionCalls, WallRunAnimToCalls {
  ts::Checker& k;
  const ts::Call& outer;
  uint64_t img;
  std::map<std::string, std::deque<const ts::Call*>> q;
  std::vector<const ts::Call*> taken;
  wallprobe::JumpHunt hunt{};
  Mat4 actor{};
  bool has_actor = false;
  Vec3 delta{};
  WallRunProbe probe{};
  uint64_t lines = 0;
  uint32_t line_comp = 0, mover = 0, clip_id = 0;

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
  const ts::Call& entity(uint32_t key, const char* what) {
    const ts::Call& c = take("a2wx_tent");
    eq(&key, c.pre_dump("h"), 4, what);
    return c;
  }

  // WallRunAnimToTransitionCalls.
  const wallprobe::JumpHunt& Hunt() override {
    std::memcpy(&hunt, take("a2wx_hunt").post_dump("h").data(), sizeof hunt);
    return hunt;
  }
  uint64_t EntityRef(uint32_t key) override {
    entity(key, "entity ref key");
    return post_at<uint64_t>(take("a2wx_tref"), "out");
  }
  Vec3 PointToEntity(const Vec3& p, uint32_t key) override {
    entity(key, "point key");
    const ts::Call& c = take("a2wx_tpoint");
    eq(&p, c.pre_dump("p"), 12, "point to entity");
    return post_at<Vec3>(c, "out");
  }
  Vec3 DirToEntity(const Vec3& v, uint32_t key) override {
    entity(key, "direction key");
    const ts::Call& c = take("a2wx_tdir");
    eq(&v, c.pre_dump("v"), 12, "direction to entity");
    return post_at<Vec3>(c, "out");
  }
  Vec3 PointToRef(const Vec3& p, uint64_t ref) override {
    const ts::Call& c = take("a2wx_tpref");
    eq(&p, c.pre_dump("p"), 12, "point to ref");
    eq(&ref, c.pre_dump("ref"), 8, "point ref");
    return post_at<Vec3>(c, "out");
  }
  Vec3 DirToRef(const Vec3& v, uint64_t ref) override {
    const ts::Call& c = take("a2wx_tdref");
    eq(&v, c.pre_dump("v"), 12, "direction to ref");
    eq(&ref, c.pre_dump("ref"), 8, "direction ref");
    return post_at<Vec3>(c, "out");
  }
  bool Request(const WallRunAnimToRequest& r) override {
    const ts::Call& c = take("a2wx_req");
    eq_u32(kProcClass, c.pre_regs().rdx - img, "request class");
    std::span<const uint8_t> d = c.pre_dump("data");
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&r);
    eq(p, d, 0x1d, "request +0x00..+0x1c");
    eq(p + 0x21, d.subspan(0x21), 2, "request +0x21..+0x22");
    eq(p + 0x24, d.subspan(0x24), 0x57, "request +0x24..+0x7a");
    eq(p + 0x7c, d.subspan(0x7c), 0x1c, "request +0x7c..+0x97");
    return uint8_t(c.post_regs().rax);
  }

  // WallRunAnimToCalls.
  uint32_t ResolveHandle(uint64_t ref) override {
    const ts::Call& c = take("a2wx_resolve");
    eq(&ref, c.pre_dump("ref"), 8, "resolve ref");
    return post_at<uint32_t>(c, "h");
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) override {
    const ts::Call& c = take("a2wx_ent");
    eq(&handle, c.pre_dump("h"), 4, "wall entity handle");
    return transform(c, m, scale);
  }
  bool RefTransform(uint64_t ref, Mat4* m, Vec3* scale) override {
    const ts::Call& c = take("a2wx_rent");
    eq(&ref, c.pre_dump("ref"), 8, "target entity ref");
    return transform(c, m, scale);
  }
  void MoverWallAttach(uint32_t handle) override {
    eq_u32(handle, take("a2wx_attach").pre_regs().r8, "mover wall attach handle");
  }
  void MoverFlagsSet() override { take("a2wx_fset"); }
  void BaseExit() override { take("a2wx_bexit"); }
  void ExitA8() override {}
  void MoverWallDetach() override { eq_u32(1, uint8_t(take("a2wx_detach").pre_regs().rdx), "mover wall detach"); }
  void MoverFlagsClear() override { take("a2wx_fclear"); }
  void MoverAnimDriven(bool on) override { mover = on ? mover | 1 : mover & ~1u; }
  Vec3 ActorPosition() override { return post_at<Vec3>(take("a2wx_pos"), "pos"); }
  const Mat4* ActorMatrix() override {
    if (!has_actor) no("actor matrix outside OnEnter and the step");
    return &actor;
  }
  void WallInfo(const Vec3& normal, const Vec3& vel) override {
    const ts::Call& c = take("a2wx_winfo");
    eq(&normal, c.pre_dump("n"), 12, "wall info normal");
    eq(&vel, c.pre_dump("v"), 12, "wall info velocity");
  }
  void AnimRequest(uint32_t anim) override { eq_u32(anim, take("a2wx_animreq").pre_regs().r8, "anim request"); }
  void AnimRate(float rate) override { eq_f(rate, take("a2wx_rate").pre_regs().xmm_f(1), "anim rate"); }
  void GraphVar(uint32_t hash, float v) override {
    const ts::Call& c = take("a2wx_gvar");
    eq_u32(hash, c.pre_regs().rdx, "graph var hash");
    eq_f(v, c.pre_regs().xmm_f(2), "graph var value");
  }
  float AnimTime() override { return take("a2wx_atime").post_regs().xmm_f(0); }
  float AnimSpeed() override { return take("a2wx_aspeed").post_regs().xmm_f(0); }
  float AnimLength() override { return take("a2wx_alen").post_regs().xmm_f(0); }
  WallRunAnimToRoot RootMotion(float from, float to) override {
    const ts::Call& c = take("a2wx_root");
    eq_f(from, c.pre_regs().xmm_f(2), "root motion from");
    eq_f(to, c.pre_regs().xmm_f(3), "root motion to");
    WallRunAnimToRoot r;
    std::memcpy(&r, c.post_dump("out").data(), sizeof r);
    return r;
  }
  Vec3 FrameDelta() override { return delta; }
  bool Facing(Vec3* facing, const Vec3& dir) override {
    const ts::Call& c = take("a2wx_face");
    eq(facing, c.pre_dump("f"), 12, "facing in");
    eq(&dir, c.pre_dump("req"), 12, "facing direction");
    *facing = post_at<Vec3>(c, "f");
    return uint8_t(c.post_regs().rax);
  }
  const void* ClipFind(uint32_t anim) override {
    const ts::Call& p = take("a2wx_cprobe");
    eq_u32(anim, p.pre_regs().r8, "clip anim");
    clip_id = post_at<uint32_t>(p, "id");
    const ts::Call& c = take("a2wx_clip");
    eq_u32(clip_id, c.pre_regs().rdx, "clip id");
    return c.post_regs().rax ? &c : nullptr;
  }
  float ClipLength(const void* clip) override { return post_at<float>(*static_cast<const ts::Call*>(clip), "len"); }
  float ConfigRange(const void* clip, uint32_t hash) override {
    const ts::Call& c = take("a2wx_range");
    eq_u32(uint32_t(static_cast<const ts::Call*>(clip)->post_regs().rax), c.pre_regs().rdx, "range clip");
    eq_u32(hash, c.pre_regs().r8, "range hash");
    return c.post_regs().xmm_f(0);
  }
  Vec3 ClipTranslation(const void* clip, float t) override {
    const ts::Call& c = take("a2wx_ctr");
    eq_u32(uint32_t(static_cast<const ts::Call*>(clip)->post_regs().rax), c.pre_regs().rdx, "translation clip");
    eq(&t, c.pre_dump("t"), 4, "translation time");
    return post_at<Vec3>(c, "out", 0x14);
  }
  void ClipRelease() override { eq_u32(clip_id, take("a2wx_crel").pre_regs().rdx, "clip release id"); }
  const void* PlayingClip() override {
    const ts::Call& c = take("a2wx_clip");
    return c.post_regs().rax ? &c : nullptr;
  }
  float ActorEvent(uint32_t hash) override {
    const ts::Call& c = take("a2wx_event");
    eq_u32(hash, c.pre_regs().rdx, "actor event hash");
    return c.post_regs().xmm_f(0);
  }
  Mat4 BoneMatrix(const void* clip, float t) override {
    const ts::Call& c = take("a2wx_bone");
    eq_u32(uint32_t(static_cast<const ts::Call*>(clip)->post_regs().rax), c.pre_regs().rcx, "bone clip");
    eq_f(t, c.pre_regs().xmm_f(3), "bone time");
    Mat4 m;
    std::memcpy(&m, c.post_dump("out").data(), sizeof m);
    return m;
  }
  void RegisterEvents() override {
    for (int i = 0; i < 2; ++i) {
      std::span<const uint8_t> d = take("a2wx_events").pre_dump("desc");
      k.eq_u32(uint32_t(ts::at<uint64_t>(d, 0) - img), 0x142b8a0, "event callback", outer.frame);
      k.eq_u32(ts::at<uint32_t>(d, 0x28), 0x10101, "event flags", outer.frame);
    }
  }
  // [cache+0x2e8] is dumped at OnExit only; in OnEnter the line prepare call shows it, and its +0x1c is the
  // processor's line_comp after OnEnter.
  const void* LineCache() override {
    if (lines) return reinterpret_cast<const void*>(lines);
    const auto& d = q["a2wx_ikprep"];
    return d.empty() ? nullptr : reinterpret_cast<const void*>(d.front()->pre_regs().rcx);
  }
  uint32_t LineComponentId(const void*) override { return line_comp; }
  void LinePrepare(const void* p) override {
    eq_u32(uint32_t(reinterpret_cast<uint64_t>(p)), take("a2wx_ikprep").pre_regs().rcx, "line prepare");
  }
  const void* LineById(uint32_t id) override {
    const ts::Call& c = take("a2wx_ikid");
    eq(&id, c.pre_dump("id"), 4, "line system id");
    return reinterpret_cast<const void*>(c.post_regs().rax);
  }
  void LineStart(const void* p, uint32_t* h, bool hand) override {
    const ts::Call& c = take("a2wx_ikacq");
    eq_u32(uint32_t(reinterpret_cast<uint64_t>(p)), c.pre_regs().rcx, "line start system");
    eq_u32(hand, uint8_t(c.pre_regs().r9), "line hand");
    *h = post_at<uint32_t>(c, "id");
  }
  void LineTarget(const void* p, uint32_t h, const Vec3& at) override {
    const ts::Call& c = take("a2wx_iktgt");
    eq_u32(uint32_t(reinterpret_cast<uint64_t>(p)), c.pre_regs().rcx, "line target system");
    eq_u32(h, c.pre_regs().rdx, "line target handle");
    eq(&at, c.pre_dump("p"), 12, "line target point");
  }
  void LineRelease(const void*, uint32_t* h) override {
    const ts::Call& c = take("a2wx_ikrel");
    eq(h, c.pre_dump("id"), 4, "line release handle");
    *h = post_at<uint32_t>(c, "id");
  }
  float JointHeight(uint32_t) override { no("joint height (the hand grab)"); }
  bool RaysDone(const uint32_t* h) override {
    const ts::Call& c = take("a2wx_rdone");
    eq(h, c.pre_dump("h"), 12, "rays done handles");
    return uint8_t(c.post_regs().rax);
  }
  const void* RayResult(uint32_t* h) override {
    const ts::Call& c = take("a2wx_cres");
    eq(h, c.pre_dump("h"), 4, "ray result handle");
    *h = 0xffff;
    return c.post_regs().rax ? &c : nullptr;
  }
  Vec3 RayHit(const void*) override { return post_at<Vec3>(take("a2wx_cpos"), "p"); }
  void IssueRays(const Vec3& from, const Vec3 (&to)[3], uint32_t (&h)[3]) override {
    for (int i = 0; i < 3; ++i) {
      const ts::Call& c = take("a2wx_ray");
      eq(&from, c.pre_dump("from"), 12, "ray from");
      eq(&to[i], c.pre_dump("to"), 12, "ray to");
      h[i] = post_at<uint32_t>(c, "h");
    }
  }
  const WallRunProbe& Probe() override { return probe; }
  void Move(const Vec3& disp, const Vec3& facing, bool flag) override {
    const ts::Call& c = take("a2wx_move");
    eq(&disp, c.pre_dump("d"), 12, "move displacement");
    eq(&facing, c.pre_dump("f"), 12, "move facing");
    eq_u32(flag, uint8_t(c.pre_regs().r9), "move flag");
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

WallRunAnimTo proc(std::span<const uint8_t> b) {
  alignas(16) WallRunAnimTo p;
  std::memcpy(&p, b.data(), sizeof p);
  return p;
}

void actor(Replay& r, const ts::Call& c) {
  std::memcpy(&r.actor, c.pre_dump("am").data(), sizeof r.actor);
  r.has_actor = true;
  r.mover = pre_at<uint32_t>(c, "mover");
}

uint64_t session(ts::Checker& k, const std::string& dir) {
  ts::Recording rec = ts::Recording::load(dir);
  if (!rec.hook_by_name("a2w_step")) {
    std::printf("%s: no AnimToWallRun hooks\n", dir.c_str());
    return 0;
  }
  const uint64_t before = k.checked;
  const uint64_t img = rec.image_base;

  size_t tr = 0, tr_ok = 0;
  {
    Inner in = inner(rec, {"a2wx_hunt", "a2wx_tent", "a2wx_tref", "a2wx_tpoint", "a2wx_tdir", "a2wx_tpref",
                           "a2wx_tdref", "a2wx_req"});
    for (const ts::Call& t : rec.calls("a2w_tr")) {
      Replay r(k, t, img);
      in.fill(r, t);
      const auto& req = r.q["a2wx_req"];
      const uint32_t type = req.empty() ? 0 : pre_at<uint32_t>(*req.front(), "data");
      const bool got = TransitionAnimToWallRun(pre_at<Vec3>(t, "pos"), pre_at<Vec3>(t, "n"), pre_at<Vec3>(t, "v"),
                                               uint32_t(t.pre_regs().r9), pre_at<float>(t, "stk"), type, r);
      r.eq_u32(got, uint8_t(t.post_regs().rax), "TransitionAnimToWallRun result");
      r.unused();
      tr++, tr_ok += got;
    }
  }

  size_t enters = 0, exits = 0, steps = 0, rays = 0, frames = 0;
  {
    Inner in = inner(rec, {"a2wx_resolve", "a2wx_ent", "a2wx_rent", "a2wx_attach", "a2wx_fset", "a2wx_pos",
                           "a2wx_winfo", "a2wx_gvar", "a2wx_cprobe", "a2wx_clip", "a2wx_range", "a2wx_ctr",
                           "a2wx_crel", "a2wx_animreq", "a2wx_rate", "a2wx_event", "a2wx_alen", "a2wx_bone",
                           "a2wx_ikprep", "a2wx_events"});
    for (const ts::Call& c : rec.calls("a2w_enter")) {
      Replay r(k, c, img);
      in.fill(r, c);
      actor(r, c);
      WallRunAnimTo p = proc(c.pre_dump("this"));
      r.line_comp = proc(c.post_dump("this")).line_comp;
      WallRunAnimToRequest q;
      std::memcpy(&q, c.pre_dump("req").data(), sizeof q);
      AnimToOnEnter(p, q, r);
      r.eq(&p, c.post_dump("this"), sizeof p, "OnEnter processor");
      r.eq(&r.mover, c.post_dump("mover"), 4, "OnEnter mover flags");
      r.unused();
      enters++;
    }
  }
  {
    Inner in = inner(rec, {"a2wx_bexit", "a2wx_detach", "a2wx_fclear", "a2wx_ikrel"});
    for (const ts::Call& c : rec.calls("a2w_exit")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.lines = pre_at<uint64_t>(c, "ik");
      WallRunAnimTo p = proc(c.pre_dump("this"));
      AnimToOnExit(p, r);
      r.eq(&p, c.post_dump("this"), sizeof p, "OnExit processor");
      r.unused();
      exits++;
    }
  }
  {
    Inner in = inner(rec, {"a2wx_atime", "a2wx_aspeed", "a2wx_root", "a2wx_pos", "a2wx_face", "a2wx_move",
                           "a2wx_ikid", "a2wx_ikrel", "a2wx_ikacq", "a2wx_iktgt", "a2wx_joint", "a2wx_winfo"});
    for (const ts::Call& c : rec.calls("a2w_step")) {
      Replay r(k, c, img);
      in.fill(r, c);
      actor(r, c);
      r.delta = pre_at<Vec3>(c, "delta");
      std::span<const uint8_t> w = c.pre_dump("wall");
      std::memcpy(reinterpret_cast<uint8_t*>(&r.probe) + 0x11b0, w.data(), w.size());
      WallRunAnimTo p = proc(c.pre_dump("this"));
      AnimToStep(p, c.pre_regs().xmm_f(1), r);
      r.eq(&p, c.post_dump("this"), sizeof p, "step processor");
      r.eq(&r.mover, c.post_dump("mover"), 4, "step mover flags");
      r.unused();
      steps++;
    }
  }
  {
    Inner in = inner(rec, {"a2wx_rdone", "a2wx_cres", "a2wx_cpos", "a2wx_ray"});
    for (const ts::Call& c : rec.calls("a2w_rays")) {
      Replay r(k, c, img);
      in.fill(r, c);
      WallRunAnimTo p = proc(c.pre_dump("this"));
      AnimToRays(p, r);
      r.eq(&p, c.post_dump("this"), sizeof p, "rays processor");
      r.unused();
      rays++;
    }
  }
  {
    Inner in = inner(rec, {"a2wx_ent", "a2wx_rent", "a2wx_winfo"});
    for (const ts::Call& c : rec.calls("a2w_frames")) {
      Replay r(k, c, img);
      in.fill(r, c);
      WallRunAnimTo p = proc(c.pre_dump("this"));
      AnimToFrames(p, r);
      r.eq(&p, c.post_dump("this"), sizeof p, "frames processor");
      r.unused();
      frames++;
    }
  }
  std::printf("%s: %zu TransitionAnimToWallRun (%zu requests), %zu/%zu OnEnter/OnExit, %zu steps, %zu rays, "
              "%zu frames, %llu checks\n",
              dir.c_str(), tr, tr_ok, enters, exits, steps, rays, frames, (unsigned long long)(k.checked - before));
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallrun_animto_replay"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0;
  for (const std::string& d : dirs) n += session(k, d);
  if (!n) {
    std::printf("no AnimToWallRun recordings\n");
    return 1;
  }
  return k.report();
}
