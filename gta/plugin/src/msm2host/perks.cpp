#include "perks.h"

#include <cstring>
#include <stdexcept>

namespace msm2host {

namespace ab = msm2::abilities;

const PerkInfo kPerks[kPerkCount] = {
    {"SlingshotLaunch", 0xb6b6720, true},       {"SlingshotFastCharge", 0xb6b6620, false},
    {"SwingLoop", 0xb6b7810, true},             {"CornerTether", 0xb6b0be0, true},
    {"SwingJumpBoost", 0xb6b7710, false},       {"SwingMomentumBoost1", 0xb6b7910, true},
    {"SwingMomentumBoost2", 0xb6b7910, true},   {"WingsuitDiveBoost", ab::kPerkWingsDiveBoost, true},
    {"WingsuitDrag", ab::kPerkWingsDrag, false}, {"WingsuitLift", ab::kPerkWingsLift, true},
    {"WingsuitSteering", ab::kPerkWingsSteer, true}, {"ChargeJumpFastCharge", 0xb6b03e0, false},
    {"PointLaunchBoost", 0xb6b48c0, true},      {"PointLaunchExitSpeed", 0xb6b49c0, false},
    {"TraversalChargeBoost", 0xb6b8510, true},  {"TrickCharge", 0xb6b8410, false},
    {"AerialEscapades", 0xb6ae8f0, true},       {"QuickRecovery", kQuickRecoveryPerk, true},
};

namespace {

// PerkSimpleModifier (0x28): ModifierType +0x20 (kSet 0, kAdd 1, kMultiply 2), ModifierValue +0x24. The perk configs
// set only the value; kMultiply is the default (configs name kSet / kAdd when they use them, never kMultiply).
constexpr uint32_t kMultiply = 2;
const ab::PerkModifier kSlingshotFastCharge{{}, kMultiply, 1.5f};
const ab::PerkModifier kChargeJumpFastCharge{{}, kMultiply, __builtin_bit_cast(float, 0x3f2ac083u)};  // 0.667

struct SwingJumpBoostPrius {
    uint8_t hdr[8];
    float SpeedBoostScale, MomentumBoostScale;
};
const SwingJumpBoostPrius kSwingJumpBoost{{}, 1.33f, 1.25f};
// SwingMomentumBoostPerkPrius BasePercentBoost +8, FullPercentBoost +0xc: the class defaults (both configs are
// empty), recorded as 0.5 / 0.5.
constexpr float kMomentumBoost = 0.5f;
const msm2::launch::PointLaunchExitSpeedPerkData kExitSpeed{{}, 0.5f, 4.0f, 5.0f};

ab::WingsPerkData Prius(std::initializer_list<float> fields) {
    ab::WingsPerkData d{};
    uint32_t o = 8;
    for (float f : fields) {
        d.setf(o, f);
        o += 4;
    }
    return d;
}
// WingsuitDiveBoostPerkPrius: DiveTimeMin, DiveTimeMid, DiveTimeMax, DiveTimeMidValue, BoostTime, BoostAccel,
// BoostCap, AeroScale.
const ab::WingsPerkData kDiveBoost = Prius({1.5f, 3.0f, 4.0f, 0.85f, 5.0f, 30.0f, 60.0f, 0.8f});
// WingsuitSteeringPerkPrius: SpeedScale, AccelScale, DecelScale.
const ab::WingsPerkData kSteering = Prius({1.05f, 1.05f, 1.05f});

uint32_t Preset(const std::string& name, bool& found) {
    found = true;
    uint32_t all = (1u << kPerkCount) - 1, save = 0;
    for (int i = 0; i < kPerkCount; i++)
        if (kPerks[i].save) save |= 1u << i;
    if (name == "all") return all;
    if (name == "save") return save;
    if (name == "none") return 0;
    found = false;
    return 0;
}

PerkSet g_perks = PerkSet::parse("save");

}  // namespace

PerkSet PerkSet::parse(const std::string& spec) {
    PerkSet s;
    size_t at = 0;
    bool first = true;
    while (at <= spec.size()) {
        size_t end = spec.find(',', at);
        if (end == std::string::npos) end = spec.size();
        std::string tok = spec.substr(at, end - at);
        at = end + 1;
        if (tok.empty()) {
            if (spec.empty()) break;
            throw std::invalid_argument("perks: empty name in '" + spec + "'");
        }
        bool preset;
        uint32_t bits = Preset(tok, preset);
        if (preset) {
            if (!first) throw std::invalid_argument("perks: preset '" + tok + "' must come first");
            s.bits_ = bits;
            first = false;
            continue;
        }
        first = false;
        bool remove = tok[0] == '-';
        std::string name = remove ? tok.substr(1) : tok;
        int i = 0;
        while (i < kPerkCount && name != kPerks[i].name) i++;
        if (i == kPerkCount) throw std::invalid_argument("perks: unknown perk '" + name + "'");
        if (remove)
            s.bits_ &= ~(1u << i);
        else
            s.bits_ |= 1u << i;
    }
    return s;
}

bool PerkSet::hasClass(uint32_t classInfo) const {
    for (int i = 0; i < kPerkCount; i++)
        if (kPerks[i].classInfo == classInfo && has(Perk(i))) return true;
    return false;
}

std::string PerkSet::str() const {
    std::string out;
    for (int i = 0; i < kPerkCount; i++)
        if (has(Perk(i))) out += (out.empty() ? "" : ",") + std::string(kPerks[i].name);
    return out.empty() ? "none" : out;
}

const ab::PerkModifier* PerkSet::slingshotFastCharge() const {
    return has(Perk::SlingshotFastCharge) ? &kSlingshotFastCharge : nullptr;
}

const ab::PerkModifier* PerkSet::chargeJumpFastCharge() const {
    return has(Perk::ChargeJumpFastCharge) ? &kChargeJumpFastCharge : nullptr;
}

const float* PerkSet::swingJumpSpeed() const {
    return has(Perk::SwingJumpBoost) ? &kSwingJumpBoost.SpeedBoostScale : nullptr;
}

float PerkSet::swingJumpMomentum() const {
    return has(Perk::SwingJumpBoost) ? kSwingJumpBoost.MomentumBoostScale : 1.0f;
}

float PerkSet::momentumBonusSum(uint32_t) const {
    float sum = 0.0f;
    if (has(Perk::SwingMomentumBoost1)) sum += kMomentumBoost;
    if (has(Perk::SwingMomentumBoost2)) sum += kMomentumBoost;
    return sum;
}

const msm2::launch::PointLaunchExitSpeedPerkData* PerkSet::exitSpeed() const {
    return has(Perk::PointLaunchExitSpeed) ? &kExitSpeed : nullptr;
}

const ab::WingsPerkData& PerkSet::wingsData(uint32_t classInfo) const {
    if (classInfo == ab::kPerkWingsDiveBoost && has(Perk::WingsuitDiveBoost)) return kDiveBoost;
    if (classInfo == ab::kPerkWingsSteer && has(Perk::WingsuitSteering)) return kSteering;
    throw std::invalid_argument("perks: no wings data for this perk");
}

const PerkSet& Perks() { return g_perks; }

void SelectPerks(const PerkSet& s) { g_perks = s; }

}  // namespace msm2host
