// Differential test of HeroStateJumpLocal vf41 0x12eb300 (air motion) and the driver virtuals it calls. Every
// recorded call is replayed from its pre-state. Each ported driver function must be entered in the recorded
// order; the driver bytes it saw on entry and left on exit and its result must match, then the recorded
// driver is taken over so a mismatch stays local. Engine calls answer from the recording and must come in
// the recorded order with the recorded arguments. The final driver, HeroCameraManager +0x15c and the
// facing blend global must match. JumpOverLedge and WallRunTopCrest also check their driver tail, the
// HeroCameraManager +0x14c hint and the air time global.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

#include "msm2/state.h"
#include "msm2/state_air_motion.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

uint32_t U(float f) { return __builtin_bit_cast(uint32_t, f); }

constexpr uint32_t kFallVt = 0x5454e08;
const std::map<uint32_t, std::pair<const char*, size_t>> kClasses = {
    {0x5446e00, {"Jump", 0x3a0}},     {kFallVt, {"Fall", 0x3c0}},
    {0x5462ca8, {"SwingJump", 0x3a0}}, {0x5455e50, {"JumpDismount", 0x3a8}},
    {0x5457808, {"JumpOverLedge", 0x3a0}}, {0x546db90, {"WallRunTopCrest", 0x3a0}},
    {0x5457d18, {"JumpWallGrasp", 0x3a0}}, {0x5463180, {"TraversalDodge", 0x3d0}},
    {0x54531e0, {"AirTrick2", 0x3a0}}};
// JumpOverLedge and WallRunTopCrest (sizes 0x498, 0x4f8) override vf56 and vf57 (0x12f3ab0, 0x12f4030). Their
// driver tail +0x3a0.. is the vf41 'crest' dump of air_crest.spec; sessions without it skip these classes.
const std::map<uint32_t, size_t> kCrest = {{0x5457808, 0x498}, {0x546db90, 0x4f8}};
// HeroStateJumpLocal children whose overrides of the air slots are not ported (data/re/vtables.tsv): counted, not run.
const std::map<uint32_t, const char*> kUnported = {
    {0x5447038, "AirFire"},      {0x5448ba0, "JumpMelee"},   {0x5449158, "MeleeAir"},
    {0x5452900, "AirDodge"},     {0x5452cf8, "AirHitReact"}, {0x5456460, "JumpDodge"},
    {0x5456888, "JumpDodgeOver"}, {0x545a4f8, "StrafeFall"}, {0x545a9d8, "StrafeJump"},
    {0x54627d8, "SwingIntroJump"}};
// HeroStateTraversalDodgeLocal: its tail +0x3a0..+0x3d0 is also in the 'crest' dump; its overrides are hooked by
// dodge.spec (docs/re/abilities/traversal-dodge.md); sessions without either skip it.
constexpr uint32_t kDodgeVt = 0x5463180;

const std::map<uint32_t, const char*> kFns = {
    {0x12ed340, "JumpLocal_vf49"}, {0x12d36b0, "FallLocal_vf49"}, {0x12eb0e0, "JumpLocal_vf40"},
    {0x12e9c30, "JumpLocal_vf24"}, {0x12e9b10, "JumpLocal_vf22"}, {0x12ed210, "JumpLocal_vf46"},
    {0x12ed4c0, "JumpLocal_vf52"}, {0x12ed550, "JumpLocal_vf53"}, {0x12ed990, "JumpLocal_vf56"},
    {0x12d3330, "FallLocal_vf56"}, {0x12d3550, "FallLocal_vf70"}, {0x12ee4e0, "JumpLocal_vf57"},
    {0x12ee9f0, "JumpLocal_vf58"}, {0x12ed250, "JumpLocal_vf48"}, {0x12eea60, "JumpLocal_vf60"},
    {0x12d34a0, "FallLocal_vf60"}, {0x12eee70, "JumpLocal_vf61"}, {0x12ef300, "JumpLocal_vf62"},
    {0x12efda0, "fn_12efda0"}, {0x12f3ab0, "OverLedgeLocal_vf56"}, {0x12f4030, "OverLedgeLocal_vf57"},
    {0x1388960, "DodgeLocal_vf46"}, {0x13885d0, "DodgeLocal_vf49"}, {0x1388670, "DodgeLocal_vf56"},
    {0x13888e0, "DodgeLocal_vf60"}};
