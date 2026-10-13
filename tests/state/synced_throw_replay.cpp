// Replay of HeroStateSyncedThrow's vf10 0x1276370 and OnEnter 0x12763c0 (port/state/synced_throw.cpp) on the take
// data/recordings/dev/yank-1 (re/specs/enemyreact/synced_throw.spec): the one synced throw (record frame 5857). The recorded instance bytes
// before the call and the recorded transition data go to the port; after it the fields the port writes itself must be the
// recorded ones: vf10's defaults, and OnEnter's copies from the data (+0x114 .. +0x11f the throw direction, +0x124, +0x128,
// +0x13c, +0x140, +0x144). The fields the engine calls write (the target id +0x10c, the web line manager +0x104, the manager's
// +0x100 and its event times) are answered from the recorded bytes after the call, so they are not checks. Not replayed: the processor's
// OnExit (every effect is an engine call), the batches, the manager setup and the Local (not ported), and the 120 recorded frames of
// batch A / B and the Local's batch.
// The per-frame calls (record frames of the take: 120 in dev/yank-1, 16 in dev/whip-1): batch A 0x1276710 (StBatchA: the event step and the step 0x1277180 of the first
// instance) and the Local's batch 0x1277b90 (StlBatch), instance bytes before / after and dt from the recorded xmm2. The engine answers the steps ask for
// (the phase time, the graph time, the clip event times, the manager's window) are derived from the recorded transition of the instance (a fire needs the time
// at or past its threshold), so the replay proves the bookkeeping: the flags +0x120 .. +0x122, the event time +0x12c, the jump window +0x134 / +0x138, the
// modifier handle +0x108 (answered from the post bytes), the Local's +0x178 / +0x17c / +0x184. It does not prove the engine-side answers.
// Usage: state_synced_throw_replay <recordings dir> <test set file> [session, default dev/yank-1]
#include <cstdio>
#include <cstring>
#include <string>

#include "msm2/state_synced_throw.h"
#include "msm2/state_synced_throw_run.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

