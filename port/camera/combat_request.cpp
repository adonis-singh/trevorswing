// The hero camera manager's two requests (msm2/combat_request.h, docs/log/claude-camhost.md round five). Every comparison follows the instruction the
// exe uses; tests/camera/combat_request_oracle.cpp checks the manager, the owner, the request and the calls against the exe.
#include "msm2/combat_request.h"

#include <cstring>

#include "msm2/combat_camera.h"
#include "msm2/combat_selection.h"

namespace msm2::combatcam {

namespace {
template <class T> T rd(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void wr(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

// "The camera system shows this camera": the camera the player's slot holds, replaced by the one it blends to while there is one.
// 0x2985910 and then 0x2985540 are both asked, in this order, every time.
bool CameraShown(RequestEnv& env, const uint8_t* owner, uint32_t handle) {
  const int32_t player = int8_t(owner[kOwnerPlayer]);  // movsx
  bool shown = env.CurrentCamera(player) == handle;
  const uint32_t pending = env.PendingCamera(player);
  if (pending != 0) shown = pending == handle;
  return shown;
}

// 0x35ddea0(0xa196530, owner, 7, 0): the layer's bit; the system applies at once when its word +0x2b4 is the owner's first word.
void PostLayer(RequestEnv& env, uint8_t* owner) {
  owner[kOwnerLayers] |= uint8_t(1u << kLayer);
  if (env.SystemSlot() == rd<uint32_t>(owner, kOwnerSlot)) env.ApplyCamera(owner, nullptr, 0);
}
// 0x35df670(0xa196530, owner, 7, handle, request): the handle in the layer's word, then the same test.
void PostCamera(RequestEnv& env, uint8_t* owner, uint32_t handle, const uint8_t* request) {
  wr<uint32_t>(owner, kOwnerCamera, handle);
  if (env.SystemSlot() == rd<uint32_t>(owner, kOwnerSlot)) env.ApplyCamera(owner, request, handle);
}
}  // namespace

void BlendRequestDefaults(uint8_t* r) {
  wr<uint32_t>(r, 0x5c, 0x3e4ccccdu);  // 0.2f
  wr<uint64_t>(r, 0x6c, 0);            // with the flags +0x70
  wr<uint64_t>(r, 0x48, 0);
  wr<uint32_t>(r, 0x50, 0);
  wr<uint32_t>(r, kReqFlags, rd<uint32_t>(r, kReqFlags) | 1);
  wr<uint64_t>(r, kReqType, 0);        // with +0x44
  wr<uint64_t>(r, kReqTime, 0);        // with +0x58
  wr<uint32_t>(r, 0x68, 0);
  r[kReqBytes64] = 0;
  wr<uint32_t>(r, kReqParam60, 0x3e4ccccdu);
}

void BlendRequestFlagBit0(uint8_t* r, bool on) {
  const uint32_t flags = rd<uint32_t>(r, kReqFlags);
  wr<uint32_t>(r, kReqFlags, on ? (flags | kReqFlagBit0) : (flags & ~kReqFlagBit0));
}

bool BlendRequestDefined(size_t off) { return (off >= kReqType && off <= kReqBytes64) || (off >= 0x68 && off < 0x74); }

void RequestCombat(uint8_t* cm, float time, RequestEnv& env) {
  uint8_t* owner = rd<uint8_t*>(cm, kCmOwner);
  const uint32_t override = rd<uint32_t>(cm, kCmOverride);
  if (env.ResolveActor(override) != nullptr && rd<uint32_t>(owner, kOwnerCamera) == override) return;  // the override camera is the owner's
  const uint32_t combat = rd<uint32_t>(cm, kCmCombat);
  if (combat != 0 && CameraShown(env, owner, combat)) return;

  void* combatActor = env.ResolveActor(combat);  // the exe does not test it
  uint8_t* preRotate = env.FindComponent(combatActor, Component::kPreRotate);
  uint8_t* blender = env.FindComponent(combatActor, Component::kBlender);

  alignas(16) uint8_t request[kReqSize] = {};
  BlendRequestDefaults(request);
  if (!(time >= 0.0f)) {  // vcomiss / jae: a negative time and a NaN
    if (preRotate[kPreRotateMode] != 0) time = kBlendToCombatPreRotate;
    else time = BlenderHoldsCamera(blender) ? kBlendToCombatTimed : kBlendToCombat;
  }
  wr<uint32_t>(request, kReqFlags, rd<uint32_t>(request, kReqFlags) | kReqFlagBlend);
  wr<uint32_t>(request, kReqType, 1);
  wr<float>(request, kReqTime, time);
  BlendRequestFlagBit0(request, true);
  if (cm[kCmCut] != 0) {
    wr<float>(request, kReqTime, 0.0f);
    BlendRequestFlagBit0(request, true);
  }
  if (cm[kCmHold] != 0) wr<float>(request, kReqTime, 0.0f);  // vblendvps on the byte: the time kept only while it is zero

  // The follow camera is the one shown: the camera left hands its pivot component over.
  const uint32_t follow = rd<uint32_t>(cm, kCmFollow);
  if (follow != 0 && CameraShown(env, owner, follow)) {
    if (void* followActor = env.ResolveActor(follow)) {
      uint8_t* from = env.FindComponent(followActor, Component::kPivot);
      uint8_t* to = env.FindComponent(combatActor, Component::kPivot);
      if (from != nullptr && to != nullptr) env.CopyPivotComponent(to, from);
    }
  }
  wr<float>(request, kReqEight, kRequestEight);
  PostLayer(env, owner);
  PostCamera(env, owner, combat, request);
}

void RequestFollow(uint8_t* cm, float time, uint32_t mode, RequestEnv& env) {
  uint8_t* owner = rd<uint8_t*>(cm, kCmOwner);
  const uint32_t override = rd<uint32_t>(cm, kCmOverride);
  if (env.ResolveActor(override) != nullptr && rd<uint32_t>(owner, kOwnerCamera) == override) return;

  const uint32_t follow = rd<uint32_t>(cm, kCmFollow);
  void* followActor = env.ResolveActor(follow);  // may be null while the follow camera is the one shown; else the exe does not test it
  cm[kCmFollowByte] = 0;

  if (follow == 0 || !CameraShown(env, owner, follow)) {
    uint8_t* cameraComponent = env.FindComponent(followActor, Component::kCameraComponent);
    const float weight = env.CameraWeight(cameraComponent);
    const bool snap = !(weight < 0.0f || weight > 0.0f);  // vucomiss / jne: equal to 0 or unordered
    env.FollowControllerUpdate(cm + kCmFollowController, kFollowUpdateDt, snap, false);

    alignas(16) uint8_t request[kReqSize] = {};
    BlendRequestDefaults(request);
    if (time < 0.0f) time = kBlendToFollow;  // vcmpltss
    wr<float>(request, kReqTime, time);
    wr<uint32_t>(request, kReqFlags, rd<uint32_t>(request, kReqFlags) | kReqFlagBlend | (!(time >= kBlendNoTime) ? kReqFlagNoTime : 0u));  // vcomiss / cmovb
    wr<uint32_t>(request, kReqType, 0);
    if (cm[kCmCut] != 0) {
      wr<float>(request, kReqTime, 0.0f);
      BlendRequestFlagBit0(request, true);
    }
    const bool bit0 = mode - 1 <= 1;  // setbe on (mode - 1) as unsigned
    if (mode == 0) {
      const uint32_t combat = rd<uint32_t>(cm, kCmCombat);
      if (combat != 0 && CameraShown(env, owner, combat)) {
        // The combat camera is the one shown: its pivot component goes to the follow camera, the request is of type 1, and a combat mover past its
        // limit (0x995030: the byte +0x1079) cuts.
        if (void* combatActor = env.ResolveActor(combat)) {
          uint8_t* from = env.FindComponent(combatActor, Component::kPivot);
          uint8_t* to = env.FindComponent(followActor, Component::kPivot);
          if (from != nullptr && to != nullptr) env.CopyPivotComponent(to, from);
        }
        wr<uint32_t>(request, kReqType, 1);
        void* again = env.ResolveActor(combat);  // resolved a second time, and not tested
        const uint8_t* combatMover = env.FindComponent(again, Component::kCombatMover);
        if (combatMover[kPastLimit] != 0) wr<float>(request, kReqTime, 0.0f);
      }
      BlendRequestFlagBit0(request, true);  // every way out of mode 0 passes 0x29873f0 with 1
    } else {
      BlendRequestFlagBit0(request, bit0);
      if (mode == 2) wr<uint32_t>(request, kReqFlags, rd<uint32_t>(request, kReqFlags) | kReqFlagMode2);
    }
    PostLayer(env, owner);
    PostCamera(env, owner, rd<uint32_t>(cm, kCmFollow), request);
  }

  // The tail, also when the follow camera was already the one shown.
  if (followActor == nullptr) return;
  uint8_t* mover = env.FindComponent(followActor, Component::kFollowMover);
  if (mover == nullptr) return;
  alignas(16) uint8_t config[kUserConfigSize];
  env.ConfigConstruct(config);
  env.ConfigDefaults(config);
  const uint8_t* user = env.UserConfig(cm[kCmUserConfigFlag]);
  env.ConfigCopy(config, user);
  if (cm[kCmControllerFlag] != 0) config[kUserConfigByte] = 0;
  uint64_t target = rd<uint64_t>(cm, kCmSlots + 0x10);
  if (target == 0) target = rd<uint64_t>(cm, kCmSlots + 8);
  if (target == 0) target = rd<uint64_t>(cm, kCmSlots);
  if (target == 0) target = rd<uint64_t>(cm, kCmFallbackTarget);
  env.AimFollowCamera(cm, target);
  env.FollowMoverArm(mover, true);
  env.SelectFollowRig(cm);
  env.ConfigDestroy(config);
}

}  // namespace msm2::combatcam
