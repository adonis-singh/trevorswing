// The RB web shooter's configs from the install (configs/equipment/wpn_web_shooter_weapon.config, WeaponConfigGame, and its ammo item), read through
// assets::ConfigNode. Fields the config does not author are left 0 / false (MSM2's class constructor defaults were not read), except the triggers'.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "msm2/assets.h"

namespace msm2::weapon {

struct WebShooterShot {
  std::string comment, shotType, motionType, damageType, knockbackLevel, reactType;
  std::string shotAsset;                        // the shot's actor (its ConduitComponent holds the shot's own sounds)
  float statusAmount = 0, knockbackAmount = 0;  // DamageData.StatusAmount and its first knockback tier
  float shotStatusAmount = 0;                   // the shot object's own StatusAmount (the charged blast's 100), 0 when not authored
  float flightSpeed = 0, flightTime = 0, minSpeed = 0, maxSpeed = 0, range = 0, collRadius = 0, collRadiusImpact = 0;
  // WallStickDistance: the install's, or for a ShotWebShooterPrius that authors none the class's default 1.0 (the plain shot: its hit's event carries 1.0 in the takes)
  float wallStickDistance = 0, kineticMultiplier = 0, percentImpactFx = 0;
  bool forceFixedSpeed = false, mustHitTarget = false, stopOnGroundHit = false, hitWaterCollision = false;
};

// A TriggerList entry (WeaponTriggerDataGame, 0xa8 bytes). The names are the install's; the numbers are the values MSM2's object holds: an unauthored field has its
// SetDefaults value (WeaponTriggerData 0x3985960: Button kInputFire, TriggerType kNone, ResponseType kFire, no flags, the five indexes kNone = 16, FireSoundRange 10,
// RoundsPerSecond 1; WeaponTriggerDataGame vf10 0x20bf550: HandType kInvalid = 2, IsChargeUp 0, ChargeTime 1, AmmoConsumption -1, VibrationLevel 1).
struct WebShooterTrigger {
  std::string comment, button, triggerType, hand, shotIndex, emitterIndex, fireAnimName;
  uint32_t buttonId = 0, type = 0, response = 1, flags = 0, emitter = 16, ammo = 16, shot = 16, accuracy = 16, userState = 16, handId = 2, vibration = 1;
  float fireSoundRange = 10, roundsPerSecond = 1, chargeTime = 1, ammoConsumption = -1;
  bool isChargeUp = false;
  // The object's scalar fields at MSM2's offsets (+8 Button .. +0x30 RoundsPerSecond, +0x60 HandType, +0x78 IsChargeUp, +0x7c ChargeTime, +0x80 AmmoConsumption,
  // +0x84 VibrationLevel); the strings' fields are zero.
  std::array<uint8_t, 0xa8> Image() const;
};

struct WebShooterConfig {
  // WeaponWebShooterPrius (Prius.Obj)
  float maxCharge = 0, maxChargeUpLevel = 0, rechargeDelay = 0, rechargeDelayMinAmmo = 0, rechargeDelayMaxAmmo = 0, rechargeRate = 0;
  float chargeUpDelay = 0, chargeUpDelayInitial = 0, chargeUpDelayRepeated = 0, chargeUpRate = 0;
  int rightPerfectDodgeTrigger = 0, leftPerfectDodgeTrigger = 0, rightDodgeOverTrigger = 0, leftDodgeOverTrigger = 0;
  float targetingRange = 0;
  std::vector<WebShooterShot> shots;       // ShotList: default, charged web blast, perfect dodge
  std::vector<WebShooterTrigger> triggers;  // TriggerList: right / left default, charged, perfect dodge
  // AmmoItemConfig (configs/weapondragonpistol_ammoitem/wpn_web_shooter_ammoitem.config)
  float maxAmmo = 0, overrideRechargeDelay = 0, overrideRechargeRateInCombat = 0, overrideRechargeRateOutOfCombat = 0;
  // HeroGadgetConfig (configs/hero/hero_gadgetconfig.config) as HeroWeaponStateFiring reads it (msm2/weapon_firing.h, 0x107db70): the object's 0x108 bytes with the
  // install's fields over the class defaults (SetDefaults vf10 0x1f2a330, HeroPartialTweenData's 0x1f2a560 at +0x58, HeroAimDualFireData's 0x1f2a1c0 at +0x78).
  std::array<uint8_t, 0x108> heroGadget{};
  // HeroMeleeConfig (HeroConfigShared.MeleeConfig) as the air assist reads it (msm2/hero_timescale.h, 0x107ddc0): the object's first 0x840 bytes holding only its
  // four MeleeAirAssistData members (+0x790, +0x7b8, +0x7e8 AirAssistFireGadget, +0x818), the install's fields over the class defaults (SetDefaults vf10 0x1f4af00).
  std::array<uint8_t, 0x840> meleeAirAssist{};
  // WeaponSettings.TapMaxHoldTime ("For trigger type kSingleShotTap, the maximum depress time before release to count as a tap"): the exe's embedded settings
  // text over the class default 0.3 (SetDefaults 0x3b20170).
  float tapMaxHoldTime = 0;
};

WebShooterConfig LoadWebShooterConfig(const assets::Archives& archives);

}  // namespace msm2::weapon
