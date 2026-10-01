#include "gta/move_ped.h"

namespace gta {
namespace {

// Parameter ids the three functions set on first use (.data 0x44c25a4-0x44c25bc, 0x44c2684-0x44c26d4,
// 0x44c26dc-0x44c271c).
constexpr uint32_t kMotionTasks = 0x3653e912, kMotionDuration = 0x03ff540d, kMotion = 0xcf5665ac,
                   kMotionTagSync = 0x0ef37865;
constexpr uint32_t kTaskNetwork = 0xaf53ded1, kTaskDuration = 0x1cd2c3fb, kTaskTrigger = 0xb9fcbe75,
                   kNoTask = 0x6e217726, kTaskBlend = 0x3c8d4f86, kTaskMerge = 0xfcfb175a, kTaskTagSync = 0x5dda6169,
                   kTaskFlag2 = 0x75e32e59, kTaskFlag3 = 0x7c41cb1d, kTaskFlag4 = 0x69eff817;
constexpr uint32_t kSecondaryNetwork = 0xd6b53085, kSecondaryDuration = 0xbccc20b8, kSecondaryTrigger = 0xc9b4499c,
                   kNoSecondary = 0xde513dcb, kSecondaryBlend = 0xdcd89684, kSecondaryMerge = 0xc37595a1,
                   kSecondaryTagSync = 0xba9ad64c, kSecondaryWeight = 0x4ec37db1;

}  // namespace

void setMotionTaskNetwork(mv::Instance& ped, mv::Instance* net, float duration, uint32_t flags) {
  ped.setFlag(kMotionTagSync, flags & 1);
  ped.setFloat(kMotionDuration, duration);
  ped.trigger(kMotion);
  ped.setNetwork(kMotionTasks, net);
}

void setTaskNetwork(mv::Instance& ped, mv::Instance* net, float duration, uint32_t flags) {
  ped.setFlag(kTaskTagSync, flags & 2);
  ped.setFlag(kTaskFlag2, flags & 4);
  ped.setFlag(kTaskFlag3, flags & 8);
  ped.setFlag(kTaskFlag4, flags & 0x10);
  ped.setFloat(kTaskDuration, duration);
  ped.trigger(kTaskTrigger);
  ped.setFlag(kNoTask, !net);
  ped.setFlag(kTaskBlend, net && !(flags & 1));
  ped.setFlag(kTaskMerge, net && (flags & 1));
  if (net) ped.setNetwork(kTaskNetwork, net);
}

void setSecondaryTaskNetwork(mv::Instance& ped, mv::Instance* net, float duration, uint32_t flags) {
  ped.setFlag(kSecondaryTagSync, flags & 2);
  ped.setFloat(kSecondaryDuration, duration);
  ped.trigger(kSecondaryTrigger);
  ped.setFloat(kSecondaryWeight, 1.f);
  ped.setFlag(kNoSecondary, !net);
  ped.setFlag(kSecondaryBlend, net && !(flags & 1));
  ped.setFlag(kSecondaryMerge, net && (flags & 1));
  if (net) ped.setNetwork(kSecondaryNetwork, net);
}

}  // namespace gta
