// Camera2::CombatCameraContextBlender (ClassInfo 0xae767a0, 0x8ed8 bytes): the component of the combat camera actor that blends the
// CombatCameraContexts a fight asks for (ground, air, perch, ..., the named ones of moves) into the one the mover reads (docs/re/combat-camera.md).
// The functions work on the blender's image by offset. Ported: the update 0x9d2360 whole: the base context's choice 0x9d1e80, the external state
// 0x9d1b30, the put 0x9cc9f0 and the lookup 0x9c93b0 they use, the puts' start 0x9c6c40, a channel's blend for the six blended parts (0x9cee80
// BasePivot, 0x9cf4c0 CollisionSource, 0x9d0150 FOV, 0x9ce830 BaseCameraDistance, 0x9d07a0 PitchLimits, 0x9cfb00 DynamicPitch), the update's blend
// 0x9d1180 round them with BoomMod's mix 0x9c8da0, the ceiling context's mix 0x9d18c0. What they read of the scene, the parts' strings and the
// config's named contexts are calls on BlenderWorld.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::combatcam {

// One part of a CombatCameraContext as the blender holds it: a DDLScoped<CombatCameraContext...> (a vtable, a mask of written fields at +8 and
// +0x18, the fields from +0x28, IsModified among them).
struct BlenderWorld;
struct ContextPart {
  size_t size;           // the object's bytes
  size_t modified;       // IsModified, a byte
  uint64_t modifiedBit;  // its bit in the two masks
  // The operand order of two instructions differs between the parts' copies of the code (the results differ on a NaN and on -0 / +0):
  bool peakFirst;   // the fade's peak is vmaxss(peak, weight), else vmaxss(weight, peak)
  bool ratioFirst;  // a layer fading out has the weight vminss(weight / peak, its share), else vminss(its share, weight / peak)
  void (*lerp)(uint8_t* out, const uint8_t* a, const uint8_t* b, float t, BlenderWorld& world);  // out's value = a's + (b's - a's) t; none for a part that is not blended
  void (*copy)(uint8_t* out, const uint8_t* from, BlenderWorld& world);
  // What a put leaves in a part behind its value (the config's SourceNameHash, Priority, Requestor), each with its bit in the two masks.
  size_t name, priority, requestor;
  uint64_t nameBit, priorityBit, requestorBit;
};
// FOV, BaseCameraDistance and DynamicPitch: {f32 value +0x28, u8 IsModified +0x2c, three more words}, 0x40 bytes (copies 0x1ed9010, 0x1ed89c0,
// 0x1ed8f90: one code).
extern const ContextPart kNumberPart;
// BasePivot: {a vector in an object of its own +0x28 (x y z at +0x48), f32 +0x58, u8 IsModified +0x5c, three words}, 0x70 bytes (lerp 0x9c7130, copy
// 0x1ed8a40).
extern const ContextPart kPivotPart;
// PitchLimits: {five f32 from +0x28, u8 +0x3c, u8 IsModified +0x3d, three words}, 0x50 bytes (lerp 0x9c73d0, copy 0x1ed94e0).
extern const ContextPart kPitchLimitsPart;
// CollisionSource: {f32 CollisionSourceHeight +0x28, the joint's name (a string: 0x10 bytes, its hash +0x3c) +0x30, u8 IsModified +0x40, a word, f32
// CollisionSourceHeightOfJoint +0x48, two words}, 0x60 bytes (lerp 0x9c7210, copy 0x1ed8e70). The lerp takes the later value's joint and, when that
// one is named and the hero has it, eases HeightOfJoint to max(the joint's height, 1) from the earlier HeightOfJoint (from the height when that is
// below 0). The lerp marks the name's bit (2) whether or not the later value has a text. The global byte 0x9937450 that gates the joint is 1 in the image and has no writer.
extern const ContextPart kCollisionSourcePart;
// The two parts that are not blended: BoomMod {OffsetDist +0x28, DistMin, DistMax, ApplyDynamicFraming +0x34, the framing offsets, IsModified +0x48},
// 0x58 bytes (copy 0x1ed8d50), and ZoomToFitEnemiesByName {the name (a string) +0x28, IsModified +0x38}, 0x50 bytes (copy 0x1ed95d0).
extern const ContextPart kBoomPart, kZoomPart;

