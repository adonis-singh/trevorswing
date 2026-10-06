// GTA host web wings (gta/plugin/src/msm2host/wings.{h,cpp}), built for Linux and chained over each recorded
// session: one HostWings runs every glide of the session in recording order, start() at each recorded
// TransitionWingsuitGlide 0x1120960 (the TM from the recording) and enter(), then per glide frame check() (with OnExit),
// update() and issue(), on its own driver from the tuning snapshot (tools/wings_tuning.py). Its configs, perks (the
// host's default perk set "save"), clip data, settings, ability table, volumes, slipstream and TM writes are the host's own; the WingsHost
// side (input, anim graph phase/pending/clip variant, air state, dropoff hunter, swing tracker, exit states), the
// TM after each HTM input update 0x113d250 (verified as abilities_tm_input) and the live TM regions (+0x760..+0x804
// at the update, +0x7c0..+0x808 at the check) come from the recording. MSM2 allocates the driver per glide: each
// enter() starts from the recorded pre-OnEnter object. Exits to states the host does not have are counted, and so are
// glides whose setup config changes (a wingsuit volume) or that find an updraft volume (comparison resumes at the next
// glide). Each sweep the host issues is checked against the game's sweep at that slot and answered with the result
// the game's collider read for it in the next frame. Compared: the start results and TM, the driver after each call (pointer and
// handle words masked), and the motion. Reads the tuning snapshot data/gta/tuning/wings.twt.
#include <algorithm>
#include <array>
#include <bit>
#include <deque>
#include <map>
#include <optional>

#include "web_wings_rec.h"
#include "wings.h"

using namespace wwrec;
namespace st_ = msm2::state;

namespace {

// Driver words the host cannot share with MSM2: engine pointers, sweep and shake handles.
void mask(WingsuitGlideLocal& got, std::span<const uint8_t> want) {
  auto copy = [&](uint32_t o, uint32_t n) { std::memcpy(got.b + o, want.data() + o, n); };
  copy(0x0, 8);              // vtable
  copy(0x10, 8);             // actor
  copy(0xe9, 1);             // transition id byte (OnEnter data +0x21, set by the state machine)
  copy(0x100, 1);            // the same byte
  copy(0x28, 4);             // engine handles, replaced between glide calls outside the glide's functions
  copy(0x34, 4);
  copy(0x110, 0x28);         // HTM, camera manager, ..., hero pointer cache, button cache
  copy(0x140, 0x74);         // collider sweep handles (21 look-ahead + 8 side)
  copy(0x140 + 0x78, 8);     // collider driver pointer
  copy(0x508, 0x10);         // config pointers H, S
  copy(0x818, 4);            // glide shake handle
}

struct Hit {
  uint64_t frame;
  bool any;
  Vec3 pos, normal;
};

// Results the game's collider read, by handle, in recording order (slot call order of 0x146d3b0).
std::map<uint32_t, std::deque<Hit>> probe_results(const st::Tree& tree) {
  std::map<uint32_t, std::deque<Hit>> m;
  std::vector<int> order;
  for (int k = 0; k < 21; k++) order.push_back(k);
  for (int k = 0; k < 4; k++)
    for (int s = 0; s < 2; s++) order.push_back(21 + s * 4 + k);
  for (auto* c : tree.calls("ww_coll")) {
    auto in = c->pre_dump("coll"), out = c->post_dump("coll");
    std::vector<const st::Node*> gets;
    for (auto* k : c->kids)
      if (k->name() == "ww_getres") gets.push_back(k);
    if (gets.size() != order.size()) std::abort();
    for (size_t i = 0; i < order.size(); i++) {
      const int slot = order[i];
      const uint32_t ho = slot < 21 ? slot * 4 : 0x54 + (slot - 21) / 4 * 0x10 + (slot - 21) % 4 * 4;
      const uint32_t h = st::load<uint32_t>(in, ho);
      if (st::load<uint32_t>(gets[i]->pre_dump("h")) != h) std::abort();
      if (h == 0xffff) continue;
      const uint32_t s = slot < 21 ? 0 : (slot - 21) / 4, j = slot < 21 ? slot : (slot - 21) % 4;
      const uint32_t pos = slot < 21 ? 0xd4 + j * 12 : 0x2ec + s * 0x30 + j * 12;
      const uint32_t nrm = slot < 21 ? 0x1d0 + j * 12 : 0x34c + s * 0x30 + j * 12;
      m[h].push_back({c->frame, gets[i]->post_regs().rax != 0, st::load<Vec3>(out, pos), st::load<Vec3>(out, nrm)});
    }
  }
  return m;
}

struct RecWorld final : msm2host::World {
  ts::Checker& chk;
  std::map<uint32_t, std::deque<Hit>> results;
  const st::Node* issue = nullptr;
  size_t next = 0;
  uint64_t unread = 0, hits = 0;
  RecWorld(ts::Checker& c, std::map<uint32_t, std::deque<Hit>> r) : chk(c), results(std::move(r)) {}

