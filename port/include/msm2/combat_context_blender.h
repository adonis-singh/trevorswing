// Camera2::CombatCameraContextBlender (ClassInfo 0xae767a0, 0x8ed8 bytes): the component of the combat camera actor that blends the
// CombatCameraContexts a fight asks for (ground, air, perch, ..., the named ones of moves) into the one the mover reads (docs/re/combat-camera.md).
// The functions work on the blender's image by offset. Ported so far: a channel's blend for five of the six blended parts (0x9cee80 BasePivot, 0x9d0150 FOV, 0x9ce830 BaseCameraDistance, 0x9d07a0
// PitchLimits, 0x9cfb00 DynamicPitch; not CollisionSource's 0x9cf4c0), the update's blend 0x9d1180 round them (BoomMod's mix 0x9c8da0 and
// CollisionSource behind BlenderWorld), the ceiling context's mix 0x9d18c0.
#pragma once
#include <cstddef>
#include <cstdint>

namespace msm2::combatcam {

// One part of a CombatCameraContext as the blender holds it: a DDLScoped<CombatCameraContext...> (a vtable, a mask of written fields at +8 and
// +0x18, the fields from +0x28, IsModified among them).
struct ContextPart {
  size_t size;           // the object's bytes
  size_t modified;       // IsModified, a byte
  uint64_t modifiedBit;  // its bit in the two masks
  // The operand order of two instructions differs between the parts' copies of the code (the results differ on a NaN and on -0 / +0):
  bool peakFirst;   // the fade's peak is vmaxss(peak, weight), else vmaxss(weight, peak)
  bool ratioFirst;  // a layer fading out has the weight vminss(weight / peak, its share), else vminss(its share, weight / peak)
  void (*lerp)(uint8_t* out, const uint8_t* a, const uint8_t* b, float t);  // out's value = a's + (b's - a's) t
  void (*copy)(uint8_t* out, const uint8_t* from);
};
// FOV, BaseCameraDistance and DynamicPitch: {f32 value +0x28, u8 IsModified +0x2c, three more words}, 0x40 bytes (copies 0x1ed9010, 0x1ed89c0,
// 0x1ed8f90: one code).
extern const ContextPart kNumberPart;
// BasePivot: {a vector in an object of its own +0x28 (x y z at +0x48), f32 +0x58, u8 IsModified +0x5c, three words}, 0x70 bytes (lerp 0x9c7130, copy
// 0x1ed8a40).
extern const ContextPart kPivotPart;
// PitchLimits: {five f32 from +0x28, u8 +0x3c, u8 IsModified +0x3d, three words}, 0x50 bytes (lerp 0x9c73d0, copy 0x1ed94e0).
extern const ContextPart kPitchLimitsPart;

// A part's channel in the blender: five layers, each with the value a context asked for (`asked`, with its IsModified: the layer is in use), the
// value the layer started from (`from`), the value it has reached (`now`) and a fade. Layout for a part of V bytes: four arrays of five parts (a
// spare one, from, now, asked), two arrays of five 0x48-byte fades (a spare one, the fades), five weights, the weights' sum, the top layer in use.
constexpr size_t ChannelFrom(size_t v, int layer) { return 5 * v + v * size_t(layer); }
constexpr size_t ChannelNow(size_t v, int layer) { return 10 * v + v * size_t(layer); }
constexpr size_t ChannelAsked(size_t v, int layer) { return 15 * v + v * size_t(layer); }
constexpr size_t ChannelFade(size_t v, int layer) { return 20 * v + 0x168 + 0x48 * size_t(layer); }
constexpr size_t ChannelWeight(size_t v, int layer) { return 20 * v + 0x2d0 + 4 * size_t(layer); }
constexpr size_t ChannelTotal(size_t v) { return 20 * v + 0x2f8; }  // f32: the sum of the weights mixed into the result
constexpr size_t ChannelTop(size_t v) { return 20 * v + 0x300; }    // i32: the highest layer fading in or held, -1 without one
constexpr size_t ChannelSize(size_t v) { return 20 * v + 0x310; }
// A layer's fade (0x48 bytes).
constexpr size_t kFadeClock = 0x04,     // i32: 0: the hold time runs on the unscaled frame time, else on the scaled one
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
bool ChannelBlend(uint8_t* channel, uint8_t* result, uint8_t* set, float unscaledDt, float dt, const ContextPart& part);

// ---- the blender's own words, and the contexts ------------------------------------------------------------------------------------------------
// A CombatCameraContext is 0x320 bytes: a header (priority, ModifyType, blend gains and times), then the parts, each behind its Modify byte:
// BasePivot +0x50 (Modify +0x4c), CollisionSource +0xc8 (+0xc0), BoomMod +0x130, FOV +0x190 (+0x188), BaseCameraDistance +0x1d8 (+0x1d0),
// PitchLimits +0x220 (+0x218), DynamicPitch +0x278 (+0x270), ZoomToFitEnemiesByName +0x2c0 (+0x2b8).
constexpr size_t kContextSize = 0x320, kCtxPivot = 0x50, kCtxCollisionSource = 0xc8, kCtxFov = 0x190, kCtxDistance = 0x1d8, kCtxPitchLimits = 0x220, kCtxDynamicPitch = 0x278;
constexpr size_t kBlenderSize = 0x8ed8,     // ClassInfo 0xae767a0 +0x78
                 kBlenderCeiling = 0x90,    // f32: the ceiling context's weight, eased
                 kBlenderResult = 0x98,     // the blended context, the one the mover reads
                 kBlenderSet = 0x3b8;       // a second context: each part the top held layer asked for
// CombatCameraContextBlenderConfig (0x1638 bytes, [blender +0x50]): six base contexts from +0x30 (Ground, GroundWithAirBias, Air, AirWithGroundBias,
// Perch, Beam), CeilingContext +0x12f0, CeilingContextBlending +0x1610 (BeginDist +8, EndDist +0xc, the gains in and out +0x10 / +0x14).
constexpr size_t kBlenderConfigSize = 0x1638, kCfgCeilingContext = 0x12f0, kCfgCeilingBegin = 0x1618, kCfgCeilingEnd = 0x161c, kCfgCeilingGainIn = 0x1620, kCfgCeilingGainOut = 0x1624;

// The blender's channels: the six blended parts' (ChannelBlend's layout) and the two parts that are not blended, BoomMod and ZoomToFitEnemiesByName
// (five layers of the part, two arrays of five fades, five weights, the top layer in use).
constexpr size_t kChPivot = 0x3968, kChCollisionSource = 0x4538, kChFov = 0x4fc8, kChDistance = 0x57d8, kChPitchLimits = 0x5fe8, kChDynamicPitch = 0x6938, kChBoom = 0x7670,
                 kChZoom = 0x7fe8;
constexpr size_t kCtxBoom = 0x130, kCtxZoom = 0x2c0;
constexpr size_t kBoomSize = 0x58, kBoomModified = 0x48, kZoomSize = 0x50, kZoomModified = 0x38;
constexpr size_t PickFade(size_t v, int layer) { return 5 * v + 0x168 + 0x48 * size_t(layer); }
constexpr size_t PickWeight(size_t v, int layer) { return 5 * v + 0x2d0 + 4 * size_t(layer); }
constexpr size_t PickTop(size_t v) { return 5 * v + 0x300; }

struct BlenderWorld {
  virtual ~BlenderWorld() = default;
  // 0x9cf4c0(channel, result, set, blender, unscaled dt, dt): CollisionSource's channel blend (not ported: its lerp is 0x9c7210, its copy 0x1ed8e70
  // assigns a string); returns whether a layer was in use.
  virtual bool BlendCollisionSource(uint8_t* channel, uint8_t* result, uint8_t* set, float unscaledDt, float dt) = 0;
  // 0x9c8da0(blender, the blended BoomMod's OffsetDist and DynamicFramingOffset and the second context's DynamicFramingOffset as they were before
  // this update's pick, unscaled dt): BoomMod's mix (not ported).
  virtual void MixBoom(uint8_t* blender, float offsetDist, float framingOffset, float setFramingOffset, float unscaledDt) = 0;
  // The string of 0x1ed95d0: the part's Name (+0x28) takes the text of `from`'s when that one has a text (0x30c9440).
  virtual void CopyName(uint8_t* part, const uint8_t* from) = 0;
  // 0x9c7210(out, out, to, weight, blender): CollisionSource's lerp (not ported: with the global byte 0x9937450 set it reads a joint of the hero).
  virtual void MixCollisionSource(uint8_t* out, const uint8_t* to, float weight) = 0;
};

// 0x9d1180(blender, unscaled dt, dt), the update's blend: the six channels in the order BasePivot, CollisionSource, FOV, BaseCameraDistance, PitchLimits,
// DynamicPitch, each leaving its result in the Modify byte before the blended part and the second context's IsModified in the one before that part;
// while no layer sets the second context's distance, the blended distance goes to the mover's held copy (mover +0x55c) by the weight the channel left
// short of 1, and the second context's takes it; then BoomMod and ZoomToFitEnemiesByName, which are not blended: the top layer in use is copied to
// both contexts, a layer whose hold time ends is taken off (its fade set up as ChannelBlend's, weight 0); 0x9c8da0 between the two.
void ContextsBlend(uint8_t* blender, float heldDistance, float unscaledDt, float dt, BlenderWorld& world);

// 0x9d18c0(blender, unscaled dt), the update's last step while the combat camera is the active one: the ceiling context's weight eases
// (ExpDecay, the config's gain in when rising, else out) to Ramp(the ceiling's distance, BeginDist, EndDist), 0 without a ceiling; above 0 it
// mixes the parts the ceiling context modifies into the blended context. found / distance: the hero's component 0xc22b320, +0x2bc +0x1a5 (u8) and
// +0x2bc +0x18c.
void CeilingMix(uint8_t* blender, const uint8_t* config, bool found, float distance, float unscaledDt, BlenderWorld& world);

}  // namespace msm2::combatcam
