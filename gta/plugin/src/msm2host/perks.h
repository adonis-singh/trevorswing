// Skill-tree perks that change traversal, selectable on the GTA host. A perk is the component MSM2 adds to the hero
// (ClassInfo image offset) and, when it has parameters, its prius object in MSM2 layout (8-byte header, then the
// reflected fields with the config values). The data getters return what MSM2's do (0x1590e40, 0x15715d0,
// 0x1596290, 0x15969b0, 0x1585f90, 0x15a13e0, 0x15a23e0), so each env answers its perk call from the selected set.
// docs/re/abilities/skill-tree.md.
#pragma once
#include <cstdint>
#include <string>

#include "msm2/abilities_slingshot.h"
#include "msm2/abilities_web_wings.h"
#include "msm2/launch.h"

namespace msm2host {

enum class Perk : uint8_t {
    SlingshotLaunch,
    SlingshotFastCharge,
    SwingLoop,
    CornerTether,
    SwingJumpBoost,
    SwingMomentumBoost1,
    SwingMomentumBoost2,
    WingsuitDiveBoost,
    WingsuitDrag,
    WingsuitLift,
    WingsuitSteering,
    ChargeJumpFastCharge,
    PointLaunchBoost,
    PointLaunchExitSpeed,
    TraversalChargeBoost,
    TrickCharge,
    AerialEscapades,
    QuickRecovery,
    Count
};
constexpr int kPerkCount = int(Perk::Count);

struct PerkInfo {
    const char* name;    // spec name (the PerkItemConfig's Name)
    uint32_t classInfo;  // component ClassInfo, image offset
    bool save;           // owned in the recording save (every test-set session)
};
extern const PerkInfo kPerks[kPerkCount];

class PerkSet {
public:
    // Comma-separated: an optional preset first (save, all, none; none when omitted), then perk names, each adding
    // the perk, or removing it with a leading '-'. Throws std::invalid_argument on an unknown name.
    static PerkSet parse(const std::string& spec);
    bool has(Perk p) const { return (bits_ >> int(p)) & 1u; }
    // Actor_FindComponent(actor, classInfo) is non-null.
    bool hasClass(uint32_t classInfo) const;
    std::string str() const;

    // SlingshotLaunchFastChargePerk ChargeSpeedModifier, or null.
    const msm2::abilities::PerkModifier* slingshotFastCharge() const;
    // ChargeJumpFastChargePerk ChargeTimeModifier, or null.
    const msm2::abilities::PerkModifier* chargeJumpFastCharge() const;
    // SwingJumpBoostPerk SpeedBoostScale (prius +8), or null.
    const float* swingJumpSpeed() const;
    // SwingJumpBoostPerk MomentumBoostScale (prius +0xc); 1 without the perk.
    float swingJumpMomentum() const;
    // Sum of the float at prius +off (8 BasePercentBoost, 0xc FullPercentBoost) over the SwingMomentumBoostPerk
    // components, as 0xf2fe00 / 0xf30000 add them.
    float momentumBonusSum(uint32_t off) const;
    // PointLaunchExitSpeedPerk data, or null.
    const msm2::launch::PointLaunchExitSpeedPerkData* exitSpeed() const;
    // 0x15a13e0 (WingsuitDiveBoostPerk) / 0x15a23e0 (WingsuitSteeringPerk) data; throws for any other perk or one
    // not in the set.
    const msm2::abilities::WingsPerkData& wingsData(uint32_t classInfo) const;

private:
    uint32_t bits_ = 0;
};

// QuickRecoveryPerk's ClassInfo (image offset): the landing's handspring exits (HeroStateJumpLand 0x12e6c60).
inline constexpr uint32_t kQuickRecoveryPerk = 0xb6b4db0;

// The host's selected set; "save" until SelectPerks.
const PerkSet& Perks();
void SelectPerks(const PerkSet& s);

}  // namespace msm2host