  void gather(Vec3, float, std::vector<msm2host::Volume>&) override { std::abort(); }
  bool ray(Vec3, Vec3, msm2host::RayHit&) override { std::abort(); }
  Mat4 entityTransform(int) override { std::abort(); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override { std::abort(); }
  bool sweep(Vec3 a, Vec3 b, float radius, msm2host::RayHit& hit) override {
    size_t seen = 0;
    const st::Node* k = nullptr;
    for (auto* s : issue->kids)
      if (s->name() == "ww_sweep" && seen++ == next) k = s;
    if (!k) {
      chk.eq_u32(1, 0, "host issues a sweep the game did not", issue->frame);
      return false;
    }
    next++;
    auto eq = [&](const char* what, const void* got, std::span<const uint8_t> rec, size_t n) {
      chk.eq_bytes({static_cast<const uint8_t*>(got), n}, rec.subspan(0, n), what, issue->frame);
    };
    eq("sweep_from", &a, k->pre_dump("from"), 12);
    eq("sweep_to", &b, k->pre_dump("to"), 12);
    eq("sweep_radius", &radius, k->pre_dump("rad"), 4);
    auto& q = results[st::load<uint32_t>(k->post_dump("h"))];
    while (!q.empty() && q.front().frame <= issue->frame) q.pop_front();
    if (q.empty() || q.front().frame != issue->frame + 1) {
      unread++;
      return false;
    }
    const Hit r = q.front();
    q.pop_front();
    if (!r.any) return false;
    hits++;
    hit = {r.pos, r.normal, 0.0f, 0, false};
    return true;
  }
  bool capsuleCast(msm2host::Vec3, msm2host::Vec3, float, msm2host::Vec3, msm2host::RayHit&) override { std::abort(); }
  void overlap(msm2host::Vec3, float, std::vector<msm2host::RayHit>&) override { std::abort(); }
};

// The WingsHost side answered from the recorded call being replayed.
struct RecHost final : msm2host::WingsHost {
    // The test set has no water (record_testset.py fails a session whose hero swims).
    bool swim(uint32_t, bool, const uint8_t*) override { return false; }
  FrameEnv* fe = nullptr;       // ww_update, ww_check or ww_enter
  FrameEnv* xfe = nullptr;      // ww_exit
  TransitionEnv* te = nullptr;  // ww_transition (during start())
  EnterEnv* ee = nullptr;
  CheckEnv* ce = nullptr;

