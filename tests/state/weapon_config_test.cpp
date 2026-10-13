// Dumps a weapon item config of the installed game: weapon_config_test [path under the install, default the RB web shooter's]. Needs the game files.
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>

#include "msm2/assets.h"
#include "msm2/web_shooter_config.h"

using msm2::assets::ConfigNode;

static void dump(const ConfigNode& n, const std::string& name, int depth) {
  std::printf("%*s%s", depth * 2, "", name.c_str());
  switch (n.kind) {
    case ConfigNode::Kind::Number: std::printf(" = %.9g\n", n.number); break;
    case ConfigNode::Kind::String: std::printf(" = \"%s\"\n", n.text.c_str()); break;
    case ConfigNode::Kind::Null: std::printf(" = null\n"); break;
    case ConfigNode::Kind::Array:
      std::printf(" [%zu]\n", n.items.size());
      for (size_t i = 0; i < n.items.size() && i < 24; i++) dump(n.items[i], "[" + std::to_string(i) + "]", depth + 1);
      break;
    case ConfigNode::Kind::Object:
      std::printf(" {\n");
      for (size_t i = 0; i < n.items.size(); i++) dump(n.items[i], i < n.names.size() ? n.names[i] : "?", depth + 1);
      break;
  }
}

int main(int argc, char** argv) {
  const msm2::assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  if (argc == 1) {  // the typed RB web shooter config
    const auto c = msm2::weapon::LoadWebShooterConfig(archives);
    std::printf("MaxCharge %g MaxChargeUpLevel %g RechargeDelay %g (min ammo %g, max ammo %g) RechargeRate %g\n", c.maxCharge, c.maxChargeUpLevel,
                c.rechargeDelay, c.rechargeDelayMinAmmo, c.rechargeDelayMaxAmmo, c.rechargeRate);
    std::printf("ChargeUpDelay %g (initial %g, repeated %g) ChargeUpRate %g TargetingRange %g; dodge triggers R%d L%d over R%d L%d\n", c.chargeUpDelay,
                c.chargeUpDelayInitial, c.chargeUpDelayRepeated, c.chargeUpRate, c.targetingRange, c.rightPerfectDodgeTrigger, c.leftPerfectDodgeTrigger,
                c.rightDodgeOverTrigger, c.leftDodgeOverTrigger);
    std::printf("ammo: MaxAmmo %g recharge delay %g rate in combat %g out of combat %g\n", c.maxAmmo, c.overrideRechargeDelay, c.overrideRechargeRateInCombat,
                c.overrideRechargeRateOutOfCombat);
    for (const auto& s : c.shots)
      std::printf("shot '%s' %s/%s: damage %s status %g (shot %g) knockback %g %s react %s speed %g (%g..%g) time %g range %g radius %g/%g wallStick %g kinetic %g "
                  "fixedSpeed %d mustHit %d stopOnGround %d\n", s.comment.c_str(), s.shotType.c_str(), s.motionType.c_str(), s.damageType.c_str(), s.statusAmount,
                  s.shotStatusAmount, s.knockbackAmount, s.knockbackLevel.c_str(), s.reactType.c_str(), s.flightSpeed, s.minSpeed, s.maxSpeed, s.flightTime, s.range, s.collRadius,
                  s.collRadiusImpact, s.wallStickDistance, s.kineticMultiplier, s.forceFixedSpeed, s.mustHitTarget, s.stopOnGroundHit);
    for (const auto& t : c.triggers)
      std::printf("trigger '%s': %s (%u) %s (%u) %s (%u) shot %s (%u) emitter %s (%u) response %u flags %#x ammo index %u accuracy %u user state %u rps %g chargeUp %d "
                  "chargeTime %g ammo %g fire anim '%s'\n", t.comment.c_str(), t.button.c_str(), t.buttonId, t.triggerType.c_str(), t.type, t.hand.c_str(), t.handId,
                  t.shotIndex.c_str(), t.shot, t.emitterIndex.c_str(), t.emitter, t.response, t.flags, t.ammo, t.accuracy, t.userState, t.roundsPerSecond, t.isChargeUp,
                  t.chargeTime, t.ammoConsumption, t.fireAnimName.c_str());
    std::printf("WeaponSettings.TapMaxHoldTime %g (the exe's embedded settings text over the class default 0.3)\n", c.tapMaxHoldTime);
    for (const size_t off : {0x790, 0x7b8, 0x7e8, 0x818}) {
      const uint8_t* d = c.meleeAirAssist.data() + off;
      float v[5];
      std::memcpy(v, d + 0xc, sizeof v);
      std::printf("HeroMeleeConfig +%#zx air assist: Enabled %d HeroTimeScale %g WorldTimeScale %g Duration %g BlendInTime %g BlendOutTime %g AllowExternal %d\n", off, d[8],
                  v[0], v[1], v[2], v[3], v[4], d[0x20]);
    }
    return 0;
  }
  const char* path = argc > 1 ? argv[1] : "configs/weapons/wpn_web_shooter_weapon.config";
  const auto config = msm2::assets::LoadConfig(archives, path);
  std::printf("%s: type %s\n", path, config.type.c_str());
  dump(config.content, "content", 0);
  return 0;
}
