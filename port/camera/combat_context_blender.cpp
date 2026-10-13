// Camera2::CombatCameraContextBlender (msm2/combat_context_blender.h, docs/re/combat-camera.md). Every comparison follows the instruction the exe uses
// (vcomiss with ja / jb / jae / jbe, vucomiss with jne: an unordered compare sets CF and ZF); tests/camera/combat_context_blender_oracle.cpp checks the
// words against the exe.
#include "msm2/combat_context_blender.h"

#include <cstring>

#include "msm2/math.h"

namespace msm2::combatcam {

namespace {
template <class T> T rd(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void wr(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
void Mark(uint8_t* part, uint64_t bits) {
  wr<uint64_t>(part, 8, rd<uint64_t>(part, 8) | bits);
  wr<uint64_t>(part, 0x18, rd<uint64_t>(part, 0x18) | bits);
}

constexpr float kEps = __builtin_bit_cast(float, 0x38d1b717u);  // .rdata 0x52f7dd4: 0.0001
sf Abs(sf v) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, v.v) & 0x7fffffffu); }  // vandps 0x52f5ab0

// num / den within 0 .. 1; for a den within 0.0001 of 0: 0 below, 1 above, 0.5 at 0.
sf Ratio(sf num, sf den) {
  if (Abs(den) > kEps) return Sat(num / den);
  if (!(num >= 0.0f)) return 0.0f;
  return sf(0.0f) < num ? 1.0f : 0.5f;
}
// A fade's countdown by the unscaled frame time: the part of `length` that has passed, 0 .. 1.
sf Countdown(uint8_t* fade, float dt, float length) {
  const float timer = rd<float>(fade, kFadeTimer);
  if (!(timer > dt) && dt >= 0.0f) {
    wr<float>(fade, kFadeTimer, 0.0f);
    return 1.0f;
  }
  const sf left = sf(timer) - dt;
  wr<float>(fade, kFadeTimer, float(left));
  if (!(left > 0.0f)) return 1.0f;
  const sf back = -sf(length);
  if (Abs(back) > kEps) return Sat((left - length) / back);
  if (!(left >= length)) return 0.0f;
  return sf(length) < left ? 1.0f : 0.5f;
}
sf Curve(sf u) { return (((u * 6.0f - 15.0f) * u + 10.0f) * u) * (u * u); }  // .rdata 0x5308310, 0x5307108, 0x52f9bec

void NumberLerp(uint8_t* out, const uint8_t* a, const uint8_t* b, float t, BlenderWorld&) {
  const sf from = rd<float>(a, 0x28);
  wr<float>(out, 0x28, float((sf(rd<float>(b, 0x28)) - from) * t + from));
  Mark(out, 1);
}
void NumberCopy(uint8_t* out, const uint8_t* from, BlenderWorld&) {
  wr<uint32_t>(out, 0x28, rd<uint32_t>(from, 0x28));
  out[0x2c] = from[0x2c];
  for (size_t off : {size_t(0x30), size_t(0x34), size_t(0x38)}) wr<uint32_t>(out, off, rd<uint32_t>(from, off));
  Mark(out, 0x1f);
}

// BasePivot: a vector in an object of its own at +0x28 (masks at +0 and +0x10, x y z at +0x20), a number +0x58.
void PivotLerp(uint8_t* out, const uint8_t* a, const uint8_t* b, float t, BlenderWorld&) {  // 0x9c7130
  float v[3];
  for (int q = 0; q < 3; q++) {
    const sf from = rd<float>(a, 0x48 + 4 * size_t(q));
    v[q] = float((sf(rd<float>(b, 0x48 + 4 * size_t(q))) - from) * t + from);
  }
  std::memcpy(out + 0x48, v, sizeof v);  // 0x2ffddb0
  wr<uint64_t>(out, 0x28, rd<uint64_t>(out, 0x28) | 7), wr<uint64_t>(out, 0x38, rd<uint64_t>(out, 0x38) | 7);
  const sf from = rd<float>(a, 0x58);
  wr<float>(out, 0x58, float((sf(rd<float>(b, 0x58)) - from) * t + from));
  Mark(out, 2);
}
void PivotCopy(uint8_t* out, const uint8_t* from, BlenderWorld&) {  // 0x1ed8a40, the vector by 0x3047850
  std::memcpy(out + 0x48, from + 0x48, 12);
  wr<uint64_t>(out, 0x28, rd<uint64_t>(out, 0x28) | 7), wr<uint64_t>(out, 0x38, rd<uint64_t>(out, 0x38) | 7);
  wr<uint32_t>(out, 0x58, rd<uint32_t>(from, 0x58));
  out[0x5c] = from[0x5c];
  for (size_t off : {size_t(0x60), size_t(0x64), size_t(0x68)}) wr<uint32_t>(out, off, rd<uint32_t>(from, off));
  wr<uint64_t>(out, 8, rd<uint64_t>(out, 8) | 0x3f), wr<uint64_t>(out, 0x18, rd<uint64_t>(out, 0x18) | 0x3e);  // the second mask without the vector's bit
}
// PitchLimits: five numbers from +0x28, a flag +0x3c the mix takes from the later value.
void PitchLimitsLerp(uint8_t* out, const uint8_t* a, const uint8_t* b, float t, BlenderWorld&) {  // 0x9c73d0
  for (size_t off : {size_t(0x2c), size_t(0x34), size_t(0x30), size_t(0x28), size_t(0x38)}) {
    const sf from = rd<float>(a, off);
    wr<float>(out, off, float((sf(rd<float>(b, off)) - from) * t + from));
  }
  out[0x3c] = b[0x3c];
  Mark(out, 0x3f);
}
void PitchLimitsCopy(uint8_t* out, const uint8_t* from, BlenderWorld&) {  // 0x1ed94e0
  std::memcpy(out + 0x28, from + 0x28, 0x14);
  out[0x3c] = from[0x3c], out[0x3d] = from[0x3d];
  std::memcpy(out + 0x40, from + 0x40, 0xc);
  Mark(out, 0x3ff);
}
void CollisionSourceLerp(uint8_t* out, const uint8_t* a, const uint8_t* b, float t, BlenderWorld& world) {  // 0x9c7210
  const sf height = rd<float>(a, 0x28), before = rd<float>(a, 0x48);
  const uint32_t joint = rd<uint32_t>(b, 0x3c);
  wr<float>(out, 0x28, float((sf(rd<float>(b, 0x28)) - height) * t + height));
  Mark(out, 1);
  world.JointName(out, b, true);
  float y;
  if (joint == 0 || !world.JointHeight(joint, &y)) return;
  const sf from = sf(0.0f) <= before ? before : height;
  wr<float>(out, 0x48, float((fmax_sse(sf(y), sf(1.0f)) - from) * t + from));
  Mark(out, 0x10);
}
void CollisionSourceCopy(uint8_t* out, const uint8_t* from, BlenderWorld& world) {  // 0x1ed8e70
  wr<uint32_t>(out, 0x28, rd<uint32_t>(from, 0x28));
  world.JointName(out, from, false);
  out[0x40] = from[0x40];
  std::memcpy(out + 0x44, from + 0x44, 0x10);
  Mark(out, 0x7f);
}
}  // namespace

