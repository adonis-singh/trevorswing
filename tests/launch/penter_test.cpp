// Differential test of the point launch processor OnEnter (port/launch/proc_enter.cpp): vf11 0x1399e70 and its
// parts vf26 0x139b260, vf44 0x139e040, vf43 0x139d5d0, vf27 0x139b4d0, vf29 0x139b950, intro start 0x13a1060,
// clip setup 0x139ed80 (through its phase tail and PlayRate) and vf30 0x139baf0. Each recorded call is replayed
// from the processor (0x540 bytes) at entry; engine and graph calls are answered from the hooks at their call
// sites in call order (the phase tail as in launch_proc), and the processor is compared byte for byte after
// the call. Taken as recorded: the base State_OnEnter 0x3673ab0 (its post processor), handles, entity matrices,
// path points, component lookups, mover ids, clip handles, instances, ranges, events and payloads, the mover
// +0x154 bit. Not checked: the calls without hooks (0x119f190, the object flags and hero signal calls, the
// messages, LiftFeet, 0x2a8 flag, PathNotify, 0xb255cb0 vf+0xa0) and the ZipAnimVars SetVar calls when
// anim_setvar is not in the spec.
#include <algorithm>

#include "msm2/launch_proc_enter.h"
#include "proc_replay.h"

namespace {

uint64_t site(const ts::Call& c, uint64_t base) { return ts::at<uint64_t>(c.pre_dump("ret"), 0) - base; }

// Calls of `v` inside `outer` whose return address is in `sites`.
std::vector<const ts::Call*> insideAt(const std::vector<ts::Call>& v, const ts::Call& outer,
                                      std::initializer_list<uint64_t> sites, uint64_t base) {
  std::vector<const ts::Call*> r;
  for (auto* c : inside(v, outer))
    for (uint64_t s : sites)
      if (site(*c, base) == s) r.push_back(c);
  return r;
}

// pb_comp and pb_comp2 calls inside `outer` at the OnEnter lookup sites, in call order.
std::vector<const ts::Call*> compCalls(const std::vector<ts::Call>& comp, const std::vector<ts::Call>& comp2,
                                       const ts::Call& outer, uint64_t base) {
  auto r = insideAt(comp, outer, {0x139b320, 0x139dac8, 0x139dc87, 0x139a0d1}, base);
  for (auto* c : insideAt(comp2, outer, {0x139b32e, 0x139dad6, 0x139dc95, 0x139a0dc}, base)) r.push_back(c);
  std::sort(r.begin(), r.end(), [](const ts::Call* a, const ts::Call* b) { return pre_ix(*a) < pre_ix(*b); });
  return r;
}

struct Hooks {
  uint64_t base;
  std::vector<ts::Call> ent, world, lpt, clen, ltan, apos, mover, handle, cinst, inst, range, event, pay1, pay2, croot,
      gbool, gvar, setvar, loc, f98190, f981d0, comp, comp2, pbase;
  // launch_proc queues
  std::vector<ts::Call> ldur, ttt, setrate, setup, request, iflag, attach, height, hash, warp, ltime, ghash, intro,
      wclip, wrange, fdone;
  bool hasSetvar;
};

struct EnterReplay final : Replay, EnterEngine {
  Queue ent, world, lpt, clen, ltan, apos, movers, handle, cinst, inst, range, event, pay1, pay2, croot, gbool, gvar,
      setvar, loc, f98190, f981d0, comp, pbase;
  Mat4 heroM;
  bool heroSet = false, hasSetvar = false;
  const ts::Call* enter = nullptr;
  size_t unchecked = 0;

