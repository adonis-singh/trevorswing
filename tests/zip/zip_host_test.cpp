// GTA host web zip (gta/plugin/src/msm2host/zip.{h,cpp}), built for Linux and chained over each recorded session:
// every manager update and state change, air-driver start (TM_TransitionWebZip), HTM vf129 (ledge crest, point
// launch or AutoLaunchSling; sessions without zip_crest start the sling from the td its OnEnter received), zip and
// sling check, probes, motion and targeting update is replayed into one HostZip in recording order, with the ZipFrame built from the recorded
// hero, camera, input and HTM values. Each collision query the host issues is checked against the game's next
// query at the same call site and answered with the game's recorded hit. Compared: the queries, the start
// decisions, the driver and processor after entry, the class the processor requests on the hero graph (one
// GraphSwingAnim for the session's hero), probes and motion, the zip displacement, the exit jump, and
// the targeting flags, aim and entry. The engine RNG (.data 0xc149df8) is shared by every MSM2 system, so before
// each fallback the host's RNG is set to the game's state at that call; the rest of the host state starts from
// HostZip's constructor and is chained.
//
// Host inputs the GTA host does not produce yet (macro bits of unhosted states, the tracker state, wall plane,
// mover plane, aim assist, mover mode 1, slingshot aim and lockout, the mover wall contact height, the registered zip points
// the cone search finds, the camera modes at entry; vf129's swing held query, perch record and point launch) come from the recording and are counted. Inputs HostZip does not model are counted, not
// skipped (a mismatch after one of them is expected): hits the fallback rejects (flags 0 or bit 8), hits with an
// entity id, the HTM and AirTrick2 context queries, volume heights, manager state classes outside
// ZipState, and the zip point component 0xb2188d0 on the ground entity.
// Preceding states' recorded graph writes are inputs: DirectionPitch, for example, selects the zip's clip
// group and thus its web-line event. Writes inside the hosted zip entry remain the host's own outputs.
#include <cstdlib>
#include <algorithm>
#include <deque>
#include <map>

#include "msm2/camera.h"
#include "msm2/coll.h"
#include "msm2/state.h"
#include "msm2/zip.h"
#include "msm2/anim_zip.h"
#include "msm2/zip_crest.h"
#include "msm2/zip_manager.h"
#include "msm2/zip_target.h"
#include "swing_anim_graph.h"
#include "zip.h"
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;
using msm2host::RayHit;

namespace {

// The aim state up to its flags byte: +0x25..+0x27 is padding MSM2 never writes (web_wings: heap bytes 31 69 21).
constexpr size_t kAimBytes = offsetof(msm2::webline::AimState, pad);

bool al(const ts::Call* c) { return (c->post_regs().rax & 0xff) != 0; }

[[noreturn]] void fail(const char* what, uint64_t frame) {
  std::fflush(stdout);
  std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
  std::abort();
}

// Processor +0x128..+0x1c0. The processor is a new heap object on every entry and its constructor 0x1392b30
// writes only the vtable and +0x108/+0x110, so the fields OnEnter, vf22 and vf23 leave alone hold old memory:
// +0x184 without a StartWebLineEvent, +0x1be/+0x1bf, and the attach point of a side that is not set. The line
// handles +0x128/+0x12c are the rope manager's.
// During the zip the attach events (animation side, not hosted) also set +0x12e and +0x1b8..+0x1ba. A side whose
// recorded td attach handle (td +0x33 left, +0x47 right) is valid holds an entity-local point; host hits carry no
// entity, so its point is the world point.
struct EntityAttach {
  bool l, r;
};
void eq_proc(ts::Checker& chk, const WebZipProc& got, std::span<const uint8_t> want, uint64_t f, bool entry,
             EntityAttach ea) {
  WebZipProc g = got, w = zt::load<WebZipProc>(want);
  const bool l = got.has168 && !ea.l, r = got.has174 && !ea.r;
  for (WebZipProc* p : {&g, &w}) {
    p->lines[0] = p->lines[1] = 0, p->line_hands = 0, p->b1be = p->b1bf = 0;
    if (!l) p->p168 = {};
    if (!r) p->p174 = {};
    if (!entry) p->has168 = p->has174 = p->b1ba = 0;
  }
  chk.eq_bytes({(const uint8_t*)&g + 0x128, 0x1c0 - 0x128}, {(const uint8_t*)&w + 0x128, 0x1c0 - 0x128},
               "processor 0x128..", f);
}

struct Unmodelled {
  uint64_t rng_moved = 0, water = 0, entity = 0, macro = 0, mover_plane = 0, htm = 0, aim_assist = 0, cam68 = 0, m716 = 0, comp = 0, tracker = 0, contact = 0, volume = 0, state_class = 0, zip_points = 0, zip_comp = 0,
           mgr_args = 0, lock = 0, floor = 0, numeric = 0, camera = 0, skip = 0, lockout = 0;
};

struct RecWorld final : msm2host::World {
  const ts::Recording& rec;
  ts::Checker& chk;
  Unmodelled& um;
  std::map<uint32_t, std::vector<const ts::Call*>> results;  // zip_cq_result by handle, in recording order
  std::deque<const ts::Call*> expect;                        // recorded queries of the current call site
  uint64_t frame = 0, issued = 0;

  RecWorld(const ts::Recording& r, ts::Checker& c, Unmodelled& u) : rec(r), chk(c), um(u) {}

