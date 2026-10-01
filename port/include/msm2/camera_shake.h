// Camera2 camera shake: the CameraShakingData config, the shake instance and its reset, init, tick, envelope
// and apply. RE notes: docs/re/camera-shake.md. Layouts from the reflection descriptors (data/re/reflect.tsv,
// CameraShakingData 0xa00d1d0, CameraShakingCurveData) and the instance functions.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::camerashake {

// CameraShakingCurveData (0x30): angle += Magnitude * sinf((t + Offset) * Frequency * 2pi), in degrees.
struct Curve {
  uint8_t Header[0x20];
  float Magnitude;  // 0x20
  float Frequency;  // 0x24
  float Offset;     // 0x28
  uint8_t Pad2c[4];
};
// CurveDataX/Y/Z (0xb0).
struct CurveData {
  uint8_t Header[0x20];
  Curve One, Two, Three;  // 0x20, 0x50, 0x80
};
// CameraShakingData (0x250), the CameraShakingConfig asset's Data at +0x30.
struct Data {
  uint8_t Header[0x20];
  float FadeinDuration;           // 0x20
  float Duration;                 // 0x24, -1: until stopped
  float FadeoutDuration;          // 0x28
  float ReferenceFOV;             // 0x2c, degrees; > 0.01 scales the shake by min(fov / ReferenceFOV, ReferenceScaleMax)
  float ReferenceScaleMax;        // 0x30
  bool UseRandomBaseOffset;       // 0x34: adds Instance::BaseOffset to the curve time
  bool OverrideViewportBlocking;  // 0x35
  uint8_t Pad36[2];
  uint32_t FilterType;  // 0x38, real or game time
  uint8_t Pad3c[4];
  CurveData X, Y, Z;  // 0x40, 0xf0, 0x1a0
};
static_assert(sizeof(Curve) == 0x30 && sizeof(CurveData) == 0xb0 && sizeof(Data) == 0x250);
static_assert(offsetof(Data, ReferenceFOV) == 0x2c && offsetof(Data, FilterType) == 0x38 && offsetof(Data, Z) == 0x1a0);

// 0x3050360 (descriptor slot 0x304e5f0): the constructor's values. Durations 0 / 1 / 2, ReferenceFOV 0,
// ReferenceScaleMax 1, UseRandomBaseOffset true, every curve Magnitude 1, Frequency 1, Offset 0.
Data Defaults();

// Spawn parameters of 0x2987410 (the HeroCameraManager spawn passes {1, -1, -1, 0, 0, 0, name, flag}).
struct Params {
  float Scale;        // Instance::Amplitude
  float InnerRadius;  // < 0 (either radius): no distance falloff
  float OuterRadius;
  Vec3 Source;
  uint32_t SourceEntity;
  bool Flag;  // Instance::Flags bit 0
};

// One instance of the manager 0x149efee10's pool (16 x 0x3b0 at [0x149efeed0]).
struct Instance {
  Data Config;          // 0x000
  float Clock[4];       // 0x250 seconds since the start, per viewport
  float Time[4];        // 0x260 curve time, per viewport
  float Amplitude;      // 0x270
  float TimeRate;       // 0x274
  float BaseOffset;     // 0x278 random [0, 1)
  int32_t TickFrame;    // 0x27c frame counter 0x14c10e708 of the last clock step
  float PendingDt;      // 0x280
  float FadeIn;         // 0x284
  uint32_t ViewportMaskExtra;  // 0x288, or'ed with the manager's in the viewport test
  uint32_t SourceEntity;       // 0x28c
  uint32_t ViewportMask;       // 0x290
  uint16_t F294;
  uint16_t Flags;              // 0x296
  Vec3 Source;                 // 0x298
  float InnerRadius;           // 0x2a4
  float OuterRadius;           // 0x2a8
  float LastScale;             // 0x2ac viewport 0's last scale
  char Name[0x100];            // 0x2b0, debug name (0x30822a0 copy, not ported)
};
static_assert(sizeof(Instance) == 0x3b0 && offsetof(Instance, Clock) == 0x250 && offsetof(Instance, F294) == 0x294 &&
              offsetof(Instance, Name) == 0x2b0);

// 0x2989e90: clears the clocks, BaseOffset = (random >> 8) * 2^-24 (random: Xorshift128 0x307ec20), the
// config to Defaults(), no source, radii -1, Amplitude and TimeRate 1.
void Reset(Instance& s, uint32_t random);
// 0x2989f80 (without the name): copies the config; FadeIn = FadeinDuration, with restart less the clock of
// the first viewport of the old mask that has run; clears the clocks; takes the parameters (null: scale 1,
// radii -1, no source). Nothing when mask is 0.
void Init(Instance& s, uint32_t mask, const Data& d, const Params* p, bool restart);
// 0x2989a40 (HeroCameraManager release 0x1062330): fades the shake out over fadeout from now: every clock
// = FadeIn + 1.0001, FadeinDuration = FadeIn, Duration = 1. 0x298a130 is the same keeping FadeoutDuration.
void Stop(Instance& s, float fadeout);
// 0x298a170: true when the shake is over. Otherwise advances the viewport's clock and time once per frame.
bool Tick(Instance& s, int viewport, float dt, int32_t frame);
// 0x2989700 for viewport < 4: shakes the camera transform m when in range (source: the source entity's
// position or s.Source; camera: the viewport camera position; read only with both radii >= 0; fov: camera
// node +0xf0, radians) and stores the scale in LastScale for viewport 0.
void Envelope(Instance& s, uint32_t viewport, Mat4& m, float fov, const Vec3& source, const Vec3& camera);
// 0x2989090: rotates m about its own rows by the summed curves at the viewport's time, scaled by a.
void Apply(const Instance& s, Mat4& m, int viewport, float a);

}  // namespace msm2::camerashake