  void init(const Hooks& h, const ts::Call& c) {
    const uint64_t b = h.base;
    ent.v = insideAt(h.ent, c, {0x139b280, 0x139b440, 0x139bb91, 0x139d62d, 0x139a16e, 0x139a17d}, b);
    world.v = inside(h.world, c), lpt.v = inside(h.lpt, c), clen.v = inside(h.clen, c), ltan.v = inside(h.ltan, c);
    apos.v = insideAt(h.apos, c, {0x139bf77}, b), movers.v = inside(h.mover, c), handle.v = inside(h.handle, c);
    cinst.v = insideAt(h.cinst, c, {0x139ef07, 0x139ef5e, 0x139efca, 0x139f055, 0x139f0f2, 0x139f283}, b);
    inst.v = insideAt(h.inst, c, {0x139ef17, 0x139ef6e, 0x139efda, 0x139f065, 0x139f102, 0x139f293}, b);
    for (auto* r : inside(h.range, c))
      if (site(*r, b) != 0x139e7d1) range.v.push_back(r);
    event.v = inside(h.event, c), pay1.v = inside(h.pay1, c), pay2.v = inside(h.pay2, c), croot.v = inside(h.croot, c);
    gbool.v = inside(h.gbool, c), gvar.v = inside(h.gvar, c), loc.v = inside(h.loc, c);
    f98190.v = inside(h.f98190, c), f981d0.v = inside(h.f981d0, c), comp.v = compCalls(h.comp, h.comp2, c, b);
    pbase.v = inside(h.pbase, c);
    hasSetvar = h.hasSetvar;
    if (hasSetvar)
      for (auto* s : inside(h.setvar, c))
        if (site(*s, b) >= 0x139caf0 && site(*s, b) < 0x139cf48) setvar.v.push_back(s);
    ldur.v = inside(h.ldur, c), ttt.v = inside(h.ttt, c), setup.v = inside(h.setup, c);
    request.v = inside(h.request, c), iflag.v = inside(h.iflag, c), attach.v = inside(h.attach, c);
    height.v = inside(h.height, c), hash.v = inside(h.hash, c), warp.v = inside(h.warp, c);
    setrate.v = inside(h.setrate, c), ltime.v = inside(h.ltime, c), ghash.v = inside(h.ghash, c);
    wclip.v = inside(h.wclip, c), wrangeAll = &h.wrange, fdone.v = inside(h.fdone, c);
    auto in = inside(h.intro, c);
    if (!in.empty()) trk = &raw(*in[0], 0, "trk"), mover = in[0]->pre_dump("mover");
    instance = !iflag.v.empty() || !warp.v.empty();
    kind.v = kindCalls(h.comp, h.comp2, c, b);
  }
  const char* leftAll() const {
#define Q(x) if (!x.done()) return #x;
    Q(ent) Q(world) Q(lpt) Q(clen) Q(ltan) Q(apos) Q(movers) Q(handle) Q(cinst) Q(inst) Q(range) Q(event) Q(pay1)
    Q(pay2) Q(croot) Q(gbool) Q(gvar) Q(setvar) Q(loc) Q(f98190) Q(f981d0) Q(comp) Q(pbase)
#undef Q
    return left();
  }

  static const ts::Call* call(const Entity* e) { return reinterpret_cast<const ts::Call*>(e); }

  // AnimGraph
  void SetVar(uint32_t h, float v) override {
    if (h == 0xddb2b88c || h == 0xc725ab73) {
      const ts::Call* c = gvar.pop(frame, "intro SetVar not recorded");
      chk->eq_u32(h, uint32_t(c->pre_regs().rdx), "intro SetVar hash", frame);
      chk->eq_f32(v, c->pre_regs().xmm_f(2), "intro SetVar value", frame);
      return;
    }
    if (!hasSetvar) {
      unchecked++;
      return;
    }
    const ts::Call* c = setvar.pop(frame, "ZipAnimVars SetVar not recorded");
    chk->eq_u32(h, uint32_t(c->pre_regs().rdx), "ZipAnimVars SetVar hash", frame);
    chk->eq_f32(v, c->pre_regs().xmm_f(2), "ZipAnimVars SetVar value", frame);
  }
  Mat4 HeroMatrix() override {
    if (!heroSet) fail(frame, "HeroMatrix without a hero dump");
    return heroM;
  }