const ContextPart kCollisionSourcePart = {0x60, 0x40, 4, false, false, CollisionSourceLerp, CollisionSourceCopy};
const ContextPart kNumberPart = {0x40, 0x2c, 2, true, false, NumberLerp, NumberCopy};
const ContextPart kPivotPart = {0x70, 0x5c, 4, false, false, PivotLerp, PivotCopy};
const ContextPart kPitchLimitsPart = {0x50, 0x3d, 0x40, true, true, PitchLimitsLerp, PitchLimitsCopy};

void FadeSpring(uint8_t* fade, float gain) {
  sf g = gain;
  if (!(g < 0.0f || g > 0.0f)) g = -1.6f;  // .rdata 0x5383cc4
  else {
    if (g > 0.0f) g = -g;
    if (!(g >= -15.0f)) g = -15.0f;  // .rdata 0x536b75c
  }
  wr<float>(fade, kFadeSpringGain, float(g));
  wr<float>(fade, kFadeSpringRate, float(g * -2.0f));               // .rdata 0x530d7d0
  wr<float>(fade, kFadeSpringDamp, float(fmin_sse(g * 10.0f, sf(-15.0f))));  // .rdata 0x52f9bec
}

bool ChannelBlend(uint8_t* channel, uint8_t* result, uint8_t* set, float unscaledDt, float dt, const ContextPart& part, BlenderWorld& world) {
  const size_t v = part.size;
  result[part.modified] = 0, Mark(result, part.modifiedBit);
  set[part.modified] = 0, Mark(set, part.modifiedBit);
  wr<int32_t>(channel, ChannelTop(v), -1);
  bool any = false, setTaken = false;
  sf total = 0.0f;
  for (int layer = 4; layer >= 0; layer--) {
    uint8_t* const asked = channel + ChannelAsked(v, layer);
    uint8_t* const now = channel + ChannelNow(v, layer);
    uint8_t* const fade = channel + ChannelFade(v, layer);
    const size_t weightAt = ChannelWeight(v, layer);
    if (!asked[part.modified]) {
      wr<uint32_t>(channel, weightAt, 0);
      continue;
    }
    any = true;
    const sf before = rd<float>(fade, kFadeWeight);
    const float target = rd<float>(fade, kFadeTarget);
    sf x = before;
    if (fade[kFadeSpring]) {
      float vel = rd<float>(fade, kFadeSpringVel);
      x = SpringStep(float(before), target, &vel, rd<float>(fade, kFadeSpringGain), rd<float>(fade, kFadeSpringDamp), rd<float>(fade, kFadeSpringRate), unscaledDt);
      wr<float>(fade, kFadeSpringVel, vel);
    } else if (target >= 1.0f && rd<float>(fade, kFadeTimer) >= 0.0f) {
      x = Curve(Countdown(fade, unscaledDt, rd<float>(fade, kFadeIn)));
    } else if (!(target > 0.0f) && rd<float>(fade, kFadeTimer) >= 0.0f) {
      x = (sf(1.0f) - Curve(Countdown(fade, unscaledDt, rd<float>(fade, kFadeOut)))) * rd<float>(fade, kFadePeak);
    }
    x = Sat(x);
    const sf peakBefore = rd<float>(fade, kFadePeak);
    const sf peak = part.peakFirst ? fmax_sse(peakBefore, x) : fmax_sse(x, peakBefore);
    wr<float>(fade, kFadePeak, float(peak));
    wr<float>(fade, kFadeWeight, float(x));
    sf weight;  // the layer's share of the mix
    if (!(sf(1.0f) > target)) {  // fading in or held
      if (rd<int32_t>(channel, ChannelTop(v)) == -1) wr<int32_t>(channel, ChannelTop(v), layer);
      if (x > 0.99f) {  // .rdata 0x5307e38
        x = 1.0f;
        wr<float>(fade, kFadeWeight, 1.0f), wr<float>(fade, kFadeTimer, -1.0f);
      }
      part.lerp(now, channel + ChannelFrom(v, layer), asked, float(x), world);
      const float hold = rd<float>(fade, kFadeHold);
      if (hold > 0.0f) {
        const float step = rd<int32_t>(fade, kFadeClock) == 0 ? unscaledDt : dt;
        if (!(hold > step) && step >= 0.0f) {  // the hold time is over: the layer starts to fade out
          wr<uint32_t>(fade, kFadeHold, 0);
          if (fade[kFadeSpring]) {
            FadeSpring(fade, rd<float>(fade, kFadeGain));
            wr<float>(fade, kFadeTimer, -1.0f);
          } else {
            const sf out = sf(rd<float>(fade, kFadeOutTime)) * rd<float>(fade, kFadePeak);
            wr<float>(fade, kFadeOut, float(out)), wr<float>(fade, kFadeTimer, float(out));
          }
          wr<uint32_t>(fade, kFadeTarget, 0);
        } else {
          wr<float>(fade, kFadeHold, float(sf(hold) - step));
        }
      }
      weight = fmin_sse((sf(rd<float>(fade, kFadeWeight)) - before) + rd<float>(channel, weightAt), sf(1.0f));
      wr<float>(channel, weightAt, float(weight));
    } else {  // fading out
      const sf share = rd<float>(channel, weightAt), left = Ratio(x, peak);
      weight = part.ratioFirst ? fmin_sse(left, share) : fmin_sse(share, left);
      wr<float>(channel, weightAt, float(weight));
      if (sf(0.01f) >= x) {  // .rdata 0x5301270: faded out, the layer is free
        asked[part.modified] = 0, Mark(asked, part.modifiedBit);
        wr<uint32_t>(fade, kFadeWeight, 0), wr<float>(fade, kFadeTimer, -1.0f);
        wr<uint32_t>(channel, weightAt, 0);
        weight = 0.0f;
      }
    }
    if (!asked[part.modified] || total >= 0.99f) continue;
    if (total < 0.0f || total > 0.0f) {
      const sf share = fmin_sse(sf(1.0f) - total, weight);
      part.lerp(result, result, now, float(Ratio(share, fmin_sse(share + total, sf(1.0f)))), world);
    } else {
      part.copy(result, now, world);
    }
    total = total + rd<float>(channel, weightAt);
    result[part.modified] = 1, Mark(result, part.modifiedBit);
    const float held = rd<float>(fade, kFadeTarget);
    if (!setTaken && !(held < 1.0f || held > 1.0f)) {
      part.copy(set, asked, world);
      setTaken = true;
    }
  }
  wr<float>(channel, ChannelTotal(v), float(total));
  return any;
}

