#include <cstring>
#include <stdexcept>

#include "msm2/web_shooter_config.h"

#include <cstdlib>
#include <string>

#include "msm2/installed_image.h"
#include "msm2/settings_source.h"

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
// An enum field's value by its name's place in the enum (data/re/enums.tsv); an unauthored field keeps its default.
template <size_t N> void named(uint32_t& f, const Node& n, std::string_view name, const char* const (&values)[N]) {
  const Node* v = n.find(name);
  if (!v) return;
  for (size_t i = 0; i < N; ++i)
    if (v->text == values[i]) return void(f = uint32_t(i));
  throw std::runtime_error("web shooter config: " + std::string(name) + " has the unknown value " + v->text);
}
// kEmitter00 .. kEmitter15 and the like: the two digits; kNone is 16.
void indexed(uint32_t& f, const Node& n, std::string_view name) {
  const Node* v = n.find(name);
  if (!v) return;
  const std::string& t = v->text;
  if (t == "kNone") return void(f = 16);
  if (t.size() < 3 || t[t.size() - 2] < '0' || t[t.size() - 2] > '1' || t[t.size() - 1] < '0' || t[t.size() - 1] > '9')
    throw std::runtime_error("web shooter config: " + std::string(name) + " has the unknown value " + t);
  f = uint32_t(t[t.size() - 2] - '0') * 10 + uint32_t(t[t.size() - 1] - '0');
}
const char* const kButtons[] = {"kInputFire", "kInputAltFire", "kInputReload", "kInputZoom", "kInputThrow", "kInputBlock", "kInputMoveX", "kInputMoveY", "kInputWebLine",
                                "kInputFireMJWebShooter", "kNone"};  // enum 0x58d054ed
const char* const kTriggerTypes[] = {"kNone", "kSingleShot", "kAutoShot", "kContinuous", "kChargeUp", "kMelee", "kCustom", "kSingleShotRelease", "kSingleShotTap",
                                     "kMultipress", "kMultiPressFireOnRelease", "kChargeUpAutoRelease"};  // enum 0x402910d0
const char* const kResponses[] = {"kNone", "kFire", "kCancelFire", "kStopFire", "kReload", "kCancelReload", "kCompleteReload", "kCustom", "kMultipressPrefire", "kPrefire",
                                  "kSustainFire"};  // enum 0xbcfeb3f2
const char* const kHands[] = {"kRight", "kLeft", "kInvalid"};  // enum 0x34b80851
const char* const kVibrations[] = {"kImpact_None", "kImpact_Light", "kImpact_Medium", "kImpact_Heavy", "kImpact_Extreme"};  // enum 0x3b1e2e8d
const char* const kTriggerFlags[] = {"kAlwaysAllowFire", "kPassiveFire", "kNoLockExternal", "kRequireAimMode", "kRequestAimMode", "kOnlyIfAimMode", "kNotInAimMode",
                                     "kAllowReadyingFire", "kUniversalRateOfFire", "kAllowDeferredFire", "kIgnoreNoFireAnim", "kFireOnEquip", "kNoTargetingData",
                                     "kIsFullBodyAnim", "kNoRecoil"};  // flags 0xa80df7b6: bit = the name's place
