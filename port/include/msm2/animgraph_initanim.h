// SwingProc_InitAnim's graph queries (msm2/anim_initanim.h) over an animgraph::Graph: new instances
// (0x28ce180), event times (0x28d7820), the SwingTroughEvent and AllowLoopEvent payloads (FindWingsuit 0x23cd870,
// 0x23cd820) and class lookups (0x28cd810). The hero answers (chase, indoors, input axis, character) are left to
// the caller.
#pragma once

#include <cstdint>
#include <unordered_map>

#include "msm2/anim_initanim.h"
#include "msm2/animgraph.h"

namespace msm2::animgraph {

struct GraphInitAnimEnv : anim::SwingInitAnimEnv {
  explicit GraphInitAnimEnv(Graph& g) : g_(g) {}
  bool Instance(uint32_t cls, float* duration) override;
  float EventTime(uint32_t cls, uint32_t hash) override;
  bool KickEvent(uint32_t cls, float* time, float* f138, float* f13c) override;
  bool LoopEvent(uint32_t cls, float* time, uint32_t* loopClass) override;
  bool HasClass(uint32_t cls) override;

 protected:
  Graph& g_;
  // Each Instance(cls) makes a new instance; the event queries read the newest of that class.
  std::unordered_map<uint32_t, const animgraph::Instance*> made_;
  const animgraph::Instance& At(uint32_t cls) const;
};

}  // namespace msm2::animgraph