// Hooks with only registers recorded (no driver dump).
const std::set<uint32_t> kNoDrv = {0x12ed210, 0x12ed4c0, 0x12ee9f0, 0x12efda0, 0x1388960};
// Hooks with a driver dump at entry only (dev/air-crest-1 predates the post dump of the vf57 override).
const std::set<uint32_t> kPreDrv = {0x12f4030};

std::set<std::string> Keep() {
  std::set<std::string> k = {"JumpLocal_vf41", "JumpLocal_vf20", "JumpLocal_vf21", "OverLedgeLocal_vf56",
                             "OverLedgeLocal_vf57", "fn_1137960", "fn_3534300", "fn_35135e0", "fn_28a8970",
                             "fn_3535590", "fn_3512df0", "fn_352f6f0", "InputQueryByHash", "anim_ltime",
                             "anim_ldur", "fn_28cbd60", "stick_world_dir", "cam_matrix", "swing_stickturn",
                             "swing_stickovr", "fn_f31190", "fn_425ee0", "fn_107ddd0", "fn_f3caa0",
                             "swing_platvel", "swing_platdisp", "MoverStandard_vf18", "fn_29bd7b0",
                             "fn_f14c70", "fn_faa7b0", "fn_f30e90", "fn_f30380", "fn_1138880", "fn_f2fd50",
                             "fn_1136980", "fn_f30e80", "fn_f2fce0", "fn_f31080", "fn_f31e30", "fn_f3c540",
                             "fn_f2f5e0", "fn_1161fd0", "fn_1138620", "fn_29e1050", "Input_AnalogAbove",
                             "fd_proc", "GetHeroTraversalConfig", "anim_instance", "fd_msgset", "fd_3678bf0",
                             "crest_actorpos", "dodge_push", "dodge_floorclamp"};
  for (auto& [rva, n] : kFns) k.insert(n);
  return k;
}

struct Frame {
  const st::Node* n;
  size_t cur;
};

struct RecordedEnv final : AirMotionEnv, AirCrestCalls, TraversalDodgeCalls {
  ts::Checker& chk;
  AirMotionDriver& drv;
  std::map<std::string, int>& calls;
  uint64_t frame, drvAddr, actorAddr;
  size_t size;
  std::vector<Frame> st;
  bool desync = false;
  AirMotionMover mover;
  ActorClock clk;
  double gtime;
  uint32_t tm7c0;
  AirCfg cfg{};
  AirCfg2 cfg2{};
  AirCfg3 cfg3{};
  AirMotionProc proc{};
  AirEntity ent{};
  Vec3 camVel{};
  uint8_t cam14c[16]{};

  RecordedEnv(const st::Node& c, ts::Checker& chk, AirMotionDriver& drv, size_t size, std::map<std::string, int>& calls)
      : chk(chk), drv(drv), calls(calls), frame(c.frame), size(size) {
    drvAddr = c.pre_regs().rcx;
    auto dd = c.pre_dump("drv");
    actorAddr = st::load<uint64_t>(dd, 0x10);
    mover = st::load<AirMotionMover>(c.pre_dump("mover"));
    clk = st::load<ActorClock>(c.pre_dump("actor"), 0x90);
    gtime = st::load<double>(c.pre_dump("clock"));
    tm7c0 = st::load<uint32_t>(c.pre_dump("tm7c0"));
    st.push_back({&c, 0});
  }

  void fail(const std::string& what) {
    chk.eq_u32(1, 0, what.c_str(), frame);
    desync = true;
  }
  const st::Node* peek() const { return st.back().cur < st.back().n->kids.size() ? st.back().n->kids[st.back().cur] : nullptr; }
  bool next(const char* name) const { return !desync && peek() && peek()->name() == name; }
  const st::Node* take(const std::string& name) {
    if (desync) return nullptr;
    const st::Node* k = peek();
    if (!k) {
      fail("port calls " + name + " in " + st.back().n->name() + ", recording has no more calls");
      return nullptr;
    }
    if (k->name() != name) {
      fail("port calls " + name + " in " + st.back().n->name() + ", recording calls " + k->name());
      return nullptr;
    }
    st.back().cur++;
    calls[name]++;
    return k;
  }
  void arg(const st::Node* k, uint64_t got, uint64_t want, const char* what) {
    chk.eq_u32((uint32_t)(got ^ want) | (uint32_t)((got ^ want) >> 32), 0, (k->name() + " " + what).c_str(), frame);
  }
  void bytes(const st::Node* k, const void* p, std::span<const uint8_t> want, const char* what) {
    chk.eq_bytes({(const uint8_t*)p, want.size()}, want, (k->name() + " " + what).c_str(), frame);
  }
  void f32(const st::Node* k, float got, float want, const char* what) {
    chk.eq_u32(U(got), U(want), (k->name() + " " + what).c_str(), frame);
  }
  template <class T>
  T stk(const st::Node* k, size_t off) { return st::load<T>(k->pre_dump("stk"), off); }
  static bool al(const st::Node* k) { return (k->post_regs().rax & 0xff) != 0; }
  static float xmm0(const st::Node* k) { return k->post_regs().xmm_f(0); }
  void driver(const st::Node* k, int phase) {
    auto d = phase ? k->post_dump("drv") : k->pre_dump("drv");
    size_t n = std::min(size, d.size());
    bytes(k, &drv, d.subspan(0, n), phase ? "driver out" : "driver in");
    std::memcpy(&drv, d.data(), n);
  }