// HeroGadgetConfig's fire fields: {offset, the class default, the member, its struct's member in the config or null}.
struct GadgetField {
  size_t off;
  float value;
  const char* name;
  const char* in;
};
const GadgetField kGadgetFields[] = {
    {0x30, 0.15f, "MaxInputBufferDefault", nullptr}, {0x34, 0.45f, "MaxInputBufferChargeUp", nullptr},
    {0x60, 0.2f, "ExtensionHoldTime", "PartialTweenFireData"}, {0x64, 0.25f, "RetractTime", "PartialTweenFireData"},
    {0x68, 0.05f, "RetractRelativeEndTime", "PartialTweenFireData"}, {0x6c, 0.033f, "WristSnapStartTime", "PartialTweenFireData"},
    {0x70, 0.133f, "WristSnapExtensionTime", "PartialTweenFireData"}, {0x74, 0.25f, "InterruptTime", "PartialTweenFireData"},
    {0x80, 0.3f, "PostFireDuration", "AimDualFireData"}, {0x84, 0.6f, "AimDuration", "AimDualFireData"}, {0x88, -1.0f, "PitchHoldTime", "AimDualFireData"},
    {0x8c, 0.25f, "PitchBlendOutTime", "AimDualFireData"}, {0x90, 2.0f, "CustomPerchBlendOutScale", "AimDualFireData"},
    {0xc0, 2.0f, "SwitchHandTime", nullptr}, {0xc4, 60.0f, "MultiHandSideAngle", nullptr}, {0xc8, 180.0f, "MultiHandMaxAngle", nullptr},
    {0xcc, 0.1f, "DefaultFireAnimTime", nullptr}, {0xd0, 0.1f, "DefaultFireTime", nullptr}, {0xd4, 0.0f, "InitialHipFireTime", nullptr},
    {0xd8, 0.1f, "DefaultPitchHoldTime", nullptr}, {0xdc, 0.1f, "DefaultPitchBlendOutTime", nullptr}, {0xe0, 0.1f, "DefaultPostFireInterruptTime", nullptr},
    {0xe4, -1.0f, "DefaultPostFireStopDriverTime", nullptr}, {0xe8, 1.0f, "DefaultPostFireIdleTime", nullptr},
};
std::array<uint8_t, 0x108> LoadHeroGadget(const assets::Archives& archives) {
  const auto config = assets::LoadConfig(archives, "configs/hero/hero_gadgetconfig.config");
  if (config.type != "HeroGadgetConfig") throw std::runtime_error("HeroGadgetConfig: unexpected asset type");
  std::array<uint8_t, 0x108> b{};
  for (const GadgetField& f : kGadgetFields) {
    float v = f.value;
    const Node* in = f.in ? config.content.find(f.in) : &config.content;
    if (in) num(v, *in, f.name);
    std::memcpy(b.data() + f.off, &v, 4);
  }
  return b;
}


// HeroMeleeConfig's four MeleeAirAssistData members (msm2/hero_timescale.h AirAssistOffset): the install's fields over the class defaults of SetDefaults vf10
// 0x1f4af00 (Enabled 1, HeroTimeScale 1, WorldTimeScale 1, Duration -1, BlendInTime 0, BlendOutTime 0, AllowExternalTimeScaleToAffectHero 0).
std::array<uint8_t, 0x840> LoadMeleeAirAssist(const assets::Archives& archives) {
  const auto shared = assets::LoadConfig(archives, "configs/heroconfigshared/heroconfigshared.config");
  const Node* path = shared.content.find("MeleeConfig");
  if (!path) throw std::runtime_error("HeroConfigShared names no MeleeConfig");
  const auto melee = assets::LoadConfig(archives, path->text);
  if (melee.type != "HeroMeleeConfig") throw std::runtime_error("HeroMeleeConfig: unexpected asset type");
  std::array<uint8_t, 0x840> b{};
  const std::pair<size_t, const char*> members[] = {{0x790, "AirAssistDefault"}, {0x7b8, "AirAssistJumpOffTarget"}, {0x7e8, "AirAssistFireGadget"}, {0x818, "AirAssistAirCounterDodge"}};
  for (const auto& [off, name] : members) {
    float hero = 1.0f, world = 1.0f, duration = -1.0f, blendIn = 0.0f, blendOut = 0.0f;
    uint8_t enabled = 1, allowExternal = 0;
    if (const Node* in = melee.content.find(name)) {
      num(enabled, *in, "Enabled"), num(hero, *in, "HeroTimeScale"), num(world, *in, "WorldTimeScale"), num(duration, *in, "Duration");
      num(blendIn, *in, "BlendInTime"), num(blendOut, *in, "BlendOutTime"), num(allowExternal, *in, "AllowExternalTimeScaleToAffectHero");
    }
    const auto put = [&b, off = off](size_t o, auto v) { std::memcpy(b.data() + off + o, &v, sizeof v); };
    put(8, enabled), put(0xc, hero), put(0x10, world), put(0x14, duration), put(0x18, blendIn), put(0x1c, blendOut), put(0x20, allowExternal);
  }
  return b;
}


