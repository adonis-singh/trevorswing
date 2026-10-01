// Differential test of the point launch processor phases (port/launch/proc.cpp): play rate vf33 0x139c5c0,
// intro exit 0x13a1af0, arrival 0x139d2b0 / 0x139d570, StartFlying 0x13a12f0. Each recorded call is replayed
// from the processor (0x540 bytes) and hero matrix at entry; graph and engine calls are answered from the
// hooks at their call sites in call order, and the processor is compared byte for byte after the call.
// ZipSpeedSetup 0x139f910 and the warp init 0x32d1340 inside these calls are applied from their own post
// dumps after checking the processor they receive. Inputs taken from the result (not checked): the mover
// velocity of 0x13a1af0 (post IntroVel) and the fly clip duration of StartFlying (post ZipTime).
// Hold 0x13a4630: replayed from the processor and hero matrix; the tracker ledge point comes from the 0xfaa060
// hook inside it. Checked: the facing request (0x28c8f30 forward and request bytes +0..+0x1a), the mover up
// (0x3509be0), the mover set (0x3514690 velocity and basis) and that the processor is unchanged.
// Align 0x13a3e40: replayed from the processor, hero matrix, T, basis and window, LayerTime and the layer root
// rotation 0x28ccad0 from hooks inside it, the graph root pose (graph +0x5b4) at entry; checked as Hold.
// IntroFly 0x13a2330: probes and TimeInState replayed; checks the processor after it and the Move arguments.
// FollowRoot 0x13a4310: graph root velocity at entry, facing request result replayed; checks the request and
// the MoverStandard_Move 0x35145b0 arguments.
#include <cstdio>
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

struct Replay final : anim::AnimGraph, ProcEngine {
  uint64_t frame;
  ts::Checker* chk;
  ZipToPointLaunch* p;
  const ZipToPointLaunch* want;
  Queue ldur, ttt, setrate, setup, request, iflag, attach, height, hash, warp, tpt, ltime, lroot, tis, pready, pres, face;
  const ts::Call* froot = nullptr;
  const ts::Call* align = nullptr;
  const ts::Call* ldurCall = nullptr;
  const ts::Dump* trk = nullptr;
  std::span<const uint8_t> mover;
  bool instance = false;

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
    Vec3 v;
    std::memcpy(&v, froot->pre_dump("gvel").data(), sizeof v);
    return v;
  }
  bool FaceToward(const Vec3& dir, bool flag) override {
    const ts::Call* f = face.pop(frame, "facing request not recorded");
    uint8_t req[0x1b];
    float tail[3] = {1e5f, 0.0f, 1e30f};
    std::memcpy(req, &dir, 12);
    std::memcpy(req + 12, tail, 12);
    req[0x18] = flag, req[0x19] = 1, req[0x1a] = 1;
    auto want = f->pre_dump("req"), fwd = f->pre_dump("fwd");
    for (size_t o = 0; o < sizeof req; o++) chk->eq_u32(req[o], want[o], "root facing request bytes", frame);
    for (size_t o = 0; o < 12; o++) chk->eq_u32(reinterpret_cast<const uint8_t*>(&dir)[o], fwd[o], "root facing dir", frame);
    return f->post_regs().rax & 0xff;
  }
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
    if (hash.v.empty()) {
      if (p->F503) fail(frame, "target kind unknown with +0x503 set");
      return 0;
    }
    const uint32_t v = uint32_t(hash.v[0]->pre_regs().r8);
    return v == 0xc5de725a ? 8 : 7;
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

  bool done() const {
    return ldur.done() && ttt.done() && setrate.done() && setup.done() && request.done() && iflag.done() &&
           attach.done() && height.done() && hash.done() && warp.done() && tpt.done() && ltime.done() && lroot.done() && tis.done() &&
           pready.done() && pres.done() && face.done();
  }
};

Mat4 heroAt(const ts::Call& c) {
  Mat4 m;
  auto d = c.pre_dump("hero");
  std::memcpy(&m, d.data(), sizeof m);
  return m;
}

