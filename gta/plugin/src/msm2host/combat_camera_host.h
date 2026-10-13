// MSM2's combat camera in the host (docs/re/combat-camera.md section 7): what the selection needs of the install.
#pragma once
#include "msm2/assets.h"
#include "msm2/combat_selection.h"

namespace msm2host {

// CombatCameraConfig.Activation from the install; a field the asset leaves out keeps the class default (msm2::combatcam::Activation's initializers).
inline msm2::combatcam::Activation LoadCombatCameraActivation(const msm2::assets::Archives& archives, const char* path = "configs/camera/camera_standard_combat.config") {
    using msm2::assets::ConfigNode;
    const auto config = msm2::assets::LoadConfig(archives, path);
    const auto number = [](const ConfigNode* n, const char* name, float* out) {
        if (const ConfigNode* f = n ? n->find(name) : nullptr) *out = f->f32();
    };
    msm2::combatcam::Activation a;
    if (const ConfigNode* n = config.content.find("Activation")) {
        number(n->find("CombatCameraOff"), "PerEnemyMinDist", &a.off.perEnemyMin), number(n->find("CombatCameraOff"), "PerEnemyMaxDist", &a.off.perEnemyMax);
        number(n->find("CombatCameraAlreadyOn"), "PerEnemyMinDist", &a.alreadyOn.perEnemyMin);
        number(n->find("CombatCameraAlreadyOn"), "PerEnemyMaxDist", &a.alreadyOn.perEnemyMax);
        number(n, "ActivationThreshold", &a.threshold), number(n, "DeactivationDelaySecs", &a.deactivationDelay);
    }
    return a;
}

}  // namespace msm2host