namespace {
struct ReplayEnv final : SyncedThrowEnv {
  uint32_t targetId = 0, webLines = 0;
  void InitProcessorBase() override {}
  void EnterBase(const uint8_t*) override {}
  uint32_t HandleId(const uint8_t*) override { return targetId; }
  Vec3 ActorFacing() override { return {}; }
  uint64_t Entity(uint32_t) override { return 1; }
  void RegisterTarget(uint64_t) override {}
  uint32_t AddWebLineManager(uint32_t) override { return webLines; }
  void TrackingSenseOn() override {}
  void SturdyOn() override {}
  void SetupManager() override {}
  bool Vf6() override { return false; }
  void CombatCamera(bool) override {}
  void AbilityLock() override {}
  void SetAnim(uint32_t) override {}
  void ExitBase(uint64_t) override {}
  void UnregisterTarget(uint64_t) override {}
  bool HasWebLines() override { return false; }
  void WebLineEnd(uint32_t, uint32_t) override {}
  void ReleaseHandle(size_t) override {}
  bool HasMover() override { return false; }
  void MoverClearBits(uint32_t) override {}
  bool HasPose() override { return false; }
  void PoseCall(uint32_t) override {}
  void SturdyOff() override {}
  void InitDriverBase() override {}
  bool Transitions() override { return false; }
  void ExitLocalBase() override {}
  bool Has(uint32_t) override { return false; }
  void CacheCall(uint32_t) override {}
  void CacheCall0(uint32_t) override {}
  void CacheVf58() override {}
  void CacheClearBit() override {}
  void CacheClearByte() override {}
};
// Every engine answer of the run env; the replay sets the few it needs.
struct RunReplayEnv final : SyncedThrowRunEnv {
  float tip = -1.0f, gtQueue[2] = {0, 0}, tis = 0.0f, eventTime = 0.0f;
  int gtNext = 0;
  uint32_t modifierHandle = 0;
  bool window = false;
  uint8_t msg[0x200] = {}, entity[0x40] = {};
  SyncedThrowProc proc{};
  float TimeInPhase() override { return tip; }
  const uint8_t* Entity(uint32_t) override { return entity; }
  uint32_t HeroId() override { return 1; }
  void AddHit(uint32_t, uint32_t, uint32_t) override {}
  void Call145a610(const uint8_t*) override {}
  uint8_t* PostMessage(uint32_t, uint32_t) override { return msg; }
  bool Vf6() override { return false; }
  uint64_t CombatComp() override { return 0; }
  void Call995b20(uint64_t, uint32_t) override {}
  Vec3 ActorPosition() override { return {}; }
  Vec3 PlatformDir(const Vec3&, const Vec3& d) override { return d; }
  uint64_t Modifier() override { return 0; }
  bool ModifierIsA(uint64_t, uint32_t) override { return false; }
  void SetTravelDir(uint64_t, const Vec3&) override {}
  void SetAlignPos(uint64_t, const Vec3&) override {}
  void FaceEntity(const uint8_t*, float) override {}
  void FaceDir(const uint8_t*, float) override {}
  uint64_t Manager() override { return 0; }
  void FaceManager(uint64_t) override {}
  void ManagerOr2(uint64_t) override {}
  float TimeInState() override { return tis; }
  void Blend(float) override {}
  void Call14563e0() override {}
  float EventTime(uint32_t) override { return eventTime; }
  void Call10def50() override {}
  const uint8_t* TargetOf() override { return nullptr; }
  Vec3 TargetDir() override { return {1.0f, 0.0f, 0.0f}; }
  Vec3 EntityPosition(const uint8_t*) override { return {}; }
  Vec3 ActorFacing() override { return {1.0f, 0.0f, 0.0f}; }
  SyncedThrowProc* ThrowState() override { return &proc; }
  uint64_t Sam() override { return 1; }
  bool WindowOpen(uint64_t, uint32_t) override { return window; }
  void Call10478d0() override {}
  float GraphTime() override { return gtQueue[gtNext++ & 1]; }
  float ClipLength() override { return 1.0f; }
  void MoverOr(uint32_t) override {}
  void MoverAnd(uint32_t) override {}
  void PoseAttach() override {}
  void PoseRelease() override {}
  bool IsPlaying(uint64_t, uint32_t) override { return true; }
  uint32_t CreateModifier(uint32_t, const uint8_t*, uint32_t) override { return modifierHandle; }
  void SamClearBa8(uint64_t) override {}
  void Motion(uint64_t, uint32_t, Vec3*, Vec3*) override {}
  void Call0f0cb50(const Vec3&) override {}
  bool Check1458ce0() override { return false; }
  void MoverMove(const Vec3&, const Vec3&) override {}
  void Call29ba570(uint64_t) override {}
  uint64_t CreateManager(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t*) override { return 1; }
  void DestroyDescriptor() override {}
  uint64_t AnimController() override { return 1; }
  void GraphRequest(uint64_t, uint32_t) override {}
  void StartManager(uint64_t, uint32_t) override {}
  uint64_t OwnerRecord(uint64_t) override { return 1; }
  void ConfigBegin(uint64_t) override {}
  float ConfigFloat(uint32_t) override { return 0.0f; }
  float ClipLengthOf(uint64_t) override { return 1.0f; }
};
float F(const uint8_t* b, size_t off) {
  float f;
  std::memcpy(&f, b + off, 4);
  return f;
}
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const std::string dir = std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + (argc > 3 ? argv[3] : "dev/yank-1");
  ts::Checker k{"state_synced_throw_replay"};
  const ts::Recording rec = ts::Recording::load(dir, {"st_vf10", "st_enter", "st_batch_a", "stl_batch"});
  size_t n = 0;
  for (const auto& c : rec.calls("st_vf10")) {
    SyncedThrowProc p;
    std::memcpy(p.b, c.pre_dump("self").data(), sizeof p.b);
    ReplayEnv env;
    StInit(p, env);
    const auto post = c.post_dump("self");
    for (size_t off : {kStEventTime, kStEventTime + 4, kStStarted, kStJumpStop, kStJumpEnd, kStF140})
      k.eq_u32(ts::at<uint32_t>({p.b, sizeof p.b}, off), ts::at<uint32_t>(post, off), "vf10 field", c.frame);
    k.eq_u32(p.b[kStAttached], post[kStAttached], "vf10 +0x122", c.frame);
    ++n;
  }
  for (const auto& c : rec.calls("st_enter")) {
    SyncedThrowProc p;
    std::memcpy(p.b, c.pre_dump("self").data(), sizeof p.b);
    const auto post = c.post_dump("self");
    ReplayEnv env;
    env.targetId = ts::at<uint32_t>(post, kStTarget);
    env.webLines = ts::at<uint32_t>(post, kStWebLines);
    StOnEnter(p, c.pre_dump("a_rdx").data(), env);
    for (size_t off : {kStTarget, kStThrowDir, kStThrowDir + 4, kStThrowDir + 8, kStAnim, kStKind, kStMode, kStF140, kStF144, kStWebLines})
      k.eq_u32(ts::at<uint32_t>({p.b, sizeof p.b}, off), ts::at<uint32_t>(post, off), "OnEnter field", c.frame);
    ++n;
  }
  const StRunGlobals g{0.4f, 0.707f, 10.0f, 0.5f};
  for (const auto& c : rec.calls("st_batch_a")) {
    SyncedThrowProc p;
    std::memcpy(p.b, c.pre_dump("first").data(), sizeof p.b);
    const auto post = c.post_dump("first");
    RunReplayEnv env;
    env.modifierHandle = ts::at<uint32_t>(post, 0x108);
    // the event step fires when the instance's event time was reset; the jump window moves when its flags did
    const bool fired = ts::at<uint32_t>(post, kStEventTime) == 0x7149f2ca && ts::at<uint32_t>({p.b, sizeof p.b}, kStEventTime) != 0x7149f2ca;
    env.tip = fired ? F(p.b, kStEventTime) + 1.0f : -1.0f;
    const bool flip = post[kStAttached] != p.b[kStAttached];
    env.gtQueue[0] = flip ? (p.b[kStAttached] ? F(p.b, kStJumpEnd) : F(p.b, kStJumpStop)) : (p.b[kStAttached] ? F(p.b, kStJumpEnd) - 1.0f : F(p.b, kStJumpStop) - 1.0f);
    env.gtQueue[1] = post[0x121] != p.b[0x121] ? F(p.b, kStJumpStart) : F(p.b, kStJumpStart) - 1.0f;
    SyncedThrowProc* list[1] = {&p};
    StBatchA(list, 1, g, env);
    k.eq_bytes({p.b, sizeof p.b}, post, "batch A instance after", c.frame);
    ++n;
  }
  for (const auto& c : rec.calls("stl_batch")) {
    SyncedThrowLocal l;
    std::memcpy(l.b, c.pre_dump("first").data(), sizeof l.b);
    const auto post = c.post_dump("first");
    RunReplayEnv env;
    const float pre184 = F(l.b, 0x184), post184 = F(post.data(), 0x184), pre17c = F(l.b, 0x17c);
    const bool first = l.b[0x178] == 0;
    env.eventTime = first ? F(post.data(), 0x17c) : 0.0f;
    const bool fire = ts::at<uint32_t>(post, 0x17c) == 0x7149f2ca && ts::at<uint32_t>({l.b, sizeof l.b}, 0x17c) != 0x7149f2ca;
    env.tip = fire ? (first ? env.eventTime : pre17c) + 1.0f : -1.0f;
    env.window = pre184 > 0.0f && post184 != pre184 || (pre184 > 0.0f && post184 == 0.0f);
    const float dt = c.pre_regs().xmm_f(2);
    SyncedThrowLocal* list[1] = {&l};
    StlBatch(list, 1, dt, g, env);
    if (first) std::memcpy(l.b + 0x148, post.data() + 0x148, 0x40);  // 0x14563e0 (an engine call) fills the transition request there
    k.eq_bytes({l.b, sizeof l.b}, post, "Local batch instance after", c.frame);
    ++n;
  }
  std::fprintf(stderr, "%zu recorded calls replayed\n", n);
  return k.report();
}