  bool issue(const Vec3& a, const Vec3& b, float radius, bool sweep, RayHit& hit) {
    issued++;
    if (expect.empty()) {
      chk.eq_u32(1, 0, "host issues a query the game did not", frame);
      return false;
    }
    const ts::Call* c = expect.front();
    expect.pop_front();
    chk.eq_u32(sweep, c->hook->name == "zip_cq_sweep", "query kind", frame);
    zt::eq_vec(chk, a, zt::vec(c->pre_dump("from")), "query from", frame);
    zt::eq_vec(chk, b, zt::vec(c->pre_dump("to")), "query to", frame);
    if (sweep) chk.eq_f32(radius, ts::at<float>(c->pre_dump("rad"), 0), "query radius", frame);
    const uint32_t h = ts::at<uint32_t>(c->post_dump("h"), 0);
    const ts::Call* r = nullptr;
    for (const ts::Call* x : results[h])
      if (zt::idx(rec, x->pre) > zt::idx(rec, c->post)) {
        r = x;
        break;
      }
    if (!r) return false;  // never read in the recording: the host reads it as no hit
    const ts::Dump* d = zt::raw(rec, r->post, "hit");
    if (!d) return false;
    const HitRecord rh = zt::load<HitRecord>(d->data);
    if (rh.flags == 0) fail("hit with flags 0", frame);
    um.water += (rh.flags & 0x100) != 0;
    const msm2::coll::Hit ch = zt::load<msm2::coll::Hit>(d->data);
    hit = {rh.pos, {0.0f, 1.0f, 0.0f}, 0.0f, 0, false, uint16_t(rh.flags), ch.material, ch.key};
    return true;
  }
  bool ray(Vec3 a, Vec3 b, RayHit& hit) override { return issue(a, b, 0.0f, false, hit); }
  bool sweep(Vec3 a, Vec3 b, float r, RayHit& hit) override { return issue(a, b, r, true, hit); }
  bool capsuleCast(msm2host::Vec3, msm2host::Vec3, float, msm2host::Vec3, msm2host::RayHit&) override { std::abort(); }
  void overlap(msm2host::Vec3, float, std::vector<msm2host::RayHit>&) override { std::abort(); }
  void gather(Vec3, float, std::vector<msm2host::Volume>&) override { std::abort(); }
  Mat4 entityTransform(int) override { std::abort(); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override { std::abort(); }
};

// Input answers inside one TM_TransitionWebZip call: the recorded zip_tm_down / zip_tm_press calls when the
// session has them, else the gate's outcome (the call reached the target query 0x1148ac0 at 0x111bb11; the
// flag and re-zip gates after the input gate are ported, so a pass there means the input gate passed).
// The registered zip points the game's cone search 0x146c570 found inside the frame's fan call.
struct RecPoints final : msm2host::ZipPoints {
  const ts::Call* call = nullptr;
  uint64_t frame = 0;
  bool cone(const Vec3&, const Vec3&, float, float, Vec3& out) override {
    if (!call) fail("cone search the game did not make", frame);
    out = zt::vec(call->post_dump("out"));
    return al(call);
  }
};

// The perch gather runs over an empty list: the recordings hold MSM2's LedgePaths, not the host's.
struct NoLedges final : msm2::zip::NearLedgeWorld {
  const msm2::zip::PerchEntity* Standing() override { return nullptr; }
  const msm2::zip::PerchEntity* Entity(uint64_t, const msm2::launch::LedgePathComponent**) override {
    __builtin_trap();
  }
  const msm2::ledge::CurveXform* resolve(uint64_t, Vec3*) override { __builtin_trap(); }
  uint64_t PathHandle(const msm2::ledge::CurveXform&) override { __builtin_trap(); }
  const msm2::ledge::CurveXform* Path(uint64_t, const msm2::launch::LedgePathComponent**) override {
    __builtin_trap();
  }
  uint64_t Handle(const msm2::zip::PerchEntity&) override { __builtin_trap(); }
};

struct RecHost final : msm2host::ZipHost {
    // The test set has no water (record_testset.py fails a session whose hero swims).
    bool swim(uint32_t, bool, const uint8_t*) override { return false; }
  ts::Checker& chk;
  const ts::Call* jump = nullptr;  // TM_TransitionSwingJump inside the current zip check
  std::vector<const ts::Call*> downs, presses;
  bool hooked = false, reached = false;
  uint64_t frame = 0, jumps = 0, consumed = 0;
  explicit RecHost(ts::Checker& c) : chk(c) {}
  bool answer(const std::vector<const ts::Call*>& v, uint32_t action) {
    for (auto* x : v)
      if ((uint32_t)x->pre_regs().rdx == action) return al(x);
    chk.eq_u32(action, 0, "input query the game did not make", frame);
    return false;
  }
  bool Down(uint32_t action) override { return hooked ? answer(downs, action) : false; }
  bool Pressed(uint32_t action, float window) override {
    if (!hooked) return reached;
    for (auto* x : presses)
      if ((uint32_t)x->pre_regs().rdx == action) chk.eq_f32(window, x->pre_regs().xmm_f(2), "press window", frame);
    return answer(presses, action);
  }
  void Consume(uint32_t action) override {
    chk.eq_u32(action, 0xd69724b0u, "consumed action", frame);
    consumed++;
  }
  // The recorded stick lock sets and their StickWorldDirection (stk_set, stk_set_stick, absent before the 19:08
  // zip.spec): the exit's is the frame's weight 1.
  const std::vector<ts::Call>* locks = nullptr;
  const std::vector<ts::Call>* lockSticks = nullptr;
  const ts::Call* lockSet = nullptr;  // the recorded set of this zip check's StickLockPolar
  const ts::Call* lockStick = nullptr;
  static inline uint64_t nlocks = 0;
  void StickLockPolar(float* mag, float* angle) override {
    nlocks++;
    *mag = *angle = 0.0f;
    if (locks)
      for (auto& c : *locks)
        if (c.frame == frame && c.pre_regs().xmm_f(2) == 1.0f) lockSet = &c;
    if (!lockSet) {
      chk.eq_u32(1, 0, "host stick lock without a recorded one", frame);
      return;
    }
    for (auto& x : *lockSticks)
      if (x.frame == frame && x.pre->tid == lockSet->pre->tid && x.pre > lockSet->pre) {
        lockStick = &x;
        break;
      }
    if (!lockStick) {
      chk.eq_u32(1, 0, "stick lock set without its StickWorldDirection call", frame);
      return;
    }
    *mag = ts::at<float>(lockStick->post_dump("mag"), 0);
    *angle = ts::at<float>(lockStick->post_dump("angle"), 0);
  }
  bool SwingJump(const Vec3& vel, const state::SwingJumpData& td, uint32_t flags) override {
    jumps++;
    if (!jump) {
      chk.eq_u32(1, 0, "host exit jump without a recorded one", frame);
      return false;
    }
    zt::eq_vec(chk, vel, zt::vec(jump->pre_dump("vel")), "exit jump vel", frame);
    chk.eq_bytes({(const uint8_t*)&td, 0x3f}, jump->pre_dump("data").subspan(0, 0x3f), "exit jump data", frame);
    chk.eq_bytes({(const uint8_t*)&td + 0x40, 0x18}, jump->pre_dump("data").subspan(0x40, 0x18),
                 "exit jump data +0x40", frame);
    chk.eq_u32(flags, ts::at<uint32_t>(jump->pre_dump("stk"), 0x28), "exit jump flags", frame);
    return (jump->post_regs().rax & 0xff) != 0;
  }
};

// The camera at the entry effects vf19: 0x105e270 is true when vf19 read the camera matrix (cam_matrix, the only
// one inside); +0x310 from camera::WebZip_CameraReaim on it, the slot handle from zip_cam_mod2. vf21 at the exit
// is not recorded and changes no driver byte: there the camera answers inactive.
struct RecCamera final : msm2host::ZipCameraHost {
  const ts::Call *matrix = nullptr, *mod2 = nullptr;
  uint64_t frame = 0;
  static inline uint64_t reaims = 0, exits = 0;
  uint64_t changes = 0;
  void entry() override {}
  bool active() override { return matrix != nullptr; }
  // The camera target is tests/camera's.
  void zipMode() override {}
  void stateChange() override { changes++; }
  EffectsWorld::Reaim reaim(const Vec3& dir, bool toEntity, bool) override {
    if (toEntity) fail("re-aim toward an entity target", frame);
    camera::WebZipReaimIn in{};
    in.dir = dir;
    in.camera = zt::load<Mat4>(matrix->post_dump("m"));
    reaims++;
    return {camera::WebZip_CameraReaim(in).f310, mod2 != nullptr, mod2 ? ts::at<uint32_t>(mod2->post_dump("h"), 0) : 0};
  }
  uint32_t followMode() override { fail("vf21's follow mode is not recorded", frame); }
  void exit(bool) override { exits++; }
  void shake(uint64_t) override { fail("vf21's exit shake is not recorded", frame); }
};

// HTM vf129 (zip_crest) and the AutoLaunchSling CheckTransitions' ledge crest (zip_sling_check): answers from
// the calls inside `call`.
struct RecCrest final : msm2host::CrestHost {
  const ts::Recording& rec;
  ts::Checker& chk;
  const ts::Call* call = nullptr;
  uint64_t frame = 0;
  std::vector<ts::Call> helds, perches, points, pls, reqs, hrts, ents, hdls;
  std::vector<uint8_t> record;
  uint64_t &perch_points, &perch_records;
  RecCrest(const ts::Recording& r, ts::Checker& c, uint64_t& n, uint64_t& nr)
      : rec(r), chk(c), perch_points(n), perch_records(nr) {}
  const ts::Call& in(const std::vector<ts::Call>& v, const char* what) {
    const ts::Call* x = zt::inner(rec, v, *call);
    if (!x) fail(what, frame);
    return *x;
  }
  bool SwingHeld() override { return al(&in(helds, "no swing held query inside vf129")); }
  const uint8_t* PerchTarget() override {
    const ts::Call& x = in(perches, "no perch target call inside vf129");
    if (!x.post_regs().rax) return nullptr;
    perch_records++;
    auto d = x.post_dump("rec");
    record.assign(d.begin(), d.end());
    return record.data();
  }
  // The zip point object is not recorded: identity frame and the world point 0x1393920 wrote.
  bool PerchZipPoint(const uint32_t[2], float, Mat4& m, Vec3& local) override {
    const ts::Call& x = in(points, "no 0x1393920 call inside vf129");
    m = Mat4{};
    m.r[0].x = m.r[1].y = m.r[2].z = m.r[3].w = 1.0f;
    local = zt::vec(x.post_dump("zt"), 0x38);
    perch_points++;
    return true;
  }
  // The requests compared outside the bytes LedgeCrestTD_Init leaves unwritten.
  bool LedgeCrest(const uint8_t (&td)[0x54]) override {
    const bool sling = call->hook->name == "zip_sling_check";
    const ts::Call& r = in(sling ? hrts : reqs, "no ledge crest request");
    chk.eq_u32(1, r.pre_regs().rdx == rec.image_base + msm2::zip::kCiHeroStateLedgeCrest, "request class", frame);
    auto want = r.pre_dump("data");
    size_t lo = 0;
    for (auto [a, b] : {std::pair<size_t, size_t>{0x1d, 0x21}, {0x23, 0x24}, {0x31, 0x34}}) {
      chk.eq_bytes({td + lo, a - lo}, want.subspan(lo, a - lo), "ledge crest td", frame);
      lo = b;
    }
    chk.eq_bytes({td + lo, sizeof td - lo}, want.subspan(lo, sizeof td - lo), "ledge crest td", frame);
    return al(&r);
  }
  bool PointLaunch() override { return al(&in(pls, "no point launch inside vf129")); }
  uint64_t EntityHandle(uint64_t h) override {
    const ts::Call& e = in(ents, "no 0x34d2d20 inside the sling CheckTransitions");
    chk.eq_bytes({(const uint8_t*)&h, 8}, e.pre_dump("h"), "perch entity handle", frame);
    const ts::Call& k = in(hdls, "no 0x34d2ea0 inside the sling CheckTransitions");
    return ts::at<uint64_t>(k.post_dump("h"), 0);
  }
};


const ts::Call* next_after(const ts::Recording& rec, const std::vector<ts::Call>& v, const ts::Call& c) {
  for (auto& x : v)
    if (zt::idx(rec, x.pre) > zt::idx(rec, c.pre)) return &x;
  return nullptr;
}

std::vector<const ts::Call*> in_range(const ts::Recording& rec, const std::vector<ts::Call>& v, const ts::Call& c,
                                      uint64_t lo, uint64_t hi) {
  std::vector<const ts::Call*> k;
  for (auto* x : zt::inner_all(rec, v, c)) {
    const uint64_t r = zt::ret_rva(rec, *x);
    if (r >= lo && r < hi) k.push_back(x);
  }
  return k;
}

msm2host::ZipState state_of(uint32_t cls, bool isa_jump) {
  using S = msm2host::ZipState;
  switch (cls) {
    case 0xb24b740: return S::Swing;
    case 0xb2550a0: return S::WebZip;
    case 0xb245e90: return S::Jump;
    case 0xb244ea0: return S::Fall;
    case 0xb2544a0: return S::SwingJump;
    case 0xb2539a0: return S::Sling;
    case 0xb2427f0: return S::AirDive;
  }
  return isa_jump ? S::Jump : S::Ground;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker q{"zip_host_query"}, st{"zip_host_start"}, zp{"zip_host_zip"}, tg{"zip_host_target"}, aim{"zip_host_aim"};
  const std::string tuning = std::string(argv[1]) + "/../gta/tuning/zip.tzt";
  uint64_t nattach = 0, nframes = 0, nstart = 0, nzip = 0, nexit = 0, nmotion = 0, ncrest = 0, nsling = 0, nsling_td = 0, rc_points = 0,
           rc_records = 0, nplatform = 0, graphInputs = 0, entryGraphs = 0, legacyEntryGraphs = 0, dodgeEntries = 0,
           aimEntries = 0, aimFrames = 0, aimRotations = 0;
  Unmodelled um;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, q, st, zp, tg, aim);
    std::set<std::string> keep = {"SSM_RequestState", "anim_request", "TM_TransitionSwingJump", "cam_matrix", "ctx_floor",
                                         "ctx_fov", "ctx_lock", "fn_1138620", "fn_f2fcd0", "hero_request_transition",
                                         "stick_world_dir", "stk_set", "stk_set_stick", "swing_volume", "zip_aim", "zip_cam_mod2",
                                         "zip_cam_mode", "zip_check",
                                         "zip_cone", "zip_lockout", "zip_cq_id", "zip_cq_ray", "zip_cq_result", "zip_cq_sweep",
                                         "zip_crest", "zip_crest_held", "zip_crest_perch", "zip_crest_pl", "zip_ctx",
                                         "zip_ctx_387d0", "zip_ctx_389b0", "zip_ctx_btn", "zip_ctx_comp", "zip_d_enter",
                                         "zip_dbatch", "zip_effects", "zip_exitvel", "zip_fallback", "zip_fan", "zip_lc_entity",
                                         "zip_lc_handle", "zip_mgr_isa", "zip_mgr_state", "zip_mgr_update",
                                         "zip_motion", "zip_p_enter", "zip_pbatch", "zip_plat_pt", "zip_plat_yaw", "zip_probes", "zip_setup", "zip_sling_check", "zip_sling_enter",
                                         "zip_target_query", "zip_td_point", "zip_tm_down", "zip_tm_press",
                                         "zip_tm_webzip", "zip_volh", "zip_anim_restart", "state_enter", "zip_aim_upd"};
    // The union can name the same graph setter differently in each spec; discover aliases by RVA.
    {
      auto defs = ts::Recording::load(dir, {"hook definitions only"});
      for (const auto& [id, h] : defs.hooks)
        if (h.rva == 0x28cebc0 || h.rva == 0x28ce990 || h.rva == 0x28ceaf0) keep.insert(h.name);
    }
    auto rec = ts::Recording::load(dir, keep);
    if (!rec.hook_by_name("zip_mgr_isa") || !rec.hook_by_name("zip_cq_id") || !rec.hook_by_name("zip_ctx")) {
      std::printf("%s: skipped, recorded without the zip_mgr_isa/zip_cq_id/zip_ctx hooks\n", dir.c_str());
      continue;
    }
    msm2host::GraphSwingAnim anim(std::string(argv[1]) + "/../anim/graph",
                                std::string(std::getenv("HOME")) + "/Games/MSM2", ts::session_hero(dir));
    auto fallbacks = rec.calls("zip_fallback");
    uint32_t rng[4] = {};
    // The tracker effects of the zip (fall mode, momentum reward, release blend) are checked by tests/tracker; here
    // the tracker only answers JumpState with the recorded +0x130.
    msm2::tracker::Tracker trk{};
    struct : msm2::tracker::TrackerHost {
      void FallModeTag(uint32_t) override {}
      void ReleaseEvent() override {}
      float BonusSum(uint32_t) override { return 0.0f; }
    } trk_host;
    const msm2::tracker::MomentumConfig momentum{};
    RecCamera cam;
    msm2host::HostZip z(tuning, rng, trk, trk_host, momentum, cam, anim);
    auto seed = [&](const ts::Call& fb) {
      if (std::memcmp(rng, fb.pre_dump("rng").data(), sizeof rng)) um.rng_moved++;
      std::memcpy(rng, fb.pre_dump("rng").data(), sizeof rng);
    };

