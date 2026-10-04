// Differential test of the dives: HeroStateFallLocal vf45 0x12d3750 (player dive, with vf19 0x12d3290),
// TransitionAirDive 0x111c4e0, HeroStateAirDiveLocal OnEnter 0x12bd2e0 and CheckTransitions 0x12bd530.
// Each recorded call is replayed from its pre-state; hooked callees answer from the recording and must be called
// in the recorded order with the recorded arguments.
#include <cstdio>
#include <cstring>
#include <string_view>

#include "kids.h"
#include "msm2/abilities_dive.h"
#include "msm2/buttons.h"

using namespace msm2;
using namespace msm2::abilities;
using ab::Kids;

namespace {

float time_in_state(const st::Node& c, std::span<const uint8_t> drv) {
  auto clk = st::load<state::ActorClock>(c.pre_dump("actor"), 0x90);
  return state::TimeInState(clk, st::load<double>(c.pre_dump("clock")), st::load<double>(drv, 0xe0));
}

struct FallEnv final : FallDiveEnv {
  Kids& k;
  const st::Node& c;
  input::ButtonCache in;
  double now;
  float f3a4;
  const char *pressedHook, *heldHook, *holdTimeHook;
  int nPressed = 0, nHeld = 0, nHoldTime = 0;
  int askedPressed = 0, askedHeld = 0, askedHoldTime = 0;
  int nSetDive = 0;
  FallEnv(Kids& k, const st::Node& c, float f3a4, const char* pressed, const char* held, const char* holdTime)
      : k(k), c(c), now(st::load<double>(c.pre_dump("clock"), 0x18)), f3a4(f3a4),
        pressedHook(pressed), heldHook(held), holdTimeHook(holdTime) {
    std::memcpy(in.b, c.pre_dump("input").data(), sizeof in.b);
  }
  float ProcessorF3a4() override { return f3a4; }
  void ProcessorSetDive() override { nSetDive++; }
  bool HasInput() override { return true; }
  void check_query(const st::Node* q, uint32_t action) {
    k.u32(q, (uint32_t)q->pre_regs().rdx, action, "action");
    if (auto p = c.dump(0, "inptr")) k.u32(q, (uint32_t)q->pre_regs().rcx, (uint32_t)st::load<uint64_t>(*p), "input object");
  }
  bool Pressed(uint32_t action, float window) override {
    ++askedPressed;
    const bool r = input::ButtonPressed(in, action, window, false, false, now);
    if (pressedHook)
      if (auto* q = k.take(pressedHook)) {
        ++nPressed;
        check_query(q, action);
        k.f32(q, window, q->pre_regs().xmm_f(2), "window");
        k.u32(q, r, q->post_regs().rax & 0xff, "input model");
      }
    return r;
  }
  bool Held(uint32_t action, float minHold, float maxAge, bool mode) override {
    ++askedHeld;
    const bool r = input::ButtonHeld(in, action, minHold, maxAge, mode, false, now);
    if (heldHook)
      if (auto* q = k.take(heldHook)) {
        ++nHeld;
        check_query(q, action);
        k.f32(q, minHold, q->pre_regs().xmm_f(2), "min hold");
        k.f32(q, maxAge, q->pre_regs().xmm_f(3), "max age");
        auto stk = q->pre_dump("stk");
        const size_t offset = std::string_view(heldHook) == "dv_held" ? 0x28 : 0;
        k.u32(q, mode, stk[offset], "mode");
        k.u32(q, 0, stk[offset + 8], "a6");
        k.u32(q, r, q->post_regs().rax & 0xff, "input model");
      }
    return r;
  }
  float HoldTime(uint32_t action) override {
    ++askedHoldTime;
    const float r = input::ButtonHoldTime(in, action, now);
    if (holdTimeHook)
      if (auto* q = k.take(holdTimeHook)) {
        ++nHoldTime;
        check_query(q, action);
        k.f32(q, r, q->post_regs().xmm_f(0), "input model");
      }
    return r;
  }
  float TimeInState() override { return time_in_state(c, c.pre_dump("drv")); }
  float HeightAboveGround() override {
    auto h = c.dump(0, "height");
    return h ? st::load<float>(*h) : 0.0f;
  }
  void DiveEnterEffects() override {}
};

struct AirDiveTmEnv final : AirDiveEnv {
  Kids& k;
  uint64_t img, tmAddr;
  AirDiveTmEnv(Kids& k, uint64_t img, uint64_t tmAddr) : k(k), img(img), tmAddr(tmAddr) {}
  bool AssistMode() override { return k.al("fn_1138d30"); }
  bool BlockedByVolume() override {
    auto* c = k.take("dv_volume");
    if (!c) return false;
    k.u32(c, (uint32_t)c->pre_regs().rcx, (uint32_t)(tmAddr + 0x710), "position pointer");
    return c->post_regs().rax & 0xff;
  }
  bool Ready258() override { return k.al("dv_ready258"); }
  bool Request(const AirDiveRequest& r) override {
    auto* c = k.take("SSM_RequestState");
    if (!c) return false;
    auto d = c->pre_dump("data");
    k.u32(c, (uint32_t)(c->pre_regs().rdx - img), kClassHeroStateAirDive, "ClassInfo");
    k.u32(c, r.w0, st::load<uint32_t>(d, 0), "data +0x00");
    k.u32(c, r.b4, d[4], "data +0x04");
    k.v3(c, r.vel, d.subspan(0x24), "data velocity");
    k.u32(c, r.anim, st::load<uint32_t>(d, 0x30), "data anim");
    return c->post_regs().rax & 0xff;
  }
};

struct AirDiveCheckReplay final : AirDiveCheckEnv {
  Kids& k;
  const st::Node& c;
  state::HeroObj50 h50;
  const st::Node* fall = nullptr;
  AirDiveCheckReplay(Kids& k, const st::Node& c)
      : k(k), c(c), h50(st::load<state::HeroObj50>(c.pre_dump("h50"))) {}
  const state::HeroObj50& Hero50() override { return h50; }
  float Hero50Time() override {
    auto* q = k.take("anim_ltime");
    return q ? q->post_regs().xmm_f(0) : 0.0f;
  }
  const st::Node* fall_call() {
    for (auto* q : c.kids)
      if (q->name() == "TM_TransitionFall") return q;
    return nullptr;
  }
  uint32_t EntityId() override {
    auto* q = fall_call();
    return q ? st::load<uint32_t>(q->pre_dump("data")) : 0;
  }
  float StartY() override { return st::load<float>(c.pre_dump("posy")); }
  float TimeInState() override { return time_in_state(c, c.pre_dump("drv")); }
  float F2fcf0() override {
    auto* q = k.take("fn_f2fcf0");
    return q ? q->post_regs().xmm_f(0) : 0.0f;
  }
  bool Fall(const AirDiveFall& f) override {
    auto* q = k.take("TM_TransitionFall");
    if (!q) return false;
    auto d = q->pre_dump("data");
    k.v3(q, f.vel, q->pre_dump("vel"), "velocity");
    k.u32(q, (uint32_t)q->pre_regs().r8 & 0xff, 1, "arg 3");
    k.u32(q, f.entity, st::load<uint32_t>(d, 0x10), "data +0x10 entity");
    k.u32(q, f.type, st::load<uint32_t>(d, 0x58), "data jump type");
    k.f32(q, f.startY, st::load<float>(d, 0x5c), "data start y");
    k.f32(q, f.time, st::load<float>(d, 0x60), "data time in state");
    k.f32(q, f.f68, st::load<float>(d, 0x68), "data +0x68");
    for (uint32_t o : {0x74u, 0x78u, 0x7cu}) k.u32(q, 0, st::load<uint32_t>(d, o), "data +0x74..0x7c");
    k.u32(q, 0, d[0x98] & 0x46, "data +0x98 bits 1, 2, 6");
    k.u32(q, 0, d[0x99] & 1, "data +0x99 bit 0");
    return q->post_regs().rax & 0xff;
  }
};

const std::set<std::string> kTmKids = {"fn_1138d30", "dv_volume", "dv_ready258", "SSM_RequestState"};
const std::set<std::string> kCheckKids = {"anim_ltime", "fn_f2fcf0", "TM_TransitionFall"};
const std::set<std::string> kHooks = {"dv_fall",     "dv_tm_airdive", "dv_airdive_check", "dv_airdive_enter",
                                      "dv_trkblock", "in_pressed",    "in_held",          "in_holdtime",
                                      "bc_pressed", "dv_held",       "dv_holdtime",
                                      "fn_1138d30",  "dv_volume",     "dv_ready258",      "SSM_RequestState",
                                      "anim_ltime",  "fn_f2fcf0",     "TM_TransitionFall"};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"abilities_dive"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("dv_fall")) {
      std::printf("%s: no dive hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    // Fall vf45 12d3750 inlines DiveButton: its returns are outside Jump's 12d4a10 helper.
    auto select = [&](std::initializer_list<const char*> names,
                      std::initializer_list<std::pair<uint64_t,uint64_t>> sites) -> const char* {
      for (const char* name : names) {
        if (!rec.hook_by_name(name)) continue;
        bool covered = true;
        for (const auto& [lo, hi] : sites) covered &= ab::hook_covers(dir, name, lo, hi);
        if (covered) return name;
      }
      return nullptr;
    };
    const char* pressed = select({"bc_pressed", "in_pressed"}, {{0x12d3811, 0x12d3812}});
    const char* held = select({"dv_held", "in_held"}, {{0x12d383c, 0x12d383d}, {0x12d3867, 0x12d3868}});
    const char* holdTime = select({"dv_holdtime", "in_holdtime"}, {{0x12d3878, 0x12d3879}});
    std::set<std::string> fallKids, hooks = kHooks;
    for (const char* name : {"bc_pressed", "in_pressed", "dv_held", "in_held", "dv_holdtime", "in_holdtime"}) hooks.erase(name);
    for (const char* name : {pressed, held, holdTime})
      if (name) fallKids.insert(name), hooks.insert(name);
    st::Tree tree(rec, hooks);
    ts::Checker chk{"abilities_dive " + st::session_name(dir)};
    const bool probe = pressed || held || holdTime;
    int nPressed = 0, nHeld = 0, nHoldTime = 0;
    int askedPressed = 0, askedHeld = 0, askedHoldTime = 0;
    uint64_t pressedFrame = 0, heldFrame = 0, holdTimeFrame = 0;
    int nFall = 0, nDiveFrames = 0, nAuto = 0, nTm = 0, nTmOk = 0, nEnter = 0, nCheck = 0, nExit = 0;

    for (auto* c : tree.calls("dv_fall")) {
      auto d = st::load<FallDiveLocal>(c->pre_dump("drv"));
      const auto want = st::load<FallDiveLocal>(c->post_dump("drv"));
      Kids k(*c, fallKids, chk);
      FallEnv env(k, *c, want.procF3a4, pressed, held, holdTime);
      const uint8_t trk = st::load<uint8_t>(c->pre_dump("trk"));
      const uint32_t tm7c0 = st::load<uint32_t>(c->pre_dump("tm7c0"));
      const float minh = st::load<float>(c->pre_dump("minh"));
      nAuto += FallCanAutoDive(st::load<FallDiveLocal>(c->pre_dump("drv")), tm7c0, minh, env);
      FallDiveUpdate(d, c->pre_regs().xmm_f(1), trk, tm7c0, minh, env);
      if (probe) {
        k.done();
        for (auto* q : c->kids)
          if (q->name() == "dv_trkblock") chk.eq_u32(trk >> 1 & 1, q->post_regs().rax & 0xff, "0xf30fc0 model", c->frame);
      }
      chk.eq_bytes({(const uint8_t*)&d, sizeof d}, {(const uint8_t*)&want, sizeof want}, "fall driver", c->frame);
      nFall++;
      nDiveFrames += env.nSetDive;
      nPressed += env.nPressed; nHeld += env.nHeld; nHoldTime += env.nHoldTime;
      if (env.askedPressed && !askedPressed) pressedFrame = c->frame;
      if (env.askedHeld && !askedHeld) heldFrame = c->frame;
      if (env.askedHoldTime && !askedHoldTime) holdTimeFrame = c->frame;
      askedPressed += env.askedPressed; askedHeld += env.askedHeld; askedHoldTime += env.askedHoldTime;
    }

    for (auto* c : tree.calls("dv_tm_airdive")) {
      auto tmBytes = c->pre_dump("tm");
      auto tm = st::load<state::TransitionManager>(tmBytes);
      Kids k(*c, kTmKids, chk);
      AirDiveTmEnv env(k, rec.image_base, c->pre_regs().rcx);
      const bool r = TransitionAirDive(tm, st::load<double>(c->pre_dump("clock")),
                                       st::load<SwingFailDiveData>(c->pre_dump("cfg")),
                                       st::load<AirDiveMover>(c->pre_dump("mover")), st::load<uint32_t>(c->pre_dump("w0")),
                                       env);
      k.done();
      chk.eq_u32(r, c->post_regs().rax & 0xff, "TransitionAirDive result", c->frame);
      chk.eq_u32(state::TmGet<uint8_t>(tm, kTmAirDive), c->post_dump("ab0")[0], "TM +0xab0", c->frame);
      nTm++;
      nTmOk += r;
    }

    for (auto* c : tree.calls("dv_airdive_enter")) {
      auto td = c->pre_dump("td");
      auto post = c->post_dump("drv");
      AirDiveLocal d{};
      AirDiveEnter(d, st::load<Vec3>(td, 0x24), st::load<uint32_t>(td, 0x30), st::load<float>(post, 0x144));
      chk.eq_bytes({(const uint8_t*)&d + 0x140, 0x20}, post.subspan(0x140, 0x20), "AirDive OnEnter +0x140..0x160",
                   c->frame);
      nEnter++;
    }

    for (auto* c : tree.calls("dv_airdive_check")) {
      auto d = st::load<AirDiveLocal>(c->pre_dump("drv"));
      Kids k(*c, kCheckKids, chk);
      AirDiveCheckReplay env(k, *c);
      const bool r = AirDiveCheckTransitions(d, env);
      k.done();
      chk.eq_u32(r, c->post_regs().rax & 0xff, "AirDive CheckTransitions result", c->frame);
      nCheck++;
      nExit += r;
    }

    std::printf("%s: %d fall updates (%d diving, %d auto-dive true), %d TransitionAirDive (%d taken), %d AirDive "
                "OnEnter, %d CheckTransitions (%d exits)%s\n",
                st::session_name(dir).c_str(), nFall, nDiveFrames, nAuto, nTm, nTmOk, nEnter, nCheck, nExit,
                probe ? ", captured input queries checked" : "");
    // Keep unavailable schemas failed only when this session actually reaches that query.
    if (askedPressed) chk.eq_u32(pressed != nullptr, 1, "coverage: Fall Pressed caller3811 unavailable", pressedFrame);
    if (askedHeld) chk.eq_u32(held != nullptr, 1, "coverage: Fall Held callers383c/3867 unavailable", heldFrame);
    if (askedHoldTime) chk.eq_u32(holdTime != nullptr, 1, "coverage: Fall HoldTime caller3878 unavailable", holdTimeFrame);
    std::printf("  input coverage: Pressed%s %d/%d, Held%s %d/%d, HoldTime%s %d/%d checked/requested\n",
                pressed ? "" : " unavailable", nPressed, askedPressed,
                held ? "" : " unavailable", nHeld, askedHeld,
                holdTime ? "" : " unavailable", nHoldTime, askedHoldTime);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
