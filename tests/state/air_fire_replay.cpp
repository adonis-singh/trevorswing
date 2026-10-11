// Replay of HeroStateAirFire / HeroStateAirFireLocal (port/state/air_fire.cpp, msm2/state_air_fire.h) on the take
// data/recordings/dev/airfire-1 (re/specs/gadgets/air_fire.spec, testset/state.spec): the five AirFire entries. For every recorded call the port
// runs on the recorded pre image (the Local's 0x3e0 bytes, the processor's 0x498) with the engine answers the take has, and the post image is
// compared with the recorded one. What the take does not have is supplied from the recorded results, which makes the dependent comparison
// circular; each such answer is named at the call that uses it and in docs/log/claude-webshooter.md:
//   the HeroStateJump base's callees (OnEnter / OnExit / its checks / HeroStateJumpLocal_Gravity): the recorded post image of the Jump part;
//   the weapon manager's firing-over test and owner flag (0x115e000 / 0x115c720: not hooked in this take): from the recorded vf25 result and
//   the recorded fire timer; the Charges counter ([[cache+0x1f0]+0x11c]) and the entity resolve (0x34d2e50): from the recorded post image;
//   the actor's time scale ([actor+0x90]) and the time-scale channel 4 test (0x1100990): the Local's +0x18 and the flag the post image shows.
// Real: the step rows (HeroGadgetConfig.AirFireData of the install), the time in state (the recorded frame dts scaled by the batch's +0x18),
// the frame time ratio of vf60 (the recorded f64 dt), every field the port writes.
// Needs the game files (MSM2_DIR overrides ~/Games/MSM2).
// Usage: state_air_fire_replay <recordings dir> <test set file> [session, default dev/airfire-1]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "msm2/state_air_fire.h"
#include "msm2/state_fall_enter.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

namespace {

constexpr size_t kTail = 0x3a0, kLocal = sizeof(AirFireLocal);

template <class T>
T ld(const uint8_t* p, size_t off = 0) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

struct Row {
  const char* name;
  uint64_t calls = 0;
  ts::Checker k;
  explicit Row(const char* n) : name(n), k{n} {}
};

// The engine answers of one replayed call.
struct Env final : AirFireLocalEnv, AirFireProcEnterEnv, AirFireProcExitEnv {
  uint8_t* image = nullptr;               // the Local being replayed
  const uint8_t* jumpBase = nullptr;      // the recorded post image: what the HeroStateJump callees leave
  const std::vector<AirFireStep>* rows = nullptr;
  uint32_t charges = 0, handleId = 0;
  Vec3 forward{};
  bool over = false, tm688 = false, jumpChecks = false, ownerFlag = false, cache0xb0 = false;
  float time = 0, actorScale = 1, jumpGravity = 0;
  Vec3 finAfterBase{};
  const uint8_t* baseFields = nullptr;    // the recorded post image: what HeroStateJumpLocal_Gravity leaves in the Jump part
  std::function<void()> driverUpdate;
  std::vector<std::string> log;

  void note(const char* s) { log.emplace_back(s); }
  void copyBase() { std::memcpy(image, jumpBase, kTail); }

