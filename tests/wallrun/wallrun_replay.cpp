// Recorded check of the wall run Motion 0x1428000 (harness/hook/specs/testset/wallrun.spec): each recorded
// Motion call runs through the port from its entry state with a WallRunWorld that answers every engine query
// from the calls the game made inside that Motion call (per hook, in call order) and checks every argument the
// port passes. Compared: the driver, the mover and the camera manager at return, the arguments of the engine
// calls (wall info, facing request, clip request, mover feet, message parameters), and that the port made
// exactly the engine calls the game made.
// Usage: wallrun_replay <recordings dir> <test set file> [session dir]
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <iterator>
#include <map>

#include "msm2/wallrun.h"
#include "msm2/wallrun_entry.h"
#include "msm2/wallrun_jump.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;

namespace {

std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

bool inside(const ts::Call& inner, const ts::Call& outer) {
  return inner.pre > outer.pre && inner.pre < outer.post && inner.pre->tid == outer.pre->tid;
}

// The dump `label` of c in `phase`, or nullptr when the game could not read it (a null pointer in the chain).
const ts::Dump* dump_if(const ts::Call& c, int phase, const std::string& label) {
  const ts::CallRecord* r = phase ? c.post : c.pre;
  for (const ts::DumpDef& def : c.hook->dumps)
    if (def.phase == phase && def.label == label)
      for (const ts::Dump& d : r->dumps)
        if (d.id == def.id) return d.ok ? &d : nullptr;
  __builtin_trap();
}

const std::vector<ts::Call>* g_wall_ents;  // the session's wrtlx_ent calls

template <class T>
T pre_at(const ts::Call& c, const char* label, size_t off = 0) {
  return ts::at<T>(c.pre_dump(label), off);
}
template <class T>
T post_at(const ts::Call& c, const char* label, size_t off = 0) {
  return ts::at<T>(c.post_dump(label), off);
}

// Hooks whose calls inside Motion the replay world consumes.
const char* const kHooks[] = {
    "wrx_tis",       "wrx_tip",       "wrx_statedt",   "wrx_pos",        "wrx_clock",     "wrx_eclock",
    "wrx_anim_req",  "wrx_play",      "wrx_events",    "fn_3257000",     "wrx_volanim",   "wrx_fwd",
    "wrx_inentry",   "wrx_analog",    "wrx_stick",     "wrx_inquery",    "wrx_lanecam",   "wrx_wallinfo",
    "wr_recv",       "wr_ranim",      "wrx_c590",      "wrx_volfaces",   "wr_move",
    "wrx_msgidx",    "wrx_msgset",    "wrx_send",      "wrx_camxf",      "wrx_ovr_650",   "wrx_ovr_600",
    "wrx_ovr_9b0",   "wrx_volang",    "wrx_ovr_0e0",   "wrx_markup",     "wrx_lane",      "wrx_sidestep",
    "wrx_sidestep2", "wrx_comp",      "wrx_contacts",  "wrx_assist_980", "wrx_assist_d30", "wrx_assist_df0",
    "wrx_anim_ltime", "wrx_hc_538",   "wrx_mover_190", "wrx_mover_2f0",  "wrx_mover_030", "wrx_anim_d2480",
    "wrx_anim_inst", "wrx_facereq",   "wr_cfg_d060",
};
// Hooks only OnEnter calls reach.
const char* const kEnterHooks[] = {
    "fn_34d2e50", "wrx_lock", "wrx_probeset", "wrx_f1ec40",   "wrx_mgrvel",   "wrx_assist_9b0",
    "wrx_movervel", "wrx_sndh", "fn_2a3eea0", "wrx_cam_e290", "wrx_cam_0790",
};
// Hooks only the batch 0x1423230 reaches.
const char* const kBatchHooks[] = {"wrx_refresh_hdr", "wrx_msgset_hdr", "wrx_refresh_send"};

// Engine state the state functions modify, as dumped around the outer call (Motion or OnEnter).
struct ReplayWorld final : WallRunWorld {
  ts::Checker& k;
  const ts::Call& motion;  // the outer call
  uint64_t img;
  uint64_t drv;            // driver address in the game
  const WallRunMove* port = nullptr;  // the port's driver
  std::map<std::string, std::deque<const ts::Call*>> q;
  std::deque<WallRunAngleConfig> angles;
  WallRunSteeringAssistant assistant{};
  alignas(16) Mat4 xform{};
  bool has_xform;
  WallRunMover mover{};
  uint8_t trk[0x20], trk_e60[8];
  // OnEnter: HeroCameraManager +0x80..+0xe0 and +0xe64, tracker [cache+0x250] +0x104..+0x11c, [cache+0x2d8]+0x240.
  uint8_t cam[0x60], cam_e64, trk104[0x18], c2d8[4];
  SpeedConfigs configs{};

  ReplayWorld(ts::Checker& k, const ts::Call& outer, uint64_t img)
      : k(k), motion(outer), img(img), drv(outer.pre_regs().rcx) {
    const bool defined = std::any_of(outer.hook->dumps.begin(), outer.hook->dumps.end(),
                                     [](const ts::DumpDef& d) { return d.phase == 0 && d.label == "xform"; });
    const ts::Dump* x = defined ? dump_if(outer, 0, "xform") : nullptr;
    has_xform = x;
    if (x) std::memcpy(&xform, x->data.data(), sizeof xform);
  }

  const ts::Call& take(const char* hook) {
    std::deque<const ts::Call*>& d = q[hook];
    if (d.empty()) {
      std::fprintf(stderr, "frame %llu: the port calls %s more often than the game\n",
                   (unsigned long long)motion.frame, hook);
      __builtin_trap();
    }
    const ts::Call* c = d.front();
    d.pop_front();
    return *c;
  }
  // Component lookup 0x29bea20 / 0x29bd860 of type `rva`: the next one of that type.
  const ts::Call& take_comp(uint64_t rva) {
    std::deque<const ts::Call*>& d = q["wrx_comp"];
    for (auto it = d.begin(); it != d.end(); ++it)
      if ((*it)->pre_regs().rdx == img + rva) {
        const ts::Call* c = *it;
        d.erase(it);
        return *c;
      }
    std::fprintf(stderr, "frame %llu: no component lookup %llx left\n", (unsigned long long)motion.frame,
                 (unsigned long long)rva);
    __builtin_trap();
  }
  void eq(const void* got, std::span<const uint8_t> want, size_t n, const char* what) {
    k.eq_bytes(span_of(got, n), want.first(n), what, motion.frame);
  }
  void eq64(uint64_t got, uint64_t want, const char* what) { k.eq_bytes(span_of(&got, 8), span_of(&want, 8), what, motion.frame); }