// A part's channel in the blender: five layers, each with the value a context asked for (`asked`, with its IsModified: the layer is in use), the
// value the layer started from (`from`), the value it has reached (`now`) and a fade. Layout for a part of V bytes: four arrays of five parts (the
// puts not yet started: `waiting`, at +0; from; now; asked), two arrays of five 0x48-byte fades (the waiting puts', the layers'), five weights, five
// stamps (the frame number at which each layer was put on), the weights' sum, a byte that says a put is waiting, the top layer in use. All eight
// parts have this layout; BoomMod's and ZoomToFitEnemiesByName's channels use neither `now` nor the weights' sum.
constexpr size_t ChannelFrom(size_t v, int layer) { return 5 * v + v * size_t(layer); }
constexpr size_t ChannelNow(size_t v, int layer) { return 10 * v + v * size_t(layer); }
constexpr size_t ChannelAsked(size_t v, int layer) { return 15 * v + v * size_t(layer); }
constexpr size_t ChannelFade(size_t v, int layer) { return 20 * v + 0x168 + 0x48 * size_t(layer); }
constexpr size_t ChannelWeight(size_t v, int layer) { return 20 * v + 0x2d0 + 4 * size_t(layer); }
constexpr size_t ChannelWaitingFade(size_t v, int layer) { return 20 * v + 0x48 * size_t(layer); }
constexpr size_t ChannelStamp(size_t v, int layer) { return 20 * v + 0x2e4 + 4 * size_t(layer); }  // u32
constexpr size_t ChannelTotal(size_t v) { return 20 * v + 0x2f8; }  // f32: the sum of the weights mixed into the result
constexpr size_t ChannelWaiting(size_t v) { return 20 * v + 0x2fc; }  // u8: a put waits in the channel (0x9c6c40 starts it)
constexpr size_t ChannelTop(size_t v) { return 20 * v + 0x300; }    // i32: the highest layer fading in or held, -1 without one
constexpr size_t ChannelSize(size_t v) { return 20 * v + 0x310; }
// A layer's fade (0x48 bytes).
constexpr size_t kFadeKind = 0x00,      // u32, of a waiting put: 0 put on for the context's Duration, 1 put on until taken off, above 1 a take-off
                 kFadeClock = 0x04,     // i32, the context's DurationType: 0: the hold time runs on the unscaled frame time, else on the scaled one
                 kFadeDuration = 0x08,  // the context's Duration
                 kFadeGainIn = 0x18,    // the context's GainIn
                 kFadeKeep = 0x45,      // u8, of a waiting take-off: the layer keeps its own fade
                 kFadeIn = 0x0c,        // the fade-in's length, seconds
                 kFadeOut = 0x10,       // the fade-out's length (set from kFadeOutTime times the peak when the hold time ends)
                 kFadeOutTime = 0x14,   // the context's blend-out time
                 kFadeGain = 0x1c,      // the context's spring gain (for the fade-out's spring)
                 kFadeHold = 0x20,      // the time the layer still holds; 0: until it is taken off
                 kFadeTimer = 0x24,     // the time left of the fade in progress; -1 at rest
                 kFadeSpringGain = 0x28, kFadeSpringDamp = 0x2c, kFadeSpringVel = 0x30, kFadeSpringRate = 0x34,  // SpringStep's c1, c2, velocity, maxRate
                 kFadeTarget = 0x38,    // 1 fading in or held, 0 fading out
                 kFadeWeight = 0x3c,    // the layer's weight, 0 .. 1
                 kFadePeak = 0x40,      // the highest weight it reached
                 kFadeSpring = 0x44;    // u8: the weight follows a spring instead of the timed curve

// 0x9d2410(fade, gain): the fade's spring from a gain: the gain made negative (0 is -1.6) and at least -15, the damping min(10 gain, -15), the
// rate -2 gain.
void FadeSpring(uint8_t* fade, float gain);