void checkMover(ts::Checker& chk, const HoldStep& h, const std::vector<const ts::Call*>& u,
                const std::vector<const ts::Call*>& m, const ts::Call& c, const ZipToPointLaunch& p, const char* what) {
  std::string w = what;
  chk.eq_u32(h.SetUp, uint32_t(u.size()), (w + " mover up").c_str(), c.frame);
  if (h.SetUp && u.size() == 1) {
    auto d = u[0]->pre_dump("up");
    for (size_t o = 0; o < 12; o++) chk.eq_u32(reinterpret_cast<const uint8_t*>(&h.Up)[o], d[o], (w + " up").c_str(), c.frame);
  }
  if (m.size() != 1) fail(c.frame, "without one mover set");
  auto vel = m[0]->pre_dump("vel"), basis = m[0]->pre_dump("basis");
  for (size_t o = 0; o < 12; o++) chk.eq_u32(reinterpret_cast<const uint8_t*>(&h.Vel)[o], vel[o], (w + " vel").c_str(), c.frame);
  for (size_t o = 0; o < sizeof h.Basis; o++)
    chk.eq_u32(reinterpret_cast<const uint8_t*>(&h.Basis)[o], basis[o], (w + " basis").c_str(), c.frame);
  auto post = c.post_dump("proc");
  for (size_t o = 0; o < sizeof p; o++)
    chk.eq_u32(reinterpret_cast<const uint8_t*>(&p)[o], post[o], (w + " processor").c_str(), c.frame);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("pr_rate")) {
      std::printf("%s: no processor phase hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_proc " + dir};
    auto ldur = rec.calls("pr_ldur"), ttt = rec.calls("pr_ttt"), setrate = rec.calls("pr_setrate");
    auto setup = rec.calls("pr_setup"), request = rec.calls("pr_request"), iflag = rec.calls("pr_iflag");
    auto attach = rec.calls("pr_attach"), height = rec.calls("pr_height"), hash = rec.calls("pr_hash");
    auto warp = rec.calls("pr_warp");
    size_t n[5] = {}, nSetup = 0;
    const char* names[5] = {"pr_rate", "pr_intro", "pr_plant", "pr_window", "pr_fly"};
    for (int kind = 0; kind < 5; kind++) {
      for (auto& c : rec.calls(names[kind])) {
        ZipToPointLaunch p = load(c.pre_dump("proc"), c.frame);
        const ZipToPointLaunch want = load(c.post_dump("proc"), c.frame);
        Replay q;
        q.frame = c.frame, q.chk = &chk, q.p = &p, q.want = &want;
        q.ldur.v = inside(ldur, c), q.ttt.v = inside(ttt, c), q.setup.v = inside(setup, c);
        q.request.v = inside(request, c), q.iflag.v = inside(iflag, c), q.attach.v = inside(attach, c);
        q.height.v = inside(height, c), q.hash.v = inside(hash, c), q.warp.v = inside(warp, c);
        q.setrate.v = inside(setrate, c);
        nSetup += q.setup.v.size();
        switch (kind) {
          case 0:
            PlayRate(p, q, q);
            break;
          case 1:
            q.trk = &raw(c, 0, "trk");
            q.mover = c.pre_dump("mover");
            q.instance = !q.iflag.v.empty();
            IntroNext(p, heroAt(c), q, q);
            break;
          case 2:
            ArrivePlanted(p, heroAt(c), q, q);
            break;
          case 3:
            ArriveWindow(p, q, q);
            break;
          case 4:
            q.instance = !q.warp.v.empty();
            StartFlying(p, heroAt(c), q, q);
            break;
        }
        if (!q.done()) fail(c.frame, "recorded calls left over");
        const uint8_t* got = reinterpret_cast<const uint8_t*>(&p);
        const uint8_t* w = reinterpret_cast<const uint8_t*>(&want);
        for (size_t o = 0; o < sizeof p; o++) {
          char what[48];
          std::snprintf(what, sizeof what, "%s: processor +0x%zx", names[kind], o);
          chk.eq_u32(got[o], w[o], what, c.frame);
        }
        n[kind]++;
      }
    }
    size_t nHold = 0, nFace = 0, nTrk = 0, nAlign = 0, nIfly = 0, nRoot = 0;
    if (rec.hook_by_name("pr_hold")) {
      auto face = rec.calls("pr_face"), up = rec.calls("pr_up"), mset = rec.calls("pr_mset"), tpt = rec.calls("pr_tpt");
      for (auto& c : rec.calls("pr_hold")) {
        const ZipToPointLaunch p = load(c.pre_dump("proc"), c.frame);
        Replay q;
        q.frame = c.frame, q.chk = &chk, q.tpt.v = inside(tpt, c);
        nTrk += q.tpt.v.size();
        HoldStep h = Hold(p, heroAt(c), q);
        if (!q.done()) fail(c.frame, "tracker point left over");
        auto f = inside(face, c), u = inside(up, c), m = inside(mset, c);
        chk.eq_u32(h.Face, uint32_t(f.size()), "hold facing request", c.frame);
        if (h.Face && f.size() == 1) {
          uint8_t req[0x1b];
          float tail[3] = {1e5f, 0.0f, 1e30f};
          std::memcpy(req, &h.FaceDir, 12);
          std::memcpy(req + 12, tail, 12);
          req[0x18] = h.FaceNear, req[0x19] = 1, req[0x1a] = 1;
          auto want = f[0]->pre_dump("req");
          for (size_t o = 0; o < sizeof req; o++) chk.eq_u32(req[o], want[o], "hold facing request bytes", c.frame);
          auto fwd = f[0]->pre_dump("fwd");
          Mat4 hm = heroAt(c);
          for (size_t o = 0; o < 12; o++)
            chk.eq_u32(reinterpret_cast<const uint8_t*>(&hm.r[2])[o], fwd[o], "hold facing fwd", c.frame);
          nFace++;
        }
        checkMover(chk, h, u, m, c, p, "hold");
        nHold++;
      }
      auto ltime = rec.calls("pr_ltime"), lroot = rec.calls("pr_lroot");
      for (auto& c : rec.calls("pr_align")) {
        const ZipToPointLaunch p = load(c.pre_dump("proc"), c.frame);
        Replay q;
        q.frame = c.frame, q.chk = &chk, q.align = &c, q.ltime.v = inside(ltime, c), q.lroot.v = inside(lroot, c);
        Mat4 T;
        Mat3 basis;
        std::memcpy(&T, c.pre_dump("t").data(), sizeof T);
        std::memcpy(&basis, c.pre_dump("basis").data(), sizeof basis);
        auto stk = c.pre_dump("stk");
        HoldStep h = Align(heroAt(c), T, basis, ts::at<float>(stk, 0x28), ts::at<float>(stk, 0x30), q, q);
        if (!q.done()) fail(c.frame, "align calls left over");
        checkMover(chk, h, inside(up, c), inside(mset, c), c, p, "align");
        nAlign++;
      }
      auto tis = rec.calls("pr_tis"), pready = rec.calls("sel_ready"), pres = rec.calls("sel_result");
      auto moves = rec.calls("hero_state_move");
      for (auto& c : rec.calls("pr_ifly")) {
        ZipToPointLaunch p = load(c.pre_dump("proc"), c.frame);
        const ZipToPointLaunch want = load(c.post_dump("proc"), c.frame);
        Replay q;
        q.frame = c.frame, q.chk = &chk, q.tis.v = inside(tis, c), q.pready.v = inside(pready, c);
        q.pres.v = inside(pres, c);
        FlightStep s = IntroFly(p, heroAt(c), c.pre_regs().xmm_f(1), q);
        if (!q.done()) fail(c.frame, "intro fly calls left over");
        auto mv = inside(moves, c);
        if (mv.size() != 1) fail(c.frame, "intro fly without one Move");
        auto disp = mv[0]->pre_dump("disp"), fac = mv[0]->pre_dump("facing");
        for (size_t o = 0; o < 12; o++) {
          chk.eq_u32(reinterpret_cast<const uint8_t*>(&s.Disp)[o], disp[o], "intro fly disp", c.frame);
          chk.eq_u32(reinterpret_cast<const uint8_t*>(&s.Facing)[o], fac[o], "intro fly facing", c.frame);
        }
        chk.eq_u32(uint32_t(mv[0]->pre_regs().r9 & 0xff), 0, "intro fly Move r9b", c.frame);
        for (size_t o = 0; o < sizeof p; o++)
          chk.eq_u32(reinterpret_cast<const uint8_t*>(&p)[o], reinterpret_cast<const uint8_t*>(&want)[o],
                     "intro fly processor", c.frame);
        nIfly++;
      }
      auto mmove = rec.calls("pr_mmove");
      for (auto& c : rec.calls("pr_froot")) {
        const ZipToPointLaunch p = load(c.pre_dump("proc"), c.frame);
        Replay q;
        q.frame = c.frame, q.chk = &chk, q.froot = &c, q.face.v = inside(face, c);
        RootStep s = FollowRoot(p, heroAt(c), c.pre_regs().r8 & 0xff, q);
        if (!q.done()) fail(c.frame, "follow root calls left over");
        auto mv = inside(mmove, c);
        if (mv.size() != 1) fail(c.frame, "follow root without one Move");
        auto vel = mv[0]->pre_dump("vel"), fac = mv[0]->pre_dump("face");
        for (size_t o = 0; o < 12; o++) {
          chk.eq_u32(reinterpret_cast<const uint8_t*>(&s.Vel)[o], vel[o], "follow root vel", c.frame);
          chk.eq_u32(reinterpret_cast<const uint8_t*>(&s.Facing)[o], fac[o], "follow root facing", c.frame);
        }
        chk.eq_u32(s.Faced, uint32_t(mv[0]->pre_regs().r9 & 0xff), "follow root Move r9b", c.frame);
        chk.eq_u32(0, mv[0]->pre_dump("stk")[0x20], "follow root Move arg 5", c.frame);
        nRoot++;
      }
    }
    std::printf("%s: %zu play rate, %zu intro exit, %zu planted, %zu window, %zu start flying calls; %zu speed setups; "
                "%zu holds (%zu facing, %zu tracker), %zu aligns, %zu intro fly, %zu follow root\n",
                dir.c_str(), n[0], n[1], n[2], n[3], n[4], nSetup, nHold, nFace, nTrk, nAlign, nIfly, nRoot);
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_proc: no processor phase calls in the test set\n");
    return 1;
  }
  return rc;
}