  float TimeInState() override { return take("wrx_tis").post_regs().xmm_f(0); }
  Vec3 Position() override { return post_at<Vec3>(take("wrx_pos"), "pos"); }
  const Mat4* ActorMatrix() override { return has_xform ? &xform : nullptr; }
  bool AssistLocked() override { return uint8_t(take("wrx_assist_980").post_regs().rax); }
  std::vector<float> ResolverContacts() override {
    std::vector<float> v;
    if (!take_comp(0xc22b880).post_regs().rax) return v;
    const ts::Call& c = take("wrx_contacts");
    if (!c.post_regs().rax) return v;
    int n = post_at<int>(c, "count");
    if (n > 8) __builtin_trap();
    for (int i = 0; i < n; ++i) v.push_back(post_at<float>(c, "recs", 0x134 * i + 0x108));
    return v;
  }
  const WallRunSteeringAssistant& SteeringAssistant() override {
    std::memcpy(&assistant, take_comp(0xb1f4dc0).post_dump("comp").data(), sizeof assistant);
    return assistant;
  }
  float Clock34588b0() override { return take("wrx_clock").post_regs().xmm_f(0); }
  double Now() override { return pre_at<double>(motion, "g_now"); }
  double Now6f8() override { return pre_at<double>(motion, "g_6f8"); }
  bool EntityClock(const uint32_t* handle, double* t) override {
    const ts::Call& c = take("wrx_sidestep2");
    if (!port) __builtin_trap();
    eq64(drv + uint64_t(reinterpret_cast<const uint8_t*>(handle) - reinterpret_cast<const uint8_t*>(port)),
         c.pre_regs().rcx, "entity clock handle pointer");
    if (!c.post_regs().rax) return false;
    double v;
    std::memcpy(&v, take("wrx_eclock").post_regs().xmm[0], 8);
    *t = v;
    return true;
  }
  bool CurrentClip(AnimClip* c) override {
    take("wrx_anim_d2480");
    const ts::Dump* clip = dump_if(take("wrx_anim_inst"), 1, "clip");
    if (!clip) return false;
    c->hash = ts::at<uint32_t>(clip->data, 0);
    c->length = ts::at<float>(clip->data, 0x400);
    c->phase = ts::at<float>(clip->data, 0x3f4);
    return true;
  }
  bool RequestClip(uint32_t hash, AnimClipInfo* c) override {
    k.eq_u32(hash, uint32_t(take("wrx_anim_req").pre_regs().r8), "clip request hash", motion.frame);
    const ts::Call& inst = take("wrx_anim_inst");
    const ts::Dump* clip = dump_if(inst, 1, "clip");
    if (!clip) return false;
    c->length = ts::at<float>(clip->data, 0x400);
    const ts::Call& e = take("wrx_events");
    c->n_events = uint32_t(e.post_regs().rax);
    if (c->n_events > 4) __builtin_trap();
    std::memcpy(c->events, e.post_dump("ev").data(), 4 * c->n_events);
    static const uint32_t kRange[4] = {0x54638a5f, 0x3889fb34, 0x39f3330f, 0x4e54fa8f};
    for (int i = 0; i < 4; ++i) {
      const ts::Call& r = take("fn_3257000");
      k.eq_u32(kRange[i], uint32_t(r.pre_regs().r8), "clip range hash", motion.frame);
      c->range[i] = r.post_regs().xmm_f(0);
    }
    // 0x28cc150 plays the instance handle 0x28ce180 returned, which the lookup got as well.
    k.eq_u32(uint32_t(inst.pre_regs().rdx), uint32_t(take("wrx_play").pre_regs().rdx), "clip play handle",
             motion.frame);
    return true;
  }
  bool HasVolume() override {
    take("wrx_pos");
    return take("wrx_ovr_650").post_regs().rax;
  }
  uint32_t VolumeAnim() override { return uint32_t(take("wrx_volanim").post_regs().rax); }
  bool VolumeLimitsAngle() override { return uint8_t(take("wrx_ovr_600").post_regs().rax); }
  float VolumeAngle() override { return take("wrx_volang").post_regs().xmm_f(0); }
  uint8_t HeroA0() override { return pre_at<uint8_t>(motion, "hc_a0", 0); }
  uint8_t HeroA8() override { return pre_at<uint8_t>(motion, "hc_a0", 8); }
  float AnimTime() override { return take("wrx_anim_ltime").post_regs().xmm_f(0); }
  bool RequestFacing(Vec3* facing, const FacingRequest& r) override {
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
    return uint8_t(c.post_regs().rax);
  }
  float StateDt() override { return take("wrx_statedt").post_regs().xmm_f(0); }
  Vec3 RootMotion() override { return post_at<Vec3>(take("wrx_hc_538"), "rm"); }
  float TimeInPhase() override {
    const ts::Call& c = take("wrx_tip");
    for (auto& [h, d] : q) std::erase_if(d, [&](const ts::Call* x) { return inside(*x, c); });
    return c.post_regs().xmm_f(0);
  }
  const WallRunAngleConfig& angle(uint8_t sel) {
    const ts::Call& c = take("wr_cfg_d060");
    k.eq_u32(sel, uint8_t(c.pre_regs().rdx), "angle config selector", motion.frame);
    angles.emplace_back();
    std::memcpy(&angles.back(), c.post_dump("ret").data(), sizeof(WallRunAngleConfig));
    return angles.back();
  }
  const WallRunAngleConfig& AngleConfig(uint8_t sel) override { return angle(sel); }
  const WallRunAngleConfig& LaneAngleConfig(uint8_t sel) override {
    take_comp(0xb220220);
    return angle(sel);
  }
  Mat4 LaneCamera() override {
    take_comp(0xb21fd70);
    return post_at<Mat4>(take("wrx_lanecam"), "m");
  }
  LaneMarkup Markup() override {
    LaneMarkup m{};
    if (!take_comp(0xc20f1e0).post_regs().rax) return m;
    if (!take("wrx_markup").post_regs().rax) return m;
    m.markup = true;
    const ts::Dump* rec = dump_if(take("wrx_lane"), 1, "rec");
    m.record = rec;
    if (rec) m.angle = ts::at<float>(rec->data, 8);
    return m;
  }
  Vec3 ActorForward() override { return post_at<Vec3>(take("wrx_fwd"), "fwd"); }
  bool ActionHeld(uint32_t hash) override {
    if (!pre_at<uint64_t>(motion, "inobj")) return false;
    const ts::Call& e = take("wrx_inentry");
    k.eq_u32(hash, pre_at<uint32_t>(e, "key", 0x14), "input entry hash", motion.frame);
    if (!e.post_regs().rax) return false;
    return uint8_t(take("wrx_analog").post_regs().rax);
  }
  bool AssistActive() override { return uint8_t(take("wrx_assist_d30").post_regs().rax); }
  bool AssistHeld() override { return uint8_t(take("wrx_assist_df0").post_regs().rax); }
  Vec3 StickWorld(float* mag, float* angle) override {
    const ts::Call& c = take("wrx_stick");
    eq(mag, c.pre_dump("mag"), 4, "stick mag in");
    *mag = post_at<float>(c, "mag");
    eq64(angle ? 1 : 0, dump_if(c, 0, "ang") ? 1 : 0, "stick angle pointer");
    if (angle) {
      eq(angle, c.pre_dump("ang"), 4, "stick angle in");
      *angle = post_at<float>(c, "ang");
    }
    return post_at<Vec3>(c, "out");
  }
  float InputQuery() override { return take("wrx_inquery").post_regs().xmm_f(0); }
  float VolumeStickFloor() override { return take("wrx_ovr_9b0").post_regs().xmm_f(0); }
  Mat4 CameraMatrix() override { return post_at<Mat4>(take("wrx_camxf"), "m"); }
  CacheMarkup BackOffMarkup() override {
    CacheMarkup m{};
    if (!pre_at<uint64_t>(motion, "cmarkup")) return m;
    if (!take("wrx_markup").post_regs().rax) return m;
    m.found = true;
    m.back_off = post_at<uint8_t>(take("wrx_lane"), "rec", 0xe);
    return m;
  }
  void WallInfo(const Vec3& normal, const Vec3& vel_dir, const Vec3& dir) override {
    const ts::Call& c = take("wrx_wallinfo");
    eq(&normal, c.pre_dump("n"), 12, "wall info normal");
    eq(&vel_dir, c.pre_dump("v"), 12, "wall info vel_dir");
    eq(&dir, c.pre_dump("d"), 12, "wall info dir");
  }
  double GameDt() override { return pre_at<double>(motion, "g_dt"); }
  bool ReadSideRecord(SideRecord* r) override {
    take_comp(0xb1f4dc0);
    const ts::Dump* rec = dump_if(take("wrx_sidestep"), 1, "rec");
    if (!rec) return false;
    std::memcpy(r, rec->data.data() + 4, 12);
    return true;
  }
  Vec3 SideAxis() override {
    const ts::Dump* e = dump_if(take("wrx_sidestep2"), 1, "ent");
    if (!e) return {1.0f, 0.0f, 0.0f};
    return ts::at<Vec3>(e->data, 0);
  }
  bool VolumeUpSpeed(float* v) override {
    const ts::Call& c = take("wrx_ovr_0e0");
    *v = post_at<float>(c, "up");
    return uint8_t(c.post_regs().rax);
  }
  void MoverClearFlag() override { mover.flags154 &= ~1u; }
  void MoverFeet(const Vec3& v) override {
    for (const char* h : {"wrx_mover_190", "wrx_mover_2f0", "wrx_mover_030"}) eq(&v, take(h).pre_dump("v"), 12, h);
  }
  void CameraPush(const Vec3& v) override {
    std::memcpy(trk + 0xc, &v, 12);
    std::memset(trk + 0x18, 0, 2);
  }
  void CameraClearE64() override { trk_e60[4] = 0; }
  void param(uint32_t hash, const void* p, uint32_t size) {
    const ts::Call& ix = take("wrx_msgidx");
    k.eq_u32(hash, uint32_t(ix.pre_regs().rdx), "message key", motion.frame);
    const ts::Dump* b = dump_if(ix, 1, "idx");
    uint32_t idx = b ? b->data[0] : 0xffffffffu;
    const ts::Call& s = take("wrx_msgset");
    k.eq_u32(idx, uint32_t(s.pre_regs().rdx), "message index", motion.frame);
    k.eq_u32(size, uint32_t(s.pre_regs().r9), "message size", motion.frame);
    eq(p, s.pre_dump("val"), size, "message value");
  }
  void SendMotion(const WallRunMessage& m) override {
    param(0xcb86ef8f, &m.disp, 12);
    param(0x7786b7be, &m.f21c, 1);
    param(0x3b88625d, &m.normal, 12);
    param(0x8c21510c, &m.vel_dir, 12);
    param(0xbcb74ebf, &m.side_left, 4);
    param(0xfaf1bd0, &m.anim_hash, 4);
    param(0x557ddd2b, &m.f1f6, 1);
    param(0xc6d5613e, &m.f1f0, 4);
    if (m.turned) param(0xb37847ee, &m.facing, 12);
    take("wrx_send");
    const ts::Call& rv = take("wr_recv");
    std::erase_if(q["wrx_msgidx"], [&](const ts::Call* x) { return inside(*x, rv); });
    alignas(16) WallRunRemote r;
    std::memcpy(&r, rv.pre_dump("this").data(), sizeof r);
    Remote c{*this};
    Receive(r, m, c);
    k.eq_bytes(span_of(&r, sizeof r), rv.post_dump("this"), "receiver state", motion.frame);
  }

