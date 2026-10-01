// Recorded check of the wall crawl move batch 0x13ee5e0 (harness/hook/specs/testset/wallcrawl.spec): each
// recorded batch call runs through wallcrawl::Frame from its entry driver with a MoveWorld that answers every
// engine query from the calls the game made inside that batch (per hook, in call order) and checks the
// arguments the port passes. The environment comes from the dumps on the motion call (mover, transform, clock,
// camera mode, flags) and the batch's speed config and tracker component. Compared: the driver and the +0x118
// object's +0x80/+0x84 at return, the engine call arguments (stick, facing, tracker, root motion times, object
// target, message fields), and that the port made exactly the engine calls the game made.
// Usage: wallcrawl_move_replay <recordings dir> <test set file> [session dir]
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>

#include "msm2/wallcrawl.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallcrawl;

namespace {

std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

bool inside(const ts::Call& inner, const ts::Call& outer) {
  return inner.pre > outer.pre && inner.pre < outer.post && inner.pre->tid == outer.pre->tid;
}

const ts::Dump* dump_if(const ts::Call& c, int phase, const std::string& label) {
  const ts::CallRecord* r = phase ? c.post : c.pre;
  for (const ts::DumpDef& def : c.hook->dumps)
    if (def.phase == phase && def.label == label)
      for (const ts::Dump& d : r->dumps)
        if (d.id == def.id) return d.ok ? &d : nullptr;
  __builtin_trap();
}

template <class T>
T pre_at(const ts::Call& c, const char* label, size_t off = 0) {
  return ts::at<T>(c.pre_dump(label), off);
}
template <class T>
T post_at(const ts::Call& c, const char* label, size_t off = 0) {
  return ts::at<T>(c.post_dump(label), off);
}

// Hooks inside the batch the replay world consumes.
const char* const kHooks[] = {
    "wc_up",       "wrx_stick",    "wc_stickat",   "wc_objhold",    "wc_objx",     "wrx_anim_ltime",
    "wrx_facereq", "wc_f310a0",    "fn_f31670",    "wrx_camxf",     "wc_rng",      "wc_setfacing",
    "wc_animlayer", "wrx_anim_d2480", "wrx_anim_inst", "wc_param",  "wc_root",     "wc_objpos",
    "wc_objtarget", "wc_facemode", "wc_tmbit",     "wc_rootmotion", "wc_trkquery", "wrx_pos",
    "wrx_msgidx",  "wrx_msgset",   "wrx_send",
};

struct ReplayWorld final : MoveWorld {
  ts::Checker& k;
  const ts::Call& batch;
  std::map<std::string, std::deque<const ts::Call*>> q;
  uint32_t obj80 = 0, obj84 = 0;

  ReplayWorld(ts::Checker& k, const ts::Call& b) : k(k), batch(b) {}

  const ts::Call& take(const char* hook) {
    std::deque<const ts::Call*>& d = q[hook];
    if (d.empty()) {
      std::fprintf(stderr, "frame %llu: the port calls %s more often than the game\n",
                   (unsigned long long)batch.frame, hook);
      __builtin_trap();
    }
    const ts::Call* c = d.front();
    d.pop_front();
    return *c;
  }
  void eq(const void* got, std::span<const uint8_t> want, size_t n, const char* what) {
    k.eq_bytes(span_of(got, n), want.first(n), what, batch.frame);
  }
  void eqf(float got, float want, const char* what) { eq(&got, span_of(&want, 4), 4, what); }
  void equ(uint64_t got, uint64_t want, const char* what) { k.eq_u32(uint32_t(got), uint32_t(want), what, batch.frame); }