// 0x9ce830 (BaseCameraDistance; the same code at 0x9d0150 for FOV and 0x9cfb00 for DynamicPitch; 0x9cee80 for BasePivot and 0x9d07a0 for PitchLimits
// with the part's own lerp and copy)(channel, result, set, blender, unscaled dt, dt):
// steps the five layers' fades from the top one down, mixes the layers in use into `result` (the blended context's part) by their weights until
// the weights reach 0.99, and copies the top held layer's asked value into `set` (the second context's part). A weight follows the timed curve
// 6u^5 - 15u^4 + 10u^3 (in over kFadeIn; out from the peak over kFadeOut) or the spring; a layer fading in is `from` + (`asked` - `from`) weight;
// a layer that fades out to 0.01 is taken off. Returns whether any layer was in use.
bool ChannelBlend(uint8_t* channel, uint8_t* result, uint8_t* set, float unscaledDt, float dt, const ContextPart& part, BlenderWorld& world);

// ---- the blender's own words, and the contexts ------------------------------------------------------------------------------------------------
// A CombatCameraContext is 0x320 bytes: a header (priority, ModifyType, blend gains and times), then the parts, each behind its Modify byte:
// BasePivot +0x50 (Modify +0x4c), CollisionSource +0xc8 (+0xc0), BoomMod +0x130, FOV +0x190 (+0x188), BaseCameraDistance +0x1d8 (+0x1d0),
// PitchLimits +0x220 (+0x218), DynamicPitch +0x278 (+0x270), ZoomToFitEnemiesByName +0x2c0 (+0x2b8).
constexpr size_t kContextSize = 0x320, kCtxPivot = 0x50, kCtxCollisionSource = 0xc8, kCtxFov = 0x190, kCtxDistance = 0x1d8, kCtxPitchLimits = 0x220, kCtxDynamicPitch = 0x278;
constexpr size_t kCtxPriority = 0x28, kCtxModifyType = 0x2c, kCtxBlendType = 0x30, kCtxDurationType = 0x34, kCtxDuration = 0x38, kCtxGainIn = 0x3c, kCtxTimeIn = 0x40, kCtxGainOut = 0x44,
                 kCtxTimeOut = 0x48;
constexpr size_t kBlenderSize = 0x8ed8,     // ClassInfo 0xae767a0 +0x78
                 kBlenderBase = 0x70,       // u32: the base context's name hash
                 kBlenderExternal = 0x74,   // u32: the external state's name hash, on now
                 kBlenderExternalAsked = 0x78,  // u32: the one asked for
                 kBlenderBaseAgain = 0x7c,  // u8: put the base context on again
                 kBlenderExternalAgain = 0x7d,  // u8: the same for the external state
                 kBlenderActive = 0x7e,     // u8: the blender's camera is the active one
                 kBlenderSnap = 0x7f,       // u8: set by the mover's enter (0x9cac70) for an update of dt 0: layer 0 starts at full weight
                 kBlenderBaseClock = 0x80,  // f64: the game clock at the base context's last change
                 kBlenderExternalClock = 0x88,  // f64: the same for the external state
                 kBlenderCustom = 0x6e0,    // sixteen contexts put on by name from outside: {u32 name hash, a context +8}, 0x328 bytes each
                 kBlenderCustomMask = 0x3960,  // u64: which of them are in use
                 kBlenderPutLayers = 0x8488;   // u32: bit n: a put of this frame put a part on layer n (cleared by 0x9c6c40)
// The base contexts' name hashes (the CRC of "Ground" ...); the config holds them in this order from +0x30, 0x320 bytes each (ContextGround,
// ContextAirWithGroundBias, ContextGroundWithAirBias, ContextAir, ContextPerch, ContextBeam).
constexpr uint32_t kBaseGround = 0x9987cd0f, kBaseAirWithGroundBias = 0xb085c380, kBaseGroundWithAirBias = 0x7310f4c8, kBaseAir = 0x96359132, kBasePerch = 0x7097b112,
                   kBaseBeam = 0x81026eec;
constexpr uint32_t kExternalLastStand = 0xec8b1cf9;  // "LastStand": the external state 0x9d1b30 ends by itself
// A context's enums (re/enums.py): ModifyType kTemporary 0, kPermanent 1, kResetSelected 2, kResetAll 3, kLeaveAlone 4; BlendType kGain 0, kTime 1;
// DurationType kRealTime 0, kGameTime 1; DefaultPriority kAutoDetermine 0, kLowest 1, kDefault 2, kUndodgableAttack 3, kHeroHighPriority 4,
// kHighest 5.
constexpr size_t kBlenderCeiling = 0x90,    // f32: the ceiling context's weight, eased
                 kBlenderResult = 0x98,     // the blended context, the one the mover reads
                 kBlenderSet = 0x3b8;       // a second context: each part the top held layer asked for
