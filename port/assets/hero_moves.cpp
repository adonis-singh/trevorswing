#include <iterator>
#include <stdexcept>
#include <string>

#include "msm2/hero_moves.h"

namespace msm2::abilitylock {

namespace {

// HeroMoveAbilities' reflected fields in offset order, +0x20 .. +0x59 (descriptor 0x9ac0700). The config's other
// names (Roll, RollLong, RollShort, SuitPower, WebPounce, ZipJump, VenomPowers) have no field in this build.
constexpr const char* kMoveNames[] = {
    "Run", "Sprint", "Jump", "LongJump", "WallRun", "WallRunLeap", "Vault", "Melee", "Shoot", "DodgeGlobal",
    "DodgeOnGround", "DodgeInAir", "DodgeToWall", "PerfectDodge", "WebSwing", "WebZip", "WallCrawl", "Perch", "Beam",
    "PointLaunch", "FreeRun", "NonCustomParkour", "RemoteHack", "AimMode", "ARPing", "ZipToSurface", "IdleFidget",
    "ChargeJump", "WebStrike", "TraversalStrike", "WebYankBot", "WebYankBotAttachment", "WebYankEnviro",
    "WebThrowObject", "GroundPound", "StealthAttack", "ActiveFinisher", "JumpOffTarget", "SpiderSense",
    "DistractionLure", "CharacterSwitch", "Wingsuit", "Invisibility", "SlottedAbilities", "WingsuitDive", "RageMode",
    "MegaVenomBlast", "Crawl", "Parry", "Slingshot", "RedirectDamage", "TargetMarking", "WebLine", "AirTrick",
    "DiveDodgeRoll", "WallCrawlSplineFire", "PhotoGadget", "UseFaceGadget"};
static_assert(std::size(kMoveNames) == 0x5a - 0x20);

}  // namespace

MoveAbilities LoadCharacterMoves(const assets::Archives& archives, std::string_view hero) {
  if (hero != "peter" && hero != "miles") throw std::runtime_error("character moves: unknown hero");
  const std::string_view name = hero == "peter" ? "Spider-Man" : "MilesMoralesHero";
  const auto config = assets::LoadConfig(archives, "configs/hero/hero_characterlistconfig.config");
  if (config.type != "HeroCharacterConfig") throw std::runtime_error("character moves: unexpected asset type");
  for (const assets::ConfigNode& c : config.content.at("CharacterList").items) {
    if (c.at("CharacterName").text != name) continue;
    const assets::ConfigNode& moves = c.at("CharacterOptions").at("Abilities").at("MoveAbilities");
    MoveAbilities out{};
    for (size_t i = 0; i < std::size(kMoveNames); i++)
      if (const assets::ConfigNode* f = moves.find(kMoveNames[i])) out.flag[i] = f->number != 0;
    return out;
  }
  throw std::runtime_error("character moves: no HeroCharacterData named " + std::string(name));
}

}  // namespace msm2::abilitylock
