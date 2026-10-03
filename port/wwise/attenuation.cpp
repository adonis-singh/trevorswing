#include "msm2/wwise_attenuation.h"

#include <algorithm>
#include <bit>
#include <stdexcept>

namespace msm2::wwise {

AttenuationTables::AttenuationTables(const Attenuation& bank)
    : heightSpread_(bank.heightSpread != 0), coneEnabled_(bank.cone != 0), selectors_(bank.curveToUse) {
  if (bank.curves.size() > selectors_.size()) throw std::invalid_argument("too many attenuation curves");
  if (coneEnabled_) {
    cone_ = bank.coneParams;
    constexpr float halfRadians = std::bit_cast<float>(0x3c0efa35u);  // 0x5335770, one native multiply
    cone_[0] *= halfRadians;
    cone_[1] *= halfRadians;
  }
  curves_.reserve(bank.curves.size());
  pointers_.reserve(bank.curves.size());
  constexpr unsigned volumeSlots[] = {0, 1, 2, 7, 10, 13, 16};
  for (size_t index = 0; index < bank.curves.size(); ++index) {
    Curve curve = bank.curves[index];
    if (curve.points.empty()) throw std::invalid_argument("attenuation curve without points");
    const bool volume = std::any_of(std::begin(volumeSlots), std::end(volumeSlots),
                                   [&](unsigned slot) { return selectors_[slot] == int(index); });
    if (volume && curve.scaling == 0) curve.scaling = 4;
    else if (volume && curve.scaling == 2) {
      // Native 0x4e01c3e: slider volume becomes linear (v+1), then its coefficients are rebuilt.
      for (GraphPoint& point : curve.points) point.to += 1.0f;
      curve.scaling = 0;
    }
    curves_.emplace_back(curve);
    curves_.back().segment = 1;  // runtime tables start at the first authored point, 0x4e01aca
    pointers_.push_back(&curves_.back());
  }
}

RayAttenuation AttenuationTables::Bind() {
  RayAttenuation out;
  out.configured = true;
  out.coneEnabled = coneEnabled_;
  out.coneInside = cone_[0];
  out.coneOutside = cone_[1];
  out.coneVolume = cone_[2];
  out.curves = pointers_;
  constexpr unsigned slots[] = {0, 1, 2, 7, 10, 13, 16};
  for (unsigned role = 0; role < out.selectors.size(); ++role) out.selectors[role] = selectors_[slots[role]];
  return out;
}

void AttenuateRays(const RayAttenuation& c, std::span<AttenuationRay> rays, RayAttenuationEnv& env) {
  std::array<RayCurve*, RayAttenuation::Count> curves{};
  for (unsigned role = 0; role < curves.size(); ++role) {
    if (!c.obstructionEnabled && (role == RayAttenuation::Obstruction || role == RayAttenuation::ObstructionAux)) continue;
    RayCurve* fallback = role == RayAttenuation::Obstruction || role == RayAttenuation::ObstructionAux
                             ? c.defaultObstruction : c.defaultOcclusion;
    if (role < RayAttenuation::Obstruction) fallback = nullptr;
    const int index = c.configured ? c.selectors[role] : -2;
    if (index == -2 && role >= RayAttenuation::Obstruction) curves[role] = fallback;
    else if (index >= 0 && c.configured) {
      if (size_t(index) >= c.curves.size()) throw std::out_of_range("ray attenuation curve selector");
      curves[role] = c.curves[index];
    }
  }
  for (AttenuationRay& r : rays) {
    if (c.configured) {
      r.dry = curves[0] ? curves[0]->Eval(r.distance) : 1.0f;
      r.gameAux = curves[1] ? (curves[1] == curves[0] ? r.dry : curves[1]->Eval(r.distance)) : 1.0f;
      r.userAux = curves[2] ? (curves[2] == curves[0] ? r.dry : curves[2]->Eval(r.distance)) : 1.0f;
      if (c.coneEnabled) {
        float volume = 1.0f;
        if (r.angle > c.coneInside) {
          r.cone = !(r.angle < c.coneOutside) ? 1.0f
                                            : (r.angle - c.coneInside) / (c.coneOutside - c.coneInside);
          volume = Pow10((r.cone * c.coneVolume) * 0.05f);
        } else r.cone = 0.0f;
        r.dry = volume * r.dry;
      }
    }
    const float inputs[] = {r.occlusion, r.occlusionAux, r.obstruction, r.obstructionAux};
    const unsigned roles[] = {RayAttenuation::Occlusion, RayAttenuation::OcclusionAux,
                              RayAttenuation::Obstruction, RayAttenuation::ObstructionAux};
    for (unsigned channel = 0; channel < 4; ++channel) {
      float db = 0, volume = 1;
      if (c.modulated[channel] && env.Modulation(channel, inputs[channel], db)) {
        if (db == 0.0f) continue;
        volume = Pow10(db * 0.05f);
        r.gameAux = volume * r.gameAux;
        r.userAux = volume * r.userAux;
      } else {
        RayCurve* curve = curves[roles[channel]];
        if (!curve || inputs[channel] == 0.0f) continue;
        volume = curve->Eval(inputs[channel]);
        if (channel < 2) {
          r.gameAux = volume * r.gameAux;
          r.userAux = volume * r.userAux;
        }
      }
      r.dry = volume * r.dry;
    }
    if (r.gain != 1.0f) {
      r.dry = r.gain * r.dry;
      r.gameAux = r.gain * r.gameAux;
      r.userAux = r.gain * r.userAux;
    }
  }
}

}  // namespace msm2::wwise
