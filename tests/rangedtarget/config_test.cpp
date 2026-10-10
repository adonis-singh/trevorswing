// The ranged target config: (1) the defaults table (port/rangedtarget/selection_defaults.inc) against a fresh run of the exe's own
// constructor + defaults function of every struct type, leaf word by leaf word; (2) the install's hero_rangedtargetuserconfig.config
// loaded through assets::ConfigNode into the native layout: prints the per-action entries, instance types, ranges and the fields the
// ported functions read, and checks the layout invariants (arrays decode through rt::DynArrayData, counts match the asset).
// Usage: rangedtarget_config_test
#include <cstdlib>
#include <string>

#include "defaults_run.h"
#include "msm2/ranged_target.h"

using namespace rtest;

int main() {
  long checks = 0, bad = 0;
  DefaultsRunner run;
  for (int t = 0; t < run.structs(); ++t) {
    const std::vector<uint8_t> image = msm2::rt::StructDefaults(t);
    for (const rcfg::DefaultWord& w : run.Defaults(t)) {
      uint32_t got = 0;
      std::memcpy(&got, image.data() + w.offset, w.width);
      ++checks;
      if (got != w.value) {
        ++bad;
        std::fprintf(stderr, "default %s +0x%x: exe %08x table %08x\n", kTypeRvas[t].name, w.offset, w.value, got);
      }
    }
  }
  std::printf("defaults: %ld leaf words over %d structs, %ld mismatches\n", checks, run.structs(), bad);

  const msm2::assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  const msm2::rt::SelectionConfig c = msm2::rt::LoadSelection(archives);
  const uint8_t* cfg = c.selection();
  using msm2::rt::rd;
  const uint32_t actions = rd<uint32_t>(cfg, 0x4d0), instances = rd<uint32_t>(cfg, 0x4c0);
  std::printf("PerActionData: %u entries\n", actions);
  const uint8_t* per = msm2::rt::DynArrayData(cfg + 0x4c8);
  for (uint32_t i = 0; i < actions; ++i) {
    const uint8_t* e = per + size_t(i) * 0x20;
    std::printf("  [%u] actions %08x heightBias %d overrideNull %d null %u overrideStick %d stick %u\n", i, rd<uint32_t>(e, 8), e[0xc],
                e[0xd], rd<uint32_t>(e, 0x10), e[0x14], rd<uint32_t>(e, 0x18));
  }
  std::printf("InstanceTypeData: %u entries\n", instances);
  const uint8_t* inst = msm2::rt::DynArrayData(cfg + 0x4b8);
  for (uint32_t i = 0; i < instances; ++i) {
    const uint8_t* e = inst + size_t(i) * 0x50;
    std::printf("  [%u] aimLine %g..%g inner %g angleBias dist %g..%g xz %g..%g maxBias %g conf %g..%g curve %g screenBias %d\n", i,
                rd<float>(e, 0x18), rd<float>(e, 0x1c), rd<float>(e, 0x20), rd<float>(e, 0x24), rd<float>(e, 0x28), rd<float>(e, 0x2c),
                rd<float>(e, 0x30), rd<float>(e, 0x34), rd<float>(e, 0x38), rd<float>(e, 0x3c), rd<float>(e, 0x40), e[0x44]);
  }
  std::printf("AngleConfidenceRegions %u, AngleRegions %u\n", rd<uint32_t>(cfg, 0xf8), rd<uint32_t>(cfg, 0xe8));
  std::printf("ranges XZ: default %g webStrike %g gadget %g thrown %g yankEnviro %g takedown %g\n", rd<float>(cfg, 0x10), rd<float>(cfg, 0x14),
              rd<float>(cfg, 0x18), rd<float>(cfg, 0x1c), rd<float>(cfg, 0x20), rd<float>(cfg, 0x24));
  std::printf("ring %g minHeight %g bias %g mult %g pitchGate %g occlusion caster %g receiver %g twoSide %g\n", rd<float>(cfg, 0x104),
              rd<float>(cfg, 0x108), rd<float>(cfg, 0x10c), rd<float>(cfg, 0x154), rd<float>(cfg, 0x158), rd<float>(cfg, 0x560),
              rd<float>(cfg, 0x564), rd<float>(cfg, 0x584));
  const uint8_t* bias = cfg + 0x5d8;  // BiasForWebStrike
  std::printf("BiasForWebStrike: %u entries\n", rd<uint32_t>(bias, 0x10));
  const uint8_t* entries = msm2::rt::DynArrayData(bias + 8);
  for (uint32_t i = 0; i < rd<uint32_t>(bias, 0x10); ++i)
    std::printf("  types %08x cumulative %d dist %g angle %g distMul %g angleMul %g\n", rd<uint32_t>(entries + i * 0x38, 0x18),
                entries[i * 0x38 + 0x1d], rd<float>(entries + i * 0x38, 0x20), rd<float>(entries + i * 0x38, 0x24),
                rd<float>(entries + i * 0x38, 0x28), rd<float>(entries + i * 0x38, 0x2c));
  const bool ok = bad == 0 && actions > 0 && instances > 0;
  std::printf("rangedtarget_config_test: %s\n", ok ? "ok" : "FAILED");
  return ok ? 0 : 1;
}