  // The receiver's engine calls.
  struct Remote final : WallRunRemoteCalls {
    ReplayWorld& w;
    explicit Remote(ReplayWorld& w) : w(w) {}
    // The write to the component's +0x48 follows the lookup, so only the lookup is checked.
    void SetF21c(uint8_t) override {
      const ts::Regs& r = w.take("wrx_c590").pre_regs();
      w.k.eq_u32(0xc21b590, uint32_t(r.rdx - w.img), "receiver component class", w.motion.frame);
      w.k.eq_u32(0, uint32_t(r.r8), "receiver component argument", w.motion.frame);
    }
    void Anim(WallRunRemote& r) override {
      const ts::Call& c = w.take("wr_ranim");
      w.k.eq_bytes(span_of(&r, sizeof r), c.pre_dump("this"), "receiver state before 0x1420730", w.motion.frame);
      std::memcpy(&r, c.post_dump("this").data(), sizeof r);
      for (auto& [h, d] : w.q) std::erase_if(d, [&](const ts::Call* x) { return inside(*x, c); });
    }
    bool HasVolume() override { return w.HasVolume(); }
    bool VolumeFacesWall() override { return uint8_t(w.take("wrx_volfaces").post_regs().rax); }
    void MoverMove(const Vec3& disp, const Vec3& facing) override {
      const ts::Call& c = w.take("wr_move");
      w.k.eq_bytes(span_of(&disp, 12), c.pre_dump("disp"), "move displacement", w.motion.frame);
      w.k.eq_bytes(span_of(&facing, 12), c.pre_dump("facing"), "move facing", w.motion.frame);
      w.k.eq_u32(1, uint8_t(c.pre_regs().r9), "move flag", w.motion.frame);
      std::memcpy(&w.mover, c.post_dump("mover").data(), sizeof w.mover);
    }
  };

  uint64_t cache_ptr(uint32_t off) { return pre_at<uint64_t>(motion, "cptrs", off - 0xf0); }
  bool CacheActionHeld(uint32_t hash) override {
    if (!pre_at<uint64_t>(motion, "inobja0")) return false;
    const ts::Call& e = take("wrx_inentry");
    k.eq_u32(hash, pre_at<uint32_t>(e, "key", 0x14), "input entry hash", motion.frame);
    if (!e.post_regs().rax) return false;
    return uint8_t(take("wrx_analog").post_regs().rax);
  }
  void AbilityLock() override {
    const ts::Regs& r = take("wrx_lock").pre_regs();
    k.eq_u32(1, uint32_t(r.rdx), "ability lock index", motion.frame);
    k.eq_u32(3, uint32_t(r.r8), "ability lock set", motion.frame);
    k.eq_u32(0, __builtin_bit_cast(uint32_t, r.xmm_f(3)), "ability lock time", motion.frame);
  }
  void CameraEnterFlags() override {
    uint32_t one = 1, two = 2;
    std::memcpy(cam, &one, 4);
    std::memcpy(cam + 4, &two, 4);
    cam[0x50] |= 0x80;
  }
  uint32_t ResolveHandle(uint64_t ref) override {
    const ts::Call& c = take("fn_34d2e50");
    eq(&ref, c.pre_dump("ref"), 8, "wall ref");
    return post_at<uint32_t>(c, "h");
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* s) override {
    const ts::Call& c = take("wrx_sidestep2");
    eq64(drv + 0x140, c.pre_regs().rcx, "wall handle pointer");
    if (!c.post_regs().rax) return false;
    // wrtlx_ent, chained behind wrx_sidestep2 on 0x28a8970, records the same call with the transform.
    auto e = std::upper_bound(g_wall_ents->begin(), g_wall_ents->end(), c.pre,
                              [](const ts::CallRecord* p, const ts::Call& x) { return p < x.pre; });
    if (e == g_wall_ents->end() || e->pre->tid != c.pre->tid || e->post_regs().rax != c.post_regs().rax)
      __builtin_trap();
    eq(&handle, e->pre_dump("h"), 4, "wall transform handle");
    const ts::Dump* xf = dump_if(*e, 1, "xf");
    if (!xf) return false;
    std::memcpy(m, xf->data.data(), 64);
    std::memcpy(s, xf->data.data() + 0x70, 12);
    return true;
  }
  void ProbeSetWall(const Vec3& p, const Vec3& n, const Vec3& d) override {
    if (!cache_ptr(0x290)) return;
    const ts::Call& c = take("wrx_probeset");
    eq(&p, c.pre_dump("p"), 12, "probe wall point");
    eq(&n, c.pre_dump("n"), 12, "probe wall normal");
    eq(&d, c.pre_dump("d"), 12, "probe wall disp");
  }
  void Cache2d8Enter() override {
    if (cache_ptr(0x2d8)) take("wrx_f1ec40");
  }
  bool ManagerVelocity(Vec3* v) override {
    if (!cache_ptr(0xf0)) return false;
    *v = post_at<Vec3>(take("wrx_mgrvel"), "v");
    return true;
  }
  uint8_t AssistSelector() override { return uint8_t(take("wrx_assist_9b0").post_regs().rax); }
  Vec3 MoverVelocity() override {
    const ts::Call& c = take("wrx_movervel");
    k.eq_u32(1, uint8_t(c.pre_regs().r8), "mover velocity flag", motion.frame);
    return post_at<Vec3>(c, "v");
  }
  float WallInfoF128() override { return cache_ptr(0x250) ? pre_at<float>(motion, "trk128") : 0.0f; }
  void ImpactSound() override {
    uint32_t h = post_at<uint32_t>(take("wrx_sndh"), "h");
    const ts::Regs& r = take("fn_2a3eea0").pre_regs();
    k.eq_u32(0x70e48e0e, uint32_t(r.rdx), "impact sound hash", motion.frame);
    k.eq_u32(h, uint32_t(r.r8), "impact sound handle", motion.frame);
  }
  void Cache2d8Mode() override {
    uint32_t two = 2;
    if (cache_ptr(0x2d8)) std::memcpy(c2d8, &two, 4);
  }
  Mat4 CameraEnter(const Vec3& v) override {
    if (!uint8_t(take("wrx_cam_e290").post_regs().rax)) eq(&v, take("wrx_cam_0790").pre_dump("v"), 12, "camera enter dir");
    return post_at<Mat4>(take("wrx_lanecam"), "m");
  }
  void CameraSetE64() override { cam_e64 = 1; }
  float EnterWallInfo(const Vec3& n, const Vec3& v) override {
    std::memcpy(trk104, &n, 12);
    std::memcpy(trk104 + 12, &v, 12);
    return pre_at<float>(motion, "trk3bc");
  }
  SpeedConfigs Configs(uint8_t sel0, uint8_t sel1) override {
    k.eq_u32(sel0, sel_seen[0], "config selector 0", motion.frame);
    k.eq_u32(sel1, sel_seen[1], "config selector 1", motion.frame);
    return configs;
  }
  float RefreshPeriod() override { return pre_at<float>(motion, "period"); }
  void SendRefresh(float since, uint8_t f21c) override {
    const ts::Call& h = take("wrx_refresh_hdr");
    eq64(drv, h.pre_regs().rcx, "refresh driver");
    const float hdr = h.pre_regs().xmm_f(2);
    k.eq_bytes(span_of(&hdr, 4), span_of("\xcd\xcc\x4c\x3d", 4), "refresh header 0.05", motion.frame);
    eq(&since, take("wrx_msgset_hdr").pre_dump("val"), 4, "refresh time since message");
    param(0x7786b7be, &f21c, 1);
    take("wrx_refresh_send");
  }
  uint32_t sel_seen[2] = {};
};

// Hooks only CheckTransitions 0x1422150 reaches.
const char* const kCtHooks[] = {
    "wrx_tm_swim",   "wrx_tm_wrjump", "wrx_tm_leap",    "wrx_tm_launch", "wrx_tm_vent",    "wrx_tm_jump",
    "wrx_tm_vault",  "wrx_tm_sling",  "wrx_tm_run",     "wrx_tm_idle",   "wrx_tm_7a0",     "wrx_tm_top",
    "wrx_tm_toledge", "wrx_tm_animwr", "wrx_tm_fall",   "wrx_tm_tunnel", "wrx_tm_yank",    "wrx_tm_wrmove",
    "wrx_lanejump",  "wrx_lanedodge", "wrx_ledgechk",   "wrx_jbutton",   "wrx_jconsume",   "wrx_idle_set",
    "wrx_idle_dir",  "wrx_1148a40",   "wrx_collect",    "wrx_movervel",  "wrx_assist_9b0", "SSM_RequestState",
    "hero_request_transition",
};

// WallRunExits answered from the calls the game made inside one CheckTransitions call. Each slot's result is the
// recorded one; its pointer arguments are checked as driver fields. The calls the game made inside a slot are
// dropped with it.
struct CtExits final : WallRunExits {
  ReplayWorld& w;
  ts::Checker& k;
  const ts::Call& ct;
  WallRunProbe& probe;
  uint64_t drv;

