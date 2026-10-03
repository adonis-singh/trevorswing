// Positioned ray gains, CAkBehavioralCtx 0x4db67e0. Layout/curve selectors: docs/re/wwise.md.
#pragma once
#include <array>
#include <cstddef>
#include <span>

#include "msm2/wwise_curve.h"

namespace msm2::wwise {

struct RayCurve {
  explicit RayCurve(const Curve& curve) : table(curve) {}
  CurveTable table;
  uint32_t segment = 0;  // native conversion table +0x10, shared by all rays/roles using this curve
  float Eval(float at) { return table.Eval(at, segment); }
};

// Native AkEmitterListenerPair, 0x98 bytes; preserved fields are owned by ray geometry/filter preparation.
struct AttenuationRay {
  uint8_t geometry[0x30]{};
  float distance = 0, angle = 0, listenerAngle = 0;
  float dry = 1, gameAux = 1, userAux = 1;
  float occlusion = 0, obstruction = 0, obstructionAux = 0, occlusionAux = 0;
  uint8_t filters[0x14]{};
  float gain = 1;
  uint8_t reserved[0x18]{};
  float cone = 0;
  uint8_t tail[0x0c]{};
};
static_assert(sizeof(AttenuationRay) == 0x98 && offsetof(AttenuationRay, dry) == 0x3c &&
              offsetof(AttenuationRay, gain) == 0x6c && offsetof(AttenuationRay, cone) == 0x88);

struct RayAttenuation {
  // Native selector indices 0,1,2,7,10,13,16 (attenuation +0x1f8..+0x208).
  enum Role { Dry, GameAux, UserAux, Obstruction, Occlusion, ObstructionAux, OcclusionAux, Count };
  bool configured = false;  // behavior +0x18c bit6 and resolved attenuation at +0x178
  bool obstructionEnabled = true;  // 0x4d69170, disabled by attached context vf8; occlusion is independent
  bool coneEnabled = false;
  float coneInside = 0, coneOutside = 0, coneVolume = 0;  // runtime angles, behavior +0x180 volume in dB
  std::array<int8_t, Count> selectors{};  // -1 absent, -2 default curve (only obstruction/occlusion roles)
  std::span<RayCurve*> curves;
  RayCurve* defaultObstruction = nullptr;
  RayCurve* defaultOcclusion = nullptr;
  std::array<bool, 4> modulated{};  // context +0x1e8 bits0..3, refreshed before the pass
};

struct RayAttenuationEnv {
  // 0x4d77560(context +0x1c0,0,global id,accum,input,&dB). Missing modulation falls back to the curve.
  virtual bool Modulation(unsigned channel, float input, float& db) = 0;
};

void AttenuateRays(const RayAttenuation& context, std::span<AttenuationRay> rays, RayAttenuationEnv& env);

// CAkAttenuation::SetInitialValues 0x4e018d0: authored bank curves become runtime volume/filter tables.
// Cursors belong to the attenuation object and are shared by its voices and aliased selectors.
class AttenuationTables {
 public:
  explicit AttenuationTables(const Attenuation& bank);
  AttenuationTables(const AttenuationTables&) = delete;
  AttenuationTables& operator=(const AttenuationTables&) = delete;
  AttenuationTables(AttenuationTables&&) = default;
  AttenuationTables& operator=(AttenuationTables&&) = default;
  RayAttenuation Bind();  // bank defaults; caller supplies current obstruction/modulation and cone-volume RTPCs
  std::span<RayCurve> Curves() { return curves_; }
  const std::array<float, 5>& Cone() const { return cone_; }  // inside/outside half radians, dB, LPF, HPF
  bool HeightSpread() const { return heightSpread_; }

 private:
  bool heightSpread_, coneEnabled_;
  std::array<float, 5> cone_{};
  std::array<int8_t, 19> selectors_;
  std::vector<RayCurve> curves_;
  std::vector<RayCurve*> pointers_;
};

}  // namespace msm2::wwise
