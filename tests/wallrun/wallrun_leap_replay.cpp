// Recorded check of HeroStateWallRunLeap (the lp_* hooks): TransitionWallRunLeap 0x1128640, the processor's OnEnter
// 0x1343e90, OnExit 0x1344460, motion 0x1345ae0 and batch B's frames 0x1344d50 + 0x13452c0, the driver's
// CheckTransitions 0x1346430 and the batch's wall info 0xf331d0. Each recorded call runs through the port from its
// entry state; the engine calls are answered from the calls the game made inside it (per hook, in call order) and
// their arguments checked, and the state at return is compared. Usage: wallrun_leap_replay <recordings dir>
// <test set file> [session dir]
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>

#include "../ledge/common.h"
#include "msm2/wallrun_leap.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;
using ledgetest::opt_dump;

namespace {

constexpr uint64_t kProcClass = 0xb24c240;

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

struct Replay final : WallRunLeapTransitionCalls, WallRunLeapCalls, WallRunLeapLocalCalls {
  ts::Checker& k;
  const ts::Call& outer;
  uint64_t img;
  std::map<std::string, std::deque<const ts::Call*>> q;
  std::vector<const ts::Call*> taken;
  std::span<const uint8_t> graph;
  uint64_t lines = 0, mgr = 0;
  uint8_t probe_flag = 0;
  bool e38 = false;
  WallRunLeapContact contact{};
  const ts::Call* ent = nullptr;  // the last entity lookup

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
  const ts::Call& entity(uint32_t h, const char* what) {
    ent = &take("lpx_ent");
    eq(&h, ent->pre_dump("h"), 4, what);
    return *ent;
  }

  // WallRunLeapTransitionCalls.
  bool LeapPressed() override {
    const ts::Call& c = take("lpx_pressed");
    eq_u32(0xd69724b0, c.pre_regs().rdx, "leap button");
    eq_f(0.2f, c.pre_regs().xmm_f(2), "leap button window");
    return uint8_t(c.post_regs().rax);
  }
  Vec3 WallNormal() override { return post_at<Vec3>(take("lpx_normal"), "out"); }
  bool ProbeTarget(Vec3* point, Vec3* normal, uint32_t* handle) override {
    const ts::Call& c = take("lpx_target");
    *point = post_at<Vec3>(c, "pt"), *normal = post_at<Vec3>(c, "n"), *handle = post_at<uint32_t>(c, "h");
    return uint8_t(c.post_regs().rax);
  }
  const WallRunLeapContact* Contact() override {
    const ts::Call& c = take("lpx_contact");
    if (!c.post_regs().rax) return nullptr;
    std::span<const uint8_t> b = c.post_dump("k");
    contact.active = b[0], contact.done = b[1];
    return &contact;
  }
  uint32_t HeroKey() override {
    const ts::Call& c = entity(pre_at<uint32_t>(outer, "hero"), "hero handle");
    if (!c.post_regs().rax) return 0;
    std::span<const uint8_t> s = c.post_dump("slot");
    return (uint32_t(ts::at<uint16_t>(s, 0)) & 0x7ff) << 20 | (ts::at<uint32_t>(s, 4) & 0xfffff);
  }
  uint64_t EntityRef(uint32_t key) override {
    entity(key, "entity ref key");
    return post_at<uint64_t>(take("lpx_ref"), "out");
  }
  Vec3 DirToEntity(const Vec3& v, uint32_t key) override {
    entity(key, "direction key");
    const ts::Call& c = take("lpx_dir");
    eq(&v, c.pre_dump("v"), 12, "direction to entity");
    return post_at<Vec3>(c, "out");
  }
  Vec3 PointToEntity(const Vec3& p, uint32_t key) override {
    entity(key, "point key");
    const ts::Call& c = take("lpx_point");
    eq(&p, c.pre_dump("p"), 12, "point to entity");
    return post_at<Vec3>(c, "out");
  }
  bool Request(const WallRunLeapRequest& r) override {
    const ts::Call& c = take("lpx_req");
    eq_u32(kProcClass, c.pre_regs().rdx - img, "request class");
    std::span<const uint8_t> d = c.pre_dump("data");
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&r);
    eq(p, d, 0x1d, "request +0x00..+0x1c");
    eq(p + 0x21, d.subspan(0x21), 2, "request +0x21..+0x22");
    eq(p + 0x24, d.subspan(0x24), 0x34, "request +0x24..+0x57");
    return uint8_t(c.post_regs().rax);
  }
  bool SsmE38() override { return e38; }
  void LeapConsume() override { eq_u32(0xd69724b0, take("lpx_consume").pre_regs().rdx, "leap consume"); }

