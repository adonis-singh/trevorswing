// Replay of the point launch processor phase calls from a recording (shared by launch_proc and launch_penter).
#pragma once

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <vector>

#include "msm2/launch.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::launch;

namespace {

[[noreturn]] void fail(uint64_t frame, const char* what) {
  std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
  std::abort();
}

const ts::Dump& raw(const ts::Call& c, int phase, const char* label) {
  for (auto& d : c.hook->dumps)
    if (d.phase == phase && d.label == label)
      for (auto& x : (phase ? c.post : c.pre)->dumps)
        if (x.id == d.id) return x;
  fail(c.frame, "dump not in spec");
}

const ts::CallRecord* g_base;
size_t pre_ix(const ts::Call& c) { return c.pre - g_base; }
size_t post_ix(const ts::Call& c) { return c.post - g_base; }

std::vector<const ts::Call*> inside(const std::vector<ts::Call>& v, const ts::Call& outer) {
  std::vector<const ts::Call*> r;
  for (auto& c : v)
    if (c.pre->tid == outer.pre->tid && pre_ix(c) > pre_ix(outer) && pre_ix(c) < post_ix(outer)) r.push_back(&c);
  return r;
}

ZipToPointLaunch load(std::span<const uint8_t> d, uint64_t frame) {
  if (d.size() != sizeof(ZipToPointLaunch)) fail(frame, "processor dump size");
  ZipToPointLaunch p;
  std::memcpy(&p, d.data(), sizeof p);
  return p;
}

struct Queue {
  std::vector<const ts::Call*> v;
  size_t n = 0;
  const ts::Call* pop(uint64_t frame, const char* what) {
    if (n == v.size()) fail(frame, what);
    return v[n++];
  }
  bool done() const { return n == v.size(); }
};

// Mover up and mover set inside the recorded sub-motion call `sub`.
void checkHoldCalls(ts::Checker& chk, const HoldStep& h, const ts::Call& sub, const std::vector<ts::Call>& up,
                    const std::vector<ts::Call>& mset, const char* what) {
  std::string w = what;
  auto u = inside(up, sub), m = inside(mset, sub);
  chk.eq_u32(h.SetUp, uint32_t(u.size()), (w + " mover up").c_str(), sub.frame);
  if (h.SetUp && u.size() == 1) {
    auto d = u[0]->pre_dump("up");
    for (size_t o = 0; o < 12; o++) chk.eq_u32(reinterpret_cast<const uint8_t*>(&h.Up)[o], d[o], (w + " up").c_str(), sub.frame);
  }
  if (m.size() != 1) fail(sub.frame, "without one mover set");
  auto vel = m[0]->pre_dump("vel"), basis = m[0]->pre_dump("basis");
  for (size_t o = 0; o < 12; o++) chk.eq_u32(reinterpret_cast<const uint8_t*>(&h.Vel)[o], vel[o], (w + " vel").c_str(), sub.frame);
  for (size_t o = 0; o < sizeof h.Basis; o++)
    chk.eq_u32(reinterpret_cast<const uint8_t*>(&h.Basis)[o], basis[o], (w + " basis").c_str(), sub.frame);
}

void checkMove(ts::Checker& chk, const FlightStep& s, const ts::Call& mv, const char* what) {
  std::string w = what;
  auto disp = mv.pre_dump("disp"), fac = mv.pre_dump("facing");
  for (size_t o = 0; o < 12; o++) {
    chk.eq_u32(reinterpret_cast<const uint8_t*>(&s.Disp)[o], disp[o], (w + " disp").c_str(), mv.frame);
    chk.eq_u32(reinterpret_cast<const uint8_t*>(&s.Facing)[o], fac[o], (w + " facing").c_str(), mv.frame);
  }
  chk.eq_u32(uint32_t(mv.pre_regs().r9 & 0xff), 0, (w + " Move r9b").c_str(), mv.frame);
}

void checkMoverMove(ts::Checker& chk, const RootStep& s, const ts::Call& mv, const char* what) {
  std::string w = what;
  auto vel = mv.pre_dump("vel"), fac = mv.pre_dump("face");
  for (size_t o = 0; o < 12; o++) {
    chk.eq_u32(reinterpret_cast<const uint8_t*>(&s.Vel)[o], vel[o], (w + " vel").c_str(), mv.frame);
    chk.eq_u32(reinterpret_cast<const uint8_t*>(&s.Facing)[o], fac[o], (w + " facing").c_str(), mv.frame);
  }
  chk.eq_u32(s.Faced, uint32_t(mv.pre_regs().r9 & 0xff), (w + " Move r9b").c_str(), mv.frame);
  chk.eq_u32(0, mv.pre_dump("stk")[0x28], (w + " Move arg 5").c_str(), mv.frame);
}

void checkProc(ts::Checker& chk, const ZipToPointLaunch& p, std::span<const uint8_t> want, const char* what,
               uint64_t frame) {
  for (size_t o = 0; o < sizeof p; o++)
    chk.eq_u32(reinterpret_cast<const uint8_t*>(&p)[o], want[o], what, frame);
}

// StartFlying's component lookups (pb_comp / pb_comp2 at 0x13a135a / 0x13a1365) inside `outer`.
std::vector<const ts::Call*> kindCalls(const std::vector<ts::Call>& comp, const std::vector<ts::Call>& comp2,
                                       const ts::Call& outer, uint64_t base) {
  std::vector<const ts::Call*> r;
  for (auto* v : {&comp, &comp2})
    for (auto* c : inside(*v, outer)) {
      uint64_t site = ts::at<uint64_t>(c->pre_dump("ret"), 0) - base;
      if (site == 0x13a135a || site == 0x13a1365) r.push_back(c);
    }
  return r;
}

Mat4 heroAt(const ts::Call& c) {
  Mat4 m;
  auto d = c.pre_dump("hero");
  std::memcpy(&m, d.data(), sizeof m);
  return m;
}

// Motion warp queries inside one recorded update 0x32d21a0 (as in warp_test.cpp).
struct WarpReplay final : WarpEngine {
  uint64_t frame;
  ts::Checker* chk;
  std::vector<const ts::Call*> root;
  size_t n = 0;
  const ts::Dump* hero = nullptr;
  bool alive = true, instance = true;