  // EnterEngine
  void StateEnter() override { *p = load(pbase.pop(frame, "State_OnEnter not recorded")->post_dump("proc"), frame); }
  uint32_t HandleId(const EntHandle& h) override {
    const ts::Call* c = handle.pop(frame, "HandleId not recorded");
    auto in = c->pre_dump("in");
    for (size_t o = 0; o < sizeof h; o++)
      chk->eq_u32(reinterpret_cast<const uint8_t*>(&h)[o], in[o], "HandleId input", frame);
    return ts::at<uint32_t>(c->post_dump("h"), 0);
  }
  uint32_t HeroComp1c() override {
    const ts::Dump& d = raw(*comp.pop(frame, "hero component 0xb262970 not recorded"), 1, "comp");
    return d.ok ? ts::at<uint32_t>(d.data, 0x1c) : 0;
  }
  const Entity* Resolve(uint32_t) override {
    const ts::Call* c = ent.pop(frame, "0x28a8970 not recorded");
    return c->post_regs().rax ? reinterpret_cast<const Entity*>(c) : nullptr;
  }
  Mat4 EntityWorld(const Entity*) override {
    Mat4 m;
    std::memcpy(&m, world.pop(frame, "0x3967b0 not recorded")->post_dump("m").data(), sizeof m);
    return m;
  }
  bool HasComponent(const Entity*, uint64_t) override {
    return raw(*comp.pop(frame, "component lookup not recorded"), 1, "comp").ok;
  }
  const ledge::CurveXform* Curve(const Entity* e) override {
    const ts::Dump& d = raw(*call(e), 1, "path");
    if (!d.ok || d.data[0x5f] != 4) return nullptr;
    return reinterpret_cast<const ledge::CurveXform*>(d.data.data());
  }
  Vec3 CurvePoint(const ledge::CurveXform&, float t) override {
    const ts::Call* c = lpt.pop(frame, "0x394bc0 not recorded");
    chk->eq_f32(t, c->pre_regs().xmm_f(2), "curve point t", frame);
    return ts::at<Vec3>(c->post_dump("p"), 0);
  }
  float CurveLength(const ledge::CurveXform&) override {
    return clen.pop(frame, "0x310ec80 not recorded")->post_regs().xmm_f(0);
  }
  Vec3 CurveTangent(const ledge::CurveXform&, float t) override {
    const ts::Call* c = ltan.pop(frame, "0x310f410 not recorded");
    chk->eq_f32(t, c->pre_regs().xmm_f(2), "curve tangent t", frame);
    return ts::at<Vec3>(c->post_dump("t"), 0);
  }
  Vec3 ActorPosition() override { return ts::at<Vec3>(apos.pop(frame, "0x29ba760 not recorded")->post_dump("p"), 0); }
  bool BoneLocator(const Entity*, uint8_t) override {
    if (!raw(*comp.pop(frame, "bone component not recorded"), 1, "comp").ok) return false;
    return loc.pop(frame, "0x36a8730 not recorded")->post_regs().rax != 0;
  }
  bool CustomLaunch(const Entity*) override {
    if (!raw(*comp.pop(frame, "CustomPointLaunch component not recorded"), 1, "comp").ok) return false;
    return f98190.pop(frame, "0xf98190 not recorded")->post_regs().rax != 0;
  }
  void PlatformAttach(uint32_t) override {}
  uint64_t Mover(const Entity*) override { return movers.pop(frame, "0x35357e0 not recorded")->post_regs().rax; }
  void SetObjFlags(uint32_t) override {}
  void HeroSignal() override {}
  void MoverFlags() override {}
  bool TakeMoverBit18() override { return ts::at<uint32_t>(enter->pre_dump("m154"), 0) >> 18 & 1; }
  void TrackerFlag() override {}
  bool CustomActor(const Entity*, uint32_t* id) override {
    if (f981d0.done()) return false;
    const ts::Call* c = f981d0.pop(frame, "0xf981d0");
    if (!c->post_regs().rax) return false;
    auto e = c->post_dump("e");
    *id = (ts::at<uint16_t>(e, 0) & 0x7ffu) << 20 | (ts::at<uint32_t>(e, 4) & 0xfffff);
    return true;
  }
  void Effect230() override {}
  void EnterMessages(const Entity*) override {}
  void LiftFeet() override {}
  void ClearTracker8() override {}
  void PathNotify(const Entity*) override {}
  void HeroCompA0() override {}
  ClipInst Clip(uint32_t clip) override {
    const ts::Call* h = cinst.pop(frame, "0x28ce180 not recorded");
    chk->eq_u32(clip, uint32_t(h->pre_regs().r8), "clip handle clip", frame);
    const ts::Call* i = inst.pop(frame, "0x28b6720 not recorded");
    const ts::Dump& d = raw(*i, 1, "inst");
    ClipInst c{ts::at<uint32_t>(h->post_dump("h"), 0), d.ok, 0, 0.0f};
    if (d.ok) c.Id = ts::at<uint32_t>(d.data, 0), c.Duration = ts::at<float>(i->post_dump("dur"), 0);
    return c;
  }
  float ClipRange(const ClipInst& c, uint32_t tag) override {
    const ts::Call* r = range.pop(frame, "EntityConfig_Range not recorded");
    chk->eq_u32(tag, uint32_t(r->pre_regs().r8), "clip range tag", frame);
    chk->eq_u32(c.Id, ts::at<uint32_t>(r->pre_dump("ent"), 0), "clip range instance", frame);
    return r->post_regs().xmm_f(0);
  }
  bool ClipEvent(const ClipInst&, uint32_t tag, float* time) override {
    const ts::Call* c = event.pop(frame, "0x3256dd0 not recorded");
    chk->eq_u32(tag, uint32_t(c->pre_regs().r8), "clip event tag", frame);
    if (!c->post_regs().rax) return false;
    *time = ts::at<float>(c->post_dump("ev"), 8);
    return true;
  }
  ZipEventPayload ZipPayload() override {
    auto d = pay2.pop(frame, "event payload not recorded")->pre_dump("pay");
    ZipEventPayload r;
    r.Mode = d[0];
    std::memcpy(r.Data, d.data() + 0x2c, sizeof r.Data);
    return r;
  }
  uint32_t PlantPayload() override {
    return ts::at<uint32_t>(pay1.pop(frame, "planted payload not recorded")->pre_dump("pay"), 0);
  }
  Vec3 ClipRoot(const ClipInst& c) override {
    const ts::Call* r = croot.pop(frame, "0x28cbd40 not recorded");
    chk->eq_u32(c.Handle, uint32_t(r->pre_regs().rdx), "clip root handle", frame);
    return ts::at<Vec3>(r->post_dump("out"), 0x14);
  }
  void GraphBool(uint32_t h, bool v) override {
    const ts::Call* c = gbool.pop(frame, "0x28ceaf0 not recorded");
    chk->eq_u32(h, uint32_t(c->pre_regs().rdx), "graph bool hash", frame);
    chk->eq_u32(v, uint32_t(c->pre_regs().r8 & 0xff), "graph bool value", frame);
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("pe_enter")) {
      std::printf("%s: no processor OnEnter hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_penter " + dir};
    Hooks h;
    h.base = rec.image_base;
    h.ent = rec.calls("fn_28a8970"), h.world = rec.calls("pe_world"), h.lpt = rec.calls("pe_lpt");
    h.clen = rec.calls("pe_clen"), h.ltan = rec.calls("pe_ltan"), h.apos = rec.calls("pe_apos");
    h.mover = rec.calls("pe_mover"), h.handle = rec.calls("pe_handle"), h.cinst = rec.calls("pe_cinst");
    h.inst = rec.calls("anim_instance"), h.range = rec.calls("fn_3257000"), h.event = rec.calls("pe_event");
    h.pay1 = rec.calls("pe_pay1"), h.pay2 = rec.calls("pe_pay2"), h.croot = rec.calls("pe_croot");
    h.gbool = rec.calls("pe_gbool"), h.gvar = rec.calls("pe_gvar"), h.loc = rec.calls("pe_loc");
    h.f98190 = rec.calls("pe_f98190"), h.f981d0 = rec.calls("pe_f981d0"), h.comp = rec.calls("pb_comp");
    h.comp2 = rec.calls("pb_comp2"), h.pbase = rec.calls("pe_base");
    h.hasSetvar = rec.hook_by_name("anim_setvar") != nullptr;
    if (h.hasSetvar) h.setvar = rec.calls("anim_setvar");
    h.ldur = rec.calls("pr_ldur"), h.ttt = rec.calls("pr_ttt"), h.setrate = rec.calls("pr_setrate");
    h.setup = rec.calls("pr_setup"), h.request = rec.calls("pr_request"), h.iflag = rec.calls("pr_iflag");
    h.attach = rec.calls("pr_attach"), h.height = rec.calls("pr_height"), h.hash = rec.calls("pr_hash");
    h.warp = rec.calls("pr_warp"), h.ltime = rec.calls("pr_ltime"), h.ghash = rec.calls("pr_ghash");
    h.intro = rec.calls("pr_intro"), h.wclip = rec.calls("pe_wclip");
    h.wrange = atSite(h.range, 0x139e7d1, rec.image_base);
    h.fdone = atSite(rec.calls("fn_2a3eea0"), 0x139ca3e, rec.image_base);

    size_t unchecked = 0;
    auto run = [&](const char* name, auto&& f) {
      size_t n = 0;
      for (auto& c : rec.calls(name)) {
        ZipToPointLaunch p = load(c.pre_dump("proc"), c.frame);
        const ZipToPointLaunch want = load(c.post_dump("proc"), c.frame);
        EnterReplay q;
        q.frame = c.frame, q.chk = &chk, q.p = &p, q.want = &want;
        q.init(h, c);
        for (auto& hd : c.hook->dumps)
          if (hd.phase == 0 && hd.label == "hero") {
            std::memcpy(&q.heroM, c.pre_dump("hero").data(), sizeof q.heroM);
            q.heroSet = true;
          }
        f(p, q, c);
        if (const char* l = q.leftAll()) fail(c.frame, (std::string(name) + " calls left over: " + l).c_str());
        checkProc(chk, p, c.post_dump("proc"), name, c.frame);
        unchecked += q.unchecked;
        n++;
      }
      return n;
    };
    const size_t nRefs = run("pe_refs", [](ZipToPointLaunch& p, EnterReplay& q, const ts::Call&) { EntityRefs(p, q); });
    const size_t nPlant = run("pe_vf44", [](ZipToPointLaunch& p, EnterReplay&, const ts::Call&) { PlantTransform(p); });
    const size_t nTarget =
        run("pe_target", [](ZipToPointLaunch& p, EnterReplay& q, const ts::Call&) { TargetTransform(p, q, q); });
    const size_t nWorld = run("pe_vf27", [](ZipToPointLaunch& p, EnterReplay&, const ts::Call&) { WorldRefresh(p); });
    const size_t nEvents = run("pe_vf29", [](ZipToPointLaunch& p, EnterReplay& q, const ts::Call& c) {
      ClipEvents(p, {0, true, ts::at<uint32_t>(c.pre_dump("inst"), 0), 0.0f}, q);
    });
    const size_t nIntro = run("pe_istart", [](ZipToPointLaunch& p, EnterReplay& q, const ts::Call&) { IntroStart(p, q); });
    const size_t nClips = run("pe_clips", [](ZipToPointLaunch& p, EnterReplay& q, const ts::Call&) { ClipSetup(p, q, q, q); });
    const size_t nFace = run("pe_face", [](ZipToPointLaunch& p, EnterReplay& q, const ts::Call&) { FacingSetup(p, q, q); });
    const size_t nEnter = run("pe_enter", [](ZipToPointLaunch& p, EnterReplay& q, const ts::Call& c) {
      PointLaunchTD td;
      std::memcpy(&td, c.pre_dump("td").data(), sizeof td);
      q.enter = &c;
      ProcOnEnter(p, td, q, q, q);
    });
    std::printf("%s: %zu entity refs, %zu plant, %zu target, %zu world, %zu clip events, %zu intro start, %zu clip setups, "
                "%zu facing setups, %zu OnEnter; %zu SetVar unchecked\n",
                dir.c_str(), nRefs, nPlant, nTarget, nWorld, nEvents, nIntro, nClips, nFace, nEnter, unchecked);
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_penter: no processor OnEnter calls in the test set\n");
    return 1;
  }
  return rc;
}