    RecWorld w(rec, q, um);
    auto cq_results = rec.calls("zip_cq_result");
    for (auto& c : cq_results) w.results[ts::at<uint32_t>(c.pre_dump("h"), 0)].push_back(&c);
    RecHost host(zp);
    std::vector<ts::Call> stk_sets, stk_sticks;
    if (rec.hook_by_name("stk_set"))
      stk_sets = rec.calls("stk_set"), stk_sticks = rec.calls("stk_set_stick"), host.locks = &stk_sets,
      host.lockSticks = &stk_sticks;
    auto rays = rec.calls("zip_cq_ray"), sweeps = rec.calls("zip_cq_sweep");
    auto cams = rec.calls("cam_matrix"), sticks = rec.calls("stick_world_dir"), aims = rec.calls("zip_aim");
    auto fans = rec.calls("zip_fan"), d_enters = rec.calls("zip_d_enter"), cones = rec.calls("zip_cone");
    const auto p_enters = rec.calls("zip_p_enter");
    auto jumps = rec.calls("TM_TransitionSwingJump"), vols = rec.calls("swing_volume"), volhs = rec.calls("zip_volh");
    auto buttons = rec.calls("zip_ctx_btn"), q387 = rec.calls("zip_ctx_387d0"), q389 = rec.calls("zip_ctx_389b0");
    auto q620 = rec.calls("fn_1138620"), comps = rec.calls("zip_ctx_comp"), states = rec.calls("fn_f2fcd0");
    auto isas = rec.calls("zip_mgr_isa"), exitvels = rec.calls("zip_exitvel"), ids = rec.calls("zip_cq_id");
    auto reqs = rec.calls("SSM_RequestState"), queries = rec.calls("zip_target_query");
    std::vector<ts::Call> class_requests;  // the processor OnEnter's (vf20) layer-0 request
    for (auto& x : rec.calls("anim_request"))
      if (zt::ret_rva(rec, x) == 0x139153b) class_requests.push_back(x);
    uint32_t class_handle = 0;
    std::set<uint64_t> heroGraphs;
    for (const auto& c : class_requests) heroGraphs.insert(c.pre_regs().rcx);
    for (const auto& c : rec.calls("zip_anim_restart")) heroGraphs.insert(c.pre_regs().rcx);
    const bool input_hooks = rec.hook_by_name("zip_tm_press") != nullptr;
    const bool numeric = rec.hook_by_name("ctx_fov") != nullptr;  // context head/tail dumps and their inputs
    std::vector<ts::Call> fovs, locks, floors;
    if (numeric) fovs = rec.calls("ctx_fov"), locks = rec.calls("ctx_lock"), floors = rec.calls("ctx_floor");
    std::vector<ts::Call> tm_downs, tm_presses;
    if (input_hooks) tm_downs = rec.calls("zip_tm_down"), tm_presses = rec.calls("zip_tm_press");
    for (auto& c : ids)
      if (ts::at<uint32_t>(c.post_dump("id"), 0)) um.entity++;
    RecCrest rc(rec, st, rc_points, rc_records);
    rc.reqs = reqs;
    rc.hrts = rec.calls("hero_request_transition");
    rc.ents = rec.calls("zip_lc_entity");
    rc.hdls = rec.calls("zip_lc_handle");
    // Without vf129 recorded, the AutoLaunchSling starts from the td its OnEnter received.
    const bool crest_hooks = rec.hook_by_name("zip_crest") != nullptr;
    if (crest_hooks) {
      rc.helds = rec.calls("zip_crest_held");
      rc.perches = rec.calls("zip_crest_perch");
      rc.points = rec.calls("zip_td_point");
      rc.pls = rec.calls("zip_crest_pl");
    }
    bool sling_started = false;
    auto effects = rec.calls("zip_effects"), cmodes = rec.calls("zip_cam_mode"), mod2s = rec.calls("zip_cam_mod2");