  CtExits(ReplayWorld& w, const ts::Call& ct, WallRunProbe& probe)
      : w(w), k(w.k), ct(ct), probe(probe), drv(ct.pre_regs().rcx) {}
  const ts::Call& slot(const char* hook) {
    const ts::Call& c = w.take(hook);
    for (auto& [h, d] : w.q) std::erase_if(d, [&](const ts::Call* x) { return inside(*x, c); });
    return c;
  }
  void field(uint64_t got, uint32_t off, const char* what) { w.eq64(got, drv + off, what); }
  [[noreturn]] void unseen(const char* what) {
    std::fprintf(stderr, "frame %llu: %s is not in the recordings\n", (unsigned long long)ct.frame, what);
    __builtin_trap();
  }
  bool result(const ts::Call& c) { return uint8_t(c.post_regs().rax); }

  bool TrySwim() override { return result(slot("wrx_tm_swim")); }
  bool TryWallRunJump(const Vec3&, const Vec3&, float speed) override {
    const ts::Call& c = slot("wrx_tm_wrjump");
    field(c.pre_regs().rdx, 0x35c, "wall run jump normal");
    field(c.pre_regs().r8, 0x24c, "wall run jump vel_dir");
    const float s = c.pre_regs().xmm_f(3);
    k.eq_bytes(span_of(&speed, 4), span_of(&s, 4), "wall run jump speed", ct.frame);
    return result(c);
  }
  bool TryWallRunLeap() override { return result(slot("wrx_tm_leap")); }
  bool TryPointLaunch() override { return result(slot("wrx_tm_launch")); }
  bool TryVent(const Vec3& dir) override {
    const ts::Call& c = slot("wrx_tm_vent");
    w.eq(&dir, c.pre_dump("v"), 12, "vent direction");
    return result(c);
  }
  bool TryJump(const Vec3&, const Vec3&, bool a, bool b) override {
    const ts::Call& c = slot("wrx_tm_jump");
    field(c.pre_regs().rdx, 0x24c, "jump vel_dir");
    field(c.pre_regs().r8, 0x35c, "jump normal");
    k.eq_u32(a, uint8_t(c.pre_regs().r9), "jump force", ct.frame);
    k.eq_u32(b, pre_at<uint8_t>(c, "stk"), "jump keep", ct.frame);
    return result(c);
  }
  bool TryAnimToVaultable(const Vec3&, const Vec3&, const uint32_t&, const Vec3&) override {
    const ts::Call& c = slot("wrx_tm_vault");
    field(c.pre_regs().rdx, 0x32c, "vault point");
    field(c.pre_regs().r8, 0x35c, "vault normal");
    field(c.pre_regs().r9, 0x140, "vault handle");
    field(pre_at<uint64_t>(c, "stk"), 0x24c, "vault vel_dir");
    return result(c);
  }
  bool TryCornerSling(const Vec3&, const Vec3& dir, Vec3&) override {
    const ts::Call& c = slot("wrx_tm_sling");
    field(c.pre_regs().rdx, 0x24c, "sling vel_dir");
    w.eq(&dir, c.pre_dump("v"), 12, "sling direction");
    field(c.pre_regs().r9, 0x3bc, "sling w3bc");
    return result(c);
  }
  bool TryRun() override { return result(slot("wrx_tm_run")); }
  bool TryIdle() override { return result(slot("wrx_tm_idle")); }
  bool Try7a0(const Vec3& v) override {
    const ts::Call& c = slot("wrx_tm_7a0");
    w.eq(&v, c.pre_dump("v"), 12, "7a0 vector");
    return result(c);
  }
  bool TryTopMount(const Vec3&, const Vec3&, float speed, bool low) override {
    const ts::Call& c = slot("wrx_tm_top");
    field(c.pre_regs().rdx, 0x35c, "top mount normal");
    field(c.pre_regs().r8, 0x24c, "top mount vel_dir");
    const float s = c.pre_regs().xmm_f(3);
    k.eq_bytes(span_of(&speed, 4), span_of(&s, 4), "top mount speed", ct.frame);
    k.eq_u32(low, pre_at<uint8_t>(c, "stk"), "top mount low", ct.frame);
    return result(c);
  }
  bool TryToLedge(const Vec3&, const Vec3&) override {
    const ts::Call& c = slot("wrx_tm_toledge");
    field(c.pre_regs().rdx, 0x35c, "to ledge normal");
    field(c.pre_regs().r8, 0x24c, "to ledge vel_dir");
    return result(c);
  }
  bool TryAnimToWallRun(const Vec3&, const Vec3&, uint32_t handle, float speed, float time) override {
    const ts::Call& c = slot("wrx_tm_animwr");
    field(c.pre_regs().rdx, 0x35c, "anim to wall run normal");
    field(c.pre_regs().r8, 0x24c, "anim to wall run vel_dir");
    k.eq_u32(handle, uint32_t(c.pre_regs().r9), "anim to wall run handle", ct.frame);
    w.eq(&speed, c.pre_dump("stk"), 4, "anim to wall run speed");
    w.eq(&time, c.pre_dump("stk").subspan(8), 4, "anim to wall run time");
    return result(c);
  }
  bool TryFallReact(const Vec3&, const Vec3&) override {
    const ts::Call& c = slot("wrx_tm_fall");
    field(c.pre_regs().rdx, 0x32c, "fall react point");
    field(c.pre_regs().r8, 0x35c, "fall react normal");
    return result(c);
  }
  bool TryTunnel() override { return result(slot("wrx_tm_tunnel")); }
  bool TryYankCollectible() override { return result(slot("wrx_tm_yank")); }
  bool TryWallRunMove(const Vec3&, const Vec3&, float run_dist) override {
    const ts::Call& c = slot("wrx_tm_wrmove");
    field(c.pre_regs().rdx, 0x35c, "wall run move normal");
    field(c.pre_regs().r8, 0x24c, "wall run move vel_dir");
    const float s = c.pre_regs().xmm_f(3);
    k.eq_bytes(span_of(&run_dist, 4), span_of(&s, 4), "wall run move distance", ct.frame);
    return result(c);
  }
  uint32_t Tm7c0() override { return pre_at<uint32_t>(ct, "tm7c0"); }
  uint32_t Tm7d0() override { return pre_at<uint32_t>(ct, "tm7c0", 0x10); }
  bool JumpButton() override { return result(slot("wrx_jbutton")); }
  void JumpButtonConsume() override {
    const ts::Regs& r = slot("wrx_jconsume").pre_regs();
    k.eq_u32(0x5f911068, uint32_t(r.rdx), "jump button consume hash", ct.frame);
    k.eq_u32(0, __builtin_bit_cast(uint32_t, r.xmm_f(2)), "jump button consume time", ct.frame);
  }
  void ProbeCollect() override {
    const ts::Call& c = slot("wrx_collect");
    std::memcpy(reinterpret_cast<uint8_t*>(&probe) + 0x11b0, c.post_dump("w").data(), 0x94);
  }
  void MoverVelocityWithPlatform() override {
    const ts::Call& c = slot("wrx_movervel");
    k.eq_u32(0, uint8_t(c.pre_regs().r8), "mover velocity flag", ct.frame);
  }
  float MoverF6e0() override { return pre_at<float>(ct, "m6e0"); }
  bool LaneJump() override { return result(slot("wrx_lanejump")); }
  bool LaneJumpDodge() override { return result(slot("wrx_lanedodge")); }
  bool LedgeCheck() override { return result(slot("wrx_ledgechk")); }
  bool RequestCornerHook(const WallRunCornerHookRequest& q) override {
    const ts::Call& c = slot("hero_request_transition");
    w.eq64(w.img + 0xb25d9a0, c.pre_regs().rdx, "corner hook request class");
    std::span<const uint8_t> d = c.pre_dump("data");
    w.eq(&q.point, d.subspan(0x24), 12, "corner hook point");
    w.eq(&q.dir, d.subspan(0x30), 12, "corner hook dir");
    w.eq(&q.vel_dir, d.subspan(0x3c), 12, "corner hook vel_dir");
    w.eq(&q.cam_dir, d.subspan(0x48), 12, "corner hook camera dir");
    w.eq(&q.f54, d.subspan(0x54), 4, "corner hook f54");
    return result(c);
  }
  bool RequestIdle(uint32_t handle, const Vec3& point, const Vec3& normal, const Vec3& vel_dir) override {
    const ts::Call& s = slot("wrx_idle_set");
    w.eq(&point, s.pre_dump("p"), 12, "idle request point");
    w.eq(&normal, s.pre_dump("n"), 12, "idle request normal");
    k.eq_u32(handle, uint32_t(s.pre_regs().r9), "idle request handle", ct.frame);
    w.eq(&vel_dir, slot("wrx_idle_dir").pre_dump("v"), 12, "idle request vel_dir");
    const ts::Call& c = slot("hero_request_transition");
    w.eq64(w.img + 0xb25df00, c.pre_regs().rdx, "idle request class");
    return result(c);
  }
  // 0x1148a40 runs only when the targeting component has its portal byte set.
  bool PortalTarget(Vec3*, Vec3*) override {
    w.take_comp(0xb223dd0);
    if (!w.q["wrx_1148a40"].empty()) unseen("PortalTarget");
    return false;
  }
  bool RequestPortal(const Vec3&, const Vec3&) override { unseen("RequestPortal"); }
};

// Hooks TransitionWallRun 0x1127070 reaches.
const char* const kEntryHooks[] = {
    "tw_cfg_e0",   "tw_cfg_f0",   "tw_cfg_200",  "tw_f31010",   "tw_attach",     "tw_hvel",
    "tw_hdir",     "tw_xf",       "tw_rec",      "wrx_markup",  "wr_lane",       "tw_validate",
    "wrx_ovr_650", "wrx_ovr_600", "wrx_idle_set", "tw_crawl_up", "tw_move_up",   "tw_consume",
    "SSM_RequestState",
};

// WallRunEntryCalls answered from the calls the game made inside one TransitionWallRun call.
struct EntryReplay final : WallRunEntryCalls {
  ts::Checker& k;
  const ts::Call& tw;
  uint64_t img, tm;
  std::map<std::string, std::deque<const ts::Call*>> q;
  WallRunEngageConfig cfg[3];
  alignas(16) Mat4 xf{};
  bool stamped = false;

