// Differential test of HeroStateJumpLocal::OnEnter 0x12e82d0 (every recorded call, any HeroStateJumpLocal child)
// and HeroStateFallLocal::OnEnter 0x12d2db0 (which runs the Jump one first). Each call is replayed from the
// driver pre-state and the recorded transition data; hooked callees answer from the recording in call order
// (for a Fall call: the nested Jump call's callees, then the Fall's own). The driver after the call (0x3c0
// bytes) and every other object the function writes (camera manager +0x80 and +0x1258, HeroWeaponManager +0x744,
// [HeroPointerCache+0xd8] +0x878, globals 0xb247100, the AirCombatMotion and HeroTraversalCameraShaker
// components) must match their post dumps.
#include "msm2/state_fall_enter.h"
#include "tree.h"

#include <cstring>
#include <initializer_list>

using namespace msm2;
using namespace msm2::state;

namespace {

struct Objects {
  JumpEnterGlobals g{};
  uint32_t wm744 = 0;
  WeaponD8Bytes d8{};
  bool hasD8 = false;
  uint32_t cam[2] = {};
  CameraEnterBytes cb{};
  AirCombatMotionBytes acm{};
  bool hasAcm = false;
  const char* acmLabel = "comp";  // its body's dump: home slot (comp) or probe slot 1 (comp1)
  uint8_t shaker[0x80] = {};
};

struct RecordedEnv final : FallEnterEnv {
  const st::Node& jn;  // the HeroStateJumpLocal_OnEnter node
  const st::Node* fn;  // the HeroStateFallLocal_OnEnter node or null
  ts::Checker& chk;
  FallDriver& s;
  Objects& o;
  uint64_t img, drvAddr, camAddr;
  std::vector<const st::Node*> kids;
  size_t cur = 0;
  bool desync = false;
  Mat4 xf;
  FrameClock clk;
  MoverStandard mover;
  std::map<std::string, int>& seen;

  RecordedEnv(const st::Node& jn, const st::Node* fn, ts::Checker& chk, FallDriver& s, Objects& o, uint64_t img,
              std::map<std::string, int>& seen)
      : jn(jn), fn(fn), chk(chk), s(s), o(o), img(img), seen(seen) {
    drvAddr = jn.pre_regs().rcx;
    camAddr = jn.dump_addr(0, "cam") - 0x80;
    kids = jn.kids;
    if (fn)
      for (size_t i = 1; i < fn->kids.size(); i++) kids.push_back(fn->kids[i]);
    xf = st::load<Mat4>(jn.pre_dump("xform"));
    clk = st::load<FrameClock>(jn.pre_dump("clock"));
    mover = st::load<MoverStandard>(jn.pre_dump("mover"));
  }
  uint64_t frame() const { return jn.frame; }
  void fail(const std::string& what) {
    chk.eq_u32(1, 0, what.c_str(), frame());
    desync = true;
  }
  const st::Node* peek(const char* name) {
    if (desync) return nullptr;
    const st::Node* k = cur < kids.size() ? kids[cur] : nullptr;
    if (!k || k->name() != name) {
      fail(std::string("port calls ") + name + ", recording calls " + (k ? k->name() : "nothing"));
      return nullptr;
    }
    return k;
  }
  const st::Node* take(const char* name) {
    const st::Node* k = peek(name);
    if (k) {
      cur++;
      seen[name]++;
    }
    return k;
  }
  void arg(const st::Node* k, uint64_t got, uint64_t want, const char* what) {
    chk.eq_u32((uint32_t)(got ^ want) | (uint32_t)((got ^ want) >> 32), 0, (k->name() + " " + what).c_str(), frame());
  }

