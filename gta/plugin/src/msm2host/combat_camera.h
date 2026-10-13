// MSM2's combat camera for the host (docs/re/combat-camera.md): the install's CombatCameraConfig and CombatCameraContextBlenderConfig. The mover itself is
// not hosted yet: the fights are framed by the follow camera until the whole per-frame update of port/camera/combat_camera.cpp replays against a take.
#pragma once
#include <cstring>
#include <initializer_list>
#include <string>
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
    if (const ConfigNode* a = config.content.find("Activation")) number(a->find("CombatCameraAlreadyOn"), "PerEnemyMaxDist", &c.targetMaxDistance);
    if (const ConfigNode* p = config.content.find("PivotHeightLimiting")) number(p, "GroundLimit", &c.groundLimit), number(p, "CeilingLimit", &c.ceilingLimit);
    if (const ConfigNode* list = config.content.find("ZoomToFitEnemiesEntries"))
        for (const ConfigNode& e : list->items) {
            cc::ZoomEntry z;
            if (const ConfigNode* n = e.find("ContextName")) z.name = msm2::wam::Crc32Name(n->text);
            number(&e, "MaxEnemyDistWorthFitting", &z.maxDistance), number(&e, "MaxEnemyVerticalDist", &z.maxVertical);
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

// The ZoomToFitEnemies entries for msm2::combatcam::ZoomFit, RuleApplies and RuleAct, in the config's order (the indices of Config::zoom): the entry's
// own numbers and every rule with its conditions and action. A field the asset leaves out keeps its class's default (the vf10 of each class, read in
// the exe: msm2::combatcam's initializers and the action values below). Enums are stored by name: BotTypes (flags 0xbcd97797: bit n is the framing
// target component's bot type n), DistanceType (0xce6c672a: an index) and Biases (flags 0x8cb3a3dc) are the exe's tables. `unported` counts what the
// port does not run: a ScaleByEnemyDistance action, a shape that is neither a sphere nor a cylinder, a name not in the tables.
inline std::vector<msm2::combatcam::FitEntry> LoadCombatCameraFitEntries(const msm2::assets::Archives& archives, const char* path = "configs/camera/camera_standard_combat.config") {
    using msm2::assets::ConfigNode;
    namespace cc = msm2::combatcam;
    const auto config = msm2::assets::LoadConfig(archives, path);
    const auto number = [](const ConfigNode& n, const char* name, float* out) {
        if (const ConfigNode* f = n.find(name)) *out = f->f32();
    };
    const auto flag = [](const ConfigNode& n, const char* name) {
        const ConfigNode* f = n.find(name);
        return f && f->number != 0;
    };
    const auto whole = [](const ConfigNode& n, const char* name, int32_t* out) {
        if (const ConfigNode* f = n.find(name)) *out = int32_t(f->number);
    };
    using Names = std::initializer_list<const char*>;
    static const Names kBotTypes = {"kUnknown", "kThug", "kElectricThug", "kSlayer", "kDrone", "kGrenadier", "kSwordsman", "kAlly", "kCivilian", "kCorrupted", "kBoss", "kQTE", "kBeast", "kTurret", "kFalcon"};
    static const Names kDistanceTypes = {"kNone", "kMedium", "kMedium2", "kFar"};
    static const Names kBiases = {"kEnemyTypeAdvanced", "kEnemyTypeHeavy", "kEnemyTypeTurret", "kEnemyTypeBoss", "kShooterDefault", "kMeleeWeaponDefault", "kShooting", "kMeleeAttacking", "kProneOnGround", "kWebbed", "kOffscreen",
                                  "kWebStrikeDenier", "kAntiWebShooterSpam", "kGadgetVulnerable", "kPayback", "kSpecialAirLaunchedTarget", "kSuggestedTarget_Primary", "kSuggestedTarget_SoftBias", "kSuggestedTarget_FiredGadget",
                                  "kSuggestedTarget_Countered", "kSuggestedTarget_NewlyWebbed", "kSuggestedTarget_JustThrown"};
    // A name or a list of names as the bits (flags) or the index (plain) of the exe's table; the combined flags kAllShooters, kAllMeleeWeapons and
    // kAllSuggestedTargets of the biases are not in the table and count as unported.
    const auto names = [](const ConfigNode* n, const Names& table, bool flags, int* unknown) {
        uint32_t value = 0;
        const auto one = [&](const std::string& text) {
            uint32_t index = 0;
            for (const char* name : table) {
                if (text == name) return void(value = flags ? value | 1u << index : index);
                ++index;
            }
            ++*unknown;
        };
        if (n && n->kind == ConfigNode::Kind::Array)
            for (const ConfigNode& item : n->items) one(item.text);
        else if (n && n->kind == ConfigNode::Kind::String)
            one(n->text);
        return value;
    };
    // A ZoomToFitShape: its TargetShape object's class and numbers (TargetShapeSphere +0x20 Radius; TargetShapeCylinder +0x20 Radius, +0x24 HeightUp,
    // +0x28 HeightDown; a number the asset leaves out is taken as 0: the shapes' own vf10 are not read) and the two offsets.
    const auto shape = [&](const ConfigNode* n, cc::FitShape* out, int* unknown) {
        if (!n) return;
        const ConfigNode* s = n->find("Shape");
        const ConfigNode* type = s ? s->find("Type") : nullptr;
        const ConfigNode* obj = s ? s->find("Obj") : nullptr;
        out->kind = type ? msm2::wam::Crc32Name(type->text) : 0;
        *unknown += out->kind != 0x8d3ae645u && out->kind != 0xcea9a73au;
        if (obj) number(*obj, "Radius", &out->radius), number(*obj, "HeightUp", &out->heightUp), number(*obj, "HeightDown", &out->heightDown);
        number(*n, "ShapeHeightOffset", &out->heightOffset), number(*n, "ShapeForwardOffsetXZ", &out->forwardOffset);
    };
    std::vector<cc::FitEntry> entries;
    if (const ConfigNode* list = config.content.find("ZoomToFitEnemiesEntries"))
        for (const ConfigNode& e : list->items) {
            cc::FitEntry f;
            number(e, "DefaultDistance", &f.defaultDistance), number(e, "EnemyOffScreenMaxIgnoreDist", &f.offScreenMaxIgnore);
            number(e, "DefaultMaxBonusDistIfNoOnScreenEnemies", &f.defaultBonus);
            int l = 0;
            for (const char* rules : {"DefaultModeRules", "CloseModeRules", "AlwaysEnforcedRules"}) {
                if (const ConfigNode* r = e.find(rules))
                    for (const ConfigNode& rule : r->items) {
                        cc::FitRule fr;
                        fr.overrideSpeed = flag(rule, "OverrideSpeed"), fr.overrideBonus = flag(rule, "OverrideMaxBonusDistIfNoOnScreenEnemies");
                        number(rule, "MaxBonusDistIfNoOnScreenEnemies", &fr.bonus);
                        if (const ConfigNode* conditions = rule.find("Conditions"))
                            for (const ConfigNode& container : conditions->items) {
                                const ConfigNode* c = container.find("Condition");
                                const ConfigNode* type = c ? c->find("Type") : nullptr;
                                const ConfigNode* obj = c ? c->find("Obj") : nullptr;
                                cc::FitCondition fc;
                                fc.kind = type ? msm2::wam::Crc32Name(type->text) : 0;
                                if (obj) {
                                    shape(obj->find("Shape"), &fc.shape, &f.unported);
                                    fc.exclude = flag(*obj, "ExcludeEnemiesInShapeFromNextConditions"), fc.onlyShooters = flag(*obj, "OnlyCountShooters");
                                    fc.botTypes = names(obj->find("BotTypes"), kBotTypes, true, &f.unported);
                                    const bool all = fc.kind == cc::kCondAllWithinShape;
                                    whole(*obj, all ? "MinEnemyCount" : "MinEnemyInShapeCount", &fc.minInShape), whole(*obj, all ? "MaxEnemyCount" : "MaxEnemyInShapeCount", &fc.maxInShape);
                                    whole(*obj, "MinTotalEnemyCount", &fc.minTotal), whole(*obj, "MaxTotalEnemyCount", &fc.maxTotal);
                                    if (obj->find("DistanceType")) fc.distanceType = names(obj->find("DistanceType"), kDistanceTypes, false, &f.unported);
                                    fc.biases = names(obj->find("Biases"), kBiases, true, &f.unported);
                                    if (const ConfigNode* allow = obj->find("AllowNames")) fc.allowNames = allow->number != 0;
                                    if (const ConfigNode* list = obj->find("BaseContextNames"))
                                        for (const ConfigNode& name : list->items) fc.names.push_back(msm2::wam::Crc32Name(name.text));
                                    fc.requireAttack = flag(*obj, "RequireAttackToStart"), whole(*obj, "MaxCloseEnemies", &fc.maxCloseEnemies);
                                    int q = 0;
                                    for (const char* field : {"MaxCloseDistanceToStart", "MaxCloseDistanceToEnd", "MaxCloseHeightUp", "MaxCloseHeightDown", "DangerRadius", "DangerHeightUp", "DangerHeightDown"})
                                        number(*obj, field, &fc.close[q++]);
                                }
                                fr.conditions.push_back(fc);
                            }
                        if (const ConfigNode* a = rule.find("Action")) {
                            const ConfigNode* type = a->find("Type");
                            const ConfigNode* obj = a->find("Obj");
                            cc::FitAction& fa = fr.action;
                            fa.kind = type ? msm2::wam::Crc32Name(type->text) : 0;
                            f.unported += fa.kind == cc::kActScaleByEnemyDistance;
                            // vf10: ClampMinimumDistance 0x1eca360 and ClampMaximumDistance 0x1eca340 6, SetDistance 0x1eca550 5, CloseMode 0x1eca380 3
                            fa.value = fa.kind == cc::kActSetDistance ? 5.0f : fa.kind == cc::kActCloseMode ? 3.0f : 6.0f;
                            if (obj) {
                                fa.useShapeFromCondition = flag(*obj, "UseShapeFromCondition"), fa.useShape = flag(*obj, "UseShape");
                                int index = 0;
                                whole(*obj, "ConditionIndex", &index), fa.conditionIndex = uint32_t(index);
                                shape(obj->find("Shape"), &fa.shape, &f.unported);
                                whole(*obj, "EnemyCountForMinDist", &fa.countForMin), whole(*obj, "EnemyCountForMaxDist", &fa.countForMax);
                                if (fa.kind == cc::kActScaleByEnemyCount) number(*obj, "SetMinCamDist", &fa.setMin), number(*obj, "SetMaxCamDist", &fa.setMax);
                                if (fa.kind == cc::kActClampMinimum) number(*obj, "SetMinCamDist", &fa.value);
                                if (fa.kind == cc::kActClampMaximum) number(*obj, "SetMaxCamDist", &fa.value);
                                if (fa.kind == cc::kActSetDistance) number(*obj, "SetCamDist", &fa.value);
                                if (fa.kind == cc::kActCloseMode) number(*obj, "MinCamDist", &fa.value);
                                number(*obj, "MaxCamDist", &fa.maxCamDist), number(*obj, "EnemyDistForMin", &fa.enemyDistForMin), number(*obj, "EnemyDistForMax", &fa.enemyDistForMax);
                            }
                        }
                        f.rules[l].push_back(fr);
                    }
                ++l;
            }
            entries.push_back(f);
        }
    return entries;
}

// A CombatCameraContext (0x320 bytes, the class's layout) from its node of the install: the class defaults (SetDefaults is vf10: the context's
// 0x1eda590, BasePivot's 0x1eda800 with the offset's 0x1edc6b0, CollisionSource's 0x1edaaf0, BoomMod's 0x1edaa50, FOV's 0x1edac00,
// BaseCameraDistance's 0x1eda7c0, PitchLimits' 0x1edb180, DynamicPitch's 0x1edabc0, ZoomToFitEnemiesByName's 0x1edb210), then the fields the node
// has. Enums are stored by name. A string is its length and hash (+8 and +0xc of the string's 0x10 bytes; the text pointer stays 0).
inline void LoadCombatCameraContext(uint8_t* c, const msm2::assets::ConfigNode* node) {
    using msm2::assets::ConfigNode;
    namespace cc = msm2::combatcam;
    const auto put = [&](size_t at, const ConfigNode* n, const char* name, float fallback) {
        const ConfigNode* f = n ? n->find(name) : nullptr;
        const float v = f ? f->f32() : fallback;
        std::memcpy(c + at, &v, 4);
    };
    const auto flag = [&](size_t at, const ConfigNode* n, const char* name) {
        const ConfigNode* f = n ? n->find(name) : nullptr;
        c[at] = f && f->number != 0;
    };
    const auto pick = [&](size_t at, const ConfigNode* n, const char* name, std::initializer_list<const char*> values) {
        uint32_t v = 0;
        if (const ConfigNode* f = n ? n->find(name) : nullptr) {
            v = uint32_t(f->number);
            uint32_t q = 0;
            for (const char* text : values) {
                if (f->kind == ConfigNode::Kind::String && f->text == text) v = q;
                ++q;
            }
        }
        std::memcpy(c + at, &v, 4);
    };
    const auto string = [&](size_t at, const ConfigNode* n, const char* name, const char* fallback) {
        const ConfigNode* f = n ? n->find(name) : nullptr;
        const std::string text = f ? f->text : fallback;
        const uint32_t words[2] = {uint32_t(text.size()), text.empty() ? 0 : msm2::wam::Crc32Name(text)};
        std::memcpy(c + at + 8, words, 8);
    };
    const auto part = [&](const char* name) { return node ? node->find(name) : nullptr; };
    std::memset(c, 0, cc::kContextSize);
    pick(cc::kCtxPriority, node, "DefaultPriority", {"kAutoDetermine", "kLowest", "kDefault", "kUndodgableAttack", "kHeroHighPriority", "kHighest"});
    pick(cc::kCtxModifyType, node, "ModifyType", {"kTemporary", "kPermanent", "kResetSelected", "kResetAll", "kLeaveAlone"});
    pick(cc::kCtxBlendType, node, "BlendType", {"kGain", "kTime"}), pick(cc::kCtxDurationType, node, "DurationType", {"kRealTime", "kGameTime"});
    put(cc::kCtxDuration, node, "Duration", 0.0f), put(cc::kCtxGainIn, node, "GainIn", -1.6f), put(cc::kCtxTimeIn, node, "TimeIn", 0.6f);
    put(cc::kCtxGainOut, node, "GainOut", -0.55f), put(cc::kCtxTimeOut, node, "TimeOut", 1.0f);
    flag(cc::kCtxPivot - 4, node, "ModifyBasePivot"), flag(cc::kCtxCollisionSource - 8, node, "ModifyCollisionSource"), flag(cc::kCtxBoom - 8, node, "ModifyBoomMod");
    flag(cc::kCtxFov - 8, node, "ModifyFOV"), flag(cc::kCtxDistance - 8, node, "ModifyBaseCameraDistance"), flag(cc::kCtxPitchLimits - 8, node, "ModifyPitchLimits");
    flag(cc::kCtxDynamicPitch - 8, node, "ModifyDynamicPitch"), flag(cc::kCtxZoom - 8, node, "ModifyZoomToFitEnemiesByName");
    const ConfigNode* pivot = part("BasePivot");
    const ConfigNode* offset = pivot ? pivot->find("BasePivotOffset") : nullptr;
    put(cc::kCtxPivot + 0x48, offset, "X", 0.0f), put(cc::kCtxPivot + 0x4c, offset, "Y", 1.3f), put(cc::kCtxPivot + 0x50, offset, "Z", 0.0f);
    put(cc::kCtxPivot + 0x58, pivot, "MaxGroundInfluenceScreenPct", 0.0f), flag(cc::kCtxPivot + cc::kPivotPart.modified, pivot, "IsModified");
    const ConfigNode* source = part("CollisionSource");
    put(cc::kCtxCollisionSource + 0x28, source, "CollisionSourceHeight", 1.3f), string(cc::kCtxCollisionSource + 0x30, source, "CollisionSourceHeightJoint", "head");
    flag(cc::kCtxCollisionSource + cc::kCollisionSourcePart.modified, source, "IsModified"), put(cc::kCtxCollisionSource + 0x48, source, "CollisionSourceHeightOfJoint", -1.0f);
    const ConfigNode* boom = part("BoomMod");
    put(cc::kCtxBoom + 0x28, boom, "OffsetDist", 0.0f), put(cc::kCtxBoom + 0x2c, boom, "DistMin", 0.0f), put(cc::kCtxBoom + 0x30, boom, "DistMax", 20.0f);
    flag(cc::kCtxBoom + 0x34, boom, "ApplyDynamicFraming"), put(cc::kCtxBoom + 0x38, boom, "DynamicFramingOffsetLeft", 0.0f), put(cc::kCtxBoom + 0x3c, boom, "DynamicFramingOffsetRight", 0.0f);
    flag(cc::kCtxBoom + 0x40, boom, "ApplyPitchFraming"), put(cc::kCtxBoom + 0x44, boom, "DynamicFramingOffset", 0.0f), flag(cc::kCtxBoom + cc::kBoomModified, boom, "IsModified");
    const ConfigNode* fov = part("FOV");
    put(cc::kCtxFov + 0x28, fov, "FOV", 80.0f), flag(cc::kCtxFov + cc::kNumberPart.modified, fov, "IsModified");
    const ConfigNode* distance = part("BaseCameraDistance");
    put(cc::kCtxDistance + 0x28, distance, "Distance", 5.0f), flag(cc::kCtxDistance + cc::kNumberPart.modified, distance, "IsModified");
    const ConfigNode* pitch = part("PitchLimits");
    const size_t p = cc::kCtxPitchLimits;
    put(p + 0x28, pitch, "MinWideDegs", 10.0f), put(p + 0x2c, pitch, "MinSettleDegs", 15.0f), put(p + 0x30, pitch, "IdealSettleDegs", 0.0f);
    put(p + 0x34, pitch, "MaxSettleDegs", 20.0f), put(p + 0x38, pitch, "MaxWideDegs", 45.0f), flag(p + 0x3c, pitch, "BiasTowardsMinForCloseCamera");
    flag(p + cc::kPitchLimitsPart.modified, pitch, "IsModified");
    const ConfigNode* dynamic = part("DynamicPitch");
    put(cc::kCtxDynamicPitch + 0x28, dynamic, "MaxDynamicPitchScreenPct", 0.33f), flag(cc::kCtxDynamicPitch + cc::kNumberPart.modified, dynamic, "IsModified");
    const ConfigNode* zoom = part("ZoomToFitEnemiesByName");
    string(cc::kCtxZoom + 0x28, zoom, "Name", ""), flag(cc::kCtxZoom + cc::kZoomModified, zoom, "IsModified");
}

// CombatCameraContextBlenderConfig from the install: `image` in the class's layout (the ported blender reads it by offset): the six base contexts
// from +0x30 (ContextGround, ContextAirWithGroundBias, ContextGroundWithAirBias, ContextAir, ContextPerch, ContextBeam), CeilingContext,
// CeilingContextBlending (0x1eda540's defaults), the count of NamedContexts at +0x1630; and the named contexts themselves with their names' hashes
// (the exe keeps them in an array of {name, context} behind +0x1628 and finds one through the blender's map +0x8490).
struct CombatCameraContextBlenderConfig {
    std::vector<uint8_t> image;
    std::vector<uint32_t> names;
    std::vector<uint8_t> named;  // 0x320 bytes each
    const uint8_t* Named(uint32_t name) const {
        for (size_t q = 0; q < names.size(); q++)
            if (names[q] == name) return named.data() + msm2::combatcam::kContextSize * q;
        return nullptr;
    }
};
inline CombatCameraContextBlenderConfig LoadCombatCameraContextBlenderConfig(const msm2::assets::Archives& archives, const char* path = "configs/camera/camera_combat_context_blender.config") {
    using msm2::assets::ConfigNode;
    namespace cc = msm2::combatcam;
    const auto config = msm2::assets::LoadConfig(archives, path);
    CombatCameraContextBlenderConfig out;
    out.image.assign(cc::kBlenderConfigSize, 0);
    size_t at = 0x30;
    for (const char* name : {"ContextGround", "ContextAirWithGroundBias", "ContextGroundWithAirBias", "ContextAir", "ContextPerch", "ContextBeam", "CeilingContext"}) {
        LoadCombatCameraContext(out.image.data() + at, config.content.find(name));
        at += cc::kContextSize;
    }
    const ConfigNode* blending = config.content.find("CeilingContextBlending");
    const auto put = [&](size_t where, const char* name, float fallback) {
        const ConfigNode* f = blending ? blending->find(name) : nullptr;
        const float v = f ? f->f32() : fallback;
        std::memcpy(out.image.data() + where, &v, 4);
    };
    put(cc::kCfgCeilingBegin, "BeginDist", 5.0f), put(cc::kCfgCeilingEnd, "EndDist", 3.0f), put(cc::kCfgCeilingGainIn, "GainIn", -3.0f), put(cc::kCfgCeilingGainOut, "GainOut", -1.0f);
    if (const ConfigNode* list = config.content.find("NamedContexts")) {
        out.named.resize(cc::kContextSize * list->items.size());
        for (const ConfigNode& entry : list->items) {
            const ConfigNode* name = entry.find("Name");
            LoadCombatCameraContext(out.named.data() + cc::kContextSize * out.names.size(), entry.find("Context"));
            out.names.push_back(name && !name->text.empty() ? msm2::wam::Crc32Name(name->text) : 0);
        }
        const uint32_t count = uint32_t(out.names.size());
        std::memcpy(out.image.data() + 0x1630, &count, 4);
    }
    return out;
}

}  // namespace msm2host