// CombatCameraContextBlenderConfig (0x1638 bytes, [blender +0x50]): six base contexts from +0x30 (Ground, GroundWithAirBias, Air, AirWithGroundBias,
// Perch, Beam), CeilingContext +0x12f0, CeilingContextBlending +0x1610 (BeginDist +8, EndDist +0xc, the gains in and out +0x10 / +0x14).
constexpr size_t kBlenderConfigSize = 0x1638, kCfgCeilingContext = 0x12f0, kCfgCeilingBegin = 0x1618, kCfgCeilingEnd = 0x161c, kCfgCeilingGainIn = 0x1620, kCfgCeilingGainOut = 0x1624;

// The blender's channels: the six blended parts' (ChannelBlend's layout) and the two parts that are not blended, BoomMod and ZoomToFitEnemiesByName
// (five layers of the part, two arrays of five fades, five weights, the top layer in use).
constexpr size_t kChPivot = 0x3968, kChCollisionSource = 0x4538, kChFov = 0x4fc8, kChDistance = 0x57d8, kChPitchLimits = 0x5fe8, kChDynamicPitch = 0x6938, kChBoom = 0x7670,
                 kChZoom = 0x7fe8;  // the last two: the channel's `asked` array (0x9d1180 reads nothing before it); the channels begin at:
constexpr size_t kChBoomWhole = 0x7148, kChZoomWhole = 0x7b38;
constexpr size_t kCtxBoom = 0x130, kCtxZoom = 0x2c0;
constexpr size_t kBoomSize = 0x58, kBoomModified = 0x48, kZoomSize = 0x50, kZoomModified = 0x38;
constexpr size_t PickFade(size_t v, int layer) { return 5 * v + 0x168 + 0x48 * size_t(layer); }
constexpr size_t PickWeight(size_t v, int layer) { return 5 * v + 0x2d0 + 4 * size_t(layer); }
constexpr size_t PickTop(size_t v) { return 5 * v + 0x300; }

// The blender's words BoomMix keeps, and the stamps of BoomMod's layers.
constexpr size_t kBlenderSideAsked = 0x6d8,  // u32 behind the second context: 2 asks for the framing side 1, 1 for the side 2
                 kBoomStamp = 0x7b0c,        // five u32: the frame number at which each BoomMod layer was put on
                 kBlenderSide = 0x8ec0,      // u8: the dynamic framing's side: 0 none, 1 (DynamicFramingOffsetLeft), 2 (DynamicFramingOffsetRight)
                 kBlenderSideDir = 0x8ec4,   // Vec3: a direction to choose the side by, used when not zero
                 kBlenderSideRetry = 0x8ed0; // u8: the side could not be chosen (the hero behind the camera): choose again the next update
struct FramingScene {
  bool hero = false;      // the mover (handle +0x48) and its hero's actor ([0x994180(mover) +0x10]) exist; else the side stays
  Vec3 heroForward{};     // the matrix the hero's vf11 returns: row 2,
  Vec3 heroPosition{};    // row 3
  bool directed = false;  // 0x9d8a90(the mover's component 0x994a40) answers at least 1
  Vec3 direction{};       // that component's +0x88
  bool target = false;    // the mover's target actor (0x28a8970 of the handle mover +0xcc8) exists
  Vec3 actorPosition{};   // 0x378800(the hero's actor)
  Vec3 targetPosition{};  // 0x378800(the target actor)
  Vec3 cameraPosition{};  // 0x378800([blender +0x10]): the blender's own actor, the camera's
};