// WeaponSettings.TapMaxHoldTime (the "Weapon" settings block, .data 0xc27a000 +8): the class default 0.3 (SetDefaults 0x3b20170) unless the exe's own embedded
// settings text (assets::SettingsSource: encrypted in the image, the text every settings block is loaded from at start) has a `Weapon { TapMaxHoldTime = .. }`
// block, which the block's loader 0x3b20130 (0x30a38f0 with the descriptor 0xa88ffe0) applies. The block is found by a plain scan of the text, not by the exe's
// settings parser (port/settings): it has no conditional (`?platform`) lines in the 1.131 image, and a line of that form is refused here.
float LoadTapMaxHoldTime(const assets::Archives& archives) {
  assets::InstalledImage image(archives.dir());
  const assets::SettingsSource settings(image);
  const auto bytes = settings.text();
  const std::string text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
  float value = 0.3f;
  enum { Outside, Named, Inside } where = Outside;  // a line `Weapon`, its `{`, the block's lines to its `}`
  for (size_t at = 0; at < text.size();) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(at, end - at);
    at = end + 1;
    if (const size_t hash = line.find('#'); hash != std::string::npos) line.erase(hash);
    const size_t first = line.find_first_not_of(" \t\r");
    if (first == std::string::npos) continue;
    line = line.substr(first, line.find_last_not_of(" \t\r") - first + 1);
    if (where == Outside) {
      if (line == "Weapon") where = Named;
    } else if (where == Named) {
      where = line == "{" ? Inside : Outside;
    } else if (line == "}") {
      where = Outside;
    } else {
      if (line[0] == '?' || line.find('{') != std::string::npos) throw std::runtime_error("the Weapon settings block has a conditional or nested line");
      const size_t eq = line.find('=');
      if (eq != std::string::npos && eq > 0 && line.substr(0, line.find_last_not_of(" \t", eq - 1) + 1) == "TapMaxHoldTime") value = std::strtof(line.c_str() + eq + 1, nullptr);
    }
  }
  return value;
}

}  // namespace

std::array<uint8_t, 0xa8> WebShooterTrigger::Image() const {
  std::array<uint8_t, 0xa8> b{};
  const auto put = [&b](size_t off, auto v) { std::memcpy(b.data() + off, &v, sizeof v); };
  put(8, buttonId), put(0xc, type), put(0x10, response), put(0x14, flags), put(0x18, emitter), put(0x1c, ammo), put(0x20, shot), put(0x24, accuracy), put(0x28, userState);
  put(0x2c, fireSoundRange), put(0x30, roundsPerSecond), put(0x60, handId), put(0x78, uint8_t(isChargeUp)), put(0x7c, chargeTime), put(0x80, ammoConsumption), put(0x84, vibration);
  return b;
}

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
    str(s.shotAsset, shot, "ShotAsset");
    str(s.shotType, req(shot, "ShotPrius"), "Type");
    if (s.shotType == "ShotWebShooterPrius") s.wallStickDistance = 1.0f;  // the class's SetDefaults (vf10 0x1c2e910, +0xd4)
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
    str(t.fireAnimName, tr, "FireAnimName");
    named(t.buttonId, tr, "Button", kButtons);
    named(t.type, tr, "TriggerType", kTriggerTypes);
    named(t.response, tr, "ResponseType", kResponses);
    named(t.handId, tr, "HandType", kHands);
    indexed(t.emitter, tr, "EmitterIndex");
    indexed(t.ammo, tr, "AmmoIndex");
    indexed(t.shot, tr, "ShotIndex");
    indexed(t.accuracy, tr, "AccuracyIndex");
    indexed(t.userState, tr, "UserStateIndex");
    if (const Node* fl = get(tr, "TriggerFlags")) {
      for (const Node& one : fl->items) {
        uint32_t bit = 0;
        Node holder;
        holder.kind = Node::Kind::Object, holder.names = {"f"}, holder.items = {one};
        named(bit, holder, "f", kTriggerFlags);
        t.flags |= 1u << bit;
      }
    }
    num(t.fireSoundRange, tr, "FireSoundRange");
    named(t.vibration, tr, "VibrationLevel", kVibrations);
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
  c.heroGadget = LoadHeroGadget(archives);
  c.meleeAirAssist = LoadMeleeAirAssist(archives);
  c.tapMaxHoldTime = LoadTapMaxHoldTime(archives);
  return c;
}

}  // namespace msm2::weapon