  void Enter(uint32_t rva) override {
    const st::Node* k = take(kFns.at(rva));
    st.push_back({k, 0});
    if (!k) return;
    arg(k, k->pre_regs().rcx, drvAddr, "this");
    if (!kNoDrv.count(rva)) driver(k, 0);
    if (rva == 0x12ed990) {
      bytes(k, &mover, k->pre_dump("mover"), "mover");
      mover = st::load<AirMotionMover>(k->pre_dump("mover"));
    }
  }
  void Leave(uint32_t rva, const void* out, uint32_t n) override {
    const st::Node* k = st.back().n;
    size_t cur = st.back().cur;
    st.pop_back();
    if (desync || !k) return;
    if (cur != k->kids.size()) {
      fail(k->name() + " has further calls: " + k->kids[cur]->name());
      return;
    }
    if (!kNoDrv.count(rva) && !kPreDrv.count(rva)) driver(k, 1);
    const uint8_t* o = (const uint8_t*)out;
    switch (rva) {
      case 0x12ed340: case 0x12d36b0: case 0x12ed990: case 0x12d3330: case 0x12ee4e0: case 0x12f3ab0:
      case 0x12f4030: case 0x13885d0: case 0x1388670:
        bytes(k, o, k->post_dump("out"), "result");
        break;
      case 0x12d3550:
        bytes(k, o, k->post_dump("res"), "result");
        break;
      case 0x12eea60: case 0x12d34a0: case 0x13888e0:
        bytes(k, o, k->post_dump("fin"), "result");
        break;
      case 0x12eee70: case 0x12ef300:
        bytes(k, o, k->post_dump("base"), "result");
        break;
      case 0x12ed250:
        bytes(k, o, k->post_dump("fac"), "facing");
        chk.eq_u32(o[12], st::load<uint8_t>(k->post_dump("flag")), "JumpLocal_vf48 flag", frame);
        break;
      case 0x12e9b10:
        bytes(k, o, k->post_dump("a"), "a");
        bytes(k, o + 4, k->post_dump("b"), "b");
        bytes(k, o + 8, k->post_dump("c"), "c");
        bytes(k, o + 12, k->post_dump("d"), "d");
        break;
      case 0x12ed210: case 0x12ee9f0: case 0x12efda0: case 0x1388960:
        chk.eq_u32(o[0], al(k), (k->name() + " result").c_str(), frame);
        break;
      case 0x12ed4c0:
        f32(k, *(const float*)o, xmm0(k), "result");
        break;
      case 0x12ed550:
        f32(k, *(const float*)o, xmm0(k), "result");
        bytes(k, o, k->post_dump("out"), "out");
        break;
      default:
        chk.eq_u32(n, 0, (k->name() + " result size").c_str(), frame);
    }
  }

  const AirMotionMover& Mover() override { return mover; }
  const AirCfg& Cfg() override {
    auto k = take("JumpLocal_vf20");
    if (k) {
      arg(k, k->pre_regs().rcx, drvAddr, "this");
      cfg = st::load<AirCfg>(k->post_dump("cfg"));
    }
    return cfg;
  }
  const AirCfg2& Cfg2() override {
    auto k = take("JumpLocal_vf21");
    if (k) {
      arg(k, k->pre_regs().rcx, drvAddr, "this");
      cfg2 = st::load<AirCfg2>(k->post_dump("cfg"));
    }
    return cfg2;
  }
  float TimeInState() override { return msm2::state::TimeInState(clk, gtime, drv.enterTime); }

