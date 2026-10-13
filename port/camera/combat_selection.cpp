// The hero camera manager's choice between the follow camera and the combat camera (msm2/combat_selection.h; docs/re/combat-camera.md section 7).
#include "msm2/combat_selection.h"

#include <cmath>
#include <cstring>

namespace msm2::combatcam {
namespace {
// vmaxss / vminss: the second operand unless the first is strictly greater / less (so a NaN in either gives the second).
inline float MaxSS(float a, float b) { return a > b ? a : b; }
inline float MinSS(float a, float b) { return a < b ? a : b; }
constexpr float kNowhere = -1048576.0f;  // 0x52f5aac: each axis of the place of an actor without a transform (the static 0xac3cc60)
}  // namespace

ActivationOut ActivationWeigh(const Activation& config, const ActivationIn& in) {
    const ActivationDists& dists = in.combatActive ? config.alreadyOn : config.off;
    const float nearDist = dists.perEnemyMin, farDist = dists.perEnemyMax;
    ActivationOut out;
    float total = 0.0f;
    for (int i = 0; i < in.count; i++) {
        const ActivationEnemy& e = in.enemies[i];
        if (!e.present || e.rider) continue;
        out.counted++;
        out.last = (uint32_t(e.slot) & 0x7ff) << 20 | (e.serial & 0xfffff);
        const Vec3 at = e.placed ? e.position : Vec3{kNowhere, kNowhere, kNowhere};
        // The distance, scaled by its largest part (0x105bcf7 .. 0x105bd6e).
        const float dz = at.z - in.hero.z, dy = at.y - in.hero.y, dx = at.x - in.hero.x;
        const float most = MaxSS(std::fabs(dx), MaxSS(std::fabs(dz), std::fabs(dy)));
        const float inv = 1.0f / most;
        const float ny = inv * dy, nx = inv * dx, nz = inv * dz;
        const float length = std::sqrt(nx * nx + ny * ny + nz * nz) * most;
        const float distance = 0.0f < most ? length : 0.0f;
        // The flat direction to the enemy (0x105bdd3 .. 0x105be26).
        float fz = at.z - in.hero.z, fx = at.x - in.hero.x;
        const float flat = MaxSS(MaxSS(std::fabs(fz), 0.0f), std::fabs(fx));
        if (flat > 0.0f) {
            const float k = 1.0f / flat;
            const float ax = k * fx, az = k * fz;
            const float r = 1.0f / std::sqrt(az * az + ax * ax);
            fx = r * ax, fz = r * az;
        }
        if (in.speed > 1.0f) {
            const float along = fz * in.direction.z + fx * in.direction.x;
            if (!(along > -0.7f) && distance > config.off.perEnemyMin) continue;
        }
        const float range = farDist - nearDist;
        float t;
        if (std::fabs(range) > 0.0001f)
            t = MinSS(MaxSS((distance - nearDist) / range, 0.0f), 1.0f);
        else if (!(distance >= nearDist))
            t = 0.0f;
        else
            t = nearDist < distance ? 1.0f : 0.5f;
        total = total + (1.0f - t);
    }
    out.wanted = total >= config.threshold;
    return out;
}

bool BlenderHoldsCamera(const uint8_t* blender) {
    if (blender[0x7b24] == 0) return false;
    for (int i = 0; i < 5; i++) {
        float weight;
        std::memcpy(&weight, blender + 0x7860 + i * 0x48, 4);
        if (blender[0x7190 + i * 0x58] != 0 && !(weight < 1.0f) && !(weight > 1.0f)) return true;
    }
    return false;
}

bool BlenderLayerOn(const uint8_t* blender, uint32_t layer) {
    if (layer > 4) return false;
    uint32_t mask;
    std::memcpy(&mask, blender + 0x8488, 4);
    return (mask >> layer & 1) != 0;
}

int ManagerMode(uint32_t word, uint8_t pivotBlendOn) { return word != 0 ? 1 : pivotBlendOn != 0 ? 2 : 0; }

bool VolumeReason(bool inVolume, bool hasHero, uint8_t heroByte770) {
    if (inVolume) return false;
    return !hasHero || (heroByte770 >> 1 & 1) == 0;
}

bool FarReason(bool present, int8_t kind) { return present && kind == 2; }

SelectOut Select(SelectState& cm, const SelectIn& in) {
    SelectOut out;
    cm.reasons = 0;
    // The hold-off time (0x1065590 .. 0x10655d0, 0x10656a7).
    if (cm.hold > 0.0001f) {
        if (cm.hold > in.dt || !(in.dt >= 0.0f)) {
            cm.hold = cm.hold - in.dt;
            cm.reasons = kReasonHold;
            return out;
        }
        cm.hold = 0.0f;
    }
    const float back = in.script == 0 ? -1.0f : 0.4f;  // the blend time of a request for the follow camera
    if (in.cinematic) {
        if (CameraActive(cm.combat, in)) {
            out.request = SelectOut::kFollow, out.blendTime = back;
            cm.chosen = cm.follow;
        }
        return out;
    }
    // The reasons for the follow camera (0x10656c5 .. 0x10659f8).
    bool followIt = (in.macro & 0x3d5004) != 0;
    bool volumeYes = false;
    if (followIt) {
        cm.reasons |= kReasonMacro;
    } else {
        if ((in.macro & 2) != 0 && in.hasState && !(in.stateClasses & kStateParkourPivot)) cm.reasons |= kReasonMacro2, followIt = true;
        if (in.hasVolume) {
            if (in.volumeYes)
                volumeYes = true;
            else
                cm.reasons |= kReasonVolume, followIt = true;
        }
        if (in.hasState) {
            if ((in.stateClasses & kStateSwingJump) && !(in.macro & 0x2000)) cm.reasons |= kReasonSwingJump, followIt = true;
            if ((in.stateClasses & kStateFall) && in.timeInState > 1.0f) cm.reasons |= kReasonFall, followIt = true;
            if (in.stateClasses & kStateSyncedAttach) cm.reasons |= kReasonSynced, followIt = true;
            // A web zip, and a web line fire without its bit, keep whichever camera is the active one: they replace the answer so far.
            if (in.stateClasses & kStateWebZip) followIt = !CameraActive(cm.combat, in);
            if ((in.stateClasses & kStateWebLineFire) && !(in.stateByte1d8 & 0x10)) followIt = !CameraActive(cm.combat, in);
            if (in.yankCollectible) followIt = true;
            if (in.stateClasses & kStateWallCrawl) cm.reasons |= kReasonWallCrawl, followIt = true;
        }
    }
    // Macro flag 0x80000 overrules a reason while the combat camera is the owned one and no script holds the camera.
    if (followIt && in.script == 0 && cm.combat != 0 && in.owned == cm.combat && (in.macro & 0x80000)) followIt = false;

    bool pivotBlend = in.managerMode == 2;
    if (pivotBlend && cm.follow != 0 && in.owned == cm.follow) out.pivotBlendOff = true, pivotBlend = false;

    // The reasons for the combat camera (0x1065ab2 .. 0x1065cb4).
    bool combatIt;
    if (followIt || in.script != 0) {
        cm.reasons |= kReasonNone;
        combatIt = false;
    } else if (volumeYes || in.preRotate != 0 || in.blenderHolds || in.blenderLayer4 || cm.wanted != 0 || pivotBlend || in.debugForce == 1) {
        combatIt = true;
        if (CameraActive(cm.follow, in) || CameraActive(cm.combat, in)) cm.lastReason = in.clock;
    } else if (CameraActive(cm.combat, in) && !(float(in.clock - cm.lastReason) >= in.deactivationDelay)) {
        combatIt = true;  // kept for DeactivationDelaySecs after the last reason
    } else if (in.hasFar && in.farYes) {
        combatIt = true;
    } else {
        cm.reasons |= kReasonNone;
        combatIt = false;
    }
    // The gates (0x1065cb7 .. 0x1065cf1).
    bool combat = cm.force != 0 || in.debugMode == 2 || (in.debugMode == 1 && combatIt);
    combat = combat && (cm.block == 0 || pivotBlend);
    // The requests (0x1065cf7 .. 0x1065de7).
    bool askFollow;
    if (combat && (in.heroByte & 0x20) && cm.follow != 0 && in.owned == cm.follow) {
        combat = false;
        askFollow = true;
    } else if (combat) {
        if (cm.follow != 0 && in.owned == cm.follow) out.request = SelectOut::kCombat, out.blendTime = -1.0f;
        askFollow = false;
    } else {
        askFollow = true;
    }
    if (askFollow && cm.combat != 0 && in.owned == cm.combat && !(cm.follow != 0 && in.owned == cm.follow)) out.request = SelectOut::kFollow, out.blendTime = back;
    cm.byte12de = 0;
    cm.chosen = combat ? cm.combat : cm.follow;
    return out;
}

}  // namespace msm2::combatcam
