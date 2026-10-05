// HeroTransitionManager +0x70 TransitionRun 0x1103340: the request that enters HeroStateRun (class 0xb248790) from
// Idle, the landings and the wall states, with its HeroStateRun data (0x1301d00, 0x48 bytes).
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_air.h"
#include "msm2/state_run.h"

namespace msm2::state {

constexpr uint32_t kRunClass = 0xb248790;

// TransitionRun(tm, mode, force, a4, a5, startClip, clip2a8, turnClip, timer, a10, forcedGait, forcedSprint).
struct TransitionRunArgs {
  int32_t mode;        // 1 by a stop target; 2 is 3 while graph 0x6341694 is 0xdbbbceaf; flags 0 0x100, >1 1, 3 4,
                       // 4 0x10, 5 0x20, 6 0x80
  bool force;          // enter without the stick; also the forced time and gait
  bool a4, a5;         // flags 0x40, 2
  uint32_t startClip;  // +0x23
  uint32_t clip2a8;    // +0x27
  uint32_t turnClip;   // +0x2b
  float timer;         // +0x3f; above 0 also the forced time and the packed direction +0x43
  bool a10;            // flags 8
  int32_t forcedGait;  // +0x37 with force
  float forcedSprint;  // +0x3b with force
};

struct TransitionRunEnv {
  virtual bool MoverHeld() = 0;              // [cache+0xf8] +0x45c == 1
  virtual const int32_t* StopTarget() = 0;   // the actor's component 0xb1f8210 +0x58, null without
  virtual bool StickGate(const Vec3& stick) = 0;  // 0x144ec00(actor, &stick)
  virtual bool HasGraph() = 0;               // [cache+0x50]
  virtual uint32_t GraphTag(uint32_t hash) = 0;   // 0x28cc260(graph, hash)
  // +0x43 by 0x13020c0: the actor's forward (+0x20) in 0x28a8970([cache+0x100] +0x88)'s frame, packed by
  // [0xc258ae0] vf+0x18, as Run's OnEnter decodes it (vf+0x20).
  virtual Vec3 ForcedDir() = 0;
  virtual bool Request(const RunEnterData& d) = 0;  // [tm+0x50] vf+0x50(0xb248790, &d)
};

// The HeroStateRun data constructor 0x1301d00: clips 0xccf0abb4 / 0xccf0abb4 / 0x6c5e4010, gait -1, gait set -1.
RunEnterData MakeRunEnterData();
// stickMin: 0x99c1820 (0.02).
bool TransitionRun(const TransitionRunArgs& a, const TransitionManager& tm, float stickMin, TransitionRunEnv& env);

}  // namespace msm2::state