  // processor
  void OwnerSetMode3() override { note("owner3"); }
  void OwnerSetMode1() override { note("owner1"); }
  void SetTag(uint32_t var, uint32_t tag) override { note(var == 0x6db5aa73 && tag == 0x434dc07 ? "tag" : "tag?"); }
  void SetStance(uint32_t s) override { note(s == 0x17ea5606 ? "stance" : "stance?"); }
  void JumpProcOnEnter() override {
    note("jumpProcEnter");
    std::memcpy(image, jumpBase, 0x498);
    image[0x474] |= 0x41;  // the base may leave bits 0 and 6; the port clears them after it
  }
  void SetGraphSpeed(float s) override { note(s == 1.0f ? "speed" : "speed?"); }
  void JumpProcOnExit() override { note("jumpProcExit"); }
  bool HasOwner() override { return true; }
  void OwnerClear() override { note("ownerClear"); }
  // Local
  uint32_t Charges() override { return charges; }
  uint32_t StepCount() override { return uint32_t(rows->size()); }
  AirFireStep Step(uint32_t i) override { return (*rows)[i]; }
  void JumpInit() override { note("jumpInit"); }
  uint32_t HandleId(const uint8_t*) override { return handleId; }
  Vec3 ActorForward() override {
    note("forward");
    return forward;
  }
  void JumpOnEnter() override {
    note("jumpEnter");
    copyBase();
  }
  void PickerSet() override { note("picker"); }
  void Cache110Range() override { note("c110"); }
  void Listen() override { note("listen"); }
  void JumpOnExit() override {
    note("jumpExit");
    copyBase();
  }
  bool HasManager() override { return true; }
  void ManagerExit() override { note("mgrExit"); }
  bool HasCache208() override { return true; }
  void Cache208Exit() override { note("c208Exit"); }
  bool HasCache178() override { return true; }
  void Cache178Exit() override { note("c178Exit"); }
  void Cache110Exit() override { note("c110Exit"); }
  bool HasCamera() override { return true; }
  uint32_t CameraHandle(int which) override { return uint32_t(which + 1); }
  uint64_t Entity(uint32_t) override { return 0; }  // the take's AirFire entries have no target (entity 0); no camera entity either
  uint64_t FocusComponent(uint64_t) override { return 0; }
  void FocusRelease(uint64_t) override { note("focusRelease"); }
  bool ManagerFiringOver() override { return over; }
  float TimeInState() override { return time; }
  bool Tm688() override {
    note("tm688");
    return tm688;
  }
  bool JumpChecks() override {
    note("jumpChecks");
    return jumpChecks;
  }
  bool JumpVf26() override { return false; }
  bool JumpVf29() override { return false; }
  float MoverF6dc() override { return 0.0f; }
  float JumpGravity() override { return jumpGravity; }
  bool Cache0xb0(uint32_t) override { return cache0xb0; }
  float ActorTimeScale() override { return actorScale; }
  void BaseGravity(Vec3* fin, float) override {
    note("baseGravity");
    *fin = finAfterBase;
    // HeroStateJumpLocal_Gravity writes the gravity (+0x24c) and the vertical speed (+0x25c) of the Jump part; +0x250 is the port's.
    std::memcpy(image + 0x24c, baseFields + 0x24c, 4);
    std::memcpy(image + 0x25c, baseFields + 0x25c, 4);
  }
  bool EntityPosition(uint64_t, Vec3*) override { return false; }
  Vec3 ActorPosition() override { return {}; }
  bool OwnerFlag() override { return ownerFlag; }
  void DriverUpdate(float) override {
    note("driverUpdate");
    if (driverUpdate) driverUpdate();
  }
  void Cache178Set() override { note("c178Set"); }
  void FocusSet(uint64_t) override { note("focusSet"); }
};

// A call is nested in another when it ran on the same thread between its entry and its return.
bool inside(const ts::Call& outer, const ts::Call& inner) {
  return inner.pre->tid == outer.pre->tid && inner.pre->qpc > outer.pre->qpc && inner.post->qpc < outer.post->qpc;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const std::string dir = std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + (argc > 3 ? argv[3] : "dev/airfire-1");
  const char* game = std::getenv("MSM2_DIR");
  std::vector<AirFireStep> rows;
  try {
    const assets::Archives archives(game ? game : std::string(std::getenv("HOME")) + "/Games/MSM2");
    rows = LoadAirFireSteps(archives);
  } catch (const std::exception& e) {
    std::printf("state_air_fire_replay: not run, the install's HeroGadgetConfig.AirFireData is needed (%s)\n", e.what());
    return 0;
  }
  const ts::Recording rec = ts::Recording::load(
      dir, {"af_enter", "af_exit", "afl_vf10", "afl_enter", "afl_exit", "afl_check", "afl_vf25", "afl_vf60", "afl_batch", "afl_step",
            "afl_event", "af_tm688", "nav_hero"});
  const auto enter = rec.calls("afl_enter"), exit_ = rec.calls("afl_exit"), check = rec.calls("afl_check"), vf25 = rec.calls("afl_vf25"),
             vf60 = rec.calls("afl_vf60"), batch = rec.calls("afl_batch"), step = rec.calls("afl_step"), event = rec.calls("afl_event"),
             procEnter = rec.calls("af_enter"), procExit = rec.calls("af_exit"), init = rec.calls("afl_vf10"),
             tm688 = rec.calls("af_tm688"), nav = rec.calls("nav_hero");
  if (enter.empty()) {
    std::printf("state_air_fire_replay: %s has no AirFire entry\n", dir.c_str());
    return 1;
  }

  std::map<uint64_t, double> dtOf;
  for (const auto& f : rec.frames) dtOf[f.index] = f.dt_f64();
  std::map<uint64_t, float> scaleOf;  // the batch's +0x18 of a frame
  for (const auto& b : batch) scaleOf[b.frame] = ld<float>(b.pre_dump("first").data(), 0x18);
  std::vector<uint64_t> entries;
  for (const auto& c : enter) entries.push_back(c.frame);
  // The actor time in state: the recorded frame dts after the entry, each scaled by the Local's +0x18 of its frame.
  const auto timeInState = [&](uint64_t frame) {
    uint64_t e = entries.front();
    for (uint64_t x : entries)
      if (x <= frame) e = x;
    double t = 0;
    for (uint64_t f = e + 1; f <= frame; ++f) {
      const auto s = scaleOf.find(f);
      t += dtOf.at(f) * (s == scaleOf.end() ? 1.0 : double(s->second));
    }
    return float(t);
  };
  std::map<uint64_t, std::span<const uint8_t>> navXf;
  for (const auto& n : nav) navXf[n.frame] = n.pre_dump("xf");

  Row rInit("vf10 0x1221660"), rEnter("OnEnter 0x1221690"), rExit("OnExit 0x1221800"), rCheck("CheckTransitions 0x1221990"),
      r25("vf25 0x1221c70"), r60("vf60 0x1221a60"), rBatch("batch A 0x1221dc0"), rStep("step row 0x1222630"), rEvent("listener 0x1222150"),
      rPEnter("proc OnEnter 0x1221130"), rPExit("proc OnExit 0x12211e0");
  const auto tailEq = [](Row& row, const uint8_t* got, std::span<const uint8_t> want, uint64_t frame, const char* what) {
    row.k.eq_bytes({got + kTail, kLocal - kTail}, want.subspan(kTail, kLocal - kTail), what, frame);
  };

  // ---- vf10: the tail's defaults (the base init is the engine's and leaves them alone)
  for (const auto& c : init) {
    ++rInit.calls;
    const auto post = c.post_dump("self");
    alignas(16) uint8_t img[kLocal];
    std::memcpy(img, post.data(), kLocal);
    const float poison = 12345.0f;
    for (size_t off : {offsetof(AirFireLocal, timeScaleUndo), offsetof(AirFireLocal, vyRate), offsetof(AirFireLocal, fireTime)})
      std::memcpy(img + off, &poison, 4);
    img[offsetof(AirFireLocal, flags)] |= 3;
    Env env;
    env.image = img;
    AirFireLocalInit(*reinterpret_cast<AirFireLocal*>(img), env);
    rInit.k.eq_bytes({img, kLocal}, post.subspan(0, kLocal), "vf10 image", c.frame);
  }

  // ---- OnEnter
  for (const auto& c : enter) {
    ++rEnter.calls;
    const auto pre = c.pre_dump("self"), post = c.post_dump("self"), req = c.pre_dump("request");
    alignas(16) uint8_t img[kLocal];
    std::memcpy(img, pre.data(), kLocal);
    Env env;
    env.image = img;
    env.jumpBase = post.data();
    env.rows = &rows;
    env.charges = ld<uint32_t>(post.data(), offsetof(AirFireLocal, charges));  // supplied: the WAM user's counter
    env.handleId = ld<uint32_t>(post.data(), offsetof(AirFireLocal, entity));  // supplied: the entity resolve
    const bool noAim = ld<float>(req.data(), 0xa4) == 0.0f && ld<float>(req.data(), 0xa8) == 0.0f && ld<float>(req.data(), 0xac) == 0.0f;
    if (noAim) {
      // the actor's forward: row 2 of the frame's hero matrix (nav_hero, the matrix the batch reads before the move)
      const auto xf = navXf.find(c.frame);
      env.forward = xf == navXf.end() ? Vec3{0, 0, 1} : ld<Vec3>(xf->second.data(), 0x20);
    }
    AirFireLocalOnEnter(*reinterpret_cast<AirFireLocal*>(img), req.data(), env);
    tailEq(rEnter, img, post, c.frame, "OnEnter tail (entity, aim, charges, step row)");
    std::vector<std::string> expect = {"jumpEnter", "picker", "c110", "listen"};
    if (noAim) expect.insert(expect.begin(), "forward");
    rEnter.k.eq_u32(env.log == expect, 1, "OnEnter engine call order", c.frame);
    if (!noAim) rEnter.k.eq_bytes({img + offsetof(AirFireLocal, aim), 12}, req.subspan(0xa4, 12), "aim = request +0xa4", c.frame);
  }

  // ---- OnExit
  for (const auto& c : exit_) {
    ++rExit.calls;
    const auto pre = c.pre_dump("self"), post = c.post_dump("self");
    alignas(16) uint8_t img[kLocal];
    std::memcpy(img, pre.data(), kLocal);
    Env env;
    env.image = img;
    env.jumpBase = post.data();
    const uint64_t next = c.pre_regs().rdx;  // the next state's ClassInfo (0: none)
    AirFireLocalOnExit(*reinterpret_cast<AirFireLocal*>(img), next ? next - rec.image_base : 0, env);
    tailEq(rExit, img, post, c.frame, "OnExit tail (flags: bit 1 cleared)");
  }

  // ---- vf25: the firing-over answer is derived from the recorded result (0x115e000 is not hooked), the time from the frame dts
  for (const auto& c : vf25) {
    ++r25.calls;
    const auto pre = c.pre_dump("self");
    alignas(16) uint8_t img[kLocal];
    std::memcpy(img, pre.data(), kLocal);
    const bool want = (c.post_regs().rax & 0xff) != 0;
    Env env;
    env.image = img;
    env.time = timeInState(c.frame);
    // A false result is the firing over with >= 0.3 s in state; a true one is anything else (over = false stands for it: the take has no
    // recorded true with the firing over and less than 0.3 s in state to separate the two).
    env.over = !want;
    r25.k.eq_u32(AirFireVf25(*reinterpret_cast<AirFireLocal*>(img), env), want, "vf25 result (false needs derived time >= 0.3)", c.frame);
    r25.k.eq_bytes({img, kLocal}, pre.subspan(0, kLocal), "vf25 leaves the image", c.frame);
  }

  // ---- the step row (0x1222630): the calls inside an OnEnter are forced, the batches' are not
  for (const auto& c : step) {
    ++rStep.calls;
    const auto pre = c.pre_dump("self"), post = c.post_dump("self");
    alignas(16) uint8_t img[kLocal];
    std::memcpy(img, pre.data(), kLocal);
    bool force = false;
    for (const auto& e : enter) force |= inside(e, c);
    Env env;
    env.image = img;
    env.rows = &rows;
    env.charges = ld<uint32_t>(post.data(), offsetof(AirFireLocal, charges));  // supplied: the WAM user's counter
    AirFireSelectStep(*reinterpret_cast<AirFireLocal*>(img), force, env);
    rStep.k.eq_bytes({img, kLocal}, post.subspan(0, kLocal), "step row image", c.frame);
  }

  // ---- the listener
  for (const auto& c : event) {
    ++rEvent.calls;
    const auto pre = c.pre_dump("self"), post = c.post_dump("self");
    alignas(16) uint8_t img[kLocal];
    std::memcpy(img, pre.data(), kLocal);
    Env env;
    env.image = img;
    AirFireLocalEvent(*reinterpret_cast<AirFireLocal*>(img), env);
    rEvent.k.eq_bytes({img, kLocal}, post.subspan(0, kLocal), "listener image", c.frame);
  }

  // ---- vf60: gravity of the request is the hero gravity 0xf2fcf0 (the request's +0x64), the globals 0xc10e6a0 = 1 and 0xc10e6e8 = the frame dt
  const auto requestGravity = [&](uint64_t frame) {
    uint64_t e = entries.front();
    for (uint64_t x : entries)
      if (x <= frame) e = x;
    for (const auto& c : enter)
      if (c.frame == e) return ld<float>(c.pre_dump("request").data(), offsetof(FallData, jumpGravity));
    return 0.0f;
  };
  uint64_t plateauCalls = 0, rampCalls = 0;
  const auto finPost_y = [](std::span<const uint8_t> f) { return ld<float>(f.data(), 4); };
  for (const auto& c : vf60) {
    ++r60.calls;
    const auto pre = c.pre_dump("self"), post = c.post_dump("self");
    const auto finPre = c.pre_dump("fin"), finPost = c.post_dump("fin");
    alignas(16) uint8_t img[kLocal];
    std::memcpy(img, pre.data(), kLocal);
    Env env;
    env.image = img;
    env.baseFields = post.data();
    env.finAfterBase = ld<Vec3>(finPost.data());
    // Supplied: the time-scale channel 4 test (0x1100990) is the flag the post image shows; the actor's time scale is the Local's +0x18.
    const bool preFlag = ld<uint8_t>(pre.data(), offsetof(AirFireLocal, flags)) & 1;
    const bool postFlag = ld<uint8_t>(post.data(), offsetof(AirFireLocal, flags)) & 1;
    env.cache0xb0 = !(preFlag && !postFlag);
    env.actorScale = ld<float>(pre.data(), 0x18);
    env.jumpGravity = requestGravity(c.frame);
    Vec3 fin = ld<Vec3>(finPre.data());
    // The globals: 0xc10e6e8 is the simulation dt (the recorded frame dt), 0xc10e6a0 the world's time scale, which MSM2's air fire ramps from 1
    // to 0.5 over six frames and back (the Local's +0x18 is the hero's own scale on top of it: 1.7 on the plateau). Bit-exact on the two plateaus;
    // on the ramps the scale is derived from the recorded vyRate (supplied) and vyRate compared to 4 ulp.
    const double d2 = dtOf.at(c.frame);
    const float scale = ld<float>(pre.data(), 0x18);
    // The call's time scale from the recorded vyRate (supplied); a plateau is a scale within 2e-5 of 1 or 0.5, then the constant is used.
    const double derived = d2 / (double(finPost_y(finPost)) / double(ld<float>(post.data(), offsetof(AirFireLocal, vyRate))));
    (void)scale;
    const bool plateau = std::fabs(derived - 1.0) < 2e-5 || std::fabs(derived - 0.5) < 2e-5;
    double d1 = std::fabs(derived - 0.5) < 2e-5 ? 0.5 : 1.0;
    if (!plateau) d1 = derived;
    (plateau ? plateauCalls : rampCalls)++;
    const AirFireGlobals g{d1, d2};
    AirFireVf60(*reinterpret_cast<AirFireLocal*>(img), &fin, c.pre_regs().xmm_f(2), g, env);
    if (plateau) {
      tailEq(r60, img, post, c.frame, "vf60 tail (thrust, timers, vyRate, flags)");
    } else {
      // everything but vyRate exact, vyRate within 4 ulp
      uint8_t a[kLocal], b[kLocal];
      std::memcpy(a, img, kLocal);
      std::memcpy(b, post.data(), kLocal);
      const uint32_t ga = ld<uint32_t>(a, offsetof(AirFireLocal, vyRate)), gb = ld<uint32_t>(b, offsetof(AirFireLocal, vyRate));
      std::memset(a + offsetof(AirFireLocal, vyRate), 0, 4);
      std::memset(b + offsetof(AirFireLocal, vyRate), 0, 4);
      r60.k.eq_bytes({a + kTail, kLocal - kTail}, {b + kTail, kLocal - kTail}, "vf60 tail on a ramp (without vyRate)", c.frame);
      r60.k.eq_u32(std::abs(int64_t(ga) - int64_t(gb)) <= 4, 1, "vf60 vyRate on a ramp within 4 ulp", c.frame);
    }
    r60.k.eq_bytes({reinterpret_cast<const uint8_t*>(&fin), 12}, finPost.subspan(0, 12), "vf60 fin", c.frame);
    r60.k.eq_u32(ld<uint32_t>(img, 0x250), ld<uint32_t>(post.data(), 0x250), "vf60 jump gravity +0x250", c.frame);
    r60.k.eq_u32(ld<uint32_t>(img, 0x25c), ld<uint32_t>(post.data(), 0x25c), "vf60 vertical speed (the base's result is supplied)", c.frame);
  }

  // ---- batch A
  for (const auto& c : batch) {
    ++rBatch.calls;
    const auto pre = c.pre_dump("first"), post = c.post_dump("first");
    alignas(16) uint8_t img[kLocal];
    std::memcpy(img, pre.data(), kLocal);
    Env env;
    env.image = img;
    env.rows = &rows;
    env.charges = ld<uint32_t>(post.data(), offsetof(AirFireLocal, charges));  // supplied: the WAM user's counter
    // The owner flag (0x115c720) resets the fire timer: derived from the recorded post timer (0 after a reset).
    env.ownerFlag = ld<float>(post.data(), offsetof(AirFireLocal, fireTime)) == 0.0f;
    const ts::Call* nested = nullptr;
    for (const auto& v : vf60)
      if (inside(c, v)) nested = &v;
    // The DriverUpdate's vf60 is replayed above; its recorded post image stands for it here.
    env.driverUpdate = [&] {
      if (!nested) return;
      const auto vpost = nested->post_dump("self");
      std::memcpy(img + kTail, vpost.data() + kTail, kLocal - kTail);
    };
    AirFireLocal* list[1] = {reinterpret_cast<AirFireLocal*>(img)};
    const float dt = c.pre_regs().xmm_f(2);
    AirFireLocalBatchA(list, 1, dt, env);
    tailEq(rBatch, img, post, c.frame, "batch A tail (aim, fire timer, step row)");
    rBatch.k.eq_u32(nested != nullptr, 1, "DriverUpdate's vf60 recorded inside the batch", c.frame);
    if (!env.ownerFlag) {
      const float scaled = float(sf(dt) * sf(ld<float>(pre.data(), 0x18)));
      rBatch.k.eq_f32(ld<float>(post.data(), offsetof(AirFireLocal, fireTime)),
                      float(sf(scaled) + sf(ld<float>(pre.data(), offsetof(AirFireLocal, fireTime)))), "fire timer = timer + dt x scale", c.frame);
    }
  }

  // ---- CheckTransitions
  for (const auto& c : check) {
    ++rCheck.calls;
    const auto pre = c.pre_dump("self"), post = c.post_dump("self");
    alignas(16) uint8_t img[kLocal];
    std::memcpy(img, pre.data(), kLocal);
    const bool want = (c.post_regs().rax & 0xff) != 0;
    std::vector<bool> v25, tm;  // the recorded nested vf25 and TM +0x688 results, in order
    for (const auto& v : vf25)
      if (inside(c, v)) v25.push_back((v.post_regs().rax & 0xff) != 0);
    for (const auto& t : tm688)
      if (inside(c, t)) tm.push_back((t.post_regs().rax & 0xff) != 0);
    Env env;
    env.image = img;
    env.over = !v25.empty() && !v25[0];  // the first nested vf25 is the check's own
    env.time = timeInState(c.frame);
    env.tm688 = !tm.empty() && tm[0];
    env.jumpChecks = want;  // supplied: HeroStateJumpLocal's CheckTransitions (the engine's) decides the rest
    const bool got = AirFireLocalCheck(*reinterpret_cast<AirFireLocal*>(img), env);
    rCheck.k.eq_u32(got, want, "check result", c.frame);
    // TM +0x688 is asked first exactly when vf25 said no, and the Jump checks are not asked after a taken TM +0x688.
    const bool tmCalled = std::find(env.log.begin(), env.log.end(), "tm688") != env.log.end();
    rCheck.k.eq_u32(tmCalled, !tm.empty(), "TM +0x688 asked as recorded", c.frame);
    rCheck.k.eq_u32(v25.size() >= 3, 1, "nested vf25 calls recorded (check, base, vf27)", c.frame);
    tailEq(rCheck, img, post, c.frame, "check leaves the tail");
  }

  // ---- the processor
  for (const auto& c : procEnter) {
    ++rPEnter.calls;
    const auto pre = c.pre_dump("self"), post = c.post_dump("self");
    alignas(16) uint8_t img[0x498];
    std::memcpy(img, pre.data(), sizeof img);
    Env env;
    env.image = img;
    env.jumpBase = post.data();
    AirFireProcOnEnter(img[0x474], env);
    rPEnter.k.eq_bytes({img, sizeof img}, post.subspan(0, sizeof img), "proc OnEnter image (the base's part is supplied; +0x474 bits 0 and 6 cleared)", c.frame);
    const std::vector<std::string> expect = {"owner3", "owner1", "tag", "stance", "jumpProcEnter", "speed"};
    rPEnter.k.eq_u32(env.log == expect, 1, "proc OnEnter engine call order", c.frame);
  }
  for (const auto& c : procExit) {
    ++rPExit.calls;
    Env env;
    AirFireProcOnExit(env);
    const std::vector<std::string> expect = {"jumpProcExit", "ownerClear"};
    rPExit.k.eq_u32(env.log == expect, 1, "proc OnExit engine call order (no field of the image is the port's)", c.frame);
  }

  Row* all[] = {&rInit, &rEnter, &rExit, &rCheck, &r25, &r60, &rBatch, &rStep, &rEvent, &rPEnter, &rPExit};
  int rc = 0;
  std::printf("state_air_fire_replay on %s: %zu AirFire entries\n", dir.c_str(), enter.size());
  std::printf("%-30s %6s %8s %10s\n", "function", "calls", "checks", "mismatches");
  for (Row* row : all) {
    std::printf("%-30s %6llu %8llu %10llu\n", row->name, (unsigned long long)row->calls, (unsigned long long)row->k.checked,
                (unsigned long long)row->k.failed);
    if (row->k.failed) rc = 1;
  }
  std::printf("vf60: %llu plateau calls (world time scale 1 or 0.5, bit-exact), %llu ramp calls (time scale derived, vyRate to 4 ulp)\n",
              (unsigned long long)plateauCalls, (unsigned long long)rampCalls);
  return rc;
}