    // Top-level events in recording order.
    std::vector<const char*> names = {"zip_mgr_update", "zip_mgr_state",   "zip_tm_webzip",  "zip_setup",
                                      "zip_check",      "zip_probes",      "zip_motion",     "zip_ctx",
                                      "zip_sling_check", "zip_sling_enter"};
    if (crest_hooks) names.push_back("zip_crest");
    std::vector<std::vector<ts::Call>> lists;
    for (auto n : names) lists.push_back(rec.calls(n));
    std::vector<std::pair<int, const ts::Call*>> ev;
    for (int i = 0; i < (int)lists.size(); i++)
      for (auto& c : lists[i]) ev.push_back({i, &c});
    const auto aimUpdates = rec.hook_by_name("zip_aim_upd") ? rec.calls("zip_aim_upd") : std::vector<ts::Call>{};
    if (!rec.hook_by_name("zip_aim_upd"))
      std::printf("%s: aim hook absent; per-frame aim state coverage unavailable\n", dir.c_str());
    for (const auto& c : aimUpdates) ev.push_back({15, &c});
    // The platform callbacks (zip_dbatch / zip_pbatch, absent before 9b03fe03's zip.spec): event 11 per driver batch.
    std::vector<ts::Call> dbatches, pbatches, plat_yaws, plat_pts;
    if (rec.hook_by_name("zip_dbatch")) {
      dbatches = rec.calls("zip_dbatch"), pbatches = rec.calls("zip_pbatch");
      plat_yaws = rec.calls("zip_plat_yaw"), plat_pts = rec.calls("zip_plat_pt");
      for (auto& c : dbatches) ev.push_back({11, &c});
    }
    // Zip lockouts from outside the zip (abilities_slingshot.spec hooks 0x1162150 without zip.spec's callers): event 12.
    std::vector<ts::Call> lockouts;
    if (rec.hook_by_name("zip_lockout")) {
      lockouts = rec.calls("zip_lockout");
      for (auto& c : lockouts) {
        const uint64_t r = zt::ret_rva(rec, c);
        const bool zip = (r >= 0x1394750 && r < 0x1394ae3) || (r >= 0x1395990 && r < 0x13959e8) ||
                         (r >= 0x1380170 && r < 0x1380400);
        if (!zip) ev.push_back({12, &c});
      }
    }
    std::vector<ts::Call> graphWrites;
    for (const auto& [id, h] : rec.hooks) {
      if (h.rva != 0x28cebc0 && h.rva != 0x28ce990 && h.rva != 0x28ceaf0) continue;
      for (const auto& c : rec.calls(h.name)) {
        if (!heroGraphs.contains(c.pre_regs().rcx)) continue;
        const auto insideEntry = [&](const ts::Call& entry) {
          return zt::idx(rec, entry.pre) < zt::idx(rec, c.pre) &&
                 zt::idx(rec, c.pre) < zt::idx(rec, entry.post);
        };
        if (std::any_of(p_enters.begin(), p_enters.end(), insideEntry) ||
            std::any_of(lists[9].begin(), lists[9].end(), insideEntry) ||
            std::any_of(aimUpdates.begin(), aimUpdates.end(), insideEntry)) continue;
        graphWrites.push_back(c);
      }
    }
    for (const auto& c : graphWrites) ev.push_back({13, &c});
    // TraversalDodgeLocal 0x1388420 calls base State::OnEnter via JumpLocal, then native ManagerDodge.
    // Exact captured driver vtable and actor distinguish it from the processor entry and NPC state entries.
    // There are no zip-manager reads between this base entry and the original 0x11620e0 call.
    std::vector<ts::Call> dodgeEnters;
    if (rec.hook_by_name("state_enter")) {
      std::set<uint64_t> heroActors;
      for (const auto& c : d_enters) heroActors.insert(ts::at<uint64_t>(c.pre_dump("drv"), 0x10));
      for (const auto& c : rec.calls("state_enter"))
        if (ts::at<uint64_t>(c.pre_dump("vt"), 0) == rec.image_base + 0x5463180 &&
            heroActors.contains(ts::at<uint64_t>(c.pre_dump("actor"), 0))) dodgeEnters.push_back(c);
      for (const auto& c : dodgeEnters) ev.push_back({14, &c});
    }
    std::sort(ev.begin(), ev.end(),
              [&](auto& x, auto& y) { return zt::idx(rec, x.second->pre) < zt::idx(rec, y.second->pre); });