  bool HeroAlive() override { return alive; }
  bool HeroMatrix(Mat4* m, Vec3* sc) override {
    *sc = {1.0f, 1.0f, 1.0f};
    if (!hero->ok) return false;
    std::memcpy(m, hero->data.data(), sizeof *m);
    std::memcpy(sc, hero->data.data() + 0x70, sizeof *sc);
    return true;
  }
  bool Instance(float* phase, float* duration, float* rate) override {
    if (!instance) return false;
    if (root.empty()) fail(frame, "Instance without a RootDelta call");
    auto inst = root[0]->pre_dump("inst");
    *phase = ts::at<float>(inst, 4), *duration = ts::at<float>(inst, 0x10), *rate = ts::at<float>(inst, 0x14);
    return true;
  }
  const uint8_t* RootPose() override {
    if (root.empty()) fail(frame, "RootPose without a RootDelta call");
    return root[0]->pre_dump("pose").data();
  }
  RootDelta Root(float t0, float t1) override {
    if (n == root.size()) fail(frame, "RootDelta not recorded");
    const ts::Call* c = root[n++];
    chk->eq_f32(t0, c->pre_regs().xmm_f(3), "RootDelta t0", frame);
    chk->eq_f32(t1, ts::at<float>(c->pre_dump("stk"), 0x28), "RootDelta t1", frame);
    auto d = c->post_dump("d");
    return {ts::at<Quat>(d, 4), ts::at<Vec3>(d, 0x14)};
  }
};

struct MissingLaunchInput { const char* detail; };

const ts::Dump* optionalRaw(const ts::Call& c, int phase, const char* name) {
  const auto* record = phase ? c.post : c.pre;
  if (!record) return nullptr;
  for (const auto& def : c.hook->dumps)
    if (def.phase == phase && def.label == name)
      for (const auto& dump : record->dumps)
        if (dump.id == def.id) return &dump;
  return nullptr;
}

struct Replay : anim::AnimGraph, ProcEngine {
  uint64_t frame;
  ts::Checker* chk;
  ZipToPointLaunch* p;
  const ZipToPointLaunch* want;
  Queue ldur, ttt, setrate, setup, request, iflag, attach, height, hash, warp, tpt, ltime, lroot, tis, pready, pres, face, hold, hmove, mmove, tscale;
  const ts::Call* froot = nullptr;
  const ts::Dump* motionRootVelocity = nullptr;
  const ts::Call* change = nullptr;
  Queue ghash, wclip, fdone, kind, tip;
  WarpReplay warpq;
  bool warpSet = false;
  const std::vector<ts::Call>* wrangeAll;
  Mat4 hero;
  const std::vector<ts::Call>*upAll, *msetAll;
  const ts::Call* align = nullptr;
  const ts::Call* ldurCall = nullptr;
  const ts::Dump* trk = nullptr;
  std::span<const uint8_t> mover;
  bool instance = false;
  // PlayRate tail-jumps to SetRate, so pr_setrate's caller filter sees PlayRate's caller: a PlayRate from a
  // site outside the filter has a SetRate the recording does not hold.
  bool rateUnrecorded = false;
  size_t nRateUnrecorded = 0;