namespace {
void BoomCopy(uint8_t* out, const uint8_t* from, BlenderWorld&) {  // 0x1ed8d50
  std::memcpy(out + 0x28, from + 0x28, 0xc);
  out[0x34] = from[0x34];
  std::memcpy(out + 0x38, from + 0x38, 8);
  out[0x40] = from[0x40];
  wr<uint32_t>(out, 0x44, rd<uint32_t>(from, 0x44));
  out[0x48] = from[0x48];
  std::memcpy(out + 0x4c, from + 0x4c, 0xc);
  Mark(out, 0xfff);
}
void ZoomCopy(uint8_t* out, const uint8_t* from, BlenderWorld& world) {  // 0x1ed95d0
  world.CopyName(out, from);
  out[0x38] = from[0x38];
  std::memcpy(out + 0x3c, from + 0x3c, 0xc);
  Mark(out, 0x1f);
}
// The channel of a part that is not blended: the top layer in use goes to both contexts.
bool Pick(uint8_t* channel, uint8_t* result, uint8_t* set, size_t v, size_t modified, uint64_t bit, float unscaledDt, float dt, BlenderWorld& world,
          void (*copy)(uint8_t*, const uint8_t*, BlenderWorld&)) {
  result[modified] = 0, Mark(result, bit);
  set[modified] = 0, Mark(set, bit);
  wr<int32_t>(channel, PickTop(v), -1);
  bool taken = false;
  for (int layer = 4; layer >= 0; layer--) {
    uint8_t* const asked = channel + v * size_t(layer);
    uint8_t* const fade = channel + PickFade(v, layer);
    const size_t weightAt = PickWeight(v, layer);
    if (!asked[modified]) {
      wr<uint32_t>(channel, weightAt, 0);
      continue;
    }
    wr<float>(channel, weightAt, 1.0f);
    const float hold = rd<float>(fade, kFadeHold);
    if (hold > 0.0f) {
      const float step = rd<int32_t>(fade, kFadeClock) == 0 ? unscaledDt : dt;
      if (!(hold > step) && step >= 0.0f) {  // the hold time is over: the layer is taken off at once
        wr<uint32_t>(fade, kFadeHold, 0);
        if (fade[kFadeSpring]) {
          FadeSpring(fade, rd<float>(fade, kFadeGain));
          wr<float>(fade, kFadeTimer, -1.0f);
        } else {
          const sf out = sf(rd<float>(fade, kFadePeak)) * rd<float>(fade, kFadeOutTime);
          wr<float>(fade, kFadeOut, float(out)), wr<float>(fade, kFadeTimer, float(out));
        }
        wr<uint64_t>(fade, kFadeTarget, 0);  // the target and the weight
        asked[modified] = 0, Mark(asked, bit);
        wr<uint32_t>(channel, weightAt, 0);
      } else {
        wr<float>(fade, kFadeHold, float(sf(hold) - step));
      }
    }
    if (taken || !asked[modified]) continue;
    if (rd<int32_t>(channel, PickTop(v)) == -1) wr<int32_t>(channel, PickTop(v), layer);
    taken = true;
    copy(result, asked, world), copy(set, asked, world);
  }
  return taken;
}
}  // namespace