    msm2host::ZipFrame f{};
    // Processor OnEnter reads MoverStandard +0x600 before it writes processor +0x138.
    // zip_p_enter dumps mover +0x2c0..+0x61f; use that input, including tilted entries.
    auto entry_up = [&](const ts::Call& c) {
      const ts::Call* pe = next_after(rec, p_enters, c);
      if (!pe) fail("zip entry without processor mover input", c.frame);
      f.moverUp = zt::vec(pe->pre_dump("mover"), 0x600 - 0x2c0);
      bool captured = false;
      for (const auto& d : pe->hook->dumps) captured |= d.phase == 0 && d.label == "vhdr";
      if (!captured) {
        ++legacyEntryGraphs;
        return;  // Legacy setter filters miss other states' final writes; resulting mismatches remain failures.
      }
      const auto hdr = pe->pre_dump("vhdr"), table = pe->pre_dump("vtab"), tags = pe->pre_dump("tags");
      const auto count = ts::at<uint16_t>(hdr, 0x28), cap = ts::at<uint16_t>(hdr, 0x2a);
      if (count > cap || size_t(cap) * sizeof(msm2::anim::VarEntry) > table.size())
        fail("zip entry graph variable table outside capture", c.frame);
      auto& g = anim.heroGraph();
      for (const auto& [key, value] : g.Tags()) g.SetTag(key, 0);
      const auto ntag = ts::at<uint16_t>(tags, 2);
      if (12u + 8u * ntag > tags.size()) fail("zip entry graph tags outside capture", c.frame);
      for (unsigned i = 0; i < ntag; ++i)
        g.SetTag(ts::at<uint32_t>(tags, 12 + 8 * i), ts::at<uint32_t>(tags, 16 + 8 * i));
      for (unsigned i = 0; i < count; ++i) {
        const auto e = ts::at<msm2::anim::VarEntry>(table, i * sizeof(msm2::anim::VarEntry));
        if (e.type == 0) g.SetVarInt(e.hash, int32_t(e.v[0]));
        else if (e.type == 1) g.SetVar(e.hash, std::bit_cast<float>(e.v[0]));
        // Two-word variables are not read by the zip class; their exact table remains captured for future consumers.
      }
      ++entryGraphs;
    };
    // The camera reads of the entry effects inside the driver OnEnter after `c`.
    auto camera_in = [&](const ts::Call& c) {
      const ts::Call* e = next_after(rec, effects, c);
      f.camD4 = ts::at<uint32_t>(e->pre_dump("cmode"), 0);
      const ts::Call* m = zt::inner(rec, cmodes, *e);
      if (!m) fail("entry effects without the camera mode read", c.frame);
      f.camMode = (uint32_t)m->post_regs().rax;
      um.camera++;
      auto mats = zt::inner_all(rec, cams, *e);
      if (mats.size() > 1) fail("two camera matrix reads inside vf19", c.frame);
      cam.matrix = mats.empty() ? nullptr : mats[0];
      cam.mod2 = zt::inner(rec, mod2s, *e);
      cam.frame = c.frame;
    };
    Mat4 hero{};  // last hero matrix the targeting saw
    bool zipping = false;
    EntityAttach attach{};
    float tis = 0;
    for (auto& [kind, cp] : ev) {
      const ts::Call& c = *cp;
      w.frame = host.frame = c.frame;
      switch (kind) {
        case 15: {  // Exact 1393eb8 caller: native entry dt0 or post-facing BatchA update.
          const auto inside = [&](const ts::Call& outer) {
            return outer.pre->tid == c.pre->tid && zt::idx(rec, outer.pre) < zt::idx(rec, c.pre) &&
                   zt::idx(rec, c.post) < zt::idx(rec, outer.post);
          };
          const bool entry = std::any_of(p_enters.begin(), p_enters.end(), inside);
          if (entry) {
            aim.eq_f32(c.pre_regs().xmm_f(1), 0.0f, "entry dt", c.frame);
            ++aimEntries;  // enterRequested already made this update before its class request.
          } else {
            aim.eq_bytes({reinterpret_cast<const uint8_t*>(&z.aimState()), kAimBytes},
                         c.pre_dump("aim").first(kAimBytes), "retained aim input", c.frame);
            const ts::Call* motion = nullptr;
            for (const auto& x : lists[6])
              if (x.frame == c.frame && x.pre->tid == c.pre->tid &&
                  zt::idx(rec, x.post) < zt::idx(rec, c.pre)) motion = &x;
            if (!motion) fail("Zip aim frame without prior native motion input", c.frame);
            const auto actor = c.pre_dump("actorxf"), before = motion->pre_dump("xform");
            // MoverStandard_Move queues translation; only its FacingTurn changes this actor before aim.
            aim.eq_bytes(actor.subspan(48, 12), before.subspan(48, 12), "aim before queued translation", c.frame);
            aim.eq_f32(c.pre_regs().xmm_f(1), motion->pre_regs().xmm_f(2), "aim native scaled dt", c.frame);
            aimRotations += !std::equal(actor.begin(), actor.begin() + 48, before.begin());
            z.updateAim(c.pre_regs().xmm_f(1), zt::load<Mat4>(actor));
            ++aimFrames;
          }
          aim.eq_bytes({reinterpret_cast<const uint8_t*>(&z.aimState()), kAimBytes},
                       c.post_dump("aim").first(kAimBytes), "native aim output", c.frame);
          for (const auto [key, value] : {std::pair<uint32_t, float>{msm2::anim::kVarDirectionYaw, z.aimState().yaw},
                                         std::pair<uint32_t, float>{msm2::anim::kVarDirectionPitch, z.aimState().pitch},
                                         std::pair<uint32_t, float>{msm2::anim::kVarAimHorizontal, z.aimState().yaw},
                                         std::pair<uint32_t, float>{msm2::anim::kVarAimVertical, z.aimState().pitch}})
            aim.eq_f32(z.heroGraph().Var(key), value, "aim graph variable", c.frame);
          break;
        }
        case 14:
          ManagerDodge(z.manager());
          ++dodgeEntries;
          break;
        case 13: {  // Graph inputs written by preceding states, not the zip processor under test.
          const auto& r = c.pre_regs();
          if (c.hook->rva == 0x28cebc0) anim.heroGraph().SetVar(uint32_t(r.rdx), r.xmm_f(2));
          else if (c.hook->rva == 0x28ce990) anim.heroGraph().SetTag(uint32_t(r.rdx), uint32_t(r.r8));
          else anim.heroGraph().SetVarInt(uint32_t(r.rdx), int32_t(r.r8));
          ++graphInputs;
          break;
        }
        case 0: {  // HeroWebZipManager update 0x1161e50
          auto pre = c.pre_dump("mgr");
          if (pre[0x25 - 0x18] != 1 || ts::at<float>(pre, 0) != 1.0f) um.mgr_args++;
          z.frameStart(c.pre_regs().xmm_f(2));
          break;
        }
        case 1: {  // state change 0x1162000
          const uint32_t cls = (uint32_t)(c.pre_regs().rdx - rec.image_base);
          if (cls == 0xb23c3e0 || cls == 0xb23f190 || cls == 0xb244c70 || cls == 0xb2472b0) {
            um.state_class++;
            break;
          }
          bool isa_jump = false;
          for (auto* x : zt::inner_all(rec, isas, c))
            if (x->pre_regs().rdx - rec.image_base == kCiHeroStateJump) isa_jump = al(x);
          z.stateChanged(state_of(cls, isa_jump));
          break;
        }
        case 2: {  // TM_TransitionWebZip (air driver vf36, swing and ground states)
          const uint32_t flags = (uint32_t)c.pre_regs().rdx;
          auto tm = c.pre_dump("tm7b0"), tma = c.pre_dump("tma7c");
          f.now = 0;
          f.moverVel = zt::vec(tm, 4);
          f.tm7c0 = ts::at<uint32_t>(tm, 0x7c0 - 0x7b0);
          f.tm7d0 = ts::at<uint32_t>(tm, 0x7d0 - 0x7b0);
          f.tm801 = ts::at<uint8_t>(tm, 0x801 - 0x7b0);
          f.tmA7c = ts::at<uint32_t>(tma, 0);
          f.tmA8c = ts::at<float>(tma, 0x10);
          f.cacheD24 = zt::vec(c.pre_dump("d24"));
          f.tracker76f = c.pre_dump("t76f")[0];
          const ts::Call* de = next_after(rec, d_enters, c);
          bool want = false;
          for (auto* x : zt::inner_all(rec, reqs, c)) want |= zt::ret_rva(rec, *x) == 0x111bd30;
          host.reached = false;
          for (auto* x : zt::inner_all(rec, queries, c))
            if (zt::ret_rva(rec, *x) == 0x111bb11) {
              host.reached = true;
              seed(*zt::inner(rec, fallbacks, *x));
            }
          host.hooked = input_hooks;
          if (host.hooked) host.downs = zt::inner_all(rec, tm_downs, c), host.presses = zt::inner_all(rec, tm_presses, c);
          f.hero = want && de ? zt::load<Mat4>(de->pre_dump("xform")) : hero;
          if (want) entry_up(c), camera_in(c);
          const auto driverBefore = z.driver();
          const auto procBefore = z.processor();
          const uint64_t cameraBefore = cam.changes;
          const bool got = z.request(flags, (uint32_t)c.pre_regs().r8, f, host, w);
          st.eq_u32(got, want, "start", c.frame);
          st.eq_bytes({(const uint8_t*)&z.driver(), sizeof driverBefore},
                      {(const uint8_t*)&driverBefore, sizeof driverBefore}, "request leaves driver", c.frame);
          st.eq_bytes({(const uint8_t*)&z.processor(), sizeof procBefore},
                      {(const uint8_t*)&procBefore, sizeof procBefore}, "request leaves processor", c.frame);
          st.eq_u32(cam.changes == cameraBefore, 1, "request leaves camera", c.frame);
          st.eq_u32(z.requested(), got, "pending web zip", c.frame);
          if (got) z.enterRequested(f);
          nstart += got;
          zipping = got;
          break;
        }
        case 3: {  // after the entry: driver OnEnter (with the effects vf19 inside), processor OnEnter, vf22, vf23
          if (!zipping) break;
          const ts::Call* de = nullptr;
          for (auto& x : d_enters)
            if (zt::idx(rec, x.pre) < zt::idx(rec, c.pre)) de = &x;
          // u28a and +0x317: written by neither the constructor nor OnEnter (old memory).
          WebZipDrv g = z.driver(), w = zt::load<WebZipDrv>(de->post_dump("drv"));
          g.u28a = w.u28a = 0;
          g.f317 = w.f317 = 0;
          const uint8_t *gb = (const uint8_t*)&g, *wb = (const uint8_t*)&w;
          st.eq_bytes({gb + 0x140, 0x1bc - 0x140}, {wb + 0x140, 0x1bc - 0x140}, "driver 0x140..0x1bc", c.frame);
          st.eq_bytes({gb + 0x288, 0x318 - 0x288}, {wb + 0x288, 0x318 - 0x288}, "driver 0x288..0x318", c.frame);
          attach = {ts::at<uint64_t>(de->pre_dump("td"), 0x33) != 0, ts::at<uint64_t>(de->pre_dump("td"), 0x47) != 0};
          nattach += attach.l || attach.r;
          eq_proc(st, z.processor(), c.post_dump("proc"), c.frame, true, attach);
          const ts::Call* req = nullptr;
          for (auto& x : class_requests)
            if (x.frame == c.frame) req = &x;
          const std::vector<msm2::animgraph::Instance*>& layer = anim.hero().Layer(0);
          const uint32_t handle = layer.empty() ? 0 : layer.back()->handle;
          st.eq_u32(handle != class_handle, req != nullptr, "class requested", c.frame);
          if (req && handle != class_handle)
            st.eq_u32(layer.back()->cls->hash(), uint32_t(req->pre_regs().r8), "class", c.frame);
          class_handle = handle;
          break;
        }
        case 4:    // CheckTransitions 0x1394750
        case 8: {  // AutoLaunchSling CheckTransitions 0x1380170
          rc.call = &c;
          rc.frame = c.frame;
          auto pre = c.pre_dump("drv");
          tis = state::TimeInState(zt::load<state::ActorClock>(c.pre_dump("aclock")),
                                   ts::at<double>(c.pre_dump("gtime"), 0), ts::at<double>(pre, 0xe0));
          f.now = tis;
          f.hero = zt::load<Mat4>(c.pre_dump("xform"));
          host.jump = zt::inner(rec, jumps, c);
          // The first call is the exit anim id's; a second one inside TM_TransitionSwingJump reads the state after
          // the tracker update 0xf329f0.
          if (auto ss = zt::inner_all(rec, states, c); !ss.empty()) trk.fallMode = (int32_t)ss[0]->post_regs().rax;
          if (const ts::Call* ev = zt::inner(rec, exitvels, c))
            f.moverVel = MoverVelocity(zt::mover_kin(ev->pre_dump("mover")), true);
          cam.matrix = nullptr;
          const bool got = z.check(f, host);
          zp.eq_u32(got, al(&c), "zip check", c.frame);
          if (host.lockStick) {
            const msm2::zip::StickLock* l = z.stickLock().lock();
            zt::eq_vec(zp, l->dir, zt::vec(host.lockSet->pre_dump("dir")), "stick lock dir", c.frame);
            zp.eq_f32(l->angle, ts::at<float>(host.lockStick->post_dump("angle"), 0), "stick lock angle", c.frame);
          }
          host.lockSet = host.lockStick = nullptr;
          nzip++;
          nexit += got;
          if (got) zipping = false;
          break;
        }
        case 9: {  // AutoLaunchSling OnEnter 0x1380140
          if (crest_hooks) {
            st.eq_u32(1, sling_started, "sling entered from vf129", c.frame);
            sling_started = false;
            break;
          }
          const ts::Call* de = next_after(rec, d_enters, c);
          f.now = 0;
          f.hero = zt::load<Mat4>(de->pre_dump("xform"));
          f.moverVel = MoverVelocity(zt::mover_kin(de->pre_dump("mover")), true);
          entry_up(c);
          camera_in(c);
          uint8_t td[0xb4];
          std::memcpy(td, c.pre_dump("td").data(), sizeof td);
          z.enterSling(td, f, rc);
          nsling_td++;
          zipping = true;
          break;
        }
        case 10: {  // HTM vf129 0x111d9d0
          auto tm = c.pre_dump("tm");  // HTM +0x7a0
          auto tmu = [&](size_t o) { return ts::at<uint32_t>(tm, o - 0x7a0); };
          msm2host::CrestFrame cf{};
          cf.arg = (c.pre_regs().rdx & 0xff) != 0;
          cf.tm7ff = tm[0x7ff - 0x7a0];
          cf.tm7c4 = tmu(0x7c4);
          cf.tmA90 = ts::at<double>(tm, 0xa90 - 0x7a0);
          cf.gameTime = ts::at<double>(c.pre_dump("gtime"), 0);
          cf.velX = ts::at<float>(tm, 0x7a8 - 0x7a0);
          cf.velZ = ts::at<float>(tm, 0x7b0 - 0x7a0);
          f.now = 0;
          f.moverVel = zt::vec(tm, 0x7b4 - 0x7a0);
          f.tm7c0 = tmu(0x7c0);
          f.tm7d0 = tmu(0x7d0);
          f.tmA7c = tmu(0xa7c);
          bool want = false;
          for (auto* x : zt::inner_all(rec, reqs, c)) want |= zt::ret_rva(rec, *x) == 0x111ddc1;
          const ts::Call* de = next_after(rec, d_enters, c);
          f.hero = want && de ? zt::load<Mat4>(de->pre_dump("xform")) : hero;
          if (want) entry_up(c), camera_in(c);
          if (want)
            st.eq_bytes({(const uint8_t*)&f.hero.r[3], 12}, c.pre_dump("tm710"), "crest hero position", c.frame);
          else
            std::memcpy(&f.hero.r[3], c.pre_dump("tm710").data(), 12);
          rc.call = &c;
          rc.frame = c.frame;
          const auto driverBefore = z.driver();
          const auto procBefore = z.processor();
          const uint64_t cameraBefore = cam.changes;
          const auto got = z.crest(cf, f, rc, w);
          st.eq_u32(got != msm2host::HostZip::Crest::None, al(&c), "crest", c.frame);
          st.eq_u32(got == msm2host::HostZip::Crest::Sling, want, "crest sling", c.frame);
          st.eq_bytes({(const uint8_t*)&z.driver(), sizeof driverBefore},
                      {(const uint8_t*)&driverBefore, sizeof driverBefore}, "crest leaves driver", c.frame);
          st.eq_bytes({(const uint8_t*)&z.processor(), sizeof procBefore},
                      {(const uint8_t*)&procBefore, sizeof procBefore}, "crest leaves processor", c.frame);
          st.eq_u32(cam.changes == cameraBefore, 1, "crest leaves camera", c.frame);
          ncrest++;
          if (got == msm2host::HostZip::Crest::Sling) {
            z.enterRequested(f);
            nsling++;
            sling_started = zipping = true;
          }
          break;
        }
        case 12:  // 0x1162150 from a state the host does not run (slingshot launch 0x1311f20)
          z.lockout(c.pre_regs().xmm_f(1), c.pre_regs().r8 & 0xff);
          um.lockout++;
          break;
        case 11: {  // platform callbacks: the driver batch 0x1395ad0 and the frame's processor batch 0x1392610
          if (!zipping) break;
          const ts::Call* pb = nullptr;
          for (auto& x : pbatches)
            if (x.frame == c.frame && x.pre->tid == c.pre->tid) pb = &x;
          if (!pb) fail("driver batch without the processor batch", c.frame);
          if ((c.pre_dump("drv")[0x25] & 3) != 1 || (pb->pre_dump("proc")[0x25] & 3) != 1)
            fail("zip state not live in its batch", c.frame);
          zt::RecPlatform pw(zp);
          pw.frame = c.frame;
          pw.yaws = zt::inner_all(rec, plat_yaws, c);
          pw.pts = zt::inner_all(rec, plat_pts, c);
          for (auto* x : zt::inner_all(rec, plat_yaws, *pb)) pw.yaws.push_back(x);
          for (auto* x : zt::inner_all(rec, plat_pts, *pb)) pw.pts.push_back(x);
          z.platformMoved(pw);
          pw.done();
          nplatform++;
          break;
        }
        case 5: {  // probes 0x1396a30: the host runs them inside motion()
          tis = state::TimeInState(zt::load<state::ActorClock>(c.pre_dump("aclock")),
                                   ts::at<double>(c.pre_dump("gtime"), 0), ts::at<double>(c.pre_dump("drv"), 0xe0));
          auto mv = c.pre_dump("mover");
          f.contactSet = ts::at<uint8_t>(mv, 0x2a8 - 0x288) != 0;
          f.contactHeight = ts::at<float>(mv, 0);
          um.contact += f.contactSet;
          if (const ts::Call* v = zt::inner(rec, vols, c); v && zt::inner(rec, volhs, c)) um.volume++;
          if (const ts::Call* cm = zt::inner(rec, cams, c)) f.camera = zt::load<Mat4>(cm->post_dump("m"));
          w.expect.clear();
          for (auto* x : zt::inner_all(rec, sweeps, c)) {
            const uint64_t r = ts::at<uint64_t>(x->pre_dump("ret"), 0) - rec.image_base;
            if (r >= 0x1396a30 && r < 0x13977e0) w.expect.push_back(x);
          }
          break;
        }
        case 6: {  // motion vf25 0x1391b30
          auto mover = c.pre_dump("mover");
          auto xform = c.pre_dump("xform");
          f.now = tis;
          f.dt = c.pre_regs().xmm_f(2);
          f.hero = zt::load<Mat4>(xform);
          f.groundActive = ts::at<uint8_t>(mover, 0x460 - 0x398) != 0;
          f.groundHeight = ts::at<float>(mover, 0);
          const Vec3 disp = z.motion(f, w);
          zp.eq_u32((uint32_t)w.expect.size(), 0, "probe sweeps the host did not issue", c.frame);
          zt::eq_vec(zp, disp, zt::vec(c.post_dump("disp")), "displacement", c.frame);
          eq_proc(zp, z.processor(), c.post_dump("proc"), c.frame, false, attach);
          nmotion++;
          break;
        }
        case 7: {  // targeting: fallback 0x114e8b0, context 0x11414b0 with the aim, fan 0x114c900
          // The context's macro bits (+0x235..+0x23b, +0x234, +0x247); hosted states set none of them.
          f.macro = ts::at<uint32_t>(c.pre_dump("macro"), 0);
          if (f.macro & 0x101d4104u) um.macro++;
          // The mover plane is not dumped; with macro 0x4000 the context stores it unchanged at +0x214. With 0x10000
          // the plane is the hero's row 2 and the mover plane is not read.
          if ((f.macro & 0x14000) == 0x4000) {
            f.moverPlane = zt::vec(c.post_dump("ctx"));
            um.mover_plane++;
          }
          std::memcpy(f.trackerWall, c.pre_dump("trk104").data(), sizeof f.trackerWall);
          if (ts::at<uint64_t>(c.pre_dump("htm"), 0) != 0) {
            const ts::Call* a = zt::inner(rec, q387, c);
            const ts::Call* b = zt::inner(rec, q389, c);
            const ts::Call* d = zt::inner(rec, q620, c);
            if (!a || !b || !d) fail("context without its HTM queries", c.frame);
            f.htm387d0 = al(a);
            f.htm389b0 = al(b);
            f.htm38620 = al(d);
          } else {
            f.htm387d0 = f.htm389b0 = f.htm38620 = false;
            um.htm++;
          }
          f.rtDown = f.ltDown = false;
          for (auto* b : in_range(rec, buttons, c, 0x1141fce, 0x11421f2)) {
            const uint32_t action = (uint32_t)b->pre_regs().rdx;
            if (action == 0xcd07a28) f.rtDown = al(b);
            else if (action == 0x514d1888) f.ltDown = al(b);
            else fail("context button query with another action", c.frame);
          }
          f.tracker76f = c.pre_dump("t76f")[0];
          const float t314 = ts::at<float>(c.pre_dump("t314"), 0);
          f.aimAssist = (c.pre_dump("t770")[0] & 0x18) || !(FloatFromBits(0x38d1b717u) >= t314);
          um.aim_assist += f.aimAssist;
          const ts::Dump* v68 = zt::raw(rec, c.pre, "c128v");
          f.slingshotAim = ts::at<uint64_t>(c.pre_dump("c128"), 0) != 0 && v68 && ts::at<uint32_t>(v68->data, 0) != 0;
          um.cam68 += f.slingshotAim;
          f.moverMode = c.pre_dump("m716")[0];
          um.m716 += f.moverMode == 1;
          f.swingState = f.jumpState = f.airTrickState = false;
          for (auto* x : in_range(rec, comps, c, 0x1142206, 0x1142402)) {
            const uint64_t cls = x->pre_regs().rdx - rec.image_base;
            const bool has = x->post_regs().rax != 0;
            if (cls == 0xb24b850) f.swingState = has;
            else if (cls == 0xb247140) f.jumpState = has;
            else if (cls == 0xb242f10) f.airTrickState = has;
            um.comp += cls == 0xb242f10 && has;
          }
          if (f.jumpState) {
            auto s = in_range(rec, states, c, 0x114234a, 0x11423be);
            if (s.empty()) fail("no tracker state call in the context", c.frame);
            trk.fallMode = (int32_t)s[0]->post_regs().rax;
            um.tracker += trk.fallMode != 0;
          }
          const ts::Call* aim = next_after(rec, aims, c);
          const ts::Call* fan = next_after(rec, fans, c);
          if (!aim || !fan) break;  // the session ends inside this frame
          bool lock_held = false, floor_actor = false;
          if (numeric) {
            const ts::Call* fov = zt::inner(rec, fovs, c);
            const ts::Call* fl = zt::inner(rec, floors, c);
            if (!fov || !fl) fail("context without its FOV or height query", c.frame);
            if (ts::at<uint64_t>(c.pre_dump("cam"), 0) == 0) fail("context without a camera", c.frame);
            f.fovRad = fov->post_regs().xmm_f(0);
            f.dt = c.pre_regs().xmm_f(1);
            // The final camera is not dumped; the context copies it verbatim to +0x94.
            std::memcpy(&f.cameraFinal, c.post_dump("head").data() + (0x94 - 0x54), sizeof f.cameraFinal);
            for (auto* x : zt::inner_all(rec, locks, c)) lock_held |= (x->post_regs().rax & 0xff) != 0;
            floor_actor = ts::at<uint32_t>(fl->post_dump("fid"), 0) != 0;
            um.lock += lock_held;
            um.floor += floor_actor;
            // Not dumped: the mover velocity, the context's stick query and the component values; the context
            // stores them verbatim (the stick only replaced below magnitude 0.05).
            auto head = c.post_dump("head");
            f.moverVelPlatform = ts::at<Vec3>(head, 0x148 - 0x54);
            f.stickCtx = {ts::at<Vec3>(head, 0x184 - 0x54), ts::at<float>(head, 0x1d8 - 0x54), 0.0f};
            f.swingAttach = ts::at<Vec3>(head, 0x1dc - 0x54);
            f.swingTan = ts::at<Vec3>(head, 0x1e8 - 0x54);
            f.swingFloor = ts::at<float>(head, 0x1f4 - 0x54);
            f.jumpGravity = ts::at<float>(head, 0x1f8 - 0x54);
            f.jumpGravityTarget = ts::at<float>(head, 0x1fc - 0x54);
            // Leaving a beam (0x1204a40, not in this test) sets the skip; apply the game's writes the same way.
            auto preTail = c.pre_dump("tail");
            const uint32_t skipId = ts::at<uint32_t>(preTail, 0x5c);
            const float skipTime = ts::at<float>(preTail, 0x60);
            const TargetingCtx& t0 = z.targeting();
            if (skipId != t0.skip_id || std::memcmp(&skipTime, &t0.skip_time, 4) != 0) {
              if (skipTime != 1.25f) fail("skip written outside the context, not by a beam exit", c.frame);
              z.skipTarget(skipId, skipTime);
              um.skip++;
            }
          }
          if (const ts::Call* cm = zt::inner(rec, cams, *aim)) f.camera = zt::load<Mat4>(cm->post_dump("m"));
          f.stick = {};
          if (const ts::Call* s = zt::inner(rec, sticks, *aim))
            f.stick = {zt::vec(s->post_dump("dir")), ts::at<float>(s->post_dump("mag"), 0),
                       ts::at<float>(s->post_dump("ang"), 0)};
          f.hero = hero = zt::load<Mat4>(c.post_dump("hero"));
          w.expect.clear();
          for (auto* x : zt::inner_all(rec, rays, *fan)) w.expect.push_back(x);
          for (auto* x : zt::inner_all(rec, sweeps, *fan)) w.expect.push_back(x);
          std::sort(w.expect.begin(), w.expect.end(),
                    [&](auto* x, auto* y) { return zt::idx(rec, x->pre) < zt::idx(rec, y->pre); });
          const ts::Call* fb = nullptr;  // the frame's fallback (0x11512e0), the last one before the context
          for (auto& x : fallbacks)
            if (zt::idx(rec, x.pre) < zt::idx(rec, c.pre)) fb = &x;
          if (fb) seed(*fb);
          RecPoints pts;
          pts.call = zt::inner(rec, cones, *fan);
          pts.frame = c.frame;
          um.zip_points += pts.call && al(pts.call);
          NoLedges noLedges;
          z.target(f, w, pts, {nullptr, 0, &noLedges, nullptr, 0});
          tg.eq_u32((uint32_t)w.expect.size(), 0, "fan queries the host did not issue", c.frame);
          const TargetingCtx& t = z.targeting();
          const uint8_t* raw = (const uint8_t*)&t;
          auto want = c.post_dump("ctx");
          // +0x249..+0x24b are never written, and the plane only on frames with +0x235/+0x237/+0x238: the game's
          // context starts as uncleared heap memory.
          tg.eq_bytes({raw + (0x234 - 0x40), 0x15}, want.subspan(0x234 - 0x214, 0x15), "context flags", c.frame);
          if (t.f235 || t.f238) tg.eq_bytes({raw + (0x214 - 0x40), 0x18}, want.subspan(0, 0x18), "plane", c.frame);
          tg.eq_bytes({raw + (0x22c - 0x40), 8}, want.subspan(0x22c - 0x214, 8), "+0x22c config", c.frame);
          if (numeric) {
            um.numeric++;
            auto head = c.post_dump("head");
            tg.eq_bytes({raw + (0x54 - 0x40), 0x148 - 0x54}, head.subspan(0, 0x148 - 0x54), "head", c.frame);
            tg.eq_bytes({raw + (0x148 - 0x40), 0x1a8 - 0x148}, head.subspan(0x148 - 0x54, 0x1a8 - 0x148),
                        "+0x148 velocity, stick", c.frame);
            tg.eq_bytes({raw + (0x1b4 - 0x40), 0x200 - 0x1b4}, head.subspan(0x1b4 - 0x54, 0x200 - 0x1b4),
                        "+0x1b4 sides, stick magnitude, component values", c.frame);
            auto tail = c.post_dump("tail");
            if (!floor_actor) tg.eq_bytes({raw + (0x200 - 0x40), 8}, tail.subspan(0, 8), "+0x200 height", c.frame);
            if (!lock_held) tg.eq_bytes({raw + (0x250 - 0x40), 3}, tail.subspan(0x50, 3), "+0x250 locks", c.frame);
            tg.eq_bytes({raw + (0x25c - 0x40), 8}, tail.subspan(0x5c, 8), "+0x25c timer", c.frame);
          }
          zt::eq_vec(tg, t.aim, zt::vec(aim->post_dump("aim")), "aim", c.frame);
          ZipEntry we = zt::load<ZipEntry>(fan->post_dump("fb"));
          if (we.type == 0x12 || zt::load<TargetingFlags>(fan->post_dump("flags")).zip_comp) um.zip_comp++;
          const ZipEntry* ge = z.entry();
          tg.eq_u32(ge != nullptr, we.valid != 0, "entry valid", c.frame);
          if (ge && we.valid) {
            zt::eq_vec(tg, ge->target, we.target, "entry target", c.frame);
            zt::eq_vec(tg, ge->left, we.left, "entry left", c.frame);
            zt::eq_vec(tg, ge->right, we.right, "entry right", c.frame);
            tg.eq_u32(ge->has_l | ge->has_r << 8, we.has_l | we.has_r << 8, "entry sides", c.frame);
          }
          nframes++;
          break;
        }
      }
    }
  }
  std::printf("targeting frames %llu, starts %llu, zip checks %llu (exits %llu), motion frames %llu, platform "
              "callbacks %llu\n",
              (unsigned long long)nframes, (unsigned long long)nstart, (unsigned long long)nzip,
              (unsigned long long)nexit, (unsigned long long)nmotion, (unsigned long long)nplatform);
  std::printf("camera re-aims %llu, camera exits %llu, stick locks %llu\n", (unsigned long long)RecCamera::reaims,
              (unsigned long long)RecCamera::exits, (unsigned long long)RecHost::nlocks);
  std::printf("recorded predecessor graph writes %llu\n", (unsigned long long)graphInputs);
  std::printf("captured aim entries %llu, frame updates %llu, facing bases changed %llu\n",
              (unsigned long long)aimEntries, (unsigned long long)aimFrames, (unsigned long long)aimRotations);
  std::printf("captured traversal dodge driver entries %llu\n", (unsigned long long)dodgeEntries);
  std::printf("entry graph snapshots %llu, legacy entries without snapshots %llu (mismatches retained)\n",
              (unsigned long long)entryGraphs, (unsigned long long)legacyEntryGraphs);
  std::printf("vf129 calls %llu (perch records %llu, slings %llu, perch zip points %llu); slings started from the "
              "recorded td %llu\n",
              (unsigned long long)ncrest, (unsigned long long)rc_records, (unsigned long long)nsling,
              (unsigned long long)rc_points,
              (unsigned long long)nsling_td);
  std::printf("recorded, not produced by the GTA host yet: context macro bits %llu, aim assist %llu, tracker state "
              "%llu, mover mode 1 %llu, slingshot aim %llu, mover plane %llu, mover wall contact %llu, zip points %llu, "
              "AirTrick2 driver %llu frames, zip lockouts %llu; entry camera modes %llu, zips attached to an entity "
              "%llu\n",
              (unsigned long long)um.macro, (unsigned long long)um.aim_assist, (unsigned long long)um.tracker,
              (unsigned long long)um.m716, (unsigned long long)um.cam68, (unsigned long long)um.mover_plane,
              (unsigned long long)um.contact, (unsigned long long)um.zip_points, (unsigned long long)um.comp,
              (unsigned long long)um.lockout, (unsigned long long)um.camera, (unsigned long long)nattach);
  std::printf("context head/tail checked on %llu frames; ability lock held %llu, height actor %llu, beam exit skips "
              "%llu\n",
              (unsigned long long)um.numeric, (unsigned long long)um.lock, (unsigned long long)um.floor,
              (unsigned long long)um.skip);
  std::printf("engine RNG moved by other systems before %llu fallbacks\n", (unsigned long long)um.rng_moved);
  std::printf("water hits %llu, unmodelled inputs: hit entity ids %llu, no HTM %llu, "
              "volume heights %llu, state classes %llu, manager args %llu, zip point components %llu\n",
              (unsigned long long)um.water, (unsigned long long)um.entity, (unsigned long long)um.htm,
              (unsigned long long)um.volume,
              (unsigned long long)um.state_class, (unsigned long long)um.mgr_args,
              (unsigned long long)um.zip_comp);
  return q.report() | st.report() | zp.report() | tg.report() | aim.report();
}