  void check(const ts::Call& c, const char* what) {
    auto d = c.pre_dump("proc");
    const uint8_t* got = reinterpret_cast<const uint8_t*>(p);
    for (size_t o = 0; o < sizeof *p; o++) {
      char w[64];
      std::snprintf(w, sizeof w, "%s: processor +0x%zx", what, o);
      chk->eq_u32(got[o], d[o], w, frame);
    }
  }
  void apply(const ts::Call& c) { *p = load(c.post_dump("proc"), frame); }

  // AnimGraph
  void SetVar(uint32_t, float) override { fail(frame, "SetVar"); }
  float LayerTime(int layer) override {
    if (layer != 0) fail(frame, "LayerTime layer");
    return ltime.pop(frame, "LayerTime not recorded")->post_regs().xmm_f(0);
  }
  float LayerDuration(int layer) override {
    if (layer != 0) fail(frame, "LayerDuration layer");
    ldurCall = ldur.pop(frame, "LayerDuration not recorded");
    return ldurCall->post_regs().xmm_f(0);
  }
  float LayerPhase(int) override { fail(frame, "LayerPhase"); }
  bool NearEnd(float, int) override { fail(frame, "NearEnd"); }
  void Restart(int layer) override { chk->eq_u32(uint32_t(layer), 0, "Restart layer", frame); }
  void SetRate(float rate, int layer) override {
    if (rateUnrecorded) {
      nRateUnrecorded++;
      return;
    }
    const ts::Call* c = setrate.pop(frame, "SetRate not recorded");
    chk->eq_f32(rate, c->pre_regs().xmm_f(1), "SetRate rate", frame);
    chk->eq_u32(uint32_t(layer), uint32_t(c->pre_regs().r8), "SetRate layer", frame);
  }
  uint32_t Request(uint32_t anim, float) override {
    const ts::Call* c = request.pop(frame, "Request not recorded");
    chk->eq_u32(anim, uint32_t(c->pre_regs().r8), "Request anim", frame);
    return ts::at<uint32_t>(c->post_dump("h"), 0);
  }
  bool LayerInstance(int) override { fail(frame, "LayerInstance"); }
  bool HandleInstance(uint32_t) override { return instance; }
  void SetInstanceFlag(uint32_t h) override {
    const ts::Call* c = iflag.pop(frame, "SetInstanceFlag not recorded");
    chk->eq_u32(h, uint32_t(c->pre_regs().rdx), "SetInstanceFlag hash", frame);
  }
  void TrackerReset() override { fail(frame, "TrackerReset"); }