  EntryReplay(ts::Checker& k, const ts::Call& tw, uint64_t img) : k(k), tw(tw), img(img), tm(tw.pre_regs().rcx) {}
  const ts::Call& take(const char* hook) {
    std::deque<const ts::Call*>& d = q[hook];
    if (d.empty()) {
      std::fprintf(stderr, "frame %llu: the port calls %s more often than the game\n", (unsigned long long)tw.frame,
                   hook);
      __builtin_trap();
    }
    const ts::Call* c = d.front();
    d.pop_front();
    return *c;
  }
  void eq(const void* got, std::span<const uint8_t> want, size_t n, const char* what) {
    k.eq_bytes(span_of(got, n), want.first(n), what, tw.frame);
  }
  void eq64(uint64_t got, uint64_t want, const char* what) {
    k.eq_bytes(span_of(&got, 8), span_of(&want, 8), what, tw.frame);
  }

  const WallRunEngageConfig& Config(int which) override {
    static const char* const kCfg[3] = {"tw_cfg_e0", "tw_cfg_f0", "tw_cfg_200"};
    std::memcpy(&cfg[which], take(kCfg[which]).post_dump("cfg").data(), sizeof cfg[which]);
    return cfg[which];
  }
  bool ActorF31010() override { return uint8_t(take("tw_f31010").post_regs().rax); }
  bool AttachTest(const Vec3& dir, const Vec3& vel, bool b17, Vec3* p, Vec3* n, uint32_t* h) override {
    const ts::Call& c = take("tw_attach");
    eq(&dir, c.pre_dump("dir"), 12, "entry attach dir");
    eq(&vel, c.pre_dump("vel"), 12, "entry attach vel");
    const float range = 3.0f;
    eq(&range, c.pre_dump("stk").subspan(0x38), 4, "entry attach range");
    const uint8_t b = b17;
    eq(&b, c.pre_dump("stk").subspan(0x40), 1, "entry attach b17");
    if (!uint8_t(c.post_regs().rax)) return false;
    *p = post_at<Vec3>(c, "p"), *n = post_at<Vec3>(c, "n"), *h = post_at<uint32_t>(c, "h");
    return true;
  }
  Vec3 MoverVelocity() override {
    if (q["tw_hvel"].empty()) __builtin_trap();
    return pre_at<Vec3>(*q["tw_hvel"].front(), "v");
  }
  void HunterDir2(Vec3* v) override {
    const auto& c = take("tw_hvel");
    eq(v, c.pre_dump("v"), 12, "entry hunter dir2 in");
    std::memcpy(v, c.post_dump("v").data(), 12);
  }
  void HunterDir(Vec3* d) override {
    const auto& c = take("tw_hdir");
    eq(d, c.pre_dump("d"), 12, "entry hunter dir in");
    std::memcpy(d, c.post_dump("d").data(), 12);
  }
  const Mat4& ActorTransform() override {
    std::memcpy(&xf, take("tw_xf").post_dump("m").data(), 0x30);
    return xf;
  }
  float MoverF6e0() override { return pre_at<float>(tw, "m6e0"); }
  bool Record(int i, Vec3* p) override {
    const ts::Call& c = take("tw_rec");
    k.eq_u32(uint32_t(i), uint32_t(c.pre_regs().rdx), "entry record index", tw.frame);
    *p = post_at<Vec3>(c, "rec");
    return post_at<uint8_t>(c, "rec", 0x92) != 0;
  }
  bool LaneMarkup() override {
    if (!pre_at<uint64_t>(tw, "cmarkup")) return false;
    const ts::Call& c = take("wrx_markup");
    eq64(img + 0xb262da0, c.pre_regs().rdx, "entry markup class");
    return c.post_regs().rax;
  }
  Vec3 Lane(const Vec3& n, float angle, uint8_t) override {
    const ts::Call& c = take("wr_lane");
    for (auto& [h, d] : q) std::erase_if(d, [&](const ts::Call* x) { return inside(*x, c); });
    eq(&n, c.pre_dump("in"), 12, "entry lane normal");
    const float a = c.pre_regs().xmm_f(3);
    k.eq_bytes(span_of(&angle, 4), span_of(&a, 4), "entry lane angle", tw.frame);
    return post_at<Vec3>(c, "out");
  }
  bool ValidateForSwing(const Vec3& p, const Vec3& n, const Vec3& v) override {
    const ts::Call& c = take("tw_validate");
    eq(&p, c.pre_dump("p"), 12, "entry validate point");
    eq(&n, c.pre_dump("n"), 12, "entry validate normal");
    eq(&v, c.pre_dump("v"), 12, "entry validate velocity");
    return uint8_t(c.post_regs().rax);
  }
  void StampA40() override { stamped = true; }
  bool VolumeAllows() override {
    const ts::Call& c = take("wrx_ovr_650");
    eq64(tm + 0x710, c.pre_regs().rcx, "entry volume position");
    if (!c.post_regs().rax) return false;
    return uint8_t(take("wrx_ovr_600").post_regs().rax);
  }
  void request_common(const Vec3& p, const Vec3& n, uint32_t h, const Vec3& up, const char* up_hook) {
    const ts::Call& s = take("wrx_idle_set");
    eq(&p, s.pre_dump("p"), 12, "entry request point");
    eq(&n, s.pre_dump("n"), 12, "entry request normal");
    k.eq_u32(h, uint32_t(s.pre_regs().r9), "entry request handle", tw.frame);
    eq(&up, take(up_hook).pre_dump("u"), 12, "entry request up");
  }
  bool RequestCrawlToWallRun(const Vec3& p, const Vec3& n, uint32_t h, const Vec3& up) override {
    request_common(p, n, h, up, "tw_crawl_up");
    const ts::Call& r = take("SSM_RequestState");
    eq64(img + 0xb25cda0, r.pre_regs().rdx, "entry crawl request class");
    return uint8_t(r.post_regs().rax);
  }
  bool RequestWallRun(const WallRunEntryRequest& q) override {
    request_common(q.point, q.normal, q.handle, q.up, "tw_move_up");
    const ts::Call& r = take("SSM_RequestState");
    eq64(img + 0xb25edc0, r.pre_regs().rdx, "entry wall run request class");
    std::span<const uint8_t> d = r.pre_dump("data");
    eq(&q.anim, d.subspan(0x5c), 4, "entry request anim");
    eq(&q.min_speed, d.subspan(0x64), 4, "entry request min speed");
    const uint8_t b[] = {q.no_b4, q.b5, d[0x6a], q.b11, q.crawl, q.swing};
    eq(b, d.subspan(0x68), 6, "entry request flags 0x68");
    eq(&q.wingsuit, d.subspan(0x70), 1, "entry request wingsuit");
    return uint8_t(r.post_regs().rax);
  }
  uint8_t RequesterE38() override { return pre_at<uint8_t>(tw, "e38"); }
  void ConsumeJump() override {
    const ts::Regs& r = take("tw_consume").pre_regs();
    k.eq_u32(0xd69724b0, uint32_t(r.rdx), "entry consume button", tw.frame);
    k.eq_u32(0, uint32_t(r.r9), "entry consume r9", tw.frame);
    const float t = r.xmm_f(2), zero = 0.0f;
    k.eq_bytes(span_of(&t, 4), span_of(&zero, 4), "entry consume time", tw.frame);
  }
};

// Hooks TransitionJump 0x1111680 reaches.
const char* const kJumpHooks[] = {
    "wj_pressed", "wj_cfg", "wj_movervel", "wj_grav", "wj_tis", "wj_plat", "SSM_RequestState", "wj_consume",
};

// WallJumpCalls answered from the calls the game made inside one TransitionJump call.
struct JumpReplay final : WallJumpCalls {
  ts::Checker& k;
  const ts::Call& tj;
  uint64_t img;
  std::map<std::string, std::deque<const ts::Call*>> q;
  WallJumpConfig cfg;
  bool cleared = false;

