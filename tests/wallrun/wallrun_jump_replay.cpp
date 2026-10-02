// Recorded check of the wall run jump (harness/hook/specs/testset/wallrun.spec): TransitionWallRunJump 0x1129240
// from the wall run's CheckTransitions, and HeroStateWallRunJump's driver (motion 0x141ba30, vf19 0x141b5f0,
// CheckTransitions 0x141b0d0 with the re-entry 0x1414610) and processor (receiver 0x1419ce0, vf20 0x1419f70). Each
// recorded call runs through the port from its entry state; the engine calls are answered from the calls the game
// made inside it (per hook, in call order) and their arguments checked, and the state at return is compared. The
// wall entity's transform is not recorded: the replay answers none (the dev/wallrun walls have none), which the
// compared state checks. Not replayed: the OnEnters, OnExits and the processor's phase A, whose engine calls are
// not all hooked. Usage: wallrun_jump_replay <recordings dir> <test set file> [session dir]
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <deque>
#include <iterator>
#include <map>

#include "msm2/wallrun_jumpstate.h"
#include "msm2/wallrun_wrjump.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;

namespace {

constexpr uint64_t kProcClass = 0xb25e260;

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

struct Replay final : WallRunJumpLocalCalls, WallRunJumpCalls, WallRunJumpRemoteCalls {
  ts::Checker& k;
  const ts::Call& outer;
  uint64_t img;
  std::map<std::string, std::deque<const ts::Call*>> q;
  alignas(16) Mat4 xform{};
  bool has_xform = false;
  alignas(16) WallRunJumpRemote remote{};
  bool stamped = false, crested = false, requested = false;
  std::vector<const ts::Call*> taken;

  Replay(ts::Checker& k, const ts::Call& o, uint64_t img) : k(k), outer(o), img(img) {}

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
  // Calls made inside an engine call the port made (the request's own entity lookups) are that call's. A hook
  // without a post record (0x14140a0) ends where the next call the port made starts: the game makes them in a
  // row.
  void unused() {
    std::sort(taken.begin(), taken.end(), [](const ts::Call* a, const ts::Call* b) { return a->pre < b->pre; });
    auto nested = [&](const ts::Call* c) {
      for (size_t i = 0; i < taken.size(); i++) {
        const ts::Call& t = *taken[i];
        const ts::CallRecord* end = t.post ? t.post : i + 1 < taken.size() ? taken[i + 1]->pre : outer.post;
        if (c->pre > t.pre && c->pre < end && c->pre->tid == t.pre->tid) return true;
      }
      return false;
    };
    for (auto& [h, left] : q) {
      uint64_t n = std::count_if(left.begin(), left.end(), [&](const ts::Call* c) { return !nested(c); });
      k.eq_bytes(span_of(&n, 8), span_of("\0\0\0\0\0\0\0\0", 8), ("calls the port did not make: " + h).c_str(),
                 outer.frame);
    }
  }
  const WallRunJumpRemote& remote_from(const ts::Call& c) {
    std::memset(&remote, 0, sizeof remote);
    std::memcpy(reinterpret_cast<uint8_t*>(&remote) + 0x3d0, c.post_dump("p").data(), 0x60);
    return remote;
  }
  [[noreturn]] static void no(const char* what) {
    std::fprintf(stderr, "not replayed: %s\n", what);
    __builtin_trap();
  }

  // WallRunJumpLocalCalls (motion, vf19, CheckTransitions).
  const WallRunJumpRemote& Remote() override { return remote_from(take("wrjx_m_proc")); }
  const WallRunJumpRemote& RemoteComponent() override {
    const ts::Call& c = take("wrx_comp_860");
    eq_u32(uint32_t(c.pre_regs().rdx - img), kProcClass, "remote component class");
    return remote_from(c);
  }
  Vec3 Position() override { return post_at<Vec3>(take("wrjx_m_pos"), "pos"); }
  bool WallTransform(uint32_t, Mat4*, Vec3*) override { return false; }
  const Mat4* ActorMatrix() override { return has_xform ? &xform : nullptr; }
  Vec3 MoverVelocity() override { return post_at<Vec3>(take("wrx_movervel"), "v"); }
  float FrameRate() override { return take("wrjx_ct_scale").post_regs().xmm_f(0); }
  bool InPhase() override { return uint8_t(take("wrjx_ct_phase").post_regs().rax); }
  bool Fall() override { return uint8_t(take("wrjx_ct_fall").post_regs().rax); }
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
  float TimeInState() override { no("TimeInState"); }
  bool CacheActionHeld(uint32_t) override { no("CacheActionHeld"); }
  Vec3 StickWorld(float*, float*) override { no("StickWorld"); }
  void AbilityLock() override { no("AbilityLock"); }
  void CameraEnterFlags() override { no("CameraEnterFlags"); }
  uint32_t ResolveHandle(uint64_t) override { no("ResolveHandle"); }
  void ProbeSetWall(const Vec3&, const Vec3&, const Vec3&) override { no("ProbeSetWall"); }
  void Cache2d8Enter() override { no("Cache2d8Enter"); }
  void CameraJumpEnter() override { no("CameraJumpEnter"); }
  uint64_t MessageDesc(const char*) override { no("MessageDesc"); }
  void BaseExit() override { no("BaseExit"); }
  void AbilityUnlock() override { no("AbilityUnlock"); }
  void Cache2d8Exit() override { no("Cache2d8Exit"); }
  void CameraJumpExit() override { no("CameraJumpExit"); }
  void SendJumpAction(const Vec3&, const Vec3&, float) override { no("SendJumpAction"); }

