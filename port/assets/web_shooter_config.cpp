#include <stdexcept>

#include "msm2/web_shooter_config.h"

namespace msm2::weapon {
namespace {
using Node = assets::ConfigNode;
const Node* get(const Node& n, std::string_view name) { return n.find(name); }
const Node& req(const Node& n, std::string_view name) {
  const Node* v = n.find(name);
  if (!v) throw std::runtime_error("web shooter config: missing " + std::string(name));
  return *v;
}
const Node& obj(const Node& wrapper) {  // { Obj { ... } Type = ... }
  const Node* o = wrapper.find("Obj");
  return o ? *o : wrapper;
}
template <class T> void num(T& f, const Node& n, std::string_view name) {
  if (const Node* v = n.find(name)) {
    if (v->kind != Node::Kind::Number) throw std::runtime_error("web shooter config: " + std::string(name) + " is not a number");
    f = T(v->number);
  }
}
void str(std::string& f, const Node& n, std::string_view name) {
  if (const Node* v = n.find(name)) f = v->text;
}
bool flag(const Node& n, std::string_view name) {
  const Node* v = n.find(name);
  return v && v->number != 0;
}
}  // namespace

WebShooterConfig LoadWebShooterConfig(const assets::Archives& archives) {
  const auto weapon = assets::LoadConfig(archives, "configs/equipment/wpn_web_shooter_weapon.config");
  if (weapon.type != "WeaponConfigGame") throw std::runtime_error("web shooter config: unexpected weapon type");
  const Node& w = weapon.content;
  WebShooterConfig c;
  const Node& prius = obj(req(w, "Prius"));
  num(c.maxCharge, prius, "MaxCharge");
  num(c.maxChargeUpLevel, prius, "MaxChargeUpLevel");
  num(c.rechargeDelay, prius, "RechargeDelay");
  num(c.rechargeDelayMinAmmo, prius, "RechargeDelayMinAmmo");
  num(c.rechargeDelayMaxAmmo, prius, "RechargeDelayMaxAmmo");
  num(c.rechargeRate, prius, "RechargeRate");
  num(c.chargeUpDelay, prius, "ChargeUpDelay");
  num(c.chargeUpDelayInitial, prius, "ChargeUpDelayInitial");
  num(c.chargeUpDelayRepeated, prius, "ChargeUpDelayRepeated");
  num(c.chargeUpRate, prius, "ChargeUpRate");
  num(c.rightPerfectDodgeTrigger, prius, "RightPerfectDodgeTriggerIndex");
  num(c.leftPerfectDodgeTrigger, prius, "LeftPerfectDodgeTriggerIndex");
  num(c.rightDodgeOverTrigger, prius, "RightDodgeOverTriggerIndex");
  num(c.leftDodgeOverTrigger, prius, "LeftDodgeOverTriggerIndex");
  if (const Node* t = get(w, "TargetingInfo")) num(c.targetingRange, *t, "TargetingRange");

  for (const Node& item : req(w, "ShotList").items) {
    WebShooterShot s;
    str(s.comment, item, "Comment");
    const Node& shot = obj(req(req(item, "Shot"), "Obj").find("ShotPrius") ? req(req(item, "Shot"), "Obj") : req(item, "Shot"));
    const Node& prius2 = obj(req(shot, "ShotPrius"));
    str(s.shotType, req(shot, "ShotPrius"), "Type");
    num(s.wallStickDistance, prius2, "WallStickDistance");
    num(s.kineticMultiplier, prius2, "KineticMultiplier");
    num(s.percentImpactFx, prius2, "PercentImpactFX");
    str(s.reactType, prius2, "ReactType");
    num(s.shotStatusAmount, prius2, "StatusAmount");
    if (const Node* d = get(prius2, "DamageData")) {
      str(s.damageType, *d, "DamageType");
      num(s.statusAmount, *d, "StatusAmount");
      if (const Node* k = get(*d, "KnockbackTiers"); k && !k->items.empty()) {
        num(s.knockbackAmount, k->items[0], "KnockbackAmount");
        str(s.knockbackLevel, k->items[0], "KnockbackLevel");
      }
    }
    if (const Node* m = get(prius2, "InitialMotion")) {
      const Node& mo = obj(*m);
      str(s.motionType, *m, "Type");
      num(s.flightSpeed, mo, "FlightSpeed");
      num(s.flightTime, mo, "FlightTime");
      num(s.minSpeed, mo, "MinSpeed");
      num(s.maxSpeed, mo, "MaxSpeed");
      num(s.range, mo, "Range");
      num(s.collRadius, mo, "CollRadius");
      num(s.collRadiusImpact, mo, "CollRadiusImpact");
      s.forceFixedSpeed = flag(mo, "ForceFixedSpeed");
      s.mustHitTarget = flag(mo, "MustHitTarget");
      s.stopOnGroundHit = flag(mo, "StopOnGroundHit");
      s.hitWaterCollision = flag(mo, "HitWaterCollision");
    }
    c.shots.push_back(s);
  }
  for (const Node& item : req(w, "TriggerList").items) {
    WebShooterTrigger t;
    str(t.comment, item, "Comment");
    const Node& tr = obj(req(item, "Trigger"));
    str(t.button, tr, "Button");
    str(t.triggerType, tr, "TriggerType");
    str(t.hand, tr, "HandType");
    str(t.shotIndex, tr, "ShotIndex");
    str(t.emitterIndex, tr, "EmitterIndex");
    num(t.roundsPerSecond, tr, "RoundsPerSecond");
    num(t.chargeTime, tr, "ChargeTime");
    num(t.ammoConsumption, tr, "AmmoConsumption");
    t.isChargeUp = flag(tr, "IsChargeUp");
    c.triggers.push_back(t);
  }
  const auto ammo = assets::LoadConfig(archives, "configs/weapondragonpistol_ammoitem/wpn_web_shooter_ammoitem.config");
  num(c.maxAmmo, ammo.content, "MaxAmmo");
  num(c.overrideRechargeDelay, ammo.content, "OverrideRechargeDelay");
  num(c.overrideRechargeRateInCombat, ammo.content, "OverrideRechargeRateInCombat");
  num(c.overrideRechargeRateOutOfCombat, ammo.content, "OverrideRechargeRateOutOfCombat");
  return c;
}

}  // namespace msm2::weapon
