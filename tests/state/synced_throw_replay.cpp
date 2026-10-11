// Replay of HeroStateSyncedThrow's vf10 0x1276370 and OnEnter 0x12763c0 (port/state/synced_throw.cpp) on the take
// data/recordings/dev/yank-1 (re/specs/enemyreact/synced_throw.spec): the one synced throw (record frame 5857). The recorded instance bytes
// before the call and the recorded transition data go to the port; after it the fields the port writes itself must be the
// recorded ones: vf10's defaults, and OnEnter's copies from the data (+0x114 .. +0x11f the throw direction, +0x124, +0x128,
// +0x13c, +0x140, +0x144). The fields the engine calls write (the target id +0x10c, the web line manager +0x104, the manager's
// +0x100 and its event times) are answered from the recorded bytes after the call, so they are not checks. Not replayed: the processor's
// OnExit (every effect is an engine call), the batches, the manager setup and the Local (not ported), and the 120 recorded frames of
// batch A / B and the Local's batch.
// Usage: state_synced_throw_replay <recordings dir> <test set file> [session, default dev/yank-1]
#include <cstdio>
#include <cstring>
#include <string>

#include "msm2/state_synced_throw.h"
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
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const std::string dir = std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + (argc > 3 ? argv[3] : "dev/yank-1");
  ts::Checker k{"state_synced_throw_replay"};
  const ts::Recording rec = ts::Recording::load(dir, {"st_vf10", "st_enter"});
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
  std::fprintf(stderr, "%zu recorded calls replayed\n", n);
  return k.report();
}
