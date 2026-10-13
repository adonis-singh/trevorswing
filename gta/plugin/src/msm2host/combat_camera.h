// MSM2's combat camera for the host (docs/re/combat-camera.md): the install's CombatCameraConfig and CombatCameraContextBlenderConfig. The mover itself is
// not hosted yet: the fights are framed by the follow camera until the whole per-frame update of port/camera/combat_camera.cpp replays against a take.
#pragma once
#include <cstring>
#include <vector>

#include "msm2/assets.h"
#include "msm2/combat_camera.h"
#include "msm2/combat_context_blender.h"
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

// CombatCameraContextBlenderConfig from the install as an image in the class's layout (the ported blender reads it by offset), so far the words the
// ported functions read: of the six base contexts and the ceiling context the header's blend words, the parts' Modify bytes and the numbers of BasePivot,
// FOV, BaseCameraDistance, PitchLimits and DynamicPitch; CeilingContextBlending. A field the asset leaves out keeps the class default (SetDefaults is
// vf10: the context's 0x1eda590, the parts' 0x1eda800 / 0x1edac00 / 0x1eda7c0 / 0x1edb180 / 0x1edabc0, the ceiling blending's 0x1eda540).
inline std::vector<uint8_t> LoadCombatCameraContextBlenderConfig(const msm2::assets::Archives& archives, const char* path = "configs/camera/camera_combat_context_blender.config") {
    using msm2::assets::ConfigNode;
    namespace cc = msm2::combatcam;
    const auto config = msm2::assets::LoadConfig(archives, path);
    std::vector<uint8_t> image(cc::kBlenderConfigSize, 0);
    const auto put = [&](size_t at, const ConfigNode* n, const char* name, float fallback) {
        const ConfigNode* f = n ? n->find(name) : nullptr;
        const float v = f ? f->f32() : fallback;
        std::memcpy(image.data() + at, &v, 4);
    };
    const auto flag = [&](size_t at, const ConfigNode* n, const char* name) {
        const ConfigNode* f = n ? n->find(name) : nullptr;
        image[at] = f && f->number != 0;
    };
    const auto context = [&](size_t at, const ConfigNode* c) {
        put(at + 0x38, c, "Duration", 0.0f), put(at + 0x3c, c, "GainIn", -1.6f), put(at + 0x40, c, "TimeIn", 0.6f), put(at + 0x44, c, "GainOut", -0.55f), put(at + 0x48, c, "TimeOut", 1.0f);
        flag(at + cc::kCtxPivot - 4, c, "ModifyBasePivot"), flag(at + cc::kCtxCollisionSource - 8, c, "ModifyCollisionSource"), flag(at + 0x128, c, "ModifyBoomMod");
        flag(at + cc::kCtxFov - 8, c, "ModifyFOV"), flag(at + cc::kCtxDistance - 8, c, "ModifyBaseCameraDistance"), flag(at + cc::kCtxPitchLimits - 8, c, "ModifyPitchLimits");
        flag(at + cc::kCtxDynamicPitch - 8, c, "ModifyDynamicPitch"), flag(at + 0x2b8, c, "ModifyZoomToFitEnemiesByName");
        const ConfigNode* pivot = c ? c->find("BasePivot") : nullptr;
        const ConfigNode* offset = pivot ? pivot->find("BasePivotOffset") : nullptr;
        put(at + cc::kCtxPivot + 0x48, offset, "X", 0.0f), put(at + cc::kCtxPivot + 0x4c, offset, "Y", 0.0f), put(at + cc::kCtxPivot + 0x50, offset, "Z", 0.0f);
        put(at + cc::kCtxPivot + 0x58, pivot, "MaxGroundInfluenceScreenPct", 0.0f);
        put(at + cc::kCtxFov + 0x28, c ? c->find("FOV") : nullptr, "FOV", 80.0f);
        put(at + cc::kCtxDistance + 0x28, c ? c->find("BaseCameraDistance") : nullptr, "Distance", 5.0f);
        const ConfigNode* pitch = c ? c->find("PitchLimits") : nullptr;
        const size_t p = at + cc::kCtxPitchLimits;
        put(p + 0x28, pitch, "MinWideDegs", 10.0f), put(p + 0x2c, pitch, "MinSettleDegs", 15.0f), put(p + 0x30, pitch, "IdealSettleDegs", 0.0f);
        put(p + 0x34, pitch, "MaxSettleDegs", 20.0f), put(p + 0x38, pitch, "MaxWideDegs", 45.0f), flag(p + 0x3c, pitch, "BiasTowardsMinForCloseCamera");
        put(at + cc::kCtxDynamicPitch + 0x28, c ? c->find("DynamicPitch") : nullptr, "MaxDynamicPitchScreenPct", 0.33f);
    };
    size_t at = 0x30;
    for (const char* name : {"ContextGround", "ContextGroundWithAirBias", "ContextAir", "ContextAirWithGroundBias", "ContextPerch", "ContextBeam", "CeilingContext"}) {
        context(at, config.content.find(name));
        at += cc::kContextSize;
    }
    const ConfigNode* blending = config.content.find("CeilingContextBlending");
    put(cc::kCfgCeilingBegin, blending, "BeginDist", 5.0f), put(cc::kCfgCeilingEnd, blending, "EndDist", 3.0f);
    put(cc::kCfgCeilingGainIn, blending, "GainIn", -3.0f), put(cc::kCfgCeilingGainOut, blending, "GainOut", -1.0f);
    return image;
}

}  // namespace msm2host