void BoomMix(uint8_t* blender, float offsetDist, float framingOffset, float setFramingOffset, float unscaledDt, uint32_t frame, BlenderWorld& world) {
  uint8_t* const set = blender + kBlenderSet + kCtxBoom;
  // The newest layer among those from the top down to the first with a weight gives the gain.
  uint32_t stamp = 0;
  int newest = 0;
  for (int layer = 4; layer >= 0; layer--) {
    const uint32_t at = rd<uint32_t>(blender, kBoomStamp + 4 * size_t(layer));
    if (at > stamp) stamp = at, newest = layer;
    if (!(sf(0.0f) >= rd<float>(blender, kChBoom + PickWeight(kBoomSize, layer)))) break;  // vcomiss / jb: a NaN weight ends the search too
  }
  const uint8_t* const fade = blender + kChBoom + PickFade(kBoomSize, newest);
  sf gain;
  if (fade[kFadeSpring]) {
    gain = rd<float>(fade, kFadeSpringGain);
  } else {
    const float time = rd<float>(fade, sf(0.0f) >= rd<float>(fade, kFadeTarget) ? kFadeOut : kFadeIn);
    gain = fmax_sse(sf(FloatFromBits(0xc0135d8du)) / fmax_sse(sf(time), sf(0.1f)), sf(-15.0f));  // .rdata 0x5380360 -2.3025849, 0x52f7de8, 0x536b75c
  }
  const bool retry = blender[kBlenderSideRetry] != 0;
  blender[kBlenderSideRetry] = 0;
  sf offsetTarget = 0.0f, framingTarget = 0.0f;
  if (blender[kBlenderSet + kCtxBoom - 8]) {
    const sf offset = rd<float>(set, 0x28), distance = rd<float>(blender, kBlenderSet + kCtxDistance + 0x28);
    offsetTarget = fmin_sse(fmax_sse(distance + offset, sf(rd<float>(set, 0x2c))), sf(rd<float>(set, 0x30))) - distance;
    if (!(offset >= 0.0f)) offsetTarget = fmin_sse(offsetTarget, sf(0.0f));
    else if (offset > 0.0f) offsetTarget = fmax_sse(offsetTarget, sf(0.0f));
    if (set[0x34] && stamp != frame) {  // ApplyDynamicFraming; nothing on the frame the newest layer is put on
      bool kept = false;  // the framing target keeps the second context's offset of before
      if (retry || stamp == frame - 1) {
        const uint32_t asked = rd<uint32_t>(blender, kBlenderSideAsked);
        const FramingScene scene = asked == 2 || asked == 1 ? FramingScene{} : world.Framing();
        if (asked == 2) blender[kBlenderSide] = 1;
        else if (asked == 1) blender[kBlenderSide] = 2;
        else if (scene.hero) {
          Vec3 dir = scene.heroForward;
          const Vec3 own = rd<Vec3>(blender, kBlenderSideDir);
          const auto zero = [](float v) { return !(v < 0.0f || v > 0.0f); };
          if (!(zero(own.x) && zero(own.y) && zero(own.z))) {
            dir = {own.x, 0.0f, own.z};
          } else if (scene.directed && (Abs(scene.direction.x) > kEps || Abs(scene.direction.z) > kEps)) {
            dir = {scene.direction.x, 0.0f, scene.direction.z};
          } else if (scene.target) {
            dir = {float(sf(scene.targetPosition.x) - scene.actorPosition.x), 0.0f, float(sf(scene.targetPosition.z) - scene.actorPosition.z)};
          }
          const uint8_t side = blender[kBlenderSide];
          if (side == 1 || side == 2) {  // 0x3129560: three degrees about the up axis, toward the side held (.rdata 0x5383cbc, 0x5383cc0)
            float s, c;
            SinCos(&s, &c, FloatFromBits(side == 2 ? 0xbd567750u : 0x3d567750u));
            dir = {float(sf(dir.x) * c + sf(dir.z) * s), dir.y, float(sf(dir.z) * c - sf(dir.x) * s)};
          }
          const sf dz = sf(scene.heroPosition.z) - scene.cameraPosition.z, dx = sf(scene.heroPosition.x) - scene.cameraPosition.x;
          const sf cross = dz * dir.x - dx * dir.z;
          const sf dy = sf(scene.heroPosition.y) - scene.cameraPosition.y;
          const sf dot = (dy * dir.y + dx * dir.x) + dz * dir.z;
          if (!(dot >= 0.0f)) {  // the hero behind the camera along the direction
            framingTarget = setFramingOffset;
            blender[kBlenderSideRetry] = 1;
            kept = true;
          } else {
            const float right = rd<float>(set, 0x3c);
            blender[kBlenderSide] = 0;
            if (right < 0.0f || right > 0.0f || !zero(rd<float>(set, 0x38))) blender[kBlenderSide] = sf(0.0f) <= cross || zero(right) ? 1 : 2;
          }
        }
      }
      if (!kept) {
        const uint8_t side = blender[kBlenderSide];
        framingTarget = side == 1 ? Abs(sf(rd<float>(set, 0x38))) : side == 2 ? -Abs(sf(rd<float>(set, 0x3c))) : sf(0.0f);
      }
    }
    world.PitchFraming(set[0x40] != 0);  // ApplyPitchFraming
  } else {
    world.PitchFraming(false);
  }
  const float eased = ExpDecay(offsetDist, float(offsetTarget), float(gain), unscaledDt);
  const float framing = ExpDecay(framingOffset, float(framingTarget), float(gain), unscaledDt);
  if (blender[kBlenderSide] && !(Abs(sf(framing)) >= 0.05f) && !(framingTarget < 0.0f || framingTarget > 0.0f)) blender[kBlenderSide] = 0;  // .rdata 0x52f9954
  uint8_t* const result = blender + kBlenderResult + kCtxBoom;
  wr<float>(result, 0x28, eased), wr<float>(result, 0x44, framing);
  result[kBoomModified] = 1;
  Mark(result, 0x181);
  wr<float>(set, 0x28, float(offsetTarget)), wr<float>(set, 0x44, float(framingTarget));
  Mark(set, 0x81);
}