  Vec3 PlatformUp() override { return post_at<Vec3>(take("wc_up"), "out"); }
  Vec3 Stick(const stick::Args&, float* mag, float* ang) override {
    const ts::Call& c = take("wrx_stick");
    if (mag) eq(mag, c.pre_dump("mag"), 4, "stick mag in"), *mag = post_at<float>(c, "mag");
    if (ang) eq(ang, c.pre_dump("ang"), 4, "stick angle in"), *ang = post_at<float>(c, "ang");
    return post_at<Vec3>(c, "out");
  }
  Vec3 StickAt(float ang, const Vec3& up) override {
    const ts::Call& c = take("wc_stickat");
    eqf(ang, c.pre_regs().xmm_f(3), "stick-at angle");
    eq(&up, c.pre_dump("up"), 12, "stick-at up");
    return post_at<Vec3>(c, "out");
  }
  float ObjHold() override { return take("wc_objhold").post_regs().xmm_f(0); }
  Mat4 ObjXform() override { return post_at<Mat4>(take("wc_objx"), "m"); }
  float AnimTime() override { return take("wrx_anim_ltime").post_regs().xmm_f(0); }
  void RequestFacing(Vec3* facing, const wallrun::FacingRequest& r) override {
    const ts::Call& c = take("wrx_facereq");
    uint8_t req[0x1b];
    std::memcpy(req, &r.dir, 12);
    std::memcpy(req + 12, &r.max_rate, 4);
    std::memcpy(req + 16, &r.f10, 4);
    std::memcpy(req + 20, &r.f14, 4);
    req[0x18] = r.f18, req[0x19] = r.f19, req[0x1a] = r.f1a;
    eq(req, c.pre_dump("req"), sizeof req, "facing request");
    eq(facing, c.pre_dump("f"), 12, "facing request in");
    *facing = post_at<Vec3>(c, "f");
  }
  bool TrackerReady() override { return uint8_t(take("wc_f310a0").post_regs().rax); }
  void TrackerSteer(Vec3* dir, float* mag, float kk, const Vec3&, float) override {
    const ts::Call& c = take("fn_f31670");
    eq(dir, c.pre_dump("dir"), 12, "tracker steer dir in");
    eq(mag, c.pre_dump("mag"), 4, "tracker steer mag in");
    eqf(kk, pre_at<float>(c, "stk", 0x28), "tracker steer k");
    *dir = post_at<Vec3>(c, "dir");
    *mag = post_at<float>(c, "mag");
  }
  // The camera component's vf+0x80 is 0x2985240 or, while crawling, 0x1059030 (the +0x118 object's class).
  Mat4 CameraXform() override {
    const std::deque<const ts::Call*>& a = q["wrx_camxf"];
    const std::deque<const ts::Call*>& b = q["wc_objx"];
    const bool useA = !a.empty() && (b.empty() || a.front()->pre < b.front()->pre);
    return post_at<Mat4>(take(useA ? "wrx_camxf" : "wc_objx"), "m");
  }
  uint32_t Random() override { return uint32_t(take("wc_rng").post_regs().rax); }
  void SetFacing(const Vec3& v) override { eq(&v, take("wc_setfacing").pre_dump("v"), 12, "set facing"); }

