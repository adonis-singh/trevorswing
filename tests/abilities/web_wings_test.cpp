// Differential test of the web wings flight steps (port/abilities/web_wings.cpp): every recorded call of a
// ported step is replayed from its pre-state (driver `this`, 0x838 bytes) with the configs, perk components
// and time in state of the enclosing update 0x143fbe0, and the driver must end bit-identical.
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>

#include "kids.h"
#include "msm2/abilities_web_wings.h"
#include "msm2/state.h"

using namespace msm2;
using namespace msm2::abilities;

namespace {

struct Frame {
  const st::Node* up = nullptr;  // ww_update
  HeroWingsuitConfig H;
  WingsuitSetupConfig S;
};

std::map<std::string, int> g_owned;

struct Env final : WingsEnv {
  const st::Node& up;
  const st::Node& call;
  uint64_t img;
  const WingsuitGlideLocal& pre;
  WingsPerkData pd{};
  Env(const st::Node& up, const st::Node& call, uint64_t img, const WingsuitGlideLocal& pre)
      : up(up), call(call), img(img), pre(pre) {}
  bool HasPerk(uint32_t perk) override {
    if (st::load<uint16_t>(up.pre_dump("ncomp")) == 0) __builtin_trap();  // lookup through [actor+0x58]
    const char* w = perk == kPerkWingsDiveBoost ? "pdive"
                    : perk == kPerkWingsDrag    ? "pdrag"
                    : perk == kPerkWingsLift    ? "plift"
                                                : "psteer";
    const bool own = ab::component_in_window(up.pre_dump(w), img + perk);
    if (own) g_owned[w]++;
    return own;
  }
  const WingsPerkData& PerkData(uint32_t) override {
    for (auto* k : call.kids)
      if (k->name() == "ww_perkdata" || k->name() == "ww_perkdata2") {
        pd = st::load<WingsPerkData>(k->post_dump("pd"));
        return pd;
      }
    std::fprintf(stderr, "perk owned but no perk data call recorded (frame %llu)\n", (unsigned long long)call.frame);
    std::abort();
  }
  bool UpdraftHandleLive(uint32_t handle) override {
    if (handle >> 20) __builtin_trap();  // volume calls are not replayed
    return false;
  }
  bool UpdraftVolumeAt(const Vec3&) override { return false; }
  void ClearTrackerUpdraftBit() override {}
  Vec3 CameraForward() override {
    for (auto* k : call.kids)
      if (k->name() == "cam_matrix") return st::load<Vec3>(k->post_dump("m"), 0x20);
    std::fprintf(stderr, "steering read the camera but no cam_matrix call recorded (frame %llu)\n",
                 (unsigned long long)call.frame);
    std::abort();
  }
  float TimeInState() override {
    auto clk = st::load<state::ActorClock>(up.pre_dump("actor"), 0x90);
    return state::TimeInState(clk, st::load<double>(up.pre_dump("clock")), pre.get<double>(0xe0));
  }
};

// Compares the driver word by word; prints the first differing offsets of the first few failing calls.
int g_prints = 0;
void compare(ts::Checker& chk, const char* step, const WingsuitGlideLocal& got, std::span<const uint8_t> want,
             uint64_t frame) {
  if (chk.eq_bytes({got.b, sizeof got.b}, want.subspan(0, sizeof got.b), step, frame)) return;
  if (g_prints++ >= 12) return;
  int n = 0;
  for (uint32_t o = 0; o < sizeof got.b && n < 8; o += 4) {
    uint32_t a, b;
    std::memcpy(&a, got.b + o, 4);
    std::memcpy(&b, want.data() + o, 4);
    if (a == b) continue;
    float fa, fb;
    std::memcpy(&fa, &a, 4);
    std::memcpy(&fb, &b, 4);
    std::printf("    %s frame %llu +0x%03x got %08x (%g) want %08x (%g)\n", step, (unsigned long long)frame, o, a, fa,
                b, fb);
    n++;
  }
}

// Mover contact flag +0x1a8 and normal +0x16c from the mover dump at update entry (the update never moves it).
bool mover_contact(const st::Node& up, Vec3* n) {
  auto m = up.pre_dump("mover");
  *n = st::load<Vec3>(m, 0x16c);
  return st::load<uint8_t>(m, 0x1a8) != 0;
}

// Whole-frame replay of 0x143fbe0: the ported glue and sub-steps run on the driver; every step that is not
// ported is checked against its recorded input and then replaced by its recorded output.
struct FrameEnv final : WingsFrameEnv {
  const st::Node& up;
  uint64_t img;
  const WingsuitGlideLocal& pre;
  std::span<const uint8_t> want;
  ts::Checker& chk;
  size_t cursor = 0;
  WingsPerkData pd{};
  FrameEnv(const st::Node& up, uint64_t img, const WingsuitGlideLocal& pre, std::span<const uint8_t> want,
           ts::Checker& chk)
      : up(up), img(img), pre(pre), want(want), chk(chk) {}
  const st::Node* find(const char* name) const {
    for (auto* k : up.kids)
      for (auto* kk : k->kids)
        if (kk->name() == name) return kk;
    return nullptr;
  }
  bool HasPerk(uint32_t perk) override {
    const char* w = perk == kPerkWingsDiveBoost ? "pdive"
                    : perk == kPerkWingsDrag    ? "pdrag"
                    : perk == kPerkWingsLift    ? "plift"
                                                : "psteer";
    return ab::component_in_window(up.pre_dump(w), img + perk);
  }
  const WingsPerkData& PerkData(uint32_t perk) override {
    const st::Node* k = find(perk == kPerkWingsSteer ? "ww_perkdata2" : "ww_perkdata");
    if (!k) std::abort();
    pd = st::load<WingsPerkData>(k->post_dump("pd"));
    return pd;
  }
  float TimeInState() override {
    auto clk = st::load<state::ActorClock>(up.pre_dump("actor"), 0x90);
    return state::TimeInState(clk, st::load<double>(up.pre_dump("clock")), pre.get<double>(0xe0));
  }
  bool UpdraftHandleLive(uint32_t handle) override {
    if (handle >> 20) __builtin_trap();
    return false;
  }
  bool UpdraftVolumeAt(const Vec3&) override { return false; }
  void ClearTrackerUpdraftBit() override {}
  Vec3 CameraForward() override {
    const st::Node* k = find("cam_matrix");
    if (!k) std::abort();
    return st::load<Vec3>(k->post_dump("m"), 0x20);
  }
  void DeployLeveling() override {}
  void CameraEffectTimerDone(float) override {}
  bool HighAltitude() override { return st::load<float>(want, 0x584) != 0.0f; }
  void TransitionTimerDone() override {}
  uint32_t CreateGlideShake() override { return st::load<uint32_t>(want, 0x818); }
  void GlideShake(uint32_t, float) override {}
  void AudioParams(float, float) override {}
  void CameraHeading(const Vec3&) override {}
  bool MoverContact(Vec3* n) override { return mover_contact(up, n); }
  void Run(Step step, WingsuitGlideLocal& d, float) override {
    const char* name = step == Step::Collider      ? "ww_coll"
                       : step == Step::Input       ? "ww_input"
                       : step == Step::UpdraftPush ? "ww_updpush"
                       : step == Step::ViewBasis   ? "ww_view"
                       : step == Step::Look        ? "ww_look"
                       : step == Step::Pose        ? "ww_pose"
                       : step == Step::Anim        ? "ww_anim"
                       : step == Step::Wind        ? "ww_wind"
                       : step == Step::Slipstream  ? "ww_slip"
                       : step == Step::SwingExit   ? "ww_swexit"
                       : step == Step::Post1440a10 ? "ww_1440a10"
                                                   : "ww_intens";
    while (cursor < up.kids.size() && up.kids[cursor]->name() != name) cursor++;
    if (cursor == up.kids.size()) {
      std::fprintf(stderr, "frame %llu: no recorded %s\n", (unsigned long long)up.frame, name);
      std::abort();
    }
    const st::Node& k = *up.kids[cursor++];
    const uint32_t base = step == Step::Collider ? 0x140 : 0;
    const char* dump = step == Step::Collider ? "coll" : "this";
    auto in = k.pre_dump(dump), out = k.post_dump(dump);
    WingsuitGlideLocal at = d;
    std::memcpy(at.b + base, in.data(), sizeof d.b - base < in.size() ? sizeof d.b - base : in.size());
    std::string label = std::string("frame_in_") + name;
    compare(chk, label.c_str(), d, {at.b, sizeof at.b}, k.frame);
    std::memcpy(d.b + base, out.data(), sizeof d.b - base < out.size() ? sizeof d.b - base : out.size());
  }
};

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
                        "ww_perkdata2", "ww_updvol",  "cam_matrix"});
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
        } else {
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
