// What makes MSM2's combat camera the hero's camera (docs/re/combat-camera.md, section 7): the hero camera manager's selection 0x1065590 between its
// follow camera (handle +0x1a8) and its combat camera (+0x1ac), the predicates it asks, and the manager's batch update 0x105ba80, which weighs the
// enemies near the hero into the byte the selection reads (+0x142c). What a function reads outside the manager's own words comes in a struct, as in
// msm2/combat_camera.h.
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::combatcam {

// ActivationDists (0x10 bytes; SetDefaults vf10 0x1ec8a40).
struct ActivationDists {
    float perEnemyMin = 15.0f;  // +0x8: an enemy at this distance or nearer adds 1 to the total
    float perEnemyMax = 30.0f;  // +0xc: an enemy at this distance or farther adds 0
};
// CombatCameraConfig.Activation (+0x98, 0x30 bytes; SetDefaults 0x1ec89d0).
struct Activation {
    ActivationDists off;             // +0x8 CombatCameraOff: the distances while the combat camera is not the active one
    ActivationDists alreadyOn;       // +0x18 CombatCameraAlreadyOn
    float threshold = 0.6f;          // +0x28 ActivationThreshold: the total from which the combat camera is wanted
    float deactivationDelay = 5.0f;  // +0x2c DeactivationDelaySecs: how long the active combat camera is kept after its last reason
};

// One handle of the manager's enemy list (+0x1320, at most 64, count +0x1420; filled by the update 0x10665a0 through 0x36a8a70).
struct ActivationEnemy {
    bool present = false;   // the handle resolves to an actor (0x28a8970)
    bool rider = false;     // the actor has a RidableRider component (ClassInfo 0xad98d80): not counted
    bool placed = false;    // the actor has a transform (its first word): else its place is the engine's "nowhere" (-1048576 on each axis)
    Vec3 position{};        // the transform's +0x30
    uint16_t slot = 0;      // the actor's +0x8
    uint32_t serial = 0;    // the actor's +0xc: the handle is (serial & 0xfffff) | (slot & 0x7ff) << 20
};
struct ActivationIn {
    bool combatActive = false;  // the combat camera is the active one (Active() below on the manager's +0x1ac)
    float speed = 0.0f;         // the hero's speed: the answer of [cache+0xf0]'s vf27 (rdx the direction, xmm2 1.0, r9b 1, a fifth argument 0)
    Vec3 direction{};           // and the direction it writes (y is not read)
    Vec3 hero{};                // the manager's actor's position (0x29ba760)
    const ActivationEnemy* enemies = nullptr;
    int count = 0;              // +0x1420
};
struct ActivationOut {
    bool wanted = false;   // +0x142c: the total is at or above ActivationThreshold
    int32_t counted = 0;   // +0x1424: the enemies weighed (present, no rider)
    uint32_t last = 0;     // +0x1428: the last weighed enemy's handle
};
// 0x105ba80 (the camera manager's batch update 0x105a570 calls it on each manager). Every weighed enemy adds 1 - t, t the enemy's distance from the hero
// between PerEnemyMinDist and PerEnemyMaxDist (CombatCameraAlreadyOn's while the combat camera is the active one); while the hero moves faster than 1 m/s
// an enemy behind him (the flat direction to it against his direction: -0.7 or less) and farther than CombatCameraOff.PerEnemyMinDist adds nothing.
ActivationOut ActivationWeigh(const Activation& config, const ActivationIn& in);

// The predicates the selection asks (leaves of the exe).
// 0x9ca240(blender): the blender's byte +0x7b24 is set and one of its five timed entries (+0x7190, 0x58 apart) is on with a weight (+0x7860, 0x48 apart)
// of 1 (or a NaN: the compare is unordered-equal).
bool BlenderHoldsCamera(const uint8_t* blender);
// 0x9ca220(blender, layer): the layer's bit in +0x8488, for a layer up to 4.
bool BlenderLayerOn(const uint8_t* blender, uint32_t layer);
// 0x10395d0(the hero's CombatCameraManager, [cache+0x110]): 1 with its +0xc0 not zero, else 2 while the pivot blend component (handle +0x60) is on
// (0x9d5df0: its byte +0xb0), else 0.
int ManagerMode(uint32_t word, uint8_t pivotBlendOn);
// 0x10cb0d0(component [cache+0x1c0]): no inside a CameraContextVolume (0x33ddb20 on the +0x2f8 object of the component's +0x48 with ClassInfo 0xae76190);
// else yes unless bit 1 of the byte +0x770 of that object's +0x250 is set.
bool VolumeReason(bool inVolume, bool hasHero, uint8_t heroByte770);
// 0x8b4a90(component): the component's +0x4a4 names an object whose byte +0x120 (0x329f0b0) is 2.
bool FarReason(bool present, int8_t kind);

// The camera manager's words the selection reads and writes.
struct SelectState {
    uint32_t follow = 0;      // +0x1a8: the follow camera's handle
    uint32_t combat = 0;      // +0x1ac: the combat camera's
    uint32_t chosen = 0;      // +0x1b8: the one the selection last chose
    double lastReason = 0.0;  // +0x12c8: the game clock 0xc10e6e0 when a reason for the combat camera last held with one of the two cameras active
    float hold = 0.0f;        // +0x12d0: seconds the selection is still held off (reason 8)
    uint8_t byte12de = 0;     // +0x12de: cleared by every selection that chooses
    uint32_t block = 0;       // +0x1308: not zero: no combat camera unless the pivot blend is on (a mask: 0x105f98c .. 0x105f9d0 set and clear its bits)
    uint32_t force = 0;       // +0x130c: not zero: the combat camera whatever the reasons
    uint32_t reasons = 0;     // +0x1310: why the follow camera (kReason*)
    uint8_t wanted = 0;       // +0x142c: ActivationWeigh's answer
};
constexpr uint32_t kReasonMacro = 1,       // one of the hero's macro flags 0x3d5004
                   kReasonMacro2 = 2,      // macro flag 2 in a state that is not HeroStateMeleeParkourPivot
                   kReasonSwingJump = 4,   // HeroStateSwingJump without macro flag 0x2000
                   kReasonHold = 8,        // the hold-off time +0x12d0 is running
                   kReasonFall = 0x10,     // HeroStateFall for more than a second
                   kReasonSynced = 0x20,   // HeroStateSyncedAnimAttach
                   kReasonWallCrawl = 0x40,  // HeroStateWallCrawlEnter or one of the six wall crawl exits
                   kReasonNone = 0x80,     // a reason against it, a script's camera, or no reason for the combat camera
                   kReasonVolume = 0x100;  // the component [cache+0x1c0] says no (0x10cb0d0: a CameraContextVolume or the hero's byte +0x770 bit 1)
// The hero state's classes the selection asks for (ClassInfo_IsA 0x29ba530), a bit each.
constexpr uint32_t kStateParkourPivot = 1,   // 0xb23bcc0
                   kStateSwingJump = 2,      // 0xb2544a0
                   kStateFall = 4,           // 0xb244ea0
                   kStateSyncedAttach = 8,   // 0xb235280
                   kStateWebZip = 0x10,      // 0xb2550a0
                   kStateWebLineFire = 0x20,  // 0xb23f190
                   kStateWallCrawl = 0x40;   // 0xb25a3d0, 0xb25bca0, 0xb25bea0, 0xb25c0a0, 0xb25c2a0, 0xb25cda0 or 0xb25c4a0
struct SelectIn {
    float dt = 0.0f;           // the update's frame time (xmm1)
    bool cinematic = false;    // 0x1069280([cache+0x78]) is 4: the follow camera, at once
    uint32_t script = 0;       // [[cache+0x120]+0x68]: not zero: no combat camera, and the blend back takes 0.4 s
    uint32_t current = 0;      // the camera system's camera for the manager's player (0x2985910 on 0x9efee10)
    uint32_t pending = 0;      // and the one it is blending to, 0 for none (0x2985540)
    uint32_t owned = 0;        // [[cm+0x48]+0x20]: the camera the manager last asked for
    uint32_t macro = 0;        // the hero's macro flags [[cache+0xa8]+0x4c]
    uint8_t heroByte = 0;      // [[cache+0x250]+0x76f]: bit 5 keeps the follow camera while it is the owned one
    bool hasState = false;     // the hero's state has a class (the state object's vf9)
    uint32_t stateClasses = 0;  // kState*
    bool yankCollectible = false;  // the class is HeroStateWebYankCollectible itself (0xb2407a0)
    float timeInState = 0.0f;  // 0x3673d70
    uint8_t stateByte1d8 = 0;  // the state object's +0x1d8 (bit 4 lets the web line fire keep the combat camera)
    bool hasVolume = false;    // [cache+0x1c0] is there
    bool volumeYes = false;    // 0x10cb0d0 on it
    uint8_t preRotate = 0;     // 0x9d8a90: the combat camera actor's CombatCameraPreRotate component's byte +0x54
    bool blenderHolds = false;  // BlenderHoldsCamera on the combat camera actor's context blender
    bool blenderLayer4 = false;  // BlenderLayerOn(blender, 4)
    int managerMode = 0;       // ManagerMode
    uint32_t debugForce = 0;   // the global 0xc1e5a60: 1 is a reason
    uint32_t debugMode = 0;    // the global 0x99e7658: 2 the combat camera always, 1 by the reasons, else never (the image has 1)
    double clock = 0.0;        // the game clock 0xc10e6e0
    float deactivationDelay = 0.0f;  // Activation.DeactivationDelaySecs
    bool hasFar = false;       // the manager's handle +0x1314 resolves
    bool farYes = false;       // FarReason on it
};
struct SelectOut {
    enum Request : uint8_t { kNone, kCombat, kFollow } request = kNone;  // 0x105eb60(cm, blend time) / 0x105f0e0(cm, blend time, 0)
    float blendTime = 0.0f;      // -1: the camera's own blend
    bool pivotBlendOff = false;  // 0x103b5f0 was called on the hero's CombatCameraManager (the pivot blend's 0x9d60a0)
};
// The camera system's answer to "is this camera the active one": the one it blends to, else the current one.
inline bool CameraActive(uint32_t handle, const SelectIn& in) { return handle != 0 && (in.pending ? in.pending == handle : in.current == handle); }
// 0x1065590(cm, dt).
SelectOut Select(SelectState& cm, const SelectIn& in);

}  // namespace msm2::combatcam