  bool AnimLayer(uint32_t h) override {
    const ts::Call& c = take("wc_animlayer");
    equ(h, c.pre_regs().rdx, "anim layer hash");
    return c.post_regs().rax != 0;
  }
  const ts::Dump* entity(uint32_t layer) {
    equ(layer, take("wrx_anim_d2480").pre_regs().r8, "entity layer");
    return dump_if(take("wrx_anim_inst"), 1, "clip");
  }
  bool PhaseClip(uint32_t* hash, Vec3* f) override {
    const ts::Dump* e = entity(0);
    if (!e) e = entity(0x17);
    if (!e) return false;
    *hash = ts::at<uint32_t>(e->data, 0);
    *f = ts::at<Vec3>(e->data, 0x3d0);
    return true;
  }
  void ClipParam(uint32_t hash, float* v) override {
    const ts::Call& c = take("wc_param");
    equ(hash, c.pre_regs().r8, "clip param hash");
    eq(v, c.pre_dump("v"), 4, "clip param in");
    *v = post_at<float>(c, "v");
  }
  bool Layer0(float* phase, float* len) override {
    const ts::Dump* e = entity(0);
    if (!e) return false;
    *phase = ts::at<float>(e->data, 0x3f4);
    *len = ts::at<float>(e->data, 0x400);
    return true;
  }
  void Root(float t0, float t1, Quat* q4, Vec3* t) override {
    const ts::Call& c = take("wc_root");
    eqf(t0, c.pre_regs().xmm_f(3), "root t0");
    eq(&t1, c.pre_dump("t1"), 4, "root t1");
    *q4 = post_at<Quat>(c, "out", 4);
    *t = post_at<Vec3>(c, "out", 0x14);
  }
  Vec3 ObjPos() override { return post_at<Vec3>(take("wc_objpos"), "m", 0x30); }
  void ObjMode(uint32_t m) override { obj84 = 2, obj80 = m; }
  void ObjTarget(const Vec3& p) override { eq(&p, take("wc_objtarget").pre_dump("p"), 12, "object target"); }
  uint32_t FaceMode() override { return uint32_t(take("wc_facemode").post_regs().rax); }
  bool TmBit802_6() override { return uint8_t(take("wc_tmbit").post_regs().rax); }
  Vec3 RootMotion() override { return post_at<Vec3>(take("wc_rootmotion"), "buf", 0x14); }
  Vec3 ActorPosition() override { return post_at<Vec3>(take("wrx_pos"), "pos"); }
  bool TrackerQuery(Vec3* disp, Vec3* dir, Vec3* target, Vec3* offset, const Vec3& v2f8) override {
    const ts::Call& c = take("wc_trkquery");
    eq(disp, c.pre_dump("disp"), 12, "tracker query disp");
    eq(dir, c.pre_dump("dir"), 12, "tracker query dir in");
    eq(&v2f8, c.pre_dump("v2f8"), 12, "tracker query v2f8");
    equ(uint8_t(c.pre_regs().r9), 0, "tracker query arg 4");
    equ(pre_at<uint8_t>(c, "stk", 0x38), 1, "tracker query arg 7");
    eqf(0.3f, pre_at<float>(c, "stk", 0x40), "tracker query k");
    if (!uint8_t(c.post_regs().rax)) return false;
    *dir = post_at<Vec3>(c, "dir");
    *target = post_at<Vec3>(c, "tgt");
    *offset = post_at<Vec3>(c, "off");
    return true;
  }
  void MessageField(uint32_t hash, const void* v, uint32_t size) override {
    equ(hash, take("wrx_msgidx").pre_regs().rdx, "message field hash");
    const ts::Call& c = take("wrx_msgset");
    equ(size, c.pre_regs().r9, "message field size");
    eq(v, c.pre_dump("val"), size, "message field value");
  }
  void SendMessage() override { take("wrx_send"); }

  // phase B only; the batch never calls these
  void StateCallback(float) override { std::abort(); }
  bool WallMatrix(Mat4*) override { std::abort(); }
  float TimeSinceMessage() override { std::abort(); }
  float TimeInState() override { std::abort(); }
  void SendPhaseMessage() override { std::abort(); }
  void SetLook(const Vec3&) override { std::abort(); }
  Mat4 ViewXform() override { std::abort(); }
  Mat4 Bone(uint32_t) override { std::abort(); }
  int16_t Fade() override { std::abort(); }
  void SetFade(int16_t) override { std::abort(); }
  Vec3 MoverUp() override { std::abort(); }
  Vec3 Facing() override { std::abort(); }
  bool StickPolar(float*, float*) override { std::abort(); }

