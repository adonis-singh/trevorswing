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
    "wrx_msgidx",    "wrx_msgset",    "wrx_send",      "wrx_camxf",      "wrx_ovr_650",   "wrx_ovr_600",
    "wrx_ovr_9b0",   "wrx_volang",    "wrx_ovr_0e0",   "wrx_markup",     "wrx_lane",      "wrx_sidestep",
    "wrx_sidestep2", "wrx_comp",      "wrx_contacts",  "wrx_assist_980", "wrx_assist_d30", "wrx_assist_df0",
    "wrx_anim_ltime", "wrx_hc_538",   "wrx_mover_190", "wrx_mover_2f0",  "wrx_mover_030", "wrx_anim_d2480",
    "wrx_anim_inst", "wrx_facereq",   "wr_cfg_d060",
};

struct ReplayWorld final : WallRunWorld {
  ts::Checker& k;
  const ts::Call& motion;
  uint64_t img;
  std::map<std::string, std::deque<const ts::Call*>> q;
  std::deque<WallRunAngleConfig> angles;
  WallRunSteeringAssistant assistant{};
  alignas(16) Mat4 xform{};
  bool has_xform;
  WallRunMover mover{};
  uint8_t trk[0x20], trk_e60[8];

  ReplayWorld(ts::Checker& k, const ts::Call& motion, uint64_t img) : k(k), motion(motion), img(img) {
    const ts::Dump* x = dump_if(motion, 0, "xform");
    has_xform = x;
    if (x) std::memcpy(&xform, x->data.data(), sizeof xform);
    std::memcpy(&mover, motion.pre_dump("mover").data(), sizeof mover);
    std::memcpy(trk, motion.pre_dump("trk").data(), sizeof trk);
    std::memcpy(trk_e60, motion.pre_dump("trk_e60").data(), sizeof trk_e60);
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
  bool EntityClock(uint32_t handle, double* t) override {
    const ts::Call& c = take("wrx_sidestep2");
    k.eq_u32(handle, uint32_t(c.pre_regs().rcx), "entity clock handle", motion.frame);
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
    const ts::Dump* clip = dump_if(take("wrx_anim_inst"), 1, "clip");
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
    k.eq_u32(hash, uint32_t(take("wrx_play").pre_regs().rdx), "clip play hash", motion.frame);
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
  float TimeInPhase() override { return take("wrx_tip").post_regs().xmm_f(0); }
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
    eq(angle, c.pre_dump("ang"), 4, "stick angle in");
    *mag = post_at<float>(c, "mag");
    *angle = post_at<float>(c, "ang");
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
  }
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
  for (const char* h : {"wr_cfg_c6f0", "wr_cfg_ce90", "wr_cfg_dd60", "wr_speed"}) calls[h] = rec.calls(h);
  std::map<std::string, size_t> cur;
  uint64_t before = k.checked;
  size_t frames = 0;
  for (const ts::Call& m : rec.calls("wr_motion")) {
    const ts::Dump* probe_d = dump_if(m, 0, "wprobe");
    if (!probe_d) __builtin_trap();
    ReplayWorld w(k, m, rec.image_base);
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
  std::printf("%s: %zu Motion frames, %llu checks\n", dir.c_str(), frames,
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