void ContextsBlend(uint8_t* blender, float heldDistance, float unscaledDt, float dt, uint32_t frame, BlenderWorld& world) {
  uint8_t* const result = blender + kBlenderResult;
  uint8_t* const set = blender + kBlenderSet;
  // A part's result: the Modify byte before the blended part, the second context's part's IsModified in the byte before that one, a bit in the contexts' masks.
  const auto done = [&](size_t part, size_t modifyBack, size_t modified, uint64_t bit, bool any) {
    result[part - modifyBack] = any, Mark(result, bit);
    set[part - modifyBack] = set[part + modified], Mark(set, bit);
  };
  const auto blend = [&](size_t channel, size_t part, const ContextPart& p) { return ChannelBlend(blender + channel, result + part, set + part, unscaledDt, dt, p, world); };
  done(kCtxPivot, 4, kPivotPart.modified, 0x200, blend(kChPivot, kCtxPivot, kPivotPart));
  done(kCtxCollisionSource, 8, kCollisionSourcePart.modified, 0x800, blend(kChCollisionSource, kCtxCollisionSource, kCollisionSourcePart));
  done(kCtxFov, 8, kNumberPart.modified, 0x8000, blend(kChFov, kCtxFov, kNumberPart));
  done(kCtxDistance, 8, kNumberPart.modified, 0x20000, blend(kChDistance, kCtxDistance, kNumberPart));
  if (!set[kCtxDistance + kNumberPart.modified]) {
    const float total = rd<float>(blender, kChDistance + ChannelTotal(kNumberPart.size));
    if (sf(1.0f) > total) {
      const sf now = rd<float>(result, kCtxDistance + 0x28);
      wr<float>(result, kCtxDistance + 0x28, float((sf(heldDistance) - now) * (sf(1.0f) - total) + now));
      Mark(result + kCtxDistance, 1);
    }
    wr<float>(set, kCtxDistance + 0x28, heldDistance);
    Mark(set + kCtxDistance, 1);
  }
  done(kCtxPitchLimits, 8, kPitchLimitsPart.modified, 0x80000, blend(kChPitchLimits, kCtxPitchLimits, kPitchLimitsPart));
  done(kCtxDynamicPitch, 8, kNumberPart.modified, 0x200000, blend(kChDynamicPitch, kCtxDynamicPitch, kNumberPart));
  const float offsetDist = rd<float>(result, kCtxBoom + 0x28), framingOffset = rd<float>(result, kCtxBoom + 0x44), setFramingOffset = rd<float>(set, kCtxBoom + 0x44);
  done(kCtxBoom, 8, kBoomModified, 0x2000, Pick(blender + kChBoom, result + kCtxBoom, set + kCtxBoom, kBoomSize, kBoomModified, 0x100, unscaledDt, dt, world, BoomCopy));
  BoomMix(blender, offsetDist, framingOffset, setFramingOffset, unscaledDt, frame, world);
  done(kCtxZoom, 8, kZoomModified, 0x800000, Pick(blender + kChZoom, result + kCtxZoom, set + kCtxZoom, kZoomSize, kZoomModified, 2, unscaledDt, dt, world, ZoomCopy));
}