  float axis(uint32_t action, float dz) override { return fe->Axis(action, dz); }
  bool pressed(uint32_t action, float buffer) override {
    return te ? te->ButtonPressed(action, buffer) : fe->ButtonPressed(action, buffer);
  }
  // 0x1139290's ActionDown: the recorded 0x1139290 result (the host evaluated ae6/ae5 first).
  bool down(uint32_t action, bool downOnly) override {
    if (te) {
      if (!downOnly) std::abort();
      return te->ButtonHeld(action);
    }
    if (action != 0xcd07a28 || downOnly) std::abort();
    return FrameEnv::ret_bool(fe->frame_next("ww_tm1139290"));
  }
  // The variant the recorded 0x143d2a0 got from the anim graph.
  size_t clipVariant(uint32_t clip, std::span<const WingsFrameEnv::AnimClip> variants) override {
    const WingsFrameEnv::AnimClip* r = fe->AnimRequest(clip, 0.0f);
    if (!r) std::abort();
    auto bits = [](float x) { return std::bit_cast<uint32_t>(x); };
    for (size_t i = 0; i < variants.size(); i++) {
      const auto& v = variants[i];
      if (bits(v.rate) == bits(r->rate) && bits(v.length) == bits(r->length) &&
          bits(v.exit_phase) == bits(r->exit_phase) && bits(v.range820) == bits(r->range820) && v.vars == r->vars &&
          v.vars_id == r->vars_id && (!v.vars || bits(v.vars_f) == bits(r->vars_f)))
        return i;
    }
    return variants.size();
  }
  // The glide's graph writes go to the recorded graph; OnEnter's reads take the recorded path (GraphInGlide false, as
  // the test's glides all enter from another class).
  uint32_t graphRequest(uint32_t, float) override { return 0; }
  void graphSpeed(float) override {}
  void graphVar(uint32_t, float) override {}
  float graphVarGet(uint32_t) override { std::abort(); }
  bool graphInGlide() override { return false; }
  void graphReset() override {}
  void graphPinTag(uint32_t, uint32_t, bool) override {}
  void consume(uint32_t action) override {
    if (te) return te->ConsumeButton(action);
    if (uint32_t(xfe->frame_next("fd_1056b90").pre_regs().rdx) != action) std::abort();
  }
  bool divePressed() override { return fe->DivePressed(); }
  bool floorPoint(const Vec3& from, Vec3* hit) override { return fe->FloorPoint(from, hit); }
  bool dropoffNear(float a, float b) override { return te->NearGround(a, b); }
  int airState() override { return te->AirState(); }
  float airStateTime() override { return te->AirStateTime(); }
  float airStateAirTime() override { return te->AirStateAirTime(); }
  // TimeInPhase 0x3673d20 and the graph phase 0x28cc750 are one value; take whichever the game called next.
  float graphPhase() override {
    const st::Node* first = nullptr;
    std::map<std::string, size_t> at;
    for (const char* n : {"ww_phase", "ww_graphq"}) at[n] = fe->fcur.count(n) ? fe->fcur[n] : 0;
    std::map<std::string, size_t> seen;
    auto visit = [&](const st::Node* k) {
      if (first || (k->name() != "ww_phase" && k->name() != "ww_graphq")) return;
      if (seen[k->name()]++ == at[k->name()]) first = k;
    };
    for (auto* k : fe->up.kids) {
      visit(k);
      for (auto* g : k->kids) visit(g);
    }
    if (!first) {
      std::fprintf(stderr, "frame %llu: graph phase read but none recorded\n", (unsigned long long)fe->up.frame);
      std::abort();
    }
    return fe->frame_next(first->name().c_str()).post_regs().xmm_f(0);
  }
  bool graphPending() override { return fe->GraphPending(); }
  bool graphBlending() override { return fe->GraphBlending(); }
  bool graphNearEnd(float w) override { return fe->GraphNearEnd(w); }
  void swingEnd() override { ee->SwingEnd(); }
  void fallMomentum(float a, float b, float c) override { fe->FallMomentum(a, b, c); }
  void aeroReward(float a, float b, float c) override { fe->FallMomentumBoost(a, b, c); }
  void swingCarry(float* a, float* b, float* rate) override { ee->SwingCarry(a, b, rate); }
  void swingHandoff(float carry, bool) override {
    xfe->same_f("swing_carry", carry, xfe->frame_next("ww_swhand").pre_regs().xmm_f(1));
  }
  bool landingEnabled() override { return ce->LandingEnabled(); }
  bool landingIdle(float t, float x) override { return ce->LandingIdle(t, x); }
  void landingPredict(float t, float x) override { ce->LandingPredict(t, x); }
  void cameraLeveling(const camera::CameraSettleDesc&) override {}  // abilities_wings_leveling checks it
  // Camera shakes, the heading hint and the target blender go to the host camera (driver +0x818 is masked).
  uint32_t shakeSpawn(uint64_t) override { return 1; }
  void shakeScale(uint32_t, float, float) override {}
  void shakeStop(uint32_t, float) override {}
  void cameraHeading(const Vec3&) override {}
  void cameraHeadingClear() override {}
  void blenderHold(float) override {}
  void blenderHoldEnd(float) override {}
  bool swing() override { return ce->Swing(); }
  bool jump() override { return ce->Jump(); }
  bool webZip(uint32_t flags) override { return ce->WebZipEarly(flags); }
  bool fall(const Vec3& vel, uint32_t hash, uint32_t hashC, bool flag) override {
    return ce->Fall(vel, hash, hashC, flag);
  }
  bool landIdle(const WingsLandIdle& r) override { return ce->RequestLandIdle(r); }
  bool land(const WingsLand& r) override { return ce->RequestLand(r); }
};

const st::Node* kid(const st::Node& c, const char* name) {
  for (auto* k : c.kids)
    if (k->name() == name) return k;
  return nullptr;
}

void clocks(msm2host::WingsFrame& f, const st::Node& c) {
  const auto clk = st::load<st_::ActorClock>(c.pre_dump("actor"), 0x90);
  const double g = st::load<double>(c.pre_dump("clock"));
  f.now = st_::ActorTime(clk, g);
  f.gameTime = g;
  f.dt = st::load<double>(c.pre_dump("clock"), 0x8);
  f.inputDt = st::load<double>(c.pre_dump("clock"), 0x20);
}

Mat4 identity() {
  Mat4 m{};
  m.r[0].x = m.r[1].y = m.r[2].z = m.r[3].w = 1.0f;
  return m;
}

// HTM slots the host declines (the states are not in the host); the glide exit the game took through one of them.
const char* unhosted_exit(const st::Node& check) {
  static const std::pair<const char*, const char*> slots[] = {
      {"ww_tm7a0", "+0x7a0"},          {"ww_tmstop", "WingsuitStop"},       {"fn_110c8a0", "WebLineFire"},
      {"TM_TransitionSwingCorner", "SwingCorner"}, {"ww_airtrick", "AirTrick"},
      {"fn_11210b0", "Drag"},          {"fn_1110150", "LedgeGrab"},         {"TM_TransitionWallRun", "WallRun"},
      {"fn_112ede0", "Swim"},          {"fn_1130c50", "Pickup"},            {"fn_110dd50", "WebYank"},
      {"ww_tm668", "WallGrasp"},       {"fn_1107910", "PowerJump"},         {"fn_11076e0", "VenomDash"}};
  for (auto& [hook, state] : slots)
    if (auto* k = kid(check, hook); k && (k->post_regs().rax & 0xff)) return state;
  return nullptr;
}

[[noreturn]] void die(const char* why, uint64_t frame) {
  std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, why);
  std::abort();
}
void compare_masked(ts::Checker& chk, const char* what, const WingsuitGlideLocal& d, std::span<const uint8_t> want,
                    uint64_t frame) {
  WingsuitGlideLocal got = d;
  mask(got, want);
  compare(chk, what, got, want, frame);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  const std::string tuning = std::string(argv[1]) + "/../gta/tuning/wings.twt";
  ts::set_game_mxcsr();
  st::SessionChecks all{"abilities_wings_host"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("ww_ssmreq")) {
      std::printf("%s: no glide entry hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    st::Tree tree(rec, {"ww_update",  "ww_cfg",       "ww_boost",  "ww_ddrag",   "ww_aero",    "ww_updraft",
                        "ww_steer",   "ww_pitch",     "ww_coll",   "ww_input",   "ww_updpush", "ww_impact",
                        "ww_view",    "ww_look",      "ww_pose",   "ww_strafe",  "ww_anim",    "ww_wind",
                        "ww_slip",    "ww_swexit",    "ww_1440a10", "ww_intens", "ww_divemom", "ww_perkdata",
                        "ww_perkdata2", "ww_updvol",  "cam_matrix", "ww_axis",    "ww_floor",   "ww_rolllock",
                        "ww_rollin",  "ww_invy",      "ww_invx",   "ww_phase",   "ww_viewvol", "ww_pushvol",
                        "ww_slipsample", "ww_move",   "ww_event",  "ww_animreq", "ww_dodge",   "ww_dodgestart",
                        "ww_button",  "ww_range",     "ww_stclock", "ww_graphq", "ww_graph2",  "ww_graph3",
                        "ww_tm1139290", "ww_travcfg", "ww_reward1",
                        "ww_reward2", "ww_swingcfg", "ww_fallmom", "ww_mom2", "ww_windsrc", "ww_graphset", "ww_1438780",
                        "ww_issue", "ww_sweep", "ww_getres", "ww_enter", "GetGameSetting", "fn_f2fcd0",
                        "anim_instance", "anim_restart", "anim_iflag2", "anim_getvar", "ww_swcarry", "ww_shake",
                        "ww_fastfx", "ww_exit", "cmapi_1062330", "fd_1056b90", "ww_swhand", "ww_check",
                        "ww_assist", "ww_stsince", "fn_f2fcf0", "ww_tm7a0", "TM_TransitionSwing", "ww_tmstop",
                        "zip_tm_webzip", "fn_110c8a0", "TM_TransitionSwingCorner", "ww_airtrick",
                        "TM_TransitionJump", "fn_11210b0", "fn_1110150", "TM_TransitionWallRun", "fn_112ede0",
                        "fn_1130c50", "fn_110dd50", "ww_tm668", "fn_1107910", "fn_11076e0", "TM_TransitionFall",
                        "fn_f30f70", "fn_f37b80", "fn_f2f010", "hero_request_transition", "ww_intest",
                        "ww_transition", "ww_setting", "ww_btntap", "ww_btnheld", "ww_findcomp", "ww_findcomp2",
                        "ww_timein", "ww_nearground", "ww_ssmreq", "ti_update"});
    ts::Checker chk{"abilities_wings_host " + st::session_name(dir)};
    std::vector<const st::Node*> seq;
    for (const char* n : {"ww_transition", "ww_enter", "ww_check", "ww_update", "ww_exit", "ww_issue", "ti_update"})
      for (auto* c : tree.calls(n)) seq.push_back(c);
    std::sort(seq.begin(), seq.end());  // tree nodes are stored in record order
    msm2host::HostWings host(tuning);
    RecWorld world(chk, probe_results(tree));
    RecHost rh;
    st_::TransitionManager tm{};
    const WingsuitGlideLocal none{};
    bool gliding = false;
    std::map<std::string, int> unhosted;
    int starts = 0, entered = 0, with_vel = 0, checks = 0, exits = 0, updates = 0, issues = 0,
        skipped_enters = 0, volume_glides = 0, updraft_glides = 0;
    uint64_t glide_setup = 0;
    WingsuitGlideLocal want_issue{};
    for (size_t i = 0; i < seq.size(); i++) {
      const st::Node& c = *seq[i];
      const std::string& n = c.name();
      const st::Node* after = i + 1 < seq.size() ? seq[i + 1] : nullptr;
      if (n == "ww_transition") {
        const auto& R = c.pre_regs();
        if (R.r8) {
          with_vel++;
          continue;
        }
        tm = st::load<st_::TransitionManager>(c.pre_dump("tm"));
        const bool rec_r = (c.post_regs().rax & 0xff) != 0;
        const st::Node* en = rec_r && after && after->name() == "ww_enter" ? after : nullptr;
        if (rec_r && !en) die("start succeeded but no ww_enter follows", c.frame);
        msm2host::WingsFrame f{};
        f.mover = c.pre_dump("mover").data();
        f.tracker3f8 = st::load<float>(c.pre_dump("trk"));
        if (auto* q = kid(c, "ww_ssmreq")) f.moverVel = st::load<Vec3>(q->pre_dump("data"), 0x28);
        f.camera = identity();
        f.xf = identity();
        FrameEnv tfe(c, rec.image_base, none, {}, chk);
        TransitionEnv te(c, tfe, chk);
        std::optional<FrameEnv> efe;
        std::optional<EnterEnv> ee;
        if (en) {
          clocks(f, *en);
          f.xf = st::load<Mat4>(en->pre_dump("xform"));
          f.aero = st::load<float>(en->pre_dump("aero"));
          if (auto* k = kid(*en, "fn_f2fcd0")) f.trackerState = uint32_t(k->post_regs().rax);
          efe.emplace(*en, rec.image_base, st::load<WingsuitGlideLocal>(en->pre_dump("this")), en->post_dump("this"),
                      chk);
          ee.emplace(*en, *efe, chk);
          rh.fe = &*efe;
          rh.ee = &*ee;
        }
        rh.te = &te;
        float arg = 0.0f;
        if (R.r9) arg = st::load<float>(c.pre_dump("arg"));
        const bool r = host.start(tm, uint32_t(R.rdx), R.r9 ? &arg : nullptr, st::load<uint32_t>(c.pre_dump("stk"), 0x28),
                                  f, rh);
        rh.te = nullptr;
        chk.eq_u32(uint32_t(r), uint32_t(rec_r), "start result", c.frame);
        chk.eq_bytes({reinterpret_cast<const uint8_t*>(&tm), sizeof tm}, c.post_dump("tm").subspan(0, sizeof tm),
                     "start tm", c.frame);
        starts++;
        if (r && en) {
          // MSM2 allocates the driver per glide; what OnEnter does not write is the allocation's old content.
          host.setDriver(st::load<WingsuitGlideLocal>(en->pre_dump("this")));
          if (auto* q = kid(c, "ww_ssmreq")) {
            // Word 0: tag of the game's request constructor. +0x1d..+0x20: not written by TransitionData_InitBase
            // 0x3674cd0 (stack contents in the recording).
            std::array<uint8_t, 0x48> got, want;
            std::memcpy(got.data(), host.request().b, got.size());
            std::memcpy(want.data(), q->pre_dump("data").data(), want.size());
            for (auto* r : {&got, &want}) {
              std::fill_n(r->begin(), 4, 0);
              std::fill_n(r->begin() + 0x1d, 4, 0);
            }
            chk.eq_bytes(got, want, "glide request", c.frame);
          }
          host.enter(f, rh);
          compare_masked(chk, "enter", host.driver(), en->post_dump("this"), en->frame);
          entered++;
          gliding = true;
          glide_setup = 0;
          i++;
        }
        continue;
      }
      if (n == "ww_enter") {  // entered without a hosted start
        skipped_enters++;
        gliding = false;
        continue;
      }
      if (!gliding) continue;
      // HTM input update 0x113d250 (abilities_tm_input): the TM bytes the glide wrote must be what the game's
      // update starts from; its result is the recorded one.
      if (n == "ti_update") {
        auto pre = c.pre_dump("tm");
        const auto* h = reinterpret_cast<const uint8_t*>(&tm);
        for (auto [o, len] : {std::pair{0xae0u, 4u}, {0xae4u, 1u}, {0xae6u, 1u}, {0xaecu, 4u}, {0xb1du, 1u}})
          chk.eq_bytes({h + o, len}, pre.subspan(o, len), "glide tm write", c.frame);
        auto post = c.post_dump("tm");
        std::memcpy(&tm, post.data(), std::min(sizeof tm, post.size()));
        continue;
      }
      if (n == "ww_update") {
        // S (+0x510) is reloaded by 0x107e260 each update: a wingsuit volume at the hero's position (0x14533d0)
        // replaces the default config. Los Santos has none, so the host keeps the default and the glide is left.
        const uint64_t setup = st::load<uint64_t>(c.post_dump("this"), 0x510);
        if (!glide_setup) glide_setup = setup;
        if (setup != glide_setup) {
          volume_glides++;
          gliding = false;
          continue;
        }
        // An updraft volume (0x143b1f0 resolves its handle into +0x5d0) is authored MSM2 content too.
        if (st::load<uint32_t>(c.post_dump("this"), 0x5d0)) {
          updraft_glides++;
          gliding = false;
          continue;
        }
        auto in = kid(c, "ww_input");
        if (!in) die("glide update without ww_input", c.frame);
        auto tmr = in->pre_dump("tm");
        std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0x760, tmr.data(), 0xa4);
        msm2host::WingsFrame f{};
        clocks(f, c);
        chk.eq_f32(float(f.dt), c.pre_regs().xmm_f(1), "update dt", c.frame);
        f.mover = c.pre_dump("mover").data();
        f.moverVel = st_::MoverVelocity(st::load<st_::MoverStandard>(c.pre_dump("mover")), true);
        f.aero = st::load<float>(c.pre_dump("aero"));
        f.xf = st::load<Mat4>(in->pre_dump("xform"));
        f.camera = identity();
        for (auto* k : c.kids)
          for (auto* g : k->kids)
            if (g->name() == "cam_matrix") f.camera = st::load<Mat4>(g->post_dump("m"));
        FrameEnv fe(c, rec.image_base, st::load<WingsuitGlideLocal>(c.pre_dump("this")), c.post_dump("this"), chk);
        rh.fe = &fe;
        const auto m = host.update(f, rh);
        rh.fe = nullptr;
        compare_masked(chk, "update", host.driver(), c.post_dump("this"), c.frame);
        if (auto* s = kid(c, "ww_slip"))
          if (auto* mv = kid(*s, "ww_move")) {
            fe.same_vec("motion_disp", m.disp, mv->pre_dump("disp"));
            fe.same_vec("motion_facing", m.facing, mv->pre_dump("facing"));
          }
        want_issue = st::load<WingsuitGlideLocal>(c.post_dump("this"));
        updates++;
        continue;
      }
      if (n == "ww_issue") {
        world.issue = &c;
        world.next = 0;
        host.issue(st::load<Mat4>(c.pre_dump("xform")), world);
        auto out = c.post_dump("coll");
        std::memcpy(want_issue.b + 0x140, out.data(), out.size());
        compare_masked(chk, "issue", host.driver(), {want_issue.b, sizeof want_issue.b}, c.frame);
        issues++;
        continue;
      }
      if (n == "ww_check") {
        auto tmr = c.pre_dump("tm");
        std::memcpy(reinterpret_cast<uint8_t*>(&tm) + 0x7c0, tmr.data(), 0x48);
        const st::Node* ex = after && after->name() == "ww_exit" ? after : nullptr;
        msm2host::WingsFrame f{};
        clocks(f, c);
        f.mover = c.pre_dump("mover").data();
        if (auto* k = kid(c, "fn_f2fcf0")) f.heroGravity = k->post_regs().xmm_f(0);
        FrameEnv fe(c, rec.image_base, st::load<WingsuitGlideLocal>(c.pre_dump("this")), c.post_dump("this"), chk);
        CheckEnv ce(c, fe, chk);
        std::optional<FrameEnv> xfe;
        if (ex) xfe.emplace(*ex, rec.image_base, st::load<WingsuitGlideLocal>(ex->pre_dump("this")),
                            ex->post_dump("this"), chk);
        rh.fe = &fe;
        rh.ce = &ce;
        rh.xfe = ex ? &*xfe : nullptr;
        const bool r = host.check(f, rh);
        rh.fe = nullptr;
        rh.ce = nullptr;
        rh.xfe = nullptr;
        if (!r && ex) {
          const char* to = unhosted_exit(c);
          if (!to) die("game exits the glide, the host does not", c.frame);
          unhosted[to]++;
          gliding = false;
          i++;
          continue;
        }
        if (r && !ex) die("host exits the glide, the game does not", c.frame);
        chk.eq_u32(uint32_t(r), uint32_t(c.post_regs().rax & 0xff), "check result", c.frame);
        compare_masked(chk, ex ? "exit" : "check", host.driver(), (ex ? *ex : c).post_dump("this"), c.frame);
        checks++;
        if (ex) {
          exits++;
          gliding = false;
          i++;
        }
        continue;
      }
    }
    std::printf("%s: %d starts (%d entered, %d with a velocity argument not hosted), %d enters without a start, "
                "%d updates, %d issues (%llu hits, %llu never read), %d checks, %d exits\n",
                st::session_name(dir).c_str(), starts, entered, with_vel, skipped_enters, updates, issues,
                (unsigned long long)world.hits, (unsigned long long)world.unread, checks, exits);
    for (auto& [state, n] : unhosted)
      std::printf("  %d exits to %s (not in the host)\n", n, state.c_str());
    if (volume_glides)
      std::printf("  %d glides left at a wingsuit volume's setup config (not in Los Santos)\n", volume_glides);
    if (updraft_glides) std::printf("  %d glides left in an updraft volume (not in Los Santos)\n", updraft_glides);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