  Vec3 Position() override { return {xf.r[3].x, xf.r[3].y, xf.r[3].z}; }
  Vec3 Forward() override { return {xf.r[2].x, xf.r[2].y, xf.r[2].z}; }
  // 0x34d2d20 is not hooked: 0xfa9d80 runs when the recording shows it (its effect on driver +0x310 applied).
  void AnimRefStart(uint64_t ref) override {
    if (desync || cur >= kids.size() || kids[cur]->name() != "fn_fa9d80") return;
    if (!ref) fail("0xfa9d80 with a null reference");
    auto k = take("fn_fa9d80");
    arg(k, k->pre_regs().rcx, drvAddr + 0x310, "rcx");
    auto d = k->post_dump("obj");
    std::memcpy((uint8_t*)&s + 0x310, d.data(), 0x90);
  }
  JumpEnterGlobals& Globals() override { return o.g; }
  float Global134() override { return st::load<float>(jn.pre_dump("g7134")); }
  uint32_t& WeaponFlags() override { return o.wm744; }
  void WeaponVf25() override {
    if (auto k = take("HeroWeaponManager_vf25")) arg(k, k->pre_regs().rcx, jn.dump_addr(0, "wm744") - 0x744, "rcx");
  }
  WeaponD8Bytes& WeaponD8() override {
    if (!o.hasD8) fail("[cache+0xd8] not readable");
    seen["branch: weapon +0xd8 path"]++;
    return o.d8;
  }
  uint32_t FrameValue() override { return __builtin_bit_cast(uint32_t, clk.frameValue); }
  float TrackerF154() override {
    auto k = take("fn_f2fd50");
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  Vec3 CameraVf36() override {
    auto k = take("HeroCameraManager_vf36");
    if (!k) return {};
    arg(k, k->pre_regs().rcx, camAddr, "rcx");
    arg(k, (uint32_t)k->pre_regs().r8, 0, "r8");
    return st::load<Vec3>(k->post_dump("out"), 0x30);
  }
  uint32_t* CameraModes() override { return o.cam; }
  void Camera1061090(const Vec3& v) override {
    auto k = take("fn_1061090");
    if (!k) return;
    arg(k, k->pre_regs().rcx, camAddr, "rcx");
    arg(k, (uint32_t)k->pre_regs().rdx, 0, "rdx");
    arg(k, (uint32_t)k->pre_regs().r9, 0, "r9");
    chk.eq_bytes({(const uint8_t*)&v, 12}, k->pre_dump("v"), "0x1061090 vector", frame());
    chk.eq_bytes({(const uint8_t*)o.cam, 8}, k->post_dump("cam"), "camera +0x80 after 0x1061090", frame());
    o.cb = st::load<CameraEnterBytes>(k->post_dump("c1258"));
  }
  CameraEnterBytes& CameraBytes() override { return o.cb; }
  bool F3d150(uint32_t type, bool cam1263) override {
    auto k = take("fn_f3d150");
    if (!k) return false;
    arg(k, (uint32_t)k->pre_regs().rdx, type, "type");
    arg(k, k->pre_regs().r8 & 0xff, cam1263, "r8b");
    bool r = (k->post_regs().rax & 0xff) != 0;
    seen[r ? "branch: fn_f3d150 true" : "branch: fn_f3d150 false"]++;
    chk.eq_u32(state::JumpCameraLatch(type, cam1263, false), r, "JumpCameraLatch (outdoors)", frame());
    return r;
  }
  Vec3 MoverVelocity() override { return state::MoverVelocity(mover, true); }
  void CombatCameraJump() override {
    if (auto k = take("fn_103b120")) arg(k, (uint32_t)k->pre_regs().rdx, 0, "rdx");
  }
  void StuckFallTracker() override { take("fn_f26a90"); }
  void TrackerF33570() override { take("fn_f33570"); }
  void TrackerF33690() override { take("fn_f33690"); }
  void Event3c6ac348() override {}
  bool AimAssist() override {
    auto k = take("fn_f310d0");
    if (!k) return false;
    arg(k, k->pre_regs().rdx & 0xff, 0, "dl");
    return (k->post_regs().rax & 0xff) != 0;
  }

  AirCombatMotionBytes* AirCombatMotion() override {
    bool has = Component(0xb215ce0, "cslot", 0x1ce0, {"comp", "comp1"});
    seen[has ? "branch: AirCombatMotion present" : "branch: no AirCombatMotion"]++;
    return has ? &o.acm : nullptr;
  }
  uint8_t& CameraShakerF7c() override {
    if (!Component(0xb1f6f00, "dslot", 0x2f00, {"dcomp"})) fail("no HeroTraversalCameraShaker component");
    seen["branch: dive"]++;
    return o.shaker[0x7c];
  }
  void Tm1136110() override {
    if (auto k = take("fn_1136110")) arg(k, k->pre_regs().rcx, st::load<uint64_t>(fn->pre_dump("drv"), 0x110), "rcx");
  }
  uint8_t TrackerFcd0() override {
    auto k = take("fn_f2fcd0");
    return k ? (uint8_t)k->post_regs().rax : 0;
  }

  // Actor_FindComponent 0x29bd860 on [actor+0x80] (u16 table size at +0x88): linear probe from the home slot,
  // stopping at an empty key. The spec dumps the home slot and the next three, and the bodies of the first
  // slots (`bodies`, by slot).
  bool Component(uint32_t cls, const char* slotLabel, uint32_t homeOff, std::initializer_list<const char*> bodies) {
    auto a = fn->pre_dump("actor");
    uint16_t n = st::load<uint16_t>(a, 0x88);
    uint64_t key = img + cls;
    uint32_t home = (uint32_t)(key >> 4) & (n - 1u);
    if (n == 0 || home * 16 != homeOff) {
      std::fprintf(stderr, "component 0x%x home slot is not +0x%x (table size %u) at frame %llu\n", cls, homeOff, n,
                   (unsigned long long)frame());
      std::abort();
    }
    auto slots = fn->pre_dump(slotLabel);
    for (uint32_t i = 0; i < 4; i++) {
      uint64_t k = st::load<uint64_t>(slots, i * 16);
      if (k == key) {
        if (i >= bodies.size() || !fn->dump(0, bodies.begin()[i])) {
          std::fprintf(stderr, "component 0x%x in probe slot %u, value not dumped at frame %llu\n", cls, i,
                       (unsigned long long)frame());
          std::abort();
        }
        return true;
      }
      if (k == 0) return false;
    }
    std::fprintf(stderr, "component probe beyond the dumped slots at frame %llu\n", (unsigned long long)frame());
    std::abort();
  }
};

void LoadObjects(Objects& o, const st::Node& jn, const st::Node* fn, uint64_t img) {
  o.g = st::load<JumpEnterGlobals>(jn.pre_dump("g7100"));
  o.wm744 = st::load<uint32_t>(jn.pre_dump("wm744"));
  if (auto d = jn.dump(0, "d8878")) {
    o.d8 = st::load<WeaponD8Bytes>(*d);
    o.hasD8 = true;
  }
  std::memcpy(o.cam, jn.pre_dump("cam").data(), 8);
  o.cb = st::load<CameraEnterBytes>(jn.pre_dump("cam1258"));
  if (fn) {
    if (st::load<uint64_t>(fn->pre_dump("cslot"), 0x10) == img + 0xb215ce0) o.acmLabel = "comp1";
    if (auto d = fn->dump(0, o.acmLabel)) {
      o.acm = st::load<AirCombatMotionBytes>(*d);
      o.hasAcm = true;
    }
    if (auto d = fn->dump(0, "dcomp")) std::memcpy(o.shaker, d->data(), sizeof o.shaker);
  }
}

void CheckObjects(ts::Checker& chk, const Objects& o, const st::Node& jn, const st::Node* fn, bool acmUsed,
                  bool shakerUsed) {
  uint64_t f = jn.frame;
  chk.eq_bytes({(const uint8_t*)&o.g, sizeof o.g}, jn.post_dump("g7100"), "globals 0xb247100", f);
  chk.eq_u32(o.wm744, st::load<uint32_t>(jn.post_dump("wm744")), "HeroWeaponManager +0x744", f);
  if (o.hasD8) chk.eq_bytes({(const uint8_t*)&o.d8, sizeof o.d8}, jn.post_dump("d8878"), "[cache+0xd8] +0x878", f);
  chk.eq_bytes({(const uint8_t*)o.cam, 8}, jn.post_dump("cam"), "camera manager +0x80", f);
  chk.eq_bytes({(const uint8_t*)&o.cb, sizeof o.cb}, jn.post_dump("cam1258"), "camera manager +0x1258", f);
  if (!fn) return;
  if (acmUsed) chk.eq_bytes({(const uint8_t*)&o.acm, sizeof o.acm}, fn->post_dump(o.acmLabel), "AirCombatMotion", f);
  if (shakerUsed)
    chk.eq_bytes({(const uint8_t*)o.shaker, sizeof o.shaker}, fn->post_dump("dcomp"), "HeroTraversalCameraShaker", f);
}

}  // namespace

static const std::set<std::string> kHooks = {
    "HeroStateJumpLocal_OnEnter", "HeroStateFallLocal_OnEnter", "fn_fa9d80", "HeroWeaponManager_vf25", "fn_f2fd50",
    "HeroCameraManager_vf36", "fn_1061090", "fn_f3d150", "fn_103b120", "fn_f26a90", "fn_f33690", "fn_f33570",
    "fn_f310d0", "fn_1136110", "fn_f2fcd0"};

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_fall_enter"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_fall_enter"};
    st::Tree tree(rec, kHooks);
    std::map<std::string, int> seen;
    std::map<uint32_t, int> jumpTypes, fallTypes;
    std::map<uint64_t, int> vtables;
    int jumpCalls = 0, fallCalls = 0, desyncs = 0;
    // Jump OnEnter calls on their own.
    for (const st::Node* jn : tree.calls("HeroStateJumpLocal_OnEnter")) {
      jumpCalls++;
      FallDriver s = st::load<FallDriver>(jn->pre_dump("drv"));
      FallData d = st::load<FallData>(jn->pre_dump("data"));
      vtables[st::load<uint64_t>(jn->pre_dump("drv")) - rec.image_base]++;
      jumpTypes[d.type]++;
      Objects o;
      LoadObjects(o, *jn, nullptr, rec.image_base);
      RecordedEnv env(*jn, nullptr, chk, s, o, rec.image_base, seen);
      JumpOnEnter(s, d, env);
      if (env.desync) {
        desyncs++;
        continue;
      }
      if (env.cur != env.kids.size()) {
        chk.eq_u32(1, 0, ("recording has further calls from " + env.kids[env.cur]->name()).c_str(), jn->frame);
        continue;
      }
      chk.eq_bytes({(const uint8_t*)&s, sizeof s}, jn->post_dump("drv"), "Jump OnEnter driver post-state", jn->frame);
      CheckObjects(chk, o, *jn, nullptr, false, false);
    }
    // Fall OnEnter calls: the nested Jump call's callees, then the Fall's.
    for (const st::Node* fn : tree.calls("HeroStateFallLocal_OnEnter")) {
      fallCalls++;
      if (fn->kids.empty() || fn->kids[0]->name() != "HeroStateJumpLocal_OnEnter") {
        chk.eq_u32(1, 0, "Fall OnEnter without a nested Jump OnEnter", fn->frame);
        continue;
      }
      const st::Node* jn = fn->kids[0];
      FallDriver s = st::load<FallDriver>(fn->pre_dump("drv"));
      FallData d = st::load<FallData>(fn->pre_dump("data"));
      fallTypes[d.type]++;
      Objects o;
      LoadObjects(o, *jn, fn, rec.image_base);
      RecordedEnv env(*jn, fn, chk, s, o, rec.image_base, seen);
      FallOnEnter(s, d, env);
      if (env.desync) {
        desyncs++;
        continue;
      }
      if (env.cur != env.kids.size()) {
        chk.eq_u32(1, 0, ("recording has further calls from " + env.kids[env.cur]->name()).c_str(), fn->frame);
        continue;
      }
      chk.eq_bytes({(const uint8_t*)&s, sizeof s}, fn->post_dump("drv"), "Fall OnEnter driver post-state", fn->frame);
      CheckObjects(chk, o, *jn, fn, o.hasAcm, d.type == 0xc);
    }
    std::printf("%s: %d Jump OnEnter calls, %d Fall OnEnter calls, %d desynced\n", st::session_name(dir).c_str(),
                jumpCalls, fallCalls, desyncs);
    for (auto [v, n] : vtables) std::printf("  driver vtable 0x%llx: %d\n", (unsigned long long)v, n);
    for (auto [t, n] : jumpTypes) std::printf("  Jump OnEnter type 0x%x: %d\n", t, n);
    for (auto [t, n] : fallTypes) std::printf("  Fall OnEnter type 0x%x: %d\n", t, n);
    for (auto& [k, n] : seen) std::printf("  callee %s: %d\n", k.c_str(), n);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
