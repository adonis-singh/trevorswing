// The finisher's config values as the loaders read them from the install (needs the game files; MSM2_DIR or ~/Games/MSM2):
// HeroMeleeConfig.DefaultFinisherDamagePercents (HeavyBot 0.5: the percent of the one 2-bar tracker in dev/finisher-4, MeleeWeaponBot 1,
// ShieldBot 1), ActiveFinisherBarsRequired of a config that authors it (lizard 5, Kraven 2) and of one that does not (the class default 1),
// and the WAMTargetPrius defaults the 9 trackers of dev/finisher-4 held (-1, -1, -1, false, false) plus an authored node.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "msm2/finisher_config.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::finisher;

int main() {
  const char* dir = std::getenv("MSM2_DIR");
  const assets::Archives archives(dir ? std::string(dir) : std::string(std::getenv("HOME")) + "/Games/MSM2");
  ts::Checker k{"finisher_config_check"};
  const FinisherDamagePercents p = LoadFinisherDamagePercents(archives);
  k.eq_f32(p.heavyBot, 0.5f, "HeavyBot", 0);
  k.eq_f32(p.meleeWeaponBot, 1.0f, "MeleeWeaponBot", 0);
  k.eq_f32(p.shieldBot, 1.0f, "ShieldBot", 0);
  k.eq_u32(ActiveFinisherBarsRequired(archives, "configs/baseodhitreactconfig/lizardhitreact.config"), 5, "lizard bars", 0);
  k.eq_u32(ActiveFinisherBarsRequired(archives, "configs/kraven/kraven_hitreact.config"), 2, "kraven bars", 0);
  k.eq_u32(ActiveFinisherBarsRequired(archives, "configs/baseodhitreactconfig/standardenemyhitreactconfig.config"), 1, "default bars", 0);
  // dev/finisher-4 and -3: a melee hit added 3.0 and a kill 2.0 (HeroEnergyRewards MeleeDefault, DefaultKill).
  const Energies en = LoadEnergies(archives);
  k.eq_f32(en.meleeDefault, 3.0f, "Energies.MeleeDefault", 0);
  k.eq_f32(en.defaultKill, 2.0f, "Energies.DefaultKill", 0);
  // docs/re/finisher-feel.md: the kill camera's slow motion of a melee kill (the plateau 0.2 and the window of dev/feedback-1's finisher).
  const KillCameraTimeScale ks = LoadKillCameraTimeScale(archives);
  k.eq_f32(ks.scale, 0.2f, "kill camera time scale", 0);
  k.eq_f32(ks.inStart, 0.3f, "kill camera TimeScale.In.Start", 0);
  k.eq_f32(ks.inEnd, 0.2f, "kill camera TimeScale.In.End", 0);
  const LoadedFocusConfig fc = LoadFocusConfig(archives);
  for (size_t i = 0; i < fc.segments.size(); i++)
    std::fprintf(stderr, "segment %zu: max %g focus x%g full x%g cooldown x%g rage x%g\n", i, fc.segments[i].maxEnergy,
                 fc.segments[i].focusMultiplier, fc.segments[i].damageMultiplierWhenFull, fc.segments[i].abilityCooldownRate,
                 fc.segments[i].rageMeterMultiplier);
  const TrackerSetup d = LoadTrackerSetup(nullptr);
  k.eq_f32(d.threshold, -1.0f, "default threshold", 0);
  k.eq_f32(d.damage, -1.0f, "default damage", 0);
  k.eq_f32(d.percent, -1.0f, "default percent", 0);
  k.eq_u32(d.always, 0, "default always", 0);
  k.eq_u32(d.ofPhase, 0, "default ofPhase", 0);
  assets::ConfigNode node;
  node.kind = assets::ConfigNode::Kind::Object;
  const auto add = [&](const char* name, double v) {
    assets::ConfigNode n;
    n.kind = assets::ConfigNode::Kind::Number;
    n.number = v;
    node.items.push_back(n);
    node.names.push_back(name);
  };
  add("OverrideActiveFinisherDamage", 40);
  add("OverrideActiveFinisherDamagePercent", 0.25);
  add("IgnoreStateForFinishers", 1);
  const TrackerSetup a = LoadTrackerSetup(&node);
  k.eq_f32(a.threshold, -1.0f, "authored threshold (not authored)", 0);
  k.eq_f32(a.damage, 40.0f, "authored damage", 0);
  k.eq_f32(a.percent, 0.25f, "authored percent", 0);
  k.eq_u32(a.always, 1, "authored always", 0);
  k.eq_u32(a.ofPhase, 0, "authored ofPhase (not authored)", 0);
  return k.report();
}
