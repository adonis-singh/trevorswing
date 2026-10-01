// Differential test of the web wings flight steps (port/abilities/web_wings.cpp): every recorded call of a
// ported step is replayed from its pre-state (driver `this`, 0x838 bytes) with the configs, perk components
// and time in state of the enclosing update 0x143fbe0, and the driver must end bit-identical.
#include <functional>

#include "web_wings_rec.h"

using namespace msm2;
using namespace msm2::abilities;
using namespace wwrec;

namespace {

// Updraft calls with a live volume handle, a volume found by the lookup, or a nonzero updraft state.
bool in_volume(const st::Node& c, const WingsuitGlideLocal& pre) {
  if (pre.get<uint32_t>(0x5d0) >> 20 || pre.get<uint32_t>(0x5d8) != 0) return true;
  for (auto* k : c.kids)
    if (k->name() == "ww_updvol" && k->post_regs().rax != 0) return true;
  return false;
}

using Step = std::function<void(WingsuitGlideLocal&, const Frame&, float, Env&)>;

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"abilities_web_wings"};
  const std::map<std::string, Step> steps = {
      {"ww_boost", [](WingsuitGlideLocal& d, const Frame& f, float h, Env& e) { WingsDiveBoost(d, f.S, h, e); }},
      {"ww_ddrag", [](WingsuitGlideLocal& d, const Frame& f, float h, Env&) { WingsDeployDrag(d, f.H, h); }},
      {"ww_aero", [](WingsuitGlideLocal& d, const Frame& f, float h, Env& e) { WingsAero(d, f.S, f.H, h, e); }},
      {"ww_updraft", [](WingsuitGlideLocal& d, const Frame&, float, Env& e) { WingsUpdraft(d, e); }},
      {"ww_steer", [](WingsuitGlideLocal& d, const Frame& f, float h, Env& e) { WingsSteer(d, f.S, h, e); }},
      {"ww_pitch", [](WingsuitGlideLocal& d, const Frame& f, float h, Env&) { WingsPitch(d, f.S, h); }},
      {"ww_strafe", [](WingsuitGlideLocal& d, const Frame& f, float dt, Env&) { WingsStrafe(d, f.S, dt); }},
      {"ww_look", [](WingsuitGlideLocal& d, const Frame&, float dt, Env& e) { WingsLook(d, dt, e); }},
      {"ww_divemom", [](WingsuitGlideLocal& d, const Frame& f, float dt, Env&) { WingsDiveMomentum(d, f.S, dt); }},
      {"ww_impact",
       [](WingsuitGlideLocal& d, const Frame& f, float dt, Env&) {
         Vec3 n;
         const bool c = mover_contact(*f.up, &n);
         WingsImpact(d, f.H, dt, c, n);
       }},
  };
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("ww_update")) {
      std::printf("%s: no web wings hooks in spec, skipped\n", dir.c_str());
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
                        "ww_timein", "ww_nearground", "ww_ssmreq"});
    const bool calls = rec.hook_by_name("ww_axis") != nullptr;
    const bool probes = rec.hook_by_name("ww_getres") != nullptr;
    if (!calls) std::printf("%s: no step callee hooks in spec, whole frames and engine-facing steps skipped\n", dir.c_str());
    if (!probes) std::printf("%s: no probe hooks in spec, whole frames, collider and probe issue skipped\n", dir.c_str());
    ts::Checker chk{"abilities_web_wings " + st::session_name(dir)};
    std::map<std::string, int> count, changed;
    g_owned.clear();
    int updates = 0, cfgs = 0, volume_calls = 0, pitch_cov[3] = {}, frames = 0, frames_vol = 0;
    for (auto* up : tree.calls("ww_update")) {
      Frame f;
      f.up = up;
      f.H = st::load<HeroWingsuitConfig>(up->post_dump("H"));
      f.S = st::load<WingsuitSetupConfig>(up->post_dump("S"));
      updates++;
      {
        bool vol = false;
        for (auto* c : up->kids)
          if (c->name() == "ww_updraft" && in_volume(*c, st::load<WingsuitGlideLocal>(c->pre_dump("this")))) vol = true;
        if (vol) {
          frames_vol++;
        } else if (calls && probes) {
          auto d = st::load<WingsuitGlideLocal>(up->pre_dump("this"));
          const auto pre = d;
          auto want = up->post_dump("this");
          d.set(0x508, st::load<uint64_t>(want, 0x508));
          d.set(0x510, st::load<uint64_t>(want, 0x510));
          FrameEnv env(*up, rec.image_base, pre, want, chk);
          WingsUpdate(d, f.H, f.S, st::load<float>(up->pre_dump("aero")), up->pre_regs().xmm_f(1), env);
          compare(chk, "ww_frame", d, want, up->frame);
          frames++;
        }
      }
      for (auto* c : up->kids) {
        if (probes && c->name() == "ww_coll") {
          auto d = st::load<WingsuitGlideLocal>(up->pre_dump("this"));
          auto in = c->pre_dump("coll"), out = c->post_dump("coll");
          const size_t n = in.size();
          std::memcpy(d.b + 0x140, in.data(), n);
          auto want = d;
          std::memcpy(want.b + 0x140, out.data(), n);
          FrameEnv env(*up, rec.image_base, st::load<WingsuitGlideLocal>(up->pre_dump("this")), up->post_dump("this"),
                       chk);
          env.start_at(*c);
          WingsCollide(d, env);
          compare(chk, "ww_coll", d, {want.b, sizeof want.b}, c->frame);
          count["ww_coll"]++;
          continue;
        }
        if (calls && (c->name() == "ww_input" || c->name() == "ww_updpush" || c->name() == "ww_view" ||
                      c->name() == "ww_slip" || c->name() == "ww_wind" || c->name() == "ww_intens" ||
                      c->name() == "ww_swexit" || c->name() == "ww_1440a10" || c->name() == "ww_pose" ||
                      c->name() == "ww_anim")) {
          auto d = st::load<WingsuitGlideLocal>(c->pre_dump("this"));
          const auto pre = d;
          const auto upPre = st::load<WingsuitGlideLocal>(up->pre_dump("this"));
          FrameEnv env(*up, rec.image_base, upPre, up->post_dump("this"), chk);
          env.start_at(*c);
          const float dt = c->pre_regs().xmm_f(1);
          if (c->name() == "ww_input") WingsInput(d, f.S, dt, env);
          else if (c->name() == "ww_updpush") WingsUpdraftPush(d, dt, env);
          else if (c->name() == "ww_view") WingsViewBasis(d, env);
          else if (c->name() == "ww_wind") WingsWind(d, env);
          else if (c->name() == "ww_intens") WingsIntensity(d, dt, env);
          else if (c->name() == "ww_pose") WingsPose(d, dt, env);
          else if (c->name() == "ww_anim") WingsAnim(d, f.H, f.S, dt, env);
          else if (c->name() == "ww_swexit") WingsSwingExit(d, dt, env);
          else if (c->name() == "ww_1440a10") WingsRewards(d, dt, env);
          else WingsMove(d, dt, env);
          compare(chk, c->name().c_str(), d, c->post_dump("this"), c->frame);
          count[c->name()]++;
          if (std::memcmp(pre.b, d.b, sizeof d.b) != 0) changed[c->name()]++;
          continue;
        }
        if (c->name() == "ww_cfg") {
          auto d = st::load<WingsuitGlideLocal>(c->pre_dump("this"));
          const auto pre = d;
          Env env(*up, *c, rec.image_base, pre);
          WingsAeroDragScale(d, f.S, st::load<float>(up->pre_dump("aero")), env);
          // The reload writes the config pointers; the port gets the configs as arguments.
          auto want = c->post_dump("this");
          d.set(0x508, st::load<uint64_t>(want, 0x508));
          d.set(0x510, st::load<uint64_t>(want, 0x510));
          compare(chk, "ww_cfg", d, want, c->frame);
          cfgs++;
          continue;
        }
        auto it = steps.find(c->name());
        if (it == steps.end()) continue;
        auto d = st::load<WingsuitGlideLocal>(c->pre_dump("this"));
        const auto pre = d;
        if (c->name() == "ww_updraft" && in_volume(*c, pre)) {
          volume_calls++;
          continue;
        }
        Env env(*up, *c, rec.image_base, pre);
        it->second(d, f, c->pre_regs().xmm_f(1), env);
        compare(chk, c->name().c_str(), d, c->post_dump("this"), c->frame);
        count[c->name()]++;
        if (std::memcmp(pre.b, d.b, sizeof d.b) != 0) changed[c->name()]++;
        if (c->name() == "ww_pitch") {
          const float y = pre.f(0x7e0), dz = f.S.f(0x158);
          pitch_cov[y > dz ? 0 : y < -dz ? 1 : 2]++;
        }
      }
    }
    int enters = 0;
    if (rec.hook_by_name("ww_swcarry"))
      for (auto* c : tree.calls("ww_enter")) {
        auto d = st::load<WingsuitGlideLocal>(c->pre_dump("this"));
        const auto pre = d;
        auto want = c->post_dump("this");
        for (uint32_t o : {0x508u, 0x510u, 0x140u + 0x78u}) d.set(o, st::load<uint64_t>(want, o));
        WingsEnterData a;
        std::memcpy(a.b, c->pre_dump("td").data(), sizeof a.b);
        const auto S = st::load<WingsuitSetupConfig>(c->post_dump("S"));
        FrameEnv fe(*c, rec.image_base, pre, want, chk);
        EnterEnv ee(*c, fe, chk);
        WingsEnter(d, a, S, st::load<float>(c->pre_dump("aero")), fe, ee);
        compare(chk, "ww_enter", d, want, c->frame);
        enters++;
      }
    std::printf("%s: %d enters\n", st::session_name(dir).c_str(), enters);
    int checks = 0, taken = 0;
    if (rec.hook_by_name("ww_tm7a0"))
      for (auto* c : tree.calls("ww_check")) {
        auto d = st::load<WingsuitGlideLocal>(c->pre_dump("this"));
        const auto pre = d;
        auto want = c->post_dump("this");
        FrameEnv fe(*c, rec.image_base, pre, want, chk);
        CheckEnv ce(*c, fe, chk);
        const bool r = WingsCheckTransitions(d, fe, ce);
        compare(chk, "ww_check", d, want, c->frame);
        chk.eq_u32(uint32_t(r), uint32_t(c->post_regs().rax & 0xff), "ww_check result", c->frame);
        checks++;
        taken += r;
      }
    std::printf("%s: %d transition checks (%d taken)\n", st::session_name(dir).c_str(), checks, taken);
    int exits = 0;
    if (rec.hook_by_name("ww_swhand"))
      for (auto* c : tree.calls("ww_exit")) {
        auto d = st::load<WingsuitGlideLocal>(c->pre_dump("this"));
        const auto pre = d;
        auto want = c->post_dump("this");
        FrameEnv fe(*c, rec.image_base, pre, want, chk);
        ExitEnv ee(*c, fe);
        WingsExit(d, fe, ee);
        compare(chk, "ww_exit", d, want, c->frame);
        exits++;
      }
    std::printf("%s: %d exits\n", st::session_name(dir).c_str(), exits);
    int intests = 0, intest_true = 0, transitions = 0, glides = 0;
    g_near = 0;
    if (rec.hook_by_name("ww_ssmreq")) {
      const WingsuitGlideLocal none{};
      for (auto* c : tree.calls("ww_intest")) {
        const auto tm = st::load<state::TransitionManager>(c->pre_dump("tm"));
        FrameEnv fe(*c, rec.image_base, none, {}, chk);
        TransitionEnv te(*c, fe, chk);
        const bool r = WingsInputTest(tm, (c->pre_regs().rdx & 0xff) != 0, te);
        chk.eq_u32(uint32_t(r), uint32_t(c->post_regs().rax & 0xff), "ww_intest result", c->frame);
        intests++;
        intest_true += r;
      }
      for (auto* c : tree.calls("ww_transition")) {
        auto tm = st::load<state::TransitionManager>(c->pre_dump("tm"));
        const auto& R = c->pre_regs();
        const Vec3 vel = R.r8 ? st::load<Vec3>(c->pre_dump("vel")) : Vec3{};
        const float arg = R.r9 ? st::load<float>(c->pre_dump("arg")) : 0.0f;
        FrameEnv fe(*c, rec.image_base, none, {}, chk);
        TransitionEnv te(*c, fe, chk);
        const bool r = WingsTransition(tm, uint32_t(R.rdx), R.r8 ? &vel : nullptr, R.r9 ? &arg : nullptr,
                                       st::load<uint32_t>(c->pre_dump("stk"), 0x28), te);
        chk.eq_bytes({reinterpret_cast<const uint8_t*>(&tm), sizeof tm}, c->post_dump("tm").subspan(0, sizeof tm),
                     "ww_transition tm", c->frame);
        chk.eq_u32(uint32_t(r), uint32_t(c->post_regs().rax & 0xff), "ww_transition result", c->frame);
        transitions++;
        glides += r;
      }
    }
    std::printf("%s: %d glide input tests (%d true), %d glide transitions (%d entered), %d dropoff queries\n",
                st::session_name(dir).c_str(), intests, intest_true, transitions, glides, g_near);
    int issues = 0;
    if (probes)
      for (auto* c : tree.calls("ww_issue")) {
        WingsuitGlideLocal d{};
        auto in = c->pre_dump("coll"), drv = c->pre_dump("drv");
        std::memcpy(d.b + 0x140, in.data(), in.size());
        std::memcpy(d.b + 0x518, drv.data(), drv.size());
        auto want = d;
        auto out = c->post_dump("coll");
        std::memcpy(want.b + 0x140, out.data(), out.size());
        ProbeEnv env(*c, chk);
        WingsIssueLookAhead(d, env);
        compare(chk, "ww_issue", d, {want.b, sizeof want.b}, c->frame);
        issues++;
      }
    std::printf("%s: %d probe issues\n", st::session_name(dir).c_str(), issues);
    std::printf("%s: %d frames replayed whole (%d with updraft volumes skipped)\n", st::session_name(dir).c_str(),
                frames, frames_vol);
    std::printf("%s: %d updates, %d config reloads", st::session_name(dir).c_str(), updates, cfgs);
    for (auto& [n, k] : count) std::printf(", %d %s (%d changed the driver)", k, n.c_str(), changed[n]);
    std::printf("; pitch stick forward %d back %d neutral %d", pitch_cov[0], pitch_cov[1], pitch_cov[2]);
    std::printf("; %d updraft calls inside or leaving a volume (not ported); perk owned:", volume_calls);
    for (auto& [n, k] : g_owned) std::printf(" %s %d", n.c_str(), k);
    std::printf("\n");
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