struct BlenderWorld {
  virtual ~BlenderWorld() = default;
  // CollisionSource's joint name: `part`'s string (+0x30: a text, its length +8 and hash +0xc) takes the text of `from`'s when that one has a
  // text (0x30c9440: in the copy, and in the lerp through 0x1edcbb0).
  virtual void JointName(uint8_t* part, const uint8_t* from) = 0;
  // The height of a joint (its name's hash) of the hero: 0x2b16f20 / 0x2b15dc0 on [[0x994180(mover) +0x10]] (not the node when its +0x5f is set): the
  // y of the transform's fourth row. false without the hero's actor or the joint.
  virtual bool JointHeight(uint32_t joint, float* y) = 0;
  // What BoomMix's choice of a framing side reads of the scene.
  virtual FramingScene Framing() = 0;
  // BoomMix's pitch framing on the mover's component at its handle +0xff8: on, 0x9d6d30(component, the handle bits of the mover's target actor,
  // handle mover +0xcc8) when the mover, that actor and the component exist; else, and for off, 0x9d6cd0(component).
  virtual void PitchFraming(bool on) = 0;
  // The string of 0x1ed95d0: the part's Name (+0x28) takes the text of `from`'s when that one has a text (0x30c9440).
  virtual void CopyName(uint8_t* part, const uint8_t* from) = 0;
  // The config's named context of a name hash (the map at blender +0x8490 gives its index in NamedContexts, 0x3093b20; the entry's context,
  // 0x1ed9af0 +0x18); null without one.
  virtual const uint8_t* NamedContext(uint32_t name) = 0;
};

// 0x9c93b0(blender, name hash, custom, out): the context of a name: with `custom` one of those put on by name from outside (blender +0x6e0), then
// the config's six base contexts, then the config's named ones. null for the name 0 and for a name nobody has. (The exe also leaves the named
// context's name text in *out; the put that gets it does not read it.)
const uint8_t* FindContext(const uint8_t* blender, const uint8_t* config, uint32_t name, bool custom, BlenderWorld& world);

// 0x9cc9f0(blender, context, name hash, layer, priority, requestor, takeOff, every, byName, byRequestor, the name's text, the owner's name): a
// context's parts are left waiting in their channels' layer (0x9c6c40 starts them at the next update), each part the context modifies: put on (the
// context's ModifyType kTemporary with a Duration, or kPermanent) or, with takeOff or kResetSelected / kResetAll, taken off; `every` (and
// kResetAll) takes the parts the context does not modify off too, by the layer's own fade; kLeaveAlone does nothing. A part refuses a put of
// lower priority than the one waiting or held in the layer from another requestor; a take-off byName / byRequestor is for the layer's held
// context of that name / requestor alone. priority: above 0 it replaces the context's DefaultPriority; kAutoDetermine (and anything above
// kHighest) becomes kHeroHighPriority for the hero's requests (requestor == hero, the handle 0x99c92c0) and kDefault for others. The two texts
// are not read.
struct ContextRequest {
  const uint8_t* context;
  uint32_t name;
  int layer;
  int priority;
  uint32_t requestor;
  bool takeOff, every, byName, byRequestor;
};
void ContextPut(uint8_t* blender, const ContextRequest& request, uint32_t hero, BlenderWorld& world);

// 0x9c6c40(blender): starts the puts that wait in the channels: a layer put on takes the waiting part as its asked value and the waiting fade, and
// starts from the blended part (from the layer's own value when a layer above it has a weight and it has one itself); a layer taken off starts to
// fade out. Layer 4's puts are dropped while the camera is not the active one. frame: the frame number 0xc10e6f4 (the layers' stamps).
void PutsStart(uint8_t* blender, uint32_t frame, BlenderWorld& world);

