// The web status values read from the install (msm2/status_config.h) against the trackers of the take data/recordings/dev/webshot-3: the Kraven melee hunter's actor names a BotConfigStatusEffects
// config; the Prius values Bot::vf105 builds from it (threshold, decay rate and delay, the duration modifier, the blockout, the resistance, the refresh) must equal what the take's trackers of that enemy
// type held in memory (the webbed_add hook's tracker image: +0x350 Threshhold, +0x354 DecayRate, +0x358 DecayDelay, +0x360 StatusDurationModifier, +0x3ac .. +0x3bc). The trackers of the take that match no
// config (the second hunter type) are listed. Needs the game files. Usage: status_webbed_config_replay <recordings dir> <test set file> [session, default dev/webshot-3]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>

#include "msm2/status_config.h"
#include "recording.h"

int main(int argc, char** argv) {
  const std::string dir = std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + (argc > 3 ? argv[3] : "dev/webshot-3");
  const char* game = std::getenv("MSM2_DIR");
  const msm2::assets::Archives archives(game ? std::string(game) : std::string(std::getenv("HOME")) + "/Games/MSM2");
  ts::Checker k{"status_webbed_config_replay"};
  const std::string actor = "characters/enemy/enm_kraven_unarmed/actors/enm_kraven_melee.actor";
  const std::string path = msm2::status::StatusEffectsConfigOf(archives, actor);
  const msm2::status::WebbedConfig cfg = msm2::status::LoadWebbedConfig(archives, path);
  std::printf("%s -> %s: threshold %g decay %g after %g s, duration mod %g, blockout %g, resistance %g..%g reset %g s, refresh min %g mode '%s'\n", actor.c_str(), path.c_str(), cfg.threshold, cfg.decayRate,
              cfg.decayDelay, cfg.durationMod, cfg.blockoutTime, cfg.resistanceGain, cfg.resistanceMax, cfg.resistanceResetTime, cfg.refreshMinTime, cfg.refreshMode.c_str());
  std::printf("the web shell's flags: DissolveWebShellOnDeath %d, DestroyWebShellOnRagdoll %d, DestroyWebShellOnFinisher %d, WebbedCanBeIncapacitated %d\n", cfg.dissolveShellOnDeath,
              cfg.destroyShellOnRagdoll, cfg.destroyShellOnFinisher, cfg.canBeIncapacitated);
  const ts::Recording rec = ts::Recording::load(dir, {"webbed_add"});
  std::set<uint64_t> seen;
  size_t matched = 0, other = 0;
  for (const auto& c : rec.calls("webbed_add")) {
    if (!seen.insert(c.pre_regs().rcx).second) continue;
    const auto t = c.pre_dump("self");
    const auto f = [&](size_t off) { return ts::at<float>(t, off); };
    if (f(0x350) != cfg.threshold) {
      std::printf("tracker %#llx (frame %llu): threshold %g, decay %g after %g s: no config of the Kraven melee hunter\n", (unsigned long long)c.pre_regs().rcx, (unsigned long long)c.frame, f(0x350), f(0x354), f(0x358));
      ++other;
      continue;
    }
    ++matched;
    k.eq_f32(cfg.threshold, f(0x350), "Threshhold +0x350", c.frame);
    k.eq_f32(cfg.decayRate, f(0x354), "DecayRate +0x354", c.frame);
    k.eq_f32(cfg.decayDelay, f(0x358), "DecayDelay +0x358", c.frame);
    k.eq_f32(cfg.durationMod, f(0x360), "StatusDurationModifier +0x360", c.frame);
    k.eq_f32(cfg.blockoutTime, f(0x3ac), "BlockoutDuration +0x3ac", c.frame);
    k.eq_f32(cfg.resistanceGain, f(0x3b0), "ResistanceGain +0x3b0", c.frame);
    k.eq_f32(cfg.resistanceMax, f(0x3b4), "ResistanceMax +0x3b4", c.frame);
    k.eq_f32(cfg.resistanceResetTime, f(0x3b8), "ResetTime +0x3b8", c.frame);
    k.eq_f32(cfg.refreshMinTime, f(0x3bc), "RefreshMinTime +0x3bc", c.frame);
    k.eq_u32(ts::at<uint32_t>(t, 0x3c0), cfg.refreshMode == "kGradual" ? 1u : 0u, "RefreshMode +0x3c0", c.frame);
    k.eq_u32(ts::at<uint8_t>(t, 0x3a2), cfg.dissolveShellOnDeath, "DissolveWebShellOnDeath +0x3a2", c.frame);
    k.eq_u32(ts::at<uint8_t>(t, 0x3a3), cfg.destroyShellOnRagdoll, "DestroyWebShellOnRagdoll +0x3a3", c.frame);
    k.eq_u32(ts::at<uint8_t>(t, 0x3a4), cfg.destroyShellOnFinisher, "DestroyWebShellOnFinisher +0x3a4", c.frame);
    k.eq_u32(ts::at<uint8_t>(t, 0x3a8), cfg.canBeIncapacitated, "CanBeIncapacitated +0x3a8", c.frame);
  }
  std::fprintf(stderr, "%zu trackers match the config, %zu do not\n", matched, other);
  return k.report();
}