  // WallRunJumpCalls (TransitionWallRunJump).
  float JumpWindow() override { return pre_at<float>(outer, "win"); }
  bool Pressed(float window) override {
    const ts::Call& c = take("wj_pressed");
    eq_u32(uint32_t(c.pre_regs().rdx), 0xd69724b0, "pressed action");
    eq(&window, span_of(c.pre_regs().xmm[2], 4), 4, "pressed window");
    return uint8_t(c.post_regs().rax);
  }
  const wallprobe::ContourResult& LedgeContour() override {
    static wallprobe::ContourResult r;
    std::memcpy(&r, outer.post_dump("rec").data(), sizeof r);
    return r;
  }
  void StampA44() override { stamped = true; }
  bool TopCrest(const wallprobe::ContourResult& c, float speed) override {
    crested = true;
    const ts::Call& l = take("wrjx_ledge");
    eq(&c.x4, span_of(l.pre_regs().xmm[2], 4), 4, "top crest ledge t");
    eq_u32(c.x8 != 0, uint8_t(l.pre_regs().r9), "top crest ledge flag");
    const ts::Call& x = take("wrjx_crest");
    eq(&speed, span_of(x.pre_regs().xmm[2], 4), 4, "top crest speed");
    eq_u32(1, uint8_t(x.pre_regs().r9), "top crest force");
    return uint8_t(x.post_regs().rax);
  }
  uint32_t WallEntityKey() override {
    const ts::Call& c = take("wrx_sidestep2");
    if (!c.post_regs().rax) return 0;
    std::span<const uint8_t> e = c.post_dump("ent");
    return (uint32_t(ts::at<uint16_t>(e, 8)) & 0x7ff) << 20 | (ts::at<uint32_t>(e, 0xc) & 0xfffff);
  }
  bool RequestJump(const WallRunJumpRequest& r) override {
    requested = true;
    const ts::Call& s = take("wrjx_setpn");
    eq(&r.point, s.pre_dump("p"), 12, "wall run jump point");
    eq(&r.normal, s.pre_dump("n"), 12, "wall run jump normal");
    eq_u32(r.handle, uint32_t(s.pre_regs().r9), "wall run jump handle");
    eq(&r.vel, take("wrjx_setvel").pre_dump("v"), 12, "wall run jump vel");
    const ts::Call& c = take("wrjx_req");
    eq_u32(uint32_t(c.pre_regs().rdx - img), kProcClass, "wall run jump request class");
    std::span<const uint8_t> d = c.pre_dump("data");
    eq(&r.anim, d.subspan(0x44), 4, "wall run jump anim");
    eq(&r.f58, d.subspan(0x58), 4, "wall run jump +0x58");
    eq(&r.f58, d.subspan(0x5c), 4, "wall run jump +0x5c");
    return uint8_t(c.post_regs().rax);
  }