// What the update reads outside the blender.
struct UpdateInput {
  bool active = false;       // 0x3361940 of the blender's actor: its camera is the active one
  float dt = 0;              // the update's argument: the frame's dt times the component's time scale
  double timeScale = 1, frameTime = 0, clock = 0;  // 0xc10e6a0, 0xc10e6e8, 0xc10e6e0
  uint32_t frame = 0;        // 0xc10e6f4
  const uint8_t* mover = nullptr;  // the mover (handle blender +0x48): its framing targets (+0x580, 0x24 bytes each, flags +0x1c; count +0xcb8), +0xcc0, the
                                   // clock +0xcb0, the held distance +0x55c
  uint32_t requestor = 0;    // the handle bits of the blender's own actor (0x29ba730): the requestor of the update's own puts
  uint32_t hero = 0;         // the hero's handle 0x99c92c0
  // The hero's state (the component 0xb1f26d0 of the hero's actor: the object +0xf8 and the flags object +0x1f0); all 0 without them.
  float stateY = 0;          // the y of the vector the +0xf8 object's vf16 returns
  bool flag2 = false, flag8 = false, flag400 = false, flag200 = false;  // 0xfb94e0(the +0x1f0 object, 2 / 8 / 0x400 / 0x200)
  float externalScale = 1;   // 0x2daf300(0x9f97420, 3): the float 0x9f97444; the external state kExternalLastStand ends when it is 1
  bool ceiling = false;      // CeilingMix's found
  float ceilingDistance = 0; // and distance
};
// 0x9d1e80(blender): the base context by the hero's state: Perch (flag 0x400), Beam (0x200); with flag 2, or flag 8 and stateY below 0: after
// 0.5 s since the last change GroundWithAirBias when the mover's +0xcc0 is above 0, else Ground; else, within 0.2 s of the mover's clock +0xcb0:
// Air when +0xcc0 is above 0 or every framing target has the flag 0x800, else AirWithGroundBias. On a change (or the byte +0x7c) the old one
// and then the new one are put on layer 0 (priority kDefault, the blender's requestor).
void BaseContextStep(uint8_t* blender, const uint8_t* config, const UpdateInput& in, BlenderWorld& world);
// 0x9d1b30(blender): the external state: when the one asked for (+0x78) is not the one on (+0x74), or the byte +0x7d is set: the one on is taken
// off layer 2 (priority kLowest, by name and requestor) and the one asked for put on (priority by the context). kExternalLastStand is asked
// off after 0.5 s once externalScale is 1.
void ExternalStateStep(uint8_t* blender, const uint8_t* config, const UpdateInput& in, BlenderWorld& world);
// 0x9d2360(blender, dt): the update whole: +0x7e = active; the unscaled dt = the frame time over the time scale (0 for a scale not above 0); while
// active the two state steps; PutsStart; ContextsBlend; while active CeilingMix.
void BlenderUpdate(uint8_t* blender, const uint8_t* config, const UpdateInput& in, BlenderWorld& world);

// 0x9d1180(blender, unscaled dt, dt), the update's blend: the six channels in the order BasePivot, CollisionSource, FOV, BaseCameraDistance, PitchLimits,
// DynamicPitch, each leaving its result in the Modify byte before the blended part and the second context's IsModified in the one before that part;
// while no layer sets the second context's distance, the blended distance goes to the mover's held copy (mover +0x55c) by the weight the channel left
// short of 1, and the second context's takes it; then BoomMod and ZoomToFitEnemiesByName, which are not blended: the top layer in use is copied to
// both contexts, a layer whose hold time ends is taken off (its fade set up as ChannelBlend's, weight 0); BoomMix between the two. frame: the frame
// number 0xc10e6f4.
void ContextsBlend(uint8_t* blender, float heldDistance, float unscaledDt, float dt, uint32_t frame, BlenderWorld& world);

// 0x9c8da0(blender, the blended BoomMod's OffsetDist and DynamicFramingOffset and the second context's DynamicFramingOffset as they were before the
// update's pick, unscaled dt): the blended BoomMod is not the picked layer's but eased to it. The gain is that of the newest layer down to the first
// with a weight (its spring's gain, or max(-2.30258 / max(fade time, 0.1), -15)). The offset's target: the second context's OffsetDist within DistMin /
// DistMax of its distance, never past 0 against the offset's sign. The framing offset's target: |DynamicFramingOffsetLeft| or -|...Right| by the
// side the blender holds; the side is chosen the update after a layer with ApplyDynamicFraming is put on (asked for at +0x6d8, else by where the
// hero stands against a direction: docs/re/combat-camera.md 6). Without a modified BoomMod both targets are 0.
void BoomMix(uint8_t* blender, float offsetDist, float framingOffset, float setFramingOffset, float unscaledDt, uint32_t frame, BlenderWorld& world);

// 0x9d18c0(blender, unscaled dt), the update's last step while the combat camera is the active one: the ceiling context's weight eases
// (ExpDecay, the config's gain in when rising, else out) to Ramp(the ceiling's distance, BeginDist, EndDist), 0 without a ceiling; above 0 it
// mixes the parts the ceiling context modifies into the blended context. found / distance: the hero's component 0xc22b320, +0x2bc +0x1a5 (u8) and
// +0x2bc +0x18c.
void CeilingMix(uint8_t* blender, const uint8_t* config, bool found, float distance, float unscaledDt, BlenderWorld& world);

}  // namespace msm2::combatcam