  // CheckTransitions only
  bool AnimNearEnd() override { std::abort(); }
  const uint8_t* Contacts(int32_t*) override { std::abort(); }
  bool ActorQuery(uint32_t) override { std::abort(); }
  bool Tm1138880() override { std::abort(); }
  void PostEvent(uint32_t) override { std::abort(); }
  bool Tm68(bool, uint32_t) override { std::abort(); }
  bool TmJump() override { std::abort(); }
  bool Tm250() override { std::abort(); }
  bool Tm260() override { std::abort(); }
  bool Tm280() override { std::abort(); }
  bool TmGroundJump() override { std::abort(); }
  bool TmWebZip() override { std::abort(); }
  bool Tm450() override { std::abort(); }
  bool Tm4c8() override { std::abort(); }
  bool Tm530(bool) override { std::abort(); }
  bool Tm538() override { std::abort(); }
  bool Tm560(const Vec3&) override { std::abort(); }
  bool Tm570(float) override { std::abort(); }
  bool Tm598() override { std::abort(); }
  bool Tm5a0(bool, bool) override { std::abort(); }
  bool Tm5a8(const Vec3&) override { std::abort(); }
  bool TmWallRun(const Vec3&) override { std::abort(); }
  bool Tm6c0() override { std::abort(); }
  bool Tm728() override { std::abort(); }
  bool Tm7a0(const Vec3&) override { std::abort(); }
  bool Tm113bab0(uint32_t) override { std::abort(); }
  bool TargetTransition() override { std::abort(); }
  bool EdgeRecord(Vec3*, Vec3*, bool*) override { std::abort(); }

