// How the hero camera manager asks the camera system for the combat camera (0x105eb60) and for the follow camera (0x105f0e0) and how long the blend takes
// (docs/re/combat-camera.md section 7b; docs/log/claude-camhost.md round five). The selection (msm2/combat_selection.h) decides WHEN; these two functions
// build the camera system's blend request (time, type, flags), put it on the manager's player (layer 7), and carry the camera actor's component 0xc1fe940
// between the two camera actors. The manager is its image, as the mover is in msm2/combat_camera.h; everything the functions call outside it is the
// RequestEnv, one method per exe function, in the exe's order. The mover's enter is NOT called here: the camera system (0x35ddd00, ApplyCamera) runs it.
#pragma once
#include <cstddef>
#include <cstdint>

namespace msm2::combatcam {

// The hero camera manager's words (the object 0x10665a0 updates; 0x1440 bytes). The selection's own words (+0x12c8 ..) are in msm2/combat_selection.h.
constexpr size_t kCmOwner = 0x48,           // ptr: the camera owner object [cm+0x48] (kOwner* below): the camera system's record of the manager's player
                 kCmCache = 0x78,           // ptr: the hero's cache object; [cache+0x80] is the object the user config is picked from (UserConfig below)
                 kCmFollowController = 0x3a8,  // the FollowController embedded in the manager (FollowController_Update's first argument)
                 kCmUserConfigFlag = 0x3a0,    // u8: the flag 0x107d9e0 picks the user config by
                 kCmSlots = 0x2c0,          // 3 x u64 (+0x2c0, +0x2c8, +0x2d0): the follow request's aim target is the last of them that is not zero ...
                 kCmFallbackTarget = 0x398,  // u64: ... else this one
                 kCmFollow = 0x1a8,         // u32: the follow camera's handle
                 kCmCombat = 0x1ac,         // u32: the combat camera's handle
                 kCmOverride = 0x200,       // u32: the override camera's handle: while it is the owner's camera nothing is requested
                 kCmControllerFlag = 0x1262,  // u8: = the FollowController's +0xeba; set: the temporary user config's byte +0x80 is cleared
                 kCmCut = 0x1270,           // u8: not zero: the blend takes 0 s
                 kCmHold = 0x12de,          // u8: not zero: the blend takes 0 s (the selection clears it; 0x1065590)
                 kCmFollowByte = 0x1303;    // u8: cleared by the follow request

// The camera owner object [cm+0x48] (the camera system 0xa196530 keeps one per player).
constexpr size_t kOwnerSlot = 0,            // u32: compared with the camera system's word +0x2b4: equal -> the system applies the change at once
                 kOwnerCamera = 0x20,       // u32: the camera of layer 7 (0x35df670 stores a handle at +4 + 4 x layer); the manager's owned camera
                 kOwnerLayers = 0x24,       // u8: the layers in use; 0x35ddea0 sets the bit of the layer
                 kOwnerPlayer = 0x25;       // s8: the player index the camera system's queries 0x2985910 / 0x2985540 take (sign-extended)
constexpr int kLayer = 7;                    // the layer both requests use

// The blend request the camera system takes (0x35df670's fifth argument; a stack object of the exe, 0x2984ae0 constructs the words from +0x40).
constexpr size_t kReqSize = 0x80,
                 kReqType = 0x40,    // u32: 0 the from pose is the left camera's, 1 it follows the to node (the combat request; the follow request when the combat camera is active)
                 kReqTime = 0x54,    // f32: seconds the blend takes
                 kReqParam5c = 0x5c,  // f32: 0.2 by default (0x2984ae0), not changed here
                 kReqParam60 = 0x60,  // f32: 0.2 by default, not changed here
                 kReqBytes64 = 0x64,  // u8 (+0x68 u32, +0x6c f32): zero by default; +0x6c is 8.0 in the combat request
                 kReqEight = 0x6c,    // f32: 8.0 in the combat request, 0 in the follow request
                 kReqFlags = 0x70;    // u32: bit 0 (0x29873f0), 0x80 both requests, 2 the follow request with a time below 0.0001 s, 0x20 the follow request in mode 2
constexpr uint32_t kReqFlagBit0 = 1, kReqFlagBlend = 0x80, kReqFlagNoTime = 2, kReqFlagMode2 = 0x20;
// 0x2984ae0(request): the words from +0x40 to the end of +0x70 set (see the .cpp), flags = 1.
void BlendRequestDefaults(uint8_t* request);
// 0x29873f0(request, on): bit 0 of the flags set or cleared.
void BlendRequestFlagBit0(uint8_t* request, bool on);
// The bytes of a request that 0x2984ae0 and the requests write (the others are the exe's stack: not defined).
bool BlendRequestDefined(size_t offset);

// The blend times (.rdata of the exe; the first float of each constant's row).
constexpr float kBlendToCombat = 2.0f,           // 0x52f9598: 0x105eb60 with a time below 0 and nothing else
                kBlendToCombatTimed = 0.5f,      // 0x52f7df0: ... while the context blender holds a full timed entry (BlenderHoldsCamera)
                kBlendToCombatPreRotate = 0.25f,  // 0x52f8510: ... while the pre-rotate component is in a mode (its byte +0x54)
                kBlendToFollow = 0.75f,          // 0x52f91cc: 0x105f0e0 with a time below 0
                kBlendNoTime = 9.99999974737875e-05f;  // 0x52f7dd4: a follow time below this (or not a number) sets kReqFlagNoTime
constexpr float kRequestEight = 8.0f;            // 0x53059b8
constexpr float kFollowUpdateDt = 0.00999999977648258f;  // 0x5301270: the FollowController's update before the follow request
constexpr size_t kPreRotateMode = 0x54;          // u8 of the combat camera actor's component 0xae76cb0 (0x9d8a90): in a mode

// The classes the exe looks components up by (RVAs of their ClassInfo in the exe's .data).
enum class Component : uint64_t {
  kPreRotate = 0xae76cb0,   // CombatCameraPreRotate, on the combat camera's actor
  kBlender = 0xae767a0,     // CombatCameraContextBlender, on the combat camera's actor
  kPivot = 0xc1fe940,       // the component both camera actors have whose words 0x33336f0 copies (the camera's own target blender; +0x6c, +0x88, +0x9c)
  kCameraComponent = 0xbae3190,  // the follow camera actor's camera component (0x29838f0: its weight in the camera system)
  kCombatMover = 0xae73370,  // Camera2::CombatCameraMover on the combat camera's actor
  kFollowMover = 0xae73660,  // FollowCameraMover on the follow camera's actor
};

constexpr size_t kUserConfigSize = 0x90;  // the temporary FollowCameraUserConfig of the follow request (the exe's stack; +0x80 is the byte it clears)
constexpr size_t kUserConfigByte = 0x80;

// Everything the two functions call outside the manager's image. The exe never tests an actor or a component for null where noted: those methods
// must answer (the camera of the manager's own handles, the combat camera's pre-rotate and context blender, the follow camera's camera component and
// the combat mover when the follow request asks for them); the port does not test them either.
struct RequestEnv {
  virtual ~RequestEnv() = default;
  virtual void* ResolveActor(uint32_t handle) = 0;                     // 0x28a8970(&handle): the actor, null for a handle that does not resolve
  virtual uint32_t CurrentCamera(int32_t player) = 0;                  // 0x2985910(0x9efee10, out, player): the camera system's camera for the player
  virtual uint32_t PendingCamera(int32_t player) = 0;                  // 0x2985540(0x9efee10, out, player): the one it is blending to, 0 for none
  // 0x29bd860(actor + 0x80, class) when the actor's word +0x88 is not zero, else 0x29bea20(actor + 0x58, class): the component of the class, null for none.
  virtual uint8_t* FindComponent(void* actor, Component cls) = 0;
  virtual float CameraWeight(uint8_t* cameraComponent) = 0;            // 0x29838f0: the camera's weight in the camera system (0x2985020 on 0x9efee10)
  virtual void CopyPivotComponent(uint8_t* to, uint8_t* from) = 0;     // 0x33336f0(to, from): +0x6c, +0x88, +0x9c and the flags +0x12c / +0x12e
  virtual uint32_t SystemSlot() = 0;                                   // the word +0x2b4 of the camera system 0xa196530
  // 0x35ddd00(system 0xa196530, owner, request, handle): the camera system applies the owner's layers: the blend itself, the mover's enter. The first
  // call of a request has no request (null) and handle 0; the second carries the request (kReqSize bytes, only the defined ones count) and the camera.
  virtual void ApplyCamera(uint8_t* owner, const uint8_t* request, uint32_t handle) = 0;
  // ---- the follow request only
  virtual void FollowControllerUpdate(uint8_t* controller, float dt, bool snap, bool hold) = 0;  // 0xf7ee30(manager + 0x3a8, 0.01, ?, 0)
  virtual void ConfigConstruct(uint8_t* config) = 0;                   // 0x1dc61a0: the temporary FollowCameraUserConfig on the stack
  virtual void ConfigDefaults(uint8_t* config) = 0;                    // 0x1dc7f30 (FollowCameraUserConfig::vf10)
  virtual const uint8_t* UserConfig(uint8_t flag) = 0;                 // 0x107d9e0([[manager + 0x78] + 0x80], flag): the user config to copy
  virtual void ConfigCopy(uint8_t* config, const uint8_t* from) = 0;   // 0x1dc73f0(config, from)
  virtual void AimFollowCamera(uint8_t* manager, uint64_t target) = 0;  // 0x105def0(manager, target): yaw / pitch (+0x12d4 / +0x12d8) onto the follow mover
  virtual void FollowMoverArm(uint8_t* mover, bool on) = 0;            // 0x99a5c0(follow mover, 1)
  virtual void SelectFollowRig(uint8_t* manager) = 0;                  // 0x1062c30(manager)
  virtual void ConfigDestroy(uint8_t* config) = 0;                     // 0x1dc6310
};

// 0x105eb60(manager, time): the combat camera is asked for. Nothing happens while the override camera is the owner's camera or the combat camera is
// already the one the camera system shows (or blends to). A time below 0 (or not a number) is kBlendToCombatPreRotate with the pre-rotate component in a
// mode, else kBlendToCombatTimed while the blender holds a full timed entry, else kBlendToCombat; the request has type 1, flags 0x81, +0x6c 8.0, and a
// time of 0 while kCmCut or kCmHold is set. While the follow camera is the one shown the follow actor's kPivot component is copied onto the combat actor's.
void RequestCombat(uint8_t* manager, float time, RequestEnv& env);

// 0x105f0e0(manager, time, mode): the follow camera is asked for. mode 0 is the selection's. Same early outs for the override camera and for the follow
// camera already shown (then only the tail below runs). A time below 0 is kBlendToFollow; flags 0x80, plus 2 when the time is below kBlendNoTime, plus
// 0x20 in mode 2; bit 0 is set for modes 0, 1 and 2 and cleared for the others; mode 0 with the combat camera shown copies the pivot component from the
// combat camera to the follow camera, makes the request type 1 and, with the combat mover's collision scale past its limit (+0x1079), a cut (time 0).
// The tail (the follow actor and its FollowCameraMover resolve): a temporary user config, the aim of the follow camera from the manager's yaw and pitch,
// the mover armed, the rig selected.
void RequestFollow(uint8_t* manager, float time, uint32_t mode, RequestEnv& env);

}  // namespace msm2::combatcam
