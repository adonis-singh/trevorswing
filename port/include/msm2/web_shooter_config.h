// The RB web shooter's configs from the install (configs/equipment/wpn_web_shooter_weapon.config, WeaponConfigGame, and its ammo item), read through
// assets::ConfigNode. Fields the config does not author are left 0 / false: MSM2's class constructor defaults were not read.
#pragma once
#include <string>
#include <vector>

#include "msm2/assets.h"

namespace msm2::weapon {

struct WebShooterShot {
  std::string comment, shotType, motionType, damageType, knockbackLevel, reactType;
  float statusAmount = 0, knockbackAmount = 0;  // DamageData.StatusAmount and its first knockback tier
  float shotStatusAmount = 0;                   // the shot object's own StatusAmount (the charged blast's 100), 0 when not authored
  float flightSpeed = 0, flightTime = 0, minSpeed = 0, maxSpeed = 0, range = 0, collRadius = 0, collRadiusImpact = 0;
  float wallStickDistance = 0, kineticMultiplier = 0, percentImpactFx = 0;
  bool forceFixedSpeed = false, mustHitTarget = false, stopOnGroundHit = false, hitWaterCollision = false;
};

struct WebShooterTrigger {
  std::string comment, button, triggerType, hand, shotIndex, emitterIndex;
  float roundsPerSecond = 0, chargeTime = 0, ammoConsumption = -1;
  bool isChargeUp = false;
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
};

WebShooterConfig LoadWebShooterConfig(const assets::Archives& archives);

}  // namespace msm2::weapon