  // WallRunLeapCalls.
  uint32_t ResolveHandle(uint64_t ref) override {
    const ts::Call& c = take("lpx_resolve");
    eq(&ref, c.pre_dump("ref"), 8, "resolve ref");
    return post_at<uint32_t>(c, "h");
  }
  Vec3 ActorPosition() override { return post_at<Vec3>(take("lpx_pos"), "pos"); }
  bool EntityMatrix(uint32_t handle, Mat4* m) override {
    const ts::Call& e = entity(handle, "frame entity");
    if (!e.post_regs().rax) return false;
    const ts::Call& c = take("lpx_mat");
    eq_u32(uint32_t(e.post_regs().rax), c.pre_regs().rcx, "frame matrix entity");
    std::memcpy(m, c.post_dump("m").data(), sizeof *m);
    return true;
  }
  void MoverWallAttach(uint32_t handle) override {
    eq_u32(handle, take("lpx_attach").pre_regs().r8, "mover wall attach handle");
  }
  void MoverFlagsSet() override { take("lpx_fset"); }
  void MoverFlagsClear() override { take("lpx_fclear"); }
  void MoverWallDetach() override { eq_u32(1, uint8_t(take("lpx_detach").pre_regs().rdx), "mover wall detach"); }
  void ProbeLeap(bool on) override { probe_flag = on; }
  void A8Enter() override {}
  void A8Exit() override {}
  void AnimRequest(uint32_t anim) override { eq_u32(anim, take("lpx_animreq").pre_regs().r8, "anim request"); }
  void AnimRate(float rate) override { eq_f(rate, take("lpx_rate").pre_regs().xmm_f(1), "anim rate"); }
  bool AnimReady() override { return !(graph[0] & 1) || (graph[8] & 1); }
  const void* ClipFind(uint32_t anim) override {
    const ts::Call& p = take("lpx_cprobe");
    eq_u32(anim, p.pre_regs().r8, "clip anim");
    const ts::Call& c = take("lpx_clip");
    eq_u32(post_at<uint32_t>(p, "id"), c.pre_regs().rdx, "clip id");
    return c.post_regs().rax ? &c : nullptr;
  }
  float ClipLength(const void* clip) override { return post_at<float>(*static_cast<const ts::Call*>(clip), "len"); }
  void ClipRelease() override { take("lpx_crel"); }
  const void* FindWingsuit(const void* clip, uint32_t hash) override {
    const ts::Call& c = take("lpx_wing");
    eq_u32(uint32_t(static_cast<const ts::Call*>(clip)->post_regs().rax), c.pre_regs().rdx, "wingsuit clip");
    eq_u32(hash, c.pre_regs().r8, "wingsuit hash");
    return c.post_regs().rax ? &c : nullptr;
  }
  uint32_t WingsuitTime(const void* e) override { return post_at<uint32_t>(*static_cast<const ts::Call*>(e), "e", 8); }
  int32_t WingsuitHand(const void* e) override {
    if (!(post_at<uint64_t>(*static_cast<const ts::Call*>(e), "e") & 1)) return 0;
    return post_at<int32_t>(take("lpx_hand"), "hand");
  }
  float ConfigRange(const void* clip, uint32_t hash) override {
    const ts::Call& c = take("lpx_range");
    eq_u32(uint32_t(static_cast<const ts::Call*>(clip)->post_regs().rax), c.pre_regs().rdx, "range clip");
    eq_u32(hash, c.pre_regs().r8, "range hash");
    return c.post_regs().xmm_f(0);
  }
  Vec3 MoverVelocity() override {
    const ts::Call& c = take("lpx_mvel");
    eq_u32(0, uint8_t(c.pre_regs().r8), "mover velocity platform flag");
    return post_at<Vec3>(c, "v");
  }
  void EnterSound() override { eq_u32(0x60517c29, take("lpx_sound").pre_regs().rdx, "enter sound"); }
  void BaseExit() override { take("lpx_bexit"); }
  void LaunchRumble() override {
    if (!q["lpx_rumble"].empty()) take("lpx_rumble");
  }
  void Move(const Vec3& disp, const Vec3& facing) override {
    const ts::Call& c = take("lpx_move");
    eq(&disp, c.pre_dump("d"), 12, "move displacement");
    eq(&facing, c.pre_dump("f"), 12, "move facing");
  }
  void Feet(const Vec3& v) override {
    if (!mgr) return;
    eq(&v, take("lpx_feet_a").pre_dump("v"), 12, "feet a");
    eq(&v, take("lpx_feet_b").pre_dump("v"), 12, "feet b");
    eq(&v, take("lpx_feet_c").pre_dump("v"), 12, "feet c");
  }
  float TimeInPhase() override { return take("lpx_tip").post_regs().xmm_f(0); }
  float HandReach() override { return take("lpx_reach").post_regs().xmm_f(0); }
  bool HasWebLines() override { return lines; }
  bool LineStart(uint32_t* id, uint32_t hand) override {
    const ts::Call& c = take("lpx_ikacq");
    eq_u32(hand, c.pre_regs().r9, "line hand");
    *id = post_at<uint32_t>(c, "id");
    return uint8_t(c.post_regs().rax);
  }
  void LineTarget(uint32_t id, uint32_t entity, const Vec3& p) override {
    const ts::Call& c = take("lpx_iktgt");
    eq_u32(id, c.pre_regs().rdx, "line target id");
    eq_u32(entity, c.pre_regs().r8, "line target entity");
    eq(&p, c.pre_dump("p"), 12, "line target point");
  }
  void LineRelease(uint32_t* id) override {
    const ts::Call& c = take("lpx_ikrel");
    eq(id, c.pre_dump("id"), 4, "line release id");
    *id = post_at<uint32_t>(c, "id");
  }
  float FrameRate() override { return take("lpx_fps").post_regs().xmm_f(0); }

