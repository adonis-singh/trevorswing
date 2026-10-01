#include "gta/move_ped.h"

namespace gta {
namespace {

// Parameter ids the two functions set on first use (.data 0x44c25a4-0x44c25bc, 0x44c26dc-0x44c271c).
constexpr uint32_t kMotionTasks = 0x3653e912, kMotionDuration = 0x03ff540d, kMotion = 0xcf5665ac,
                   kMotionTagSync = 0x0ef37865;
constexpr uint32_t kTaskNetwork = 0xd6b53085, kTaskDuration = 0xbccc20b8, kTaskTrigger = 0xc9b4499c,
                   kNoTask = 0xde513dcb, kTaskBlend = 0xdcd89684, kTaskMerge = 0xc37595a1, kTaskTagSync = 0xba9ad64c,
                   kTaskWeight = 0x4ec37db1;

}  // namespace

void setMotionTaskNetwork(mv::Instance& ped, mv::Instance* net, float duration, uint32_t flags) {
  ped.setFlag(kMotionTagSync, flags & 1);
  ped.setFloat(kMotionDuration, duration);
  ped.trigger(kMotion);
  ped.setNetwork(kMotionTasks, net);
}

void setTaskNetwork(mv::Instance& ped, mv::Instance* net, float duration, uint32_t flags) {
  ped.setFlag(kTaskTagSync, flags & 2);
  ped.setFloat(kTaskDuration, duration);
  ped.trigger(kTaskTrigger);
  ped.setFloat(kTaskWeight, 1.f);
  ped.setFlag(kNoTask, !net);
  ped.setFlag(kTaskBlend, net && !(flags & 1));
  ped.setFlag(kTaskMerge, net && (flags & 1));
  if (net) ped.setNetwork(kTaskNetwork, net);
}

}  // namespace gta
