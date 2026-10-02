// IKManager entry weights (docs/re/ik.md "Per frame" 1).
#include "msm2/ik.h"
#include "msm2/math.h"

namespace msm2::ik {

namespace {

constexpr uint32_t kLeftGunWide = 0x1cd17317;   // crc32 igLoc_LF_gunAttach_wide (0xc1e2288, set by 0x29ef40)
constexpr uint32_t kLeftGun = 0xbb15a07f;       // igLoc_LF_gunAttach (0xc1e2284)
constexpr uint32_t kRightGunWide = 0x2b230901;  // igLoc_RT_gunAttach_wide (0xc1e2560)
constexpr uint32_t kRightGun = 0xa8a6e397;      // igLoc_RT_gunAttach (0xc1e228c)

void Blend(Entry& e, float time, float weight) {
  e.driven = 0;
  e.targetWeight = weight;
  if (time >= 0.01f) {
    e.rate = float(sf(1.0f) / time);
  } else {
    e.weight = weight;
    e.rate = 100000.0f;
  }
}

}  // namespace

bool Output(const AnimOutputs& out, uint32_t hash, Vec4& value) {
  for (uint32_t i = 0; i < out.count; ++i) {
    if (out.hash[i] == hash) {
      value = out.value[i];
      return true;
    }
  }
  return false;
}

void Drive(Entry* entries, uint32_t count, uint32_t hash) {
  for (uint32_t i = 0; i < count; ++i) {
    Entry& e = entries[i];
    if (e.hash != hash) continue;
    e.driven = 1;
    e.targetWeight = 1.0f;
    e.weight = 0.0f;
    e.rate = 0.0f;
    return;
  }
}

void DriveZero(Entry* entries, uint32_t count, uint32_t hash) {
  for (uint32_t i = 0; i < count; ++i) {
    Entry& e = entries[i];
    if (e.hash != hash) continue;
    e.driven = 1;
    e.targetWeight = 0.0f;
    e.weight = 0.0f;
    e.rate = 0.0f;
  }
}

void BlendTo(Entry* entries, uint32_t count, uint32_t hash, float time, float weight) {
  for (uint32_t i = 0; i < count; ++i) {
    if (entries[i].hash != hash) continue;
    Blend(entries[i], time, weight);
    return;
  }
}

void BlendOff(Entry* entries, uint32_t count, uint32_t hash, float time) {
  for (uint32_t i = 0; i < count; ++i)
    if (entries[i].hash == hash) Blend(entries[i], time, 0.0f);
}

void UpdateWeights(Entry* entries, uint32_t count, bool& snap, float dt, const AnimOutputs& out) {
  for (uint32_t i = 0; i < count; ++i) {
    Entry& e = entries[i];
    if (!e.driven) {
      e.weight = snap ? e.targetWeight : MoveTowards(e.weight, e.targetWeight, e.rate, dt);
      continue;
    }
    Vec4 v{};
    bool found = Output(out, e.hash, v);
    if (!found && e.hash == kLeftGunWide) found = Output(out, kLeftGun, v);
    if (!found && e.hash == kRightGunWide) found = Output(out, kRightGun, v);
    // ucomiss: an unordered target weight counts as 0.
    const bool zeroTarget = !(e.targetWeight < 0.0f || e.targetWeight > 0.0f);
    if (!found) {
      e.weight = 0.0f;
      if (zeroTarget) e.driven = 0;
      continue;
    }
    e.weight = float(fmin_sse(fmax_sse(sf(v.x), sf(0.0f)), sf(1.0f)));
    if (zeroTarget && 0.0001f > e.weight) e.driven = 0;
  }
  snap = false;
}

}  // namespace msm2::ik