  // WallRunLeapLocalCalls.
  bool TryWallRun() override {
    const ts::Call& c = take("lpx_wallrun");
    eq_u32(0x4043, c.pre_regs().rdx, "wall run flags");
    eq_u32(0, c.pre_regs().r8, "wall run direction");
    eq_u32(0xf0be60c6, c.pre_regs().r9, "wall run anim");
    return uint8_t(c.post_regs().rax);
  }
  bool Fall(const Vec3& v) override {
    const ts::Call& c = take("lpx_fall");
    eq(&v, c.pre_dump("v"), 12, "fall velocity");
    eq_u32(1, uint8_t(c.pre_regs().r8), "fall 3rd");
    return uint8_t(c.post_regs().rax);
  }
  void WallInfo(const Vec3&, const Vec3&) override {}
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

WallRunLeap proc(std::span<const uint8_t> b) {
  alignas(16) WallRunLeap p;
  std::memcpy(&p, b.data(), sizeof p);
  return p;
}

uint64_t session(ts::Checker& k, const std::string& dir) {
  ts::Recording rec = ts::Recording::load(dir);
  if (!rec.hook_by_name("lp_motion")) {
    std::printf("%s: no wall run leap hooks\n", dir.c_str());
    return 0;
  }
  const uint64_t before = k.checked;
  const uint64_t img = rec.image_base;

  size_t tr = 0, tr_ok = 0;
  {
    Inner in = inner(rec, {"lpx_pressed", "lpx_consume", "lpx_normal", "lpx_target", "lpx_contact", "lpx_ent",
                           "lpx_ref", "lpx_dir", "lpx_point", "lpx_req"});
    for (const ts::Call& t : rec.calls("lp_tr")) {
      Replay r(k, t, img);
      in.fill(r, t);
      r.e38 = pre_at<uint8_t>(t, "e38");
      std::span<const uint8_t> b = t.pre_dump("tm");
      WallRunLeapTm tm;
      tm.f7c0 = ts::at<uint32_t>(b, 0x60), tm.stick = ts::at<Vec3>(b, 0), tm.stick_mag = ts::at<float>(b, 0x74);
      const auto& req = r.q["lpx_req"];
      const uint32_t type = req.empty() ? 0 : pre_at<uint32_t>(*req.front(), "data");
      const bool got = TransitionWallRunLeap(tm, type, r);
      r.eq_u32(got, uint8_t(t.post_regs().rax), "TransitionWallRunLeap result");
      r.unused();
      tr++, tr_ok += got;
    }
  }

  size_t enters = 0, exits = 0, motions = 0, refreshes = 0, cts = 0, ct_exits = 0, faces = 0;
  {
    Inner in = inner(rec, {"lpx_resolve", "lpx_pos", "lpx_ent", "lpx_mat", "lpx_attach", "lpx_animreq",
                           "lpx_rate", "lpx_fset", "lpx_cprobe", "lpx_clip", "lpx_crel", "lpx_wing", "lpx_hand",
                           "lpx_range", "lpx_mvel", "lpx_sound"});
    for (const ts::Call& c : rec.calls("lp_enter")) {
      Replay r(k, c, img);
      in.fill(r, c);
      WallRunLeap p = proc(c.pre_dump("this"));
      WallRunLeapRequest q;
      std::memcpy(&q, c.pre_dump("req").data(), sizeof q);
      LeapOnEnter(p, q, r);
      r.eq(&p, c.post_dump("this"), sizeof p, "OnEnter processor");
      std::span<const uint8_t> f = opt_dump(c, 1, "probe");
      if (!f.empty()) r.eq(&r.probe_flag, f, 1, "OnEnter probe leap flag");
      r.unused();
      enters++;
    }
  }
  {
    Inner in = inner(rec, {"lpx_bexit", "lpx_fclear", "lpx_detach", "lpx_ikrel"});
    for (const ts::Call& c : rec.calls("lp_exit")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.lines = pre_at<uint64_t>(c, "ik");
      r.probe_flag = 1;
      WallRunLeap p = proc(c.pre_dump("this"));
      LeapOnExit(p, r);
      r.eq(&p, c.post_dump("this"), sizeof p, "OnExit processor");
      std::span<const uint8_t> f = opt_dump(c, 1, "probe");
      if (!f.empty()) r.eq(&r.probe_flag, f, 1, "OnExit probe leap flag");
      r.unused();
      exits++;
    }
  }
  {
    Inner in = inner(rec, {"lpx_pos", "lpx_move", "lpx_feet_a", "lpx_feet_b", "lpx_feet_c", "lpx_animreq",
                           "lpx_rate", "lpx_rumble", "lpx_tip", "lpx_reach", "lpx_ikacq", "lpx_iktgt", "lpx_ikrel"});
    for (const ts::Call& c : rec.calls("lp_motion")) {
      Replay r(k, c, img);
      in.fill(r, c);
      r.graph = c.pre_dump("graph");
      r.lines = pre_at<uint64_t>(c, "ik");
      r.mgr = pre_at<uint64_t>(c, "mgr");
      WallRunLeap p = proc(c.pre_dump("this"));
      LeapMotion(p, c.pre_regs().xmm_f(1), r);
      r.eq(&p, c.post_dump("this"), sizeof p, "motion processor");
      r.unused();
      motions++;
    }
  }
  {
    Inner in = inner(rec, {"lpx_ent", "lpx_mat"});
    const std::vector<ts::Call> world = rec.calls("lp_world");
    size_t w = 0;
    for (const ts::Call& c : rec.calls("lp_frames")) {
      Replay r(k, c, img);
      in.fill(r, c);
      WallRunLeap p = proc(c.pre_dump("this"));
      LeapFrames(p, r);
      r.eq(&p, c.post_dump("this"), sizeof p, "frames processor");
      r.unused();
      while (w < world.size() && world[w].pre < c.post) w++;
      if (w == world.size()) Replay::no("batch B frames without the world values");
      LeapToWorld(p);
      r.eq(&p, world[w].post_dump("this"), sizeof p, "world values processor");
      refreshes++;
    }
  }
  {
    Inner in = inner(rec, {"lpx_proc", "lpx_fps", "lpx_wallrun", "lpx_fall"});
    for (const ts::Call& c : rec.calls("lp_ct")) {
      Replay r(k, c, img);
      in.fill(r, c);
      const WallRunLeap p = proc(r.take("lpx_proc").post_dump("p"));
      const bool got = LeapCheckTransitions(p, r, r);
      r.eq_u32(got, uint8_t(c.post_regs().rax), "CheckTransitions result");
      r.unused();
      cts++, ct_exits += got;
    }
  }
  {
    // The batch's wall info is the latest processor state's normal and (0, 1, 0).
    std::vector<std::pair<const ts::CallRecord*, std::span<const uint8_t>>> states;
    for (const char* h : {"lp_enter", "lp_motion", "lp_world"})
      for (const ts::Call& c : rec.calls(h)) states.emplace_back(c.post, c.post_dump("this"));
    std::sort(states.begin(), states.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const ts::Call& c : rec.calls("lpx_winfo")) {
      auto it = std::lower_bound(states.begin(), states.end(), c.pre,
                                 [](const auto& s, const ts::CallRecord* r) { return s.first < r; });
      if (it == states.begin()) Replay::no("wall info before any processor state");
      const WallRunLeap p = proc(std::prev(it)->second);
      const Vec3 up{0.0f, 1.0f, 0.0f};
      k.eq_bytes(span_of(&p.normal, 12), c.pre_dump("n").first(12), "batch wall info normal", c.frame);
      k.eq_bytes(span_of(&up, 12), c.pre_dump("v").first(12), "batch wall info vel_dir", c.frame);
      faces++;
    }
  }
  std::printf("%s: %zu TransitionWallRunLeap (%zu requests), %zu/%zu OnEnter/OnExit, %zu motions, %zu frames, "
              "%zu CheckTransitions (%zu exit), %zu wall infos, %llu checks\n",
              dir.c_str(), tr, tr_ok, enters, exits, motions, refreshes, cts, ct_exits, faces,
              (unsigned long long)(k.checked - before));
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallrun_leap_replay"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0;
  for (const std::string& d : dirs) n += session(k, d);
  if (!n) {
    std::printf("no wall run leap recordings\n");
    return 1;
  }
  return k.report();
}