  // ProcEngine
  float TimeToTarget() override { return ttt.pop(frame, "TimeToTarget not recorded")->post_regs().xmm_f(0); }
  bool Layer0Phase(float* phase) override {
    if (!ldurCall) fail(frame, "Layer0Phase before LayerDuration");
    const ts::Dump& d = raw(*ldurCall, 0, "inst");
    if (!d.ok) return false;
    *phase = ts::at<float>(d.data, 0);
    return true;
  }
  Quat LayerRootQuat() override {
    Quat q;
    std::memcpy(&q, lroot.pop(frame, "layer root not recorded")->post_dump("pose").data() + 4, sizeof q);
    return q;
  }
  bool IntroProbeHit(ZipToPointLaunch& p) override {
    const ts::Call* r = pready.pop(frame, "probe ready not recorded");
    if (std::memcmp(r->pre_dump("h").data(), p.Probe[0], 4)) fail(frame, "probe ready handle");
    if (!(r->post_regs().rax & 0xff)) return false;
    bool hit = false;
    for (int i = 0; i < 2; i++) {
      const ts::Call* g = pres.pop(frame, "probe result not recorded");
      if (std::memcmp(g->pre_dump("h").data(), p.Probe[i], 4)) fail(frame, "probe result handle");
      std::memcpy(p.Probe[i], g->post_dump("h").data(), 4);
      hit |= g->post_regs().rax != 0;
    }
    return hit;
  }
  float TimeInState() override { return tis.pop(frame, "TimeInState not recorded")->post_regs().xmm_f(0); }
  Vec3 GraphRootVelocity() override {
    const ts::Dump* source = froot ? optionalRaw(*froot, 0, "gvel") : motionRootVelocity;
    if (!source || !source->ok || source->data.size() < sizeof(Vec3))
      throw MissingLaunchInput{"motion graph-root velocity input missing"};
    Vec3 v;
    std::memcpy(&v, source->data.data(), sizeof v);
    return v;
  }
  Vec3 ClipRootMotion() override { fail(frame, "0x28ccbe0 clip root motion not recorded"); }
  bool RequestFacing(Vec3* fwd, const FacingRequest& r) override {
    const ts::Call* f = face.pop(frame, "facing request not recorded");
    auto want = f->pre_dump("req"), pre = f->pre_dump("fwd"), post = f->post_dump("fwd");
    for (size_t o = 0; o < 0x1b; o++)
      chk->eq_u32(reinterpret_cast<const uint8_t*>(&r)[o], want[o], "facing request bytes", frame);
    for (size_t o = 0; o < 12; o++) chk->eq_u32(reinterpret_cast<const uint8_t*>(fwd)[o], pre[o], "facing fwd", frame);
    std::memcpy(fwd, post.data(), 12);
    nFace++;
    return f->post_regs().rax & 0xff;
  }
  void ApplyHold(const HoldStep& h) override {
    checkHoldCalls(*chk, h, *hold.pop(frame, "hold sub-motion not recorded"), *upAll, *msetAll, "motion hold");
  }
  void HeroMove(const FlightStep& s) override { checkMove(*chk, s, *hmove.pop(frame, "Move not recorded"), "motion"); }
  void MoverMove(const RootStep& s) override {
    checkMoverMove(*chk, s, *mmove.pop(frame, "mover Move not recorded"), "motion");
  }
  bool LayerDone() override {
    auto d = change->pre_dump("gdone");
    return !(d[0] & 1) || (d[8] & 1);
  }
  uint32_t GraphHash(uint32_t var) override {
    const ts::Call* c = ghash.pop(frame, "graph hash not recorded");
    chk->eq_u32(var, uint32_t(c->pre_regs().rdx), "graph hash var", frame);
    return uint32_t(c->post_regs().rax);
  }
  bool WindowClipRange(uint32_t clip, float* range) override {
    const ts::Call* c = wclip.pop(frame, "window clip swap not recorded");
    chk->eq_u32(clip, uint32_t(c->pre_regs().rdx), "window clip", frame);
    auto r = inside(*wrangeAll, *c);
    if (r.empty()) return false;
    *range = r[0]->post_regs().xmm_f(0);
    return true;
  }
  void FlightDoneMessage(uint32_t) override { fdone.pop(frame, "flight done message not recorded"); }
  Mat4 HeroMatrix() override { fail(frame, "HeroMatrix"); }
  bool NearEnd(float) override { fail(frame, "NearEnd"); }
  bool TargetVelocity(Vec3*) override { fail(frame, "TargetVelocity"); }
  float TimeInPhase() override { return tip.pop(frame, "TimeInPhase not recorded")->post_regs().xmm_f(0); }
  WarpEngine& Warp() override {
    if (!warpSet) fail(frame, "warp update not recorded");
    return warpq;
  }
  void TargetNotify() override { fail(frame, "TargetNotify"); }
  void MoverTimeScales() override { tscale.pop(frame, "time scales not recorded"); }
  // HeroStateZipToWall planted motion (launch_wall.spec: pz_winst, pz_wclip, pz_wrest, pz_lroot, pz_lpos inside
  // pz_motion; the normal set 0x10bb390 from pz_motion's post dump of hero component +0xea0/+0xeac).
  Queue winst, wclipd, wrest, groot, lpos;
  const ts::Call* wmotion = nullptr;
  Layer0Inst Layer0Instance() override {
    auto d = winst.pop(frame, "0x28b6720 layer 0 instance not recorded")->post_dump("inst");
    return {ts::at<float>(d, 0), ts::at<float>(d, 0x10), ts::at<float>(d, 0x14)};
  }
  RootDelta ClipRootDelta() override {
    auto d = wclipd.pop(frame, "0x28cbcf0 not recorded")->post_dump("d");
    return {ts::at<Quat>(d, 4), ts::at<Vec3>(d, 0x14)};
  }
  RootDelta Layer0Root(float t0, float t1) override {
    const ts::Call* c = wrest.pop(frame, "0x28cbdd0 not recorded");
    chk->eq_f32(t0, c->pre_regs().xmm_f(3), "layer 0 root t0", frame);
    chk->eq_f32(t1, ts::at<float>(c->pre_dump("stk"), 0x28), "layer 0 root t1", frame);
    auto d = c->post_dump("d");
    return {ts::at<Quat>(d, 4), ts::at<Vec3>(d, 0x14)};
  }
  RootDelta GraphRoot(float t0, float t1) override {
    const ts::Call* c = groot.pop(frame, "0x28cbd60 not recorded");
    chk->eq_f32(t0, c->pre_regs().xmm_f(2), "graph root t0", frame);
    chk->eq_f32(t1, c->pre_regs().xmm_f(3), "graph root t1", frame);
    auto d = c->post_dump("d");
    return {ts::at<Quat>(d, 4), ts::at<Vec3>(d, 0x14)};
  }
  Vec3 ActorPosition() override { return ts::at<Vec3>(lpos.pop(frame, "0x29ba760 not recorded")->post_dump("p"), 0); }
  void WallNormalSet(const Vec3& n) override {
    if (!wmotion) fail(frame, "0x10bb390 not recorded");
    auto d = wmotion->post_dump("comp");
    for (size_t o : {size_t(0), size_t(12)}) {
      chk->eq_f32(n.x, ts::at<float>(d, o), "wall normal x", frame);
      chk->eq_f32(n.y, ts::at<float>(d, o + 4), "wall normal y", frame);
      chk->eq_f32(n.z, ts::at<float>(d, o + 8), "wall normal z", frame);
    }
  }
  uint32_t SlingSweep(const Vec3&, const Vec3&, float) override { fail(frame, "batch B is not replayed"); }
  void WebLines() override { fail(frame, "batch B is not replayed"); }
  size_t nFace = 0;
  void GraphRootPose(Quat* q, Vec3* t) override {
    auto d = align->pre_dump("gpose");
    std::memcpy(q, d.data(), sizeof *q);
    std::memcpy(t, d.data() + 0x10, sizeof *t);
  }
  float RequestedDuration() override { return want->ZipTime; }
  void ZipSpeedSetup() override {
    const ts::Call* c = setup.pop(frame, "ZipSpeedSetup not recorded");
    check(*c, "before ZipSpeedSetup");
    apply(*c);
  }
  void IntroAttach() override {
    const ts::Call* c = attach.pop(frame, "0x13a0430 not recorded");
    check(*c, "before 0x13a0430");
    apply(*c);
  }
  Vec3 MoverVelocity() override { return want->IntroVel; }
  bool TrackerVelocity(Vec3*) override {
    if (trk->ok) fail(frame, "tracker velocity branch: mover velocity not recorded");
    return false;
  }
  float MoverHeight() override {
    return fmin_sse(height.pop(frame, "0x35139b0 not recorded")->post_regs().xmm_f(0), ts::at<float>(mover, 4));
  }
  float MoverF6dc() override { return ts::at<float>(mover, 0); }
  void PlantedMessages() override {}
  void WindowDetach() override {}
  uint8_t TargetKind() override {
    if (kind.v.empty()) return 0;
    const ts::Dump& d = raw(*kind.pop(frame, "target kind"), 1, "comp");
    return d.ok ? d.data[0x87] : 0;
  }
  void SetGraphHash(uint32_t var, uint32_t value) override {
    const ts::Call* c = hash.pop(frame, "0x28ce990 not recorded");
    chk->eq_u32(var, uint32_t(c->pre_regs().rdx), "graph hash var", frame);
    chk->eq_u32(value, uint32_t(c->pre_regs().r8), "graph hash value", frame);
  }
  void BendableNotify() override {}
  void WarpInit() override {
    const ts::Call* c = warp.pop(frame, "warp init not recorded");
    auto pre = c->pre_dump("w");
    const uint8_t* got = reinterpret_cast<const uint8_t*>(&p->Warp);
    for (size_t o = 0; o < sizeof p->Warp; o++) chk->eq_u32(got[o], pre[o], "warp before init", frame);
    std::memcpy(&p->Warp, c->post_dump("w").data(), sizeof p->Warp);
  }
  void TrackerLedge() override {}
  void GraphFlag() override {}
  void HeroF32780() override {}
  void ObjSetFlag(uint32_t, bool) override {}
  bool TrackerPoint(Vec3* pt) override {
    if (tpt.done()) return false;
    std::memcpy(pt, tpt.pop(frame, "tracker point")->post_dump("pt").data() + 4, sizeof *pt);
    return true;
  }

  // Name of the first queue with calls the port did not make, null when all are used.
  const char* left() const {
#define Q(x) if (!x.done()) return #x;
    Q(ldur) Q(ttt) Q(setrate) Q(setup) Q(request) Q(iflag) Q(attach) Q(height) Q(hash) Q(warp) Q(tpt) Q(ltime)
    Q(lroot) Q(tis) Q(pready) Q(pres) Q(face) Q(hold) Q(hmove) Q(mmove) Q(tscale) Q(ghash) Q(wclip) Q(fdone)
    Q(kind) Q(tip) Q(winst) Q(wclipd) Q(wrest) Q(groot) Q(lpos)
#undef Q
    if (warpSet && warpq.n != warpq.root.size()) return "warp root";
    return nullptr;
  }
  bool done() const { return !left(); }
};

}  // namespace