void CeilingMix(uint8_t* blender, const uint8_t* config, bool found, float distance, float unscaledDt, BlenderWorld& world) {
  const float want = found ? Ramp(distance, rd<float>(config, kCfgCeilingBegin), rd<float>(config, kCfgCeilingEnd)) : 0.0f;
  const float before = rd<float>(blender, kBlenderCeiling);
  const float weight = ExpDecay(before, want, rd<float>(config, want > before ? kCfgCeilingGainIn : kCfgCeilingGainOut), unscaledDt);
  wr<float>(blender, kBlenderCeiling, weight);
  if (!(weight > 0.0f)) return;
  uint8_t* const result = blender + kBlenderResult;
  const uint8_t* const ceiling = config + kCfgCeilingContext;
  const auto number = [&](size_t part) {
    if (!ceiling[part - 8]) return;
    NumberLerp(result + part, result + part, ceiling + part, weight, world);
  };
  if (ceiling[kCtxPivot - 4]) PivotLerp(result + kCtxPivot, result + kCtxPivot, ceiling + kCtxPivot, weight, world);
  if (ceiling[kCtxCollisionSource - 8]) CollisionSourceLerp(result + kCtxCollisionSource, result + kCtxCollisionSource, ceiling + kCtxCollisionSource, weight, world);
  number(kCtxFov);
  number(kCtxDistance);
  if (ceiling[kCtxPitchLimits - 8]) PitchLimitsLerp(result + kCtxPitchLimits, result + kCtxPitchLimits, ceiling + kCtxPitchLimits, weight, world);
  number(kCtxDynamicPitch);
}

}  // namespace msm2::combatcam