  JumpReplay(ts::Checker& k, const ts::Call& tj, uint64_t img) : k(k), tj(tj), img(img) {}
  const ts::Call& take(const char* hook) {
    std::deque<const ts::Call*>& d = q[hook];
    if (d.empty()) {
      std::fprintf(stderr, "frame %llu: the port calls %s more often than the game\n", (unsigned long long)tj.frame,
                   hook);
      __builtin_trap();
    }
    const ts::Call* c = d.front();
    d.pop_front();
    return *c;
  }

  bool Pressed() override {
    const ts::Call& c = take("wj_pressed");
    k.eq_u32(0xd69724b0, uint32_t(c.pre_regs().rdx), "jump pressed button", tj.frame);
    return uint8_t(c.post_regs().rax);
  }
  const WallJumpConfig& Config() override {
    std::memcpy(&cfg, take("wj_cfg").post_dump("cfg").data(), sizeof cfg);
    return cfg;
  }
  Vec3 MoverVelocity() override {
    const ts::Call& c = take("wj_movervel");
    k.eq_u32(1, uint8_t(c.pre_regs().r8), "jump mover velocity flag", tj.frame);
    return post_at<Vec3>(c, "v");
  }
  float HeroGravity() override { return take("wj_grav").post_regs().xmm_f(0); }
  float TimeInState() override { return take("wj_tis").post_regs().xmm_f(0); }
  // A platform with velocity 0 gives the same outputs as none; the test set has no moving wall run platforms.
  bool PlatformVelocity(Vec3*) override {
    const ts::Call& c = take("wj_plat");
    const bool moved = std::memcmp(c.pre_dump("hs").data(), c.post_dump("hs").data(), 4) ||
                       std::memcmp(c.post_dump("carry").data(), "\0\0\0\0\0\0\0\0\0\0\0\0", 12);
    if (moved) {
      std::fprintf(stderr, "frame %llu: jump off a moving platform\n", (unsigned long long)tj.frame);
      __builtin_trap();
    }
    return false;
  }
  bool RequestJump(const state::FallData& d) override {
    const ts::Call& r = take("SSM_RequestState");
    const uint64_t cls = img + 0xb245e90;
    k.eq_bytes(span_of(&cls, 8), span_of(&r.pre_regs().rdx, 8), "jump request class", tj.frame);
    alignas(16) uint8_t want[0x9c];
    std::memcpy(want, r.pre_dump("data").data(), sizeof want);
    std::memset(want + 0x1d, 0, 4);
    want[0x23] = 0, want[0x93] = 0, want[0x9a] &= 3, want[0x9b] = 0;
    k.eq_bytes(span_of(&d, sizeof want), span_of(want, sizeof want), "jump request data", tj.frame);
    return uint8_t(r.post_regs().rax);
  }
  bool InputHeld() override { return post_at<uint8_t>(tj, "e38"); }
  void Consume() override {
    const ts::Regs& r = take("wj_consume").pre_regs();
    k.eq_u32(0xd69724b0, uint32_t(r.rdx), "jump consume button", tj.frame);
  }
  void ClearB48() override { cleared = true; }
};

// Calls of `hook` inside `outer`, from a cursor into the hook's call list (both lists are in call order).
std::deque<const ts::Call*> within(const std::vector<ts::Call>& calls, size_t& cur, const ts::Call& outer) {
  while (cur < calls.size() && calls[cur].pre < outer.pre) cur++;
  std::deque<const ts::Call*> out;
  for (size_t i = cur; i < calls.size() && calls[i].pre < outer.post; ++i)
    if (inside(calls[i], outer)) out.push_back(&calls[i]);
  return out;
}

uint64_t session(ts::Checker& k, const std::string& dir) {
  ts::Recording rec = ts::Recording::load(dir);
  if (!rec.hook_by_name("wrx_msgset")) {
    std::printf("%s: no wall run replay hooks\n", dir.c_str());
    return 0;
  }
  std::map<std::string, std::vector<ts::Call>> calls;
  for (const char* h : kHooks)
    if (std::string(h) != "wrx_comp") calls[h] = rec.calls(h);
  {
    // Both component lookups (0x29bea20 or 0x29bd860, by actor+0x88) in one call order.
    std::vector<ts::Call> a = rec.calls("wrx_comp_a20"), b = rec.calls("wrx_comp_860");
    std::vector<ts::Call>& c = calls["wrx_comp"];
    std::merge(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(c),
               [](const ts::Call& x, const ts::Call& y) { return x.pre < y.pre; });
  }
  for (const char* h : {"wr_cfg_c6f0", "wr_cfg_ce90", "wr_cfg_dd60", "wr_speed", "wrtlx_ent"}) calls[h] = rec.calls(h);
  g_wall_ents = &calls["wrtlx_ent"];
  std::map<std::string, size_t> cur;
  uint64_t before = k.checked;
  size_t frames = 0;
  for (const ts::Call& m : rec.calls("wr_motion")) {
    const ts::Dump* probe_d = dump_if(m, 0, "wprobe");
    if (!probe_d) __builtin_trap();
    ReplayWorld w(k, m, rec.image_base);
    std::memcpy(&w.mover, m.pre_dump("mover").data(), sizeof w.mover);
    std::memcpy(w.trk, m.pre_dump("trk").data(), sizeof w.trk);
    std::memcpy(w.trk_e60, m.pre_dump("trk_e60").data(), sizeof w.trk_e60);
    for (const char* h : kHooks) w.q[h] = within(calls[h], cur[h], m);
    // Speed's configs: the first getter call of each kind inside the Speed call; its angle config is not a
    // world query.
    std::deque<const ts::Call*> sp = within(calls["wr_speed"], cur["wr_speed"], m);
    if (sp.size() != 1) __builtin_trap();
    const ts::Call& speed = *sp.front();
    const uint8_t* blk[4];
    const char* cfg[4] = {"wr_cfg_c6f0", "wr_cfg_ce90", "wr_cfg_dd60", "wr_cfg_d060"};
    for (int i = 0; i < 4; ++i) {
      std::deque<const ts::Call*> in = within(calls[cfg[i]], cur[cfg[i]], speed);
      if (in.empty()) __builtin_trap();
      blk[i] = in.front()->post_dump("ret").data();
    }
    std::erase_if(w.q["wr_cfg_d060"], [&](const ts::Call* c) { return inside(*c, speed); });
    WallRunSpeedPair a, b;
    WallRunConfig run;
    WallRunAngleConfig ang;
    std::memcpy(&a, blk[0], sizeof a);
    std::memcpy(&b, blk[1], sizeof b);
    std::memcpy(&run, blk[2], sizeof run);
    std::memcpy(&ang, blk[3], sizeof ang);
    alignas(16) static WallRunProbe probe;
    std::memcpy(&probe, probe_d->data.data(), sizeof probe);
    alignas(16) WallRunMove d;
    w.port = &d;
    std::memcpy(&d, m.pre_dump("this").data(), sizeof d);
    const WallRunMover mover = w.mover;
    Motion(d, probe, mover, {&a, &b, &run, &ang}, m.pre_regs().xmm_f(1), w);
    k.eq_bytes(span_of(&d, sizeof d), m.post_dump("this"), "motion driver", m.frame);
    k.eq_bytes(span_of(&w.mover, sizeof w.mover), m.post_dump("mover"), "motion mover", m.frame);
    k.eq_bytes(span_of(w.trk, sizeof w.trk), m.post_dump("trk"), "motion camera", m.frame);
    k.eq_bytes(span_of(w.trk_e60, sizeof w.trk_e60), m.post_dump("trk_e60"), "motion camera e60", m.frame);
    for (auto& [h, left] : w.q) {
      uint64_t n = left.size();
      k.eq_bytes(span_of(&n, 8), span_of("\0\0\0\0\0\0\0\0", 8), ("calls the port did not make: " + h).c_str(),
                 m.frame);
    }
    frames++;
  }

  std::map<std::string, size_t> ecur;
  size_t enters = 0;
  const bool enter_hooks = rec.hook_by_name("wrx_movervel");
  if (enter_hooks)
    for (const char* h : kEnterHooks) calls[h] = rec.calls(h);
  else
    std::printf("%s: no OnEnter replay hooks\n", dir.c_str());
  for (const ts::Call& e : enter_hooks ? rec.calls("wr_onenter") : std::vector<ts::Call>{}) {
    ReplayWorld w(k, e, rec.image_base);
    for (const char* h : kHooks) w.q[h] = within(calls[h], ecur[h], e);
    for (const char* h : kEnterHooks) w.q[h] = within(calls[h], ecur[h], e);
    std::memcpy(w.cam, e.pre_dump("cam").data(), sizeof w.cam);
    w.cam_e64 = e.pre_dump("cam_e64")[0];
    const ts::Dump* c2d8 = dump_if(e, 0, "c2d8");
    if (c2d8) std::memcpy(w.c2d8, c2d8->data.data(), 4);
    const uint8_t* blk[3];
    const char* cfg[3] = {"wr_cfg_c6f0", "wr_cfg_ce90", "wr_cfg_dd60"};
    for (int i = 0; i < 3; ++i) {
      std::deque<const ts::Call*> in = within(calls[cfg[i]], ecur[cfg[i]], e);
      if (in.empty()) __builtin_trap();
      blk[i] = in.front()->post_dump("ret").data();
      if (i == 0) w.sel_seen[0] = uint8_t(in.front()->pre_regs().rdx), w.sel_seen[1] = uint8_t(in.front()->pre_regs().r8);
    }
    WallRunSpeedPair a, b;
    WallRunConfig run;
    std::memcpy(&a, blk[0], sizeof a);
    std::memcpy(&b, blk[1], sizeof b);
    std::memcpy(&run, blk[2], sizeof run);
    w.configs = {&a, &b, &run, nullptr};
    alignas(16) WallRunMove d;
    w.port = &d;
    std::memcpy(&d, e.pre_dump("this").data(), sizeof d);
    WallRunEnterRequest req;
    std::memcpy(&req, e.pre_dump("req").data(), sizeof req);
    OnEnter(d, req, w);
    k.eq_bytes(span_of(&d, sizeof d), e.post_dump("this"), "onenter driver", e.frame);
    k.eq_bytes(span_of(w.cam, sizeof w.cam), e.post_dump("cam"), "onenter camera", e.frame);
    k.eq_bytes(span_of(&w.cam_e64, 1), e.post_dump("cam_e64"), "onenter camera e64", e.frame);
    k.eq_bytes(span_of(w.trk104, sizeof w.trk104), e.post_dump("trk104"), "onenter tracker", e.frame);
    if (c2d8) k.eq_bytes(span_of(w.c2d8, 4), e.post_dump("c2d8"), "onenter cache+0x2d8", e.frame);
    for (auto& [h, left] : w.q) {
      uint64_t n = left.size();
      k.eq_bytes(span_of(&n, 8), span_of("\0\0\0\0\0\0\0\0", 8), ("calls the port did not make: " + h).c_str(),
                 e.frame);
    }
    enters++;
  }
  std::map<std::string, size_t> bcur;
  size_t batches = 0;
  const bool batch_hooks = rec.hook_by_name("wr_batch");
  if (batch_hooks)
    for (const char* h : kBatchHooks) calls[h] = rec.calls(h);
  else
    std::printf("%s: no batch replay hooks\n", dir.c_str());
  for (const ts::Call& b : batch_hooks ? rec.calls("wr_batch") : std::vector<ts::Call>{}) {
    const uint32_t count = uint32_t(b.pre_regs().rdx);
    if (!count) continue;
    if (count != 1) __builtin_trap();
    ReplayWorld w(k, b, rec.image_base);
    w.drv = pre_at<uint64_t>(b, "drvp");
    for (const char* h : kHooks) w.q[h] = within(calls[h], bcur[h], b);
    for (const char* h : kBatchHooks) w.q[h] = within(calls[h], bcur[h], b);
    alignas(16) WallRunMove d;
    w.port = &d;
    std::memcpy(&d, b.pre_dump("this").data(), sizeof d);
    Batch(d, w);
    k.eq_bytes(span_of(&d, sizeof d), b.post_dump("this"), "batch driver", b.frame);
    for (auto& [h, left] : w.q) {
      uint64_t n = left.size();
      k.eq_bytes(span_of(&n, 8), span_of("\0\0\0\0\0\0\0\0", 8), ("calls the port did not make: " + h).c_str(),
                 b.frame);
    }
    batches++;
  }
  std::map<std::string, size_t> ccur;
  size_t cts = 0, ct_exits = 0;
  for (const char* h : kCtHooks) calls[h] = rec.calls(h);
  for (const ts::Call& c : rec.calls("wr_ct")) {
    ReplayWorld w(k, c, rec.image_base);
    for (const char* h : kHooks) w.q[h] = within(calls[h], ccur[h], c);
    for (const char* h : kCtHooks) w.q[h] = within(calls[h], ccur[h], c);
    alignas(16) static WallRunProbe probe;
    std::memset(&probe, 0, sizeof probe);
    std::memcpy(reinterpret_cast<uint8_t*>(&probe) + 0x11b0, c.pre_dump("wprobe").data(), 0x94);
    alignas(16) WallRunMove d;
    w.port = &d;
    std::memcpy(&d, c.pre_dump("this").data(), sizeof d);
    CtExits x(w, c, probe);
    const bool got = CheckTransitions(d, probe, x, w);
    k.eq_u32(got, uint8_t(c.post_regs().rax), "check transitions result", c.frame);
    k.eq_bytes(span_of(&d, sizeof d), c.post_dump("this"), "check transitions driver", c.frame);
    for (auto& [h, left] : w.q) {
      uint64_t n = left.size();
      k.eq_bytes(span_of(&n, 8), span_of("\0\0\0\0\0\0\0\0", 8), ("calls the port did not make: " + h).c_str(),
                 c.frame);
    }
    cts++, ct_exits += got;
  }
  std::map<std::string, size_t> tcur;
  size_t entries = 0, entered = 0;
  const bool entry_hooks = rec.hook_by_name("tw_attach");
  if (entry_hooks)
    for (const char* h : kEntryHooks) calls[h] = rec.calls(h);
  else
    std::printf("%s: no TransitionWallRun replay hooks\n", dir.c_str());
  for (const ts::Call& t : entry_hooks ? rec.calls("TM_TransitionWallRun") : std::vector<ts::Call>{}) {
    EntryReplay x(k, t, rec.image_base);
    for (const char* h : kEntryHooks) x.q[h] = within(calls[h], tcur[h], t);
    std::span<const uint8_t> f = t.pre_dump("tmf"), g = t.pre_dump("g181c");
    auto at = [&](size_t off, void* out, size_t n) { std::memcpy(out, f.data() + off, n); };
    WallRunEntryInput in;
    at(0xc0, &in.f7c0, 4), at(0xd4, &in.f7d4, 4), at(0x84, &in.dir, 12), at(0xa8, &in.vel, 12);
    at(0x00, &in.wall_dir, 12), at(0x10, &in.pos, 12), at(0x40, &in.cam_x, 4), at(0x48, &in.cam_z, 4);
    at(0xe0, &in.lane_angle, 4), at(0xff, &in.f7ff, 1), at(0x102, &in.f802, 1), at(0x404, &in.up_override, 12);
    at(0x410, &in.min_speed, 4);
    std::memcpy(&in.g181c, g.data(), 4), std::memcpy(&in.g1820, g.data() + 4, 4);
    const ts::Regs& r = t.pre_regs();
    const ts::Dump* ovr_d = r.r8 ? dump_if(t, 0, "ovr") : nullptr;
    if (r.r8 && !ovr_d) __builtin_trap();
    Vec3 ovr;
    if (ovr_d) std::memcpy(&ovr, ovr_d->data.data(), 12);
    const bool got = TransitionWallRun(in, uint32_t(r.rdx), ovr_d ? &ovr : nullptr, uint32_t(r.r9),
                                       pre_at<float>(t, "stk", 0x28), x);
    k.eq_u32(got, uint8_t(t.post_regs().rax), "entry result", t.frame);
    uint32_t a40;
    std::memcpy(&a40, x.stamped ? t.pre_dump("g708").data() : f.data() + 0x340, 4);
    x.eq(&a40, t.post_dump("a40"), 4, "entry 0xa40 stamp");
    for (auto& [h, left] : x.q) {
      uint64_t n = left.size();
      k.eq_bytes(span_of(&n, 8), span_of("\0\0\0\0\0\0\0\0", 8), ("calls the port did not make: " + h).c_str(),
                 t.frame);
    }
    entries++, entered += got;
  }
  std::map<std::string, size_t> jcur;
  size_t jumps = 0, jumped = 0;
  const bool jump_hooks = rec.hook_by_name("TM_WallJump");
  if (jump_hooks)
    for (const char* h : kJumpHooks) calls[h] = rec.calls(h);
  else
    std::printf("%s: no TransitionJump replay hooks\n", dir.c_str());
  for (const ts::Call& t : jump_hooks ? rec.calls("TM_WallJump") : std::vector<ts::Call>{}) {
    JumpReplay x(k, t, rec.image_base);
    for (const char* h : kJumpHooks) x.q[h] = within(calls[h], jcur[h], t);
    std::span<const uint8_t> f = t.pre_dump("tmf");
    auto at = [&](size_t off, void* out, size_t n) { std::memcpy(out, f.data() + off, n); };
    WallJumpTm tm;
    at(0x00, &tm.f700, 12), at(0x40, &tm.cam, 12), at(0x60, &tm.stick, 12), at(0x9c, &tm.stick79c, 12);
    at(0xc0, &tm.f7c0, 4), at(0xd0, &tm.f7d0, 4), at(0xd4, &tm.f7d4, 4), at(0xff, &tm.f7ff, 1);
    const ts::Regs& r = t.pre_regs();
    const bool got = TransitionJump(tm, pre_at<Vec3>(t, "vd"), pre_at<Vec3>(t, "nrm"), uint8_t(r.r9),
                                    pre_at<uint8_t>(t, "stk", 0x28), pre_at<uint32_t>(t, "tid"), x);
    k.eq_u32(got, uint8_t(t.post_regs().rax), "jump result", t.frame);
    if (x.cleared) k.eq_bytes(span_of("\0\0\0\0\0\0\0\0", 8), t.post_dump("b48"), "jump tm+0xb48", t.frame);
    for (auto& [h, left] : x.q) {
      uint64_t n = left.size();
      k.eq_bytes(span_of(&n, 8), span_of("\0\0\0\0\0\0\0\0", 8), ("calls the port did not make: " + h).c_str(),
                 t.frame);
    }
    jumps++, jumped += got;
  }
  std::printf("%s: %zu Motion frames, %zu OnEnter calls, %zu batches, %zu CheckTransitions calls (%zu exit), "
              "%zu TransitionWallRun calls (%zu enter), %zu TransitionJump calls (%zu jump), %llu checks\n",
              dir.c_str(), frames, enters, batches, cts, ct_exits, entries, entered, jumps, jumped,
              (unsigned long long)(k.checked - before));
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallrun_replay"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0;
  for (const std::string& d : dirs) n += session(k, d);
  if (!n) {
    std::printf("no wall run replay recordings\n");
    return 1;
  }
  return k.report();
}