  RootMotion Root() override {
    auto k = take("fn_425ee0");
    return k ? st::load<RootMotion>(k->post_dump("out")) : RootMotion{};
  }
  float StickInput() override {
    auto k = take("InputQueryByHash");
    if (!k) return 0.0f;
    arg(k, k->pre_regs().rcx, actorAddr, "actor");
    arg(k, k->pre_regs().r8 & 0xffffffff, 0x4453c00, "r8");
    arg(k, k->pre_regs().r9 & 0xffffffff, 0x73420c96, "r9");
    return xmm0(k);
  }
  bool StickBlocked() override { return (tm7c0 >> 4) & 1; }
  float AnimDuration() override {
    auto k = take("anim_ldur");
    return k ? xmm0(k) : 0.0f;
  }
  float AnimTime() override {
    auto k = take("anim_ltime");
    return k ? xmm0(k) : 0.0f;
  }
  Quat AnimRot(float t0, float t1) override {
    auto k = take("fn_28cbd60");
    if (!k) return {};
    f32(k, t0, k->pre_regs().xmm_f(2), "t0");
    f32(k, t1, k->pre_regs().xmm_f(3), "t1");
    return st::load<Quat>(k->post_dump("out"), 4);
  }
  Vec3 StickWorldDir(float deadzone) override {
    auto k = take("stick_world_dir");
    if (!k) return {};
    arg(k, k->pre_regs().rdx, actorAddr, "actor");
    arg(k, k->pre_regs().r8, 0, "r8");
    arg(k, k->pre_regs().r9, 0, "r9");
    arg(k, stk<uint8_t>(k, 0x28), 1, "a5");
    chk.eq_u32(stk<uint32_t>(k, 0x30), 0x3ca3d70a, "stick_world_dir a6", frame);
    chk.eq_u32(stk<uint32_t>(k, 0x38), U(deadzone), "stick_world_dir a7", frame);
    return st::load<Vec3>(k->post_dump("dir"));
  }
  Mat4 CameraMatrix() override {
    auto k = take("cam_matrix");
    return k ? st::load<Mat4>(k->post_dump("m")) : Mat4{};
  }
  Vec3 StickTurn(const Vec3& dir, const Mat4&) override {
    auto k = take("swing_stickturn");
    if (!k) return {};
    bytes(k, &dir, k->pre_dump("dir"), "dir");
    chk.eq_u32(k->pre_regs().xmm_u(3), 0x3f490fdb, "swing_stickturn xmm3", frame);
    return st::load<Vec3>(k->post_dump("ret"));
  }
  void StickOverride(Vec3* dir) override {
    auto k = take("swing_stickovr");
    if (!k) return;
    arg(k, k->pre_regs().rcx, actorAddr, "actor");
    bytes(k, dir, k->pre_dump("dir"), "dir");
    *dir = st::load<Vec3>(k->post_dump("dir"));
  }
  void Track(const Vec3& pos, Vec3* dir, float* mag) override {
    auto k = take("fn_f31190");
    if (!k) return;
    bytes(k, &pos, k->pre_dump("pos"), "pos");
    bytes(k, dir, k->pre_dump("dir"), "dir");
    bytes(k, mag, k->pre_dump("mag"), "mag");
    chk.eq_u32(stk<uint32_t>(k, 0x30), 0x3f333333, "fn_f31190 a6", frame);
    *dir = st::load<Vec3>(k->post_dump("dir"));
    *mag = st::load<float>(k->post_dump("mag"));
  }
  void CameraAirVel(const Vec3& v) override { camVel = v; }
  uint64_t Platform() override {
    auto k = take("fn_35135e0");
    return k ? k->post_regs().rax : 0;
  }
  uint64_t PlatformRef() override {
    auto k = take("fn_28a8970");
    return k ? k->post_regs().rax : 0;
  }
  uint64_t PlatformBody(uint64_t p) override {
    auto k = take("fn_3535590");
    if (!k) return 0;
    arg(k, k->pre_regs().rcx, p, "p");
    return k->post_regs().rax;
  }
  void PlatformUpdate() override {
    auto k = take("fn_3512df0");
    if (k) mover = st::load<AirMotionMover>(k->post_dump("mover"));
  }
  Vec3 PlatformVel(uint64_t body) override {
    auto k = take("fn_352f6f0");
    if (!k) return {};
    arg(k, k->pre_regs().rcx, body, "body");
    return st::load<Vec3>(k->post_dump("out"));
  }
  bool HasTarget367(uint32_t h) override {
    auto k = take("fn_29bd7b0");
    if (!k) return false;
    arg(k, k->pre_regs().rcx, drvAddr + 0x30c, "handle");
    arg(k, st::load<uint32_t>(k->pre_dump("h")), h, "h");
    return k->post_regs().rax != 0;
  }
  void Target367(Vec3* res) override {
    auto k = take("fn_f14c70");
    if (!k) return;
    bytes(k, res, k->pre_dump("res"), "res");
    *res = st::load<Vec3>(k->post_dump("res"));
  }
  bool TrackerGravityOn() override {
    auto k = take("fn_f30e80");
    return k && al(k);
  }
  float TrackerGravity() override {
    auto k = take("fn_f2fce0");
    return k ? xmm0(k) : 0.0f;
  }
  void FacingUpdate(const Vec3& res, Vec3* fac, bool a7) override {
    auto k = take("fn_f31e30");
    if (!k) return;
    arg(k, k->pre_regs().rcx, actorAddr, "actor");
    bytes(k, &res, k->pre_dump("res"), "res");
    bytes(k, fac, k->pre_dump("fac"), "fac");
    arg(k, stk<uint8_t>(k, 0x38), a7, "a7");
    chk.eq_u32(stk<uint32_t>(k, 0x40), 0x3f333333, "fn_f31e30 a8", frame);
    *fac = st::load<Vec3>(k->post_dump("fac"));
  }
  bool FacingOverride() override {
    auto k = take("fn_f31080");
    return k && al(k);
  }
  void MsgSet(uint32_t key, const void* v, uint32_t size) override {
    auto k = take("fd_msgset");
    if (!k) return;
    arg(k, k->pre_regs().r9 & 0xffffffff, size, "size");
    char what[32];
    std::snprintf(what, sizeof what, "value %#x", key);
    bytes(k, v, k->pre_dump("val").subspan(0, size), what);
  }
  void MsgSend() override {
    auto k = take("fd_3678bf0");
    if (k) arg(k, k->pre_regs().rcx, drvAddr, "this");
  }
  Vec3 MoverDisp() override {
    auto k = take("fn_1137960");
    return k ? st::load<Vec3>(k->post_dump("out")) : Vec3{};
  }
  Quat PlatformRot() override {
    auto k = take("fn_3534300");
    return k ? st::load<Quat>(k->post_dump("q")) : Quat{};
  }
  bool JumpButton() override {
    if (!next("fn_29e1050")) return false;
    auto k = take("fn_29e1050");
    if (!k->post_regs().rax) return false;
    auto a = take("Input_AnalogAbove");
    return a && al(a);
  }
  const AirCfg3& Cfg3(const AirCfg&) override {
    auto k = take("fn_f3c540");
    if (k) {
      arg(k, k->pre_regs().rcx, actorAddr, "actor");
      cfg3 = st::load<AirCfg3>(k->post_dump("cfg"));
    }
    return cfg3;
  }
  float TrackerSpeedScale() override {
    auto k = take("fn_f2f5e0");
    return k ? xmm0(k) : 0.0f;
  }
  bool TmAssist() override {
    auto k = take("fn_1138620");
    return k && al(k);
  }
  uint32_t SpeedStacks() override {
    auto k = take("fn_1161fd0");
    return k ? (uint32_t)k->post_regs().rax : 0;
  }
  void Touch107ddd0() override { take("fn_107ddd0"); }
  bool TypeKeepsDir(uint32_t type) override {
    auto k = take("fn_f3caa0");
    if (!k) return false;
    arg(k, k->pre_regs().rcx & 0xffffffff, type, "type");
    return al(k);
  }
  bool HasEnvironment() override { return next("swing_platvel"); }
  Vec3 EnvVel(const Vec3& pos, const Vec3& v) override {
    auto k = take("swing_platvel");
    if (!k) return {};
    bytes(k, &pos, k->pre_dump("pos"), "pos");
    bytes(k, &v, k->pre_dump("v"), "v");
    return st::load<Vec3>(k->post_dump("out"));
  }
  Vec3 EnvDisp(const Vec3& pos, const Vec3& d) override {
    auto k = take("swing_platdisp");
    if (!k) return {};
    bytes(k, &pos, k->pre_dump("pos"), "pos");
    bytes(k, &d, k->pre_dump("d"), "d");
    return st::load<Vec3>(k->post_dump("out"));
  }
  uint32_t MoverMode() override {
    auto k = take("MoverStandard_vf18");
    return k ? (uint32_t)k->post_regs().rax : 0;
  }
  const AirMotionProc& Proc() override {
    auto k = take("fd_proc");
    if (k) proc = st::load<AirMotionProc>(k->post_dump("proc"));
    return proc;
  }
  float TraversalCfg1fe0() override {
    auto k = take("GetHeroTraversalConfig");
    return k ? st::load<float>(k->post_dump("c1fe0")) : 0.0f;
  }
  const AirEntity* Entity() override {
    if (!next("anim_instance")) return nullptr;
    auto k = take("anim_instance");
    if (!k->post_regs().rax) return nullptr;
    auto head = k->post_dump("inst");
    auto tail = k->post_dump("ent3f4");
    std::memcpy(&ent, head.data(), head.size());
    std::memcpy((uint8_t*)&ent + 0x3f4, tail.data(), sizeof ent - 0x3f4);
    return &ent;
  }
  bool TrackerFacingOn() override {
    auto k = take("fn_f30e90");
    return k && al(k);
  }
  Vec3 TrackerFacing() override {
    auto k = take("fn_f30380");
    return k ? st::load<Vec3>(k->post_dump("out")) : Vec3{};
  }
  bool TmNoCeiling() override {
    auto k = take("fn_1138880");
    return k && al(k);
  }
  float Terminal() override {
    auto k = take("fn_f2fd50");
    if (!k) return 0.0f;
    arg(k, k->pre_regs().rcx, actorAddr, "actor");
    return xmm0(k);
  }
  bool HasVertical(uint32_t h) override {
    auto k = take("fn_29bd7b0");
    if (!k) return false;
    arg(k, k->pre_regs().rcx, drvAddr + 0x3bc, "handle");
    arg(k, st::load<uint32_t>(k->pre_dump("h")), h, "h");
    return k->post_regs().rax != 0;
  }
  bool Vertical(float gravity, float vy, float dt, float* h) override {
    auto k = take("fn_faa7b0");
    if (!k) return false;
    f32(k, gravity, k->pre_regs().xmm_f(2), "gravity");
    f32(k, vy, k->pre_regs().xmm_f(3), "vy");
    f32(k, dt, stk<float>(k, 0x28), "dt");
    *h = st::load<float>(k->post_dump("h"));
    return al(k);
  }
  float TmTurnScale() override {
    auto k = take("fn_1136980");
    return k ? xmm0(k) : 0.0f;
  }
  Vec3 ActorPosition() override {
    auto k = take("crest_actorpos");
    return k ? st::load<Vec3>(k->post_dump("pos")) : Vec3{};
  }
  void CameraHintClear() override {
    std::memset(cam14c, 0, 13);
  }
  void CameraVelHint(const Vec3& v) override {
    std::memcpy(cam14c, &v, 12);
    cam14c[12] = 1;
  }
  void Push(const Vec3& p) override {
    auto k = take("dodge_push");
    if (k) bytes(k, &p, k->pre_dump("p"), "p");
  }
  Vec3 FloorClamp(const Vec3& r) override {
    auto k = take("dodge_floorclamp");
    if (!k) return Vec3{};
    arg(k, k->pre_regs().rdx, actorAddr, "actor");
    arg(k, k->pre_regs().r9 & 0xff, 1, "r9b");
    bytes(k, &r, k->pre_dump("r"), "r");
    return st::load<Vec3>(k->post_dump("out"));
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_air_motion"};
  const std::set<std::string> keep = Keep();
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_air_motion"};
    st::Tree tree(rec, keep);
    std::map<std::string, int> perClass, skipped, calls;
    int rootBranch = 0;
    bool dodgeHooks = std::any_of(rec.hooks.begin(), rec.hooks.end(), [](auto& h) { return h.second.name == "DodgeLocal_vf56"; });
    for (const st::Node* c : tree.calls("JumpLocal_vf41")) {
      alignas(16) uint8_t buf[0x4f8]{};
      auto pre = c->pre_dump("drv");
      std::memcpy(buf, pre.data(), pre.size());
      AirMotionDriver& drv = *reinterpret_cast<AirMotionDriver*>(buf);
      uint32_t vt = (uint32_t)(drv.vtable - rec.image_base);
      if (auto u = kUnported.find(vt); u != kUnported.end()) {
        skipped[u->second]++;
        continue;
      }
      auto cls = kClasses.find(vt);
      if (cls == kClasses.end()) {
        std::fprintf(stderr, "driver vtable %#x not a known HeroStateJumpLocal child at frame %llu\n", vt,
                     (unsigned long long)c->frame);
        std::abort();
      }
      auto crest = kCrest.find(vt);
      bool dodge = vt == kDodgeVt;
      bool tail = crest != kCrest.end() || dodge;
      bool hasCrest = std::any_of(c->hook->dumps.begin(), c->hook->dumps.end(),
                                  [](auto& d) { return d.phase == 0 && d.label == "crest"; });
      if ((tail && !hasCrest) || (dodge && !dodgeHooks)) {
        skipped[cls->second.first]++;
        continue;
      }
      size_t size = crest != kCrest.end() ? crest->second : cls->second.second;
      if (tail) {
        auto t = c->pre_dump("crest");
        std::memcpy(buf + 0x3a0, t.data(), t.size());
      }
      chk.eq_u32(st::load<uint8_t>(c->pre_dump("gdbg")), 0, "debug flag 0xb24b630", c->frame);
      Mat4 xf = st::load<Mat4>(c->pre_dump("xform"));
      auto gk = c->pre_dump("gk");
      AirMotionGlobals g;
      g.airTime = st::load<float>(c->pre_dump("glead"));
      g.stickMin = st::load<float>(gk, 0);
      g.stickDeadzone = st::load<float>(gk, 8);
      g.ceilMargin = st::load<float>(c->pre_dump("g81d0"));
      g.frameDt = st::load<double>(c->pre_dump("clock"), 8);
      g.facingBlend = st::load<float>(c->pre_dump("gair"));
      float dt = c->pre_regs().xmm_f(1);
      RecordedEnv env(*c, chk, drv, size, calls);
      bool root = !(0.0f > drv.f274);
      rootBranch += root;
      if (tail) {
        auto cam = c->pre_dump("cam14c");
        std::memcpy(env.cam14c, cam.data(), 16);
      }
      if (crest != kCrest.end()) {
        AirMotionOverLedge(drv, dt, xf, g, env, env);
      } else if (dodge) {
        AirMotionDodge(drv, dt, xf, g, env, env);
      } else {
        AirMotion(drv, vt == kFallVt, dt, xf, g, env);
      }
      if (env.desync) continue;
      if (env.st.size() != 1 || env.st[0].cur != c->kids.size()) {
        env.fail("recording has further calls from vf41: " + c->kids[env.st[0].cur]->name());
        continue;
      }
      if (tail) {
        alignas(16) uint8_t want[0x4f8];
        std::memcpy(want, c->post_dump("drv").data(), 0x3a0);
        std::memcpy(want + 0x3a0, c->post_dump("crest").data(), 0x158);
        chk.eq_bytes({buf, size}, {want, size}, "driver post-state", c->frame);
        chk.eq_bytes({env.cam14c, 16}, c->post_dump("cam14c"), "HeroCameraManager +0x14c", c->frame);
        chk.eq_u32(U(g.airTime), st::load<uint32_t>(c->post_dump("glead2")), "air time 0xb24710c", c->frame);
      } else {
        chk.eq_bytes({buf, size}, c->post_dump("drv").subspan(0, size), "driver post-state", c->frame);
      }
      chk.eq_u32(U(g.facingBlend), st::load<uint32_t>(c->post_dump("gair")), "facing blend 0xb247134", c->frame);
      if (!root)
        chk.eq_bytes({(const uint8_t*)&env.camVel, 12}, c->post_dump("cam15c"), "HeroCameraManager +0x15c", c->frame);
      perClass[cls->second.first]++;
    }
    std::printf("%s: %zu vf41 calls (%d root-motion branch)\n", st::session_name(dir).c_str(),
                tree.calls("JumpLocal_vf41").size(), rootBranch);
    for (auto& [n, k] : perClass) std::printf("  class %-24s %d\n", n.c_str(), k);
    for (auto& [n, k] : skipped) std::printf("  skipped %-22s %d (not ported, or no crest dump / dodge hooks)\n", n.c_str(), k);
    for (auto& [n, k] : calls) std::printf("  call %-25s %d\n", n.c_str(), k);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