  // OnEnter / OnExit only
  void DriverOnEnter() override { std::abort(); }
  uint32_t EnterHandle() override { std::abort(); }
  uint32_t AnimHandle(uint32_t) override { std::abort(); }
  uint32_t Layer0Handle() override { std::abort(); }
  const void* Entity(uint32_t) override { std::abort(); }
  uint8_t EntityFlags(const void*) override { std::abort(); }
  float EntityLength(const void*) override { std::abort(); }
  float EntityRange(const void*, uint32_t) override { std::abort(); }
  void AnimActivate(uint32_t) override { std::abort(); }
  void ActionMessage(int32_t) override { std::abort(); }
  bool TrackerReset() override { std::abort(); }
  void ObjSetup(bool) override { std::abort(); }
  void TrackerStop() override { std::abort(); }
  void StateOnExit() override { std::abort(); }
  bool NextIsA(uint32_t) override { std::abort(); }
  void CameraExit() override { std::abort(); }
  void ResetLook() override { std::abort(); }
  void TrackerRelease() override { std::abort(); }
  void DriverActivate() override { std::abort(); }
  void ActivateFlags(bool) override { std::abort(); }
  void GraphHold(bool) override { std::abort(); }
  void GraphUpdate() override { std::abort(); }
  void AimUpdate() override { std::abort(); }
  float AimYaw() override { std::abort(); }
  float AimPitch() override { std::abort(); }
  int32_t ActionBusy() override { std::abort(); }
  bool Tm70() override { std::abort(); }
  bool Tm660() override { std::abort(); }
};

std::deque<const ts::Call*> within(const std::vector<ts::Call>& calls, size_t& cur, const ts::Call& outer) {
  while (cur < calls.size() && calls[cur].pre < outer.pre) cur++;
  std::deque<const ts::Call*> out;
  for (size_t i = cur; i < calls.size() && calls[i].pre < outer.post; ++i)
    if (inside(calls[i], outer)) out.push_back(&calls[i]);
  return out;
}

uint64_t session(ts::Checker& k, const std::string& dir) {
  ts::Recording rec = ts::Recording::load(dir);
  if (!rec.hook_by_name("wc_trkquery")) {
    std::printf("%s: no wall crawl replay hooks\n", dir.c_str());
    return 0;
  }
  std::map<std::string, std::vector<ts::Call>> calls;
  for (const char* h : kHooks) calls[h] = rec.calls(h);
  for (const char* h : {"wc_move_m", "wc_cfg", "wrx_comp_860", "wrx_comp_a20"}) calls[h] = rec.calls(h);
  std::map<std::string, size_t> cur;
  const uint64_t before = k.checked;
  size_t frames = 0;
  for (const ts::Call& b : rec.calls("wc_move_a")) {
    std::deque<const ts::Call*> mv = within(calls["wc_move_m"], cur["wc_move_m"], b);
    std::deque<const ts::Call*> cfg = within(calls["wc_cfg"], cur["wc_cfg"], b);
    if (mv.size() != 1 || cfg.empty()) __builtin_trap();
    const ts::Call& m = *mv.front();
    ReplayWorld w(k, b);
    for (const char* h : kHooks) w.q[h] = within(calls[h], cur[h], b);
    // The batch ends with the send; later calls come from the message handlers it runs.
    if (w.q["wrx_send"].size() != 1) __builtin_trap();
    const ts::CallRecord* send = w.q["wrx_send"].front()->pre;
    for (auto& [h, dq] : w.q)
      if (h != "wrx_send") std::erase_if(dq, [&](const ts::Call* c) { return c->pre > send; });

    MoveEnv e{};
    const std::span<const uint8_t> mover = m.pre_dump("mover");
    e.moverUp = ts::at<Vec3>(mover, 0x60c);
    e.mover2f8 = ts::at<Vec3>(mover, 0x2f8);
    e.moverRates = ts::at<Vec3>(mover, 0x5c8);
    e.moverPos = ts::at<Vec3>(mover, 0x2d4);
    e.moverNormal = ts::at<Vec3>(mover, 0x2e0);
    e.moverStep = ts::at<Vec3>(mover, 0x304);
    e.moverPrev = ts::at<Vec3>(mover, 0x3c4);
    e.moverDt = ts::at<float>(mover, 0x44c);
    const ts::Dump* x = dump_if(m, 0, "xform");
    e.xform = x ? ts::at<Mat4>(x->data, 0) : Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    e.gameTimeScale = pre_at<double>(m, "clock");
    e.mode = pre_at<int32_t>(m, "mode");
    e.hasObj = pre_at<uint64_t>(m, "o118p") != 0;
    e.hasTracker = pre_at<uint64_t>(m, "trkp") != 0;
    e.animA0 = pre_at<uint8_t>(m, "animf", 0) & 1;
    e.animA8 = pre_at<uint8_t>(m, "animf", 8) & 1;
    e.cfg = post_at<SpeedConfig>(*cfg.front(), "cfg", 0x20);
    e.tm7c0 = pre_at<uint32_t>(m, "tm7c0");
    e.altClip = pre_at<uint8_t>(m, "alt");
    for (const char* h : {"wrx_comp_860", "wrx_comp_a20"})
      for (const ts::Call* c : within(calls[h], cur[h], m))
        if (c->pre_regs().rdx == rec.image_base + 0xb1f4bb0 && c->post_regs().rax)
          e.tracker50 = post_at<float>(*c, "comp", 0x50);
    if (e.hasObj) {
      w.obj80 = pre_at<uint32_t>(m, "objm", 0);
      w.obj84 = pre_at<uint32_t>(m, "objm", 4);
    }

    alignas(16) MoveLocal d;
    std::memcpy(&d, b.pre_dump("drv").data(), sizeof d);
    Frame(d, b.pre_regs().xmm_f(1), e, w);
    k.eq_bytes(span_of(&d, sizeof d), b.post_dump("drv"), "batch driver", b.frame);
    if (e.hasObj) {
      const uint32_t om[2] = {w.obj80, w.obj84};
      k.eq_bytes(span_of(om, 8), b.post_dump("objm"), "object +0x80/+0x84", b.frame);
    }
    for (auto& [h, left] : w.q) {
      const uint64_t n = left.size();
      k.eq_bytes(span_of(&n, 8), span_of("\0\0\0\0\0\0\0\0", 8), ("calls the port did not make: " + h).c_str(),
                 b.frame);
    }
    frames++;
  }
  std::printf("%s: %zu move batches, %llu checks\n", dir.c_str(), frames,
              (unsigned long long)(k.checked - before));
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallcrawl_move_replay"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0;
  for (const std::string& d : dirs) n += session(k, d);
  if (!n) {
    std::printf("no wall crawl replay recordings\n");
    return 1;
  }
  return k.report();
}