  // WallRunJumpRemoteCalls (receiver, vf20).
  void Move(const Vec3& disp, const Vec3& forward) override {
    const ts::Call& c = take("wrjx_p_move");
    eq(&disp, c.pre_dump("disp"), 12, "receiver move disp");
    eq(&forward, c.pre_dump("facing"), 12, "receiver move facing");
  }
  float Dt() override { return take("wrjx_p_dt").post_regs().xmm_f(0); }
  void WallInfo(const Vec3& normal, const Vec3& vel_dir) override {
    const ts::Call& c = take("wrx_wallinfo");
    eq(&normal, c.pre_dump("n"), 12, "vf20 wall info normal");
    eq(&vel_dir, c.pre_dump("v"), 12, "vf20 wall info vel_dir");
  }
  void MoverWallAttach(uint32_t) override { no("MoverWallAttach"); }
  void MoverFlagsSet() override { no("MoverFlagsSet"); }
  void MoverFlagsClear() override { no("MoverFlagsClear"); }
  void MoverWallDetach() override { no("MoverWallDetach"); }
  void ExitA8() override { no("ExitA8"); }
  uint64_t ClipLookup(uint32_t) override { no("ClipLookup"); }
  float ClipRange(uint64_t, uint32_t) override { no("ClipRange"); }
  float ClipLength(uint64_t) override { no("ClipLength"); }
  void AnimRequest(uint32_t) override { no("AnimRequest"); }
  float AnimTime() override { no("AnimTime"); }
  float AnimRate() override { no("AnimRate"); }
  float AnimLength() override { no("AnimLength"); }
  void SetAnimRate(float) override { no("SetAnimRate"); }
  void RegisterEvents() override { no("RegisterEvents"); }
  float LandOffset() override { no("LandOffset"); }
  Vec3 ActorPosition() override { no("ActorPosition"); }
  void Predict(predict::TrajectoryResult&, const predict::PredictArgs&) override { no("Predict"); }
  bool HasEffects() override { no("HasEffects"); }
  void StopEffect(uint32_t*) override { no("StopEffect"); }
  void StartEffect(uint32_t*, uint8_t) override { no("StartEffect"); }
  void PlaceEffect(uint32_t, uint32_t, const Vec3&) override { no("PlaceEffect"); }
};

// The calls of `hooks` inside each call of `outer`, in order, with one cursor per hook.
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

uint64_t session(ts::Checker& k, const std::string& dir) {
  ts::Recording rec = ts::Recording::load(dir);
  if (!rec.hook_by_name("wrj_l_motion")) {
    std::printf("%s: no wall run jump hooks\n", dir.c_str());
    return 0;
  }
  const uint64_t before = k.checked;

  // TransitionWallRunJump.
  size_t tj = 0, tj_req = 0, tj_crest = 0, tj_ledge = 0;
  {
    Inner in = inner(rec, {"wj_pressed", "wrx_sidestep2", "wrjx_ledge", "wrjx_crest", "wrjx_setpn", "wrjx_setvel",
                           "wrjx_req"});
    for (const ts::Call& t : rec.calls("wrx_tm_wrjump")) {
      Replay r(k, t, rec.image_base);
      in.fill(r, t);
      std::span<const uint8_t> f = t.pre_dump("tmf");
      WallRunJumpTm tm;
      tm.f7c3 = f[0xc3], tm.f7ff = f[0xff], tm.fb1e = f[0x41e];
      std::memcpy(&tm.f76c, f.data() + 0x6c, 12), std::memcpy(&tm.f7d4, f.data() + 0xd4, 4);
      std::memcpy(&tm.pos, f.data() + 0x10, 12);
      const bool got = TransitionWallRunJump(tm, pre_at<Vec3>(t, "n"), pre_at<Vec3>(t, "vd"),
                                             t.pre_regs().xmm_f(3), r);
      k.eq_u32(got, uint8_t(t.post_regs().rax), "TransitionWallRunJump result", t.frame);
      if (!r.stamped) r.eq(f.data() + 0x344, t.post_dump("a44"), 4, "TransitionWallRunJump +0xa44 kept");
      r.unused();
      tj++, tj_req += r.requested, tj_crest += r.crested, tj_ledge += post_at<uint8_t>(t, "rec", 0x30);
    }
  }

  // Driver: motion, vf19, CheckTransitions.
  std::vector<std::pair<uint64_t, std::array<uint8_t, 0x218>>> motion_post;
  size_t motions = 0, frames19 = 0, cts = 0, ct_exits = 0;
  {
    Inner in = inner(rec, {"wrjx_m_proc", "wrjx_m_pos"});
    for (const ts::Call& m : rec.calls("wrj_l_motion")) {
      Replay r(k, m, rec.image_base);
      in.fill(r, m);
      alignas(16) WallRunJumpLocal d;
      std::memcpy(&d, m.pre_dump("this").data(), sizeof d);
      const Vec3 out = JumpMotion(d, m.pre_regs().xmm_f(2), r);
      k.eq_bytes(span_of(&d, sizeof d), m.post_dump("this"), "jump motion driver", m.frame);
      k.eq_bytes(span_of(&out, 12), m.post_dump("out"), "jump motion displacement", m.frame);
      r.unused();
      std::array<uint8_t, 0x218> b;
      std::memcpy(b.data(), m.post_dump("this").data(), b.size());
      motion_post.push_back({m.frame, b});
      motions++;
    }
  }
  for (const ts::Call& v : rec.calls("wrj_l_vf19")) {
    Replay r(k, v, rec.image_base);
    alignas(16) WallRunJumpLocal d;
    std::memcpy(&d, v.pre_dump("this").data(), sizeof d);
    JumpFrame(d, r);
    k.eq_bytes(span_of(&d, sizeof d), v.post_dump("this"), "jump vf19 driver", v.frame);
    frames19++;
  }
  {
    Inner in = inner(rec, {"wrx_comp_860", "wrjx_m_pos", "wrx_movervel", "wrjx_ct_scale", "wrjx_ct_phase",
                           "wrjx_ct_fall", "wrjx_rw_set", "wrjx_rw_up", "wrjx_rw_req"});
    for (const ts::Call& c : rec.calls("wrj_l_ct")) {
      Replay r(k, c, rec.image_base);
      in.fill(r, c);
      std::memcpy(&r.xform, c.pre_dump("xform").data(), sizeof r.xform);
      r.has_xform = true;
      alignas(16) static WallRunProbe W;
      std::memset(&W, 0, sizeof W);
      std::memcpy(reinterpret_cast<uint8_t*>(&W) + 0x11a0, c.pre_dump("W").data(), 0xa4);
      WallRunReentryTm tm;
      std::memcpy(&tm, c.pre_dump("tmb04").data(), sizeof tm);
      alignas(16) WallRunJumpLocal d;
      std::memcpy(&d, c.pre_dump("this").data(), sizeof d);
      const bool got = JumpCheckTransitions(d, W, tm, r);
      k.eq_u32(got, uint8_t(c.post_regs().rax), "jump CheckTransitions result", c.frame);
      k.eq_bytes(span_of(&d, sizeof d), c.post_dump("this"), "jump CheckTransitions driver", c.frame);
      r.unused();
      cts++, ct_exits += got;
    }
  }

  // Processor: receiver (message from the driver's motion of that frame), vf20.
  size_t recvs = 0, frames20 = 0;
  {
    Inner in = inner(rec, {"wrjx_p_move", "wrjx_p_dt"});
    for (const ts::Call& c : rec.calls("wrj_p_recv")) {
      Replay r(k, c, rec.image_base);
      in.fill(r, c);
      const auto m = std::find_if(motion_post.begin(), motion_post.end(), [&](auto& x) { return x.first == c.frame; });
      if (m == motion_post.end() || r.q["wrjx_p_move"].size() != 1) __builtin_trap();
      WallRunJumpMessage msg;
      const ts::Call& mv = *r.q["wrjx_p_move"].front();
      std::memcpy(&msg.disp, mv.pre_dump("disp").data(), 12);
      std::memcpy(&msg.forward, mv.pre_dump("facing").data(), 12);
      std::memcpy(&msg.grav, m->second.data() + offsetof(WallRunJumpLocal, grav), 4);
      alignas(16) WallRunJumpRemote p;
      std::memcpy(&p, c.pre_dump("this").data(), sizeof p);
      JumpProcReceive(p, msg, r);
      k.eq_bytes(span_of(&p, sizeof p), c.post_dump("this"), "jump receiver processor", c.frame);
      r.unused();
      recvs++;
    }
  }
  {
    Inner in = inner(rec, {"wrx_wallinfo"});
    for (const ts::Call& v : rec.calls("wrj_p_vf20")) {
      Replay r(k, v, rec.image_base);
      in.fill(r, v);
      alignas(16) WallRunJumpRemote p;
      std::memcpy(&p, v.pre_dump("this").data(), sizeof p);
      JumpProcFrame(p, r);
      k.eq_bytes(span_of(&p, sizeof p), v.post_dump("this"), "jump vf20 processor", v.frame);
      r.unused();
      frames20++;
    }
  }
  std::printf("%s: %zu TransitionWallRunJump calls (%zu with the ledge ok, %zu top crest tries, %zu requests), "
              "%zu motion, %zu vf19, %zu CheckTransitions (%zu exit), %zu receiver, %zu vf20 calls, %llu checks\n",
              dir.c_str(), tj, tj_ledge, tj_crest, tj_req, motions, frames19, cts, ct_exits, recvs, frames20,
              (unsigned long long)(k.checked - before));
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallrun_jump_replay"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0;
  for (const std::string& d : dirs) n += session(k, d);
  if (!n) {
    std::printf("no wall run jump recordings\n");
    return 1;
  }
  return k.report();
}
