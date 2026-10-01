#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/animgraph_initanim.h"

namespace msm2::animgraph {

namespace {
constexpr uint32_t kTroughEvent = 0x875e46a8, kAllowLoopEvent = 0xa5e6644e;
constexpr uint32_t kMaxRiseAngle = 0x6bb904b2, kStartRiseTime = 0xe57d12ea, kCustomLoopAnim = 0xa10a04ea;
}  // namespace

const animgraph::Instance& GraphInitAnimEnv::At(uint32_t cls) const {
  auto it = made_.find(cls);
  if (it == made_.end()) {
    std::fprintf(stderr, "InitAnim: event query on class %08x without an instance\n", cls);
    std::abort();
  }
  return *it->second;
}

bool GraphInitAnimEnv::Instance(uint32_t cls, float* duration) {
  if (!HasClass(cls)) return false;
  const animgraph::Instance& in = g_.Probe(cls);
  made_[cls] = &in;
  *duration = in.duration;
  return true;
}

float GraphInitAnimEnv::EventTime(uint32_t cls, uint32_t hash) {
  auto e = g_.FirstEvent(At(cls), hash);
  return e ? e->time : -1.0f;
}

bool GraphInitAnimEnv::KickEvent(uint32_t cls, float* time, float* f138, float* f13c) {
  auto e = g_.FirstEvent(At(cls), kTroughEvent);
  if (!e) return false;
  // Members the payload does not set keep the SwingTroughEvent object's -1 (Web_Swing_Kick_RH_A/LH_A's events have
  // no payload: recorded +0x238/+0x23c = -1 with the event's time at +0x234).
  const uint32_t* a = e->ev->Field(kMaxRiseAngle);
  const uint32_t* b = e->ev->Field(kStartRiseTime);
  *time = e->time;
  *f138 = a ? std::bit_cast<float>(*a) : -1.0f;
  *f13c = b ? std::bit_cast<float>(*b) : -1.0f;
  return true;
}

bool GraphInitAnimEnv::LoopEvent(uint32_t cls, float* time, uint32_t* loopClass) {
  auto e = g_.FirstEvent(At(cls), kAllowLoopEvent);
  if (!e) return false;
  const uint32_t* c = e->ev->Field(kCustomLoopAnim);
  *time = e->time;
  *loopClass = c ? *c : 0;
  return true;
}

bool GraphInitAnimEnv::HasClass(uint32_t cls) { return g_.data().classes.count(cls) != 0; }

}  // namespace msm2::animgraph
