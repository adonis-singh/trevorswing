// MSM2's combat camera for the host (docs/re/combat-camera.md): the install's CombatCameraConfig. The mover itself is not hosted yet: the fights are
// framed by the follow camera until the whole per-frame update of port/camera/combat_camera.cpp replays against a take.
#pragma once
#include "msm2/assets.h"
#include "msm2/combat_camera.h"
#include "msm2/wam_graph.h"

namespace msm2host {

// CombatCameraConfig from the install; a field the asset leaves out keeps the class default (msm2::combatcam's initializers).
inline msm2::combatcam::Config LoadCombatCameraConfig(const msm2::assets::Archives& archives, const char* path = "configs/camera/camera_standard_combat.config") {
    using msm2::assets::ConfigNode;
    namespace cc = msm2::combatcam;
    const auto config = msm2::assets::LoadConfig(archives, path);
    const auto number = [](const ConfigNode* n, const char* name, float* out) {
        if (const ConfigNode* f = n ? n->find(name) : nullptr) *out = f->f32();
    };
    const auto speed = [&](const ConfigNode* n) {
        cc::ZoomSpeed s;
        number(n, "EnemyFitHysteresisIn", &s.hysteresisIn), number(n, "EnemyFitHysteresisOut", &s.hysteresisOut);
        number(n, "EnemyFitChangeGainIn", &s.gainIn), number(n, "EnemyFitChangeGainOut", &s.gainOut), number(n, "EnemyFitChangeCooldownTime", &s.cooldown);
        return s;
    };
    cc::Config c;
    if (const ConfigNode* f = config.content.find("FrustumSize")) {
        number(f, "LeftMult", &c.frustum[0]), number(f, "RightMult", &c.frustum[1]);
        number(f, "TopMult", &c.frustum[2]), number(f, "BottomMult", &c.frustum[3]);
    }
    if (const ConfigNode* list = config.content.find("ZoomToFitEnemiesEntries"))
        for (const ConfigNode& e : list->items) {
            cc::ZoomEntry z;
            if (const ConfigNode* n = e.find("ContextName")) z.name = msm2::wam::Crc32Name(n->text);
            z.defaultSpeed = speed(e.find("DefaultZoomSpeed"));
            for (const char* rules : {"DefaultModeRules", "CloseModeRules", "AlwaysEnforcedRules"})
                if (const ConfigNode* r = e.find(rules))
                    for (const ConfigNode& rule : r->items) {
                        const ConfigNode* on = rule.find("OverrideSpeed");
                        if (on && on->number != 0) z.ruleSpeeds.push_back(speed(rule.find("ZoomSpeed")));
                    }
            c.zoom.push_back(z);
        }
    return c;
}

}  // namespace msm2host
