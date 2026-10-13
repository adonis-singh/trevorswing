// Camera2::CombatCameraContextBlender (msm2/combat_context_blender.h, docs/re/combat-camera.md). Every comparison follows the instruction the exe uses
// (vcomiss with ja / jb / jae / jbe, vucomiss with jne: an unordered compare sets CF and ZF); tests/camera/combat_context_blender_oracle.cpp checks the
// words against the exe.
#include "msm2/combat_context_blender.h"

#include <cstring>
#include <iterator>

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
  world.JointName(out, b);
  Mark(out, 2);  // 0x1edcbb0 marks the name's bit with or without a text
  float y;
  if (joint == 0 || !world.JointHeight(joint, &y)) return;
  const sf from = sf(0.0f) <= before ? before : height;
  wr<float>(out, 0x48, float((fmax_sse(sf(y), sf(1.0f)) - from) * t + from));
  Mark(out, 0x10);
}
void CollisionSourceCopy(uint8_t* out, const uint8_t* from, BlenderWorld& world) {  // 0x1ed8e70
  wr<uint32_t>(out, 0x28, rd<uint32_t>(from, 0x28));
  world.JointName(out, from);
  out[0x40] = from[0x40];
  std::memcpy(out + 0x44, from + 0x44, 0x10);
  Mark(out, 0x7f);
}
}  // namespace

const ContextPart kCollisionSourcePart = {0x60, 0x40, 4, false, false, CollisionSourceLerp, CollisionSourceCopy, 0x44, 0x4c, 0x50, 8, 0x20, 0x40};
const ContextPart kNumberPart = {0x40, 0x2c, 2, true, false, NumberLerp, NumberCopy, 0x30, 0x34, 0x38, 4, 8, 0x10};
const ContextPart kPivotPart = {0x70, 0x5c, 4, false, false, PivotLerp, PivotCopy, 0x60, 0x64, 0x68, 8, 0x10, 0x20};
const ContextPart kPitchLimitsPart = {0x50, 0x3d, 0x40, true, true, PitchLimitsLerp, PitchLimitsCopy, 0x40, 0x44, 0x48, 0x80, 0x100, 0x200};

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

const ContextPart kBoomPart = {kBoomSize, kBoomModified, 0x100, false, false, nullptr, BoomCopy, 0x4c, 0x50, 0x54, 0x200, 0x400, 0x800};
const ContextPart kZoomPart = {kZoomSize, kZoomModified, 2, false, false, nullptr, ZoomCopy, 0x3c, 0x40, 0x44, 4, 8, 0x10};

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

// ---- the puts ---------------------------------------------------------------------------------------------------------------------------------
namespace {
// The eight parts in the put's order: the context's Modify byte and part, the part's channel in the blender.
struct PutPart {
  size_t modify, part, channel;
  const ContextPart* layout;
};
const PutPart kPutParts[] = {{0x4c, kCtxPivot, kChPivot, &kPivotPart},
                             {0xc0, kCtxCollisionSource, kChCollisionSource, &kCollisionSourcePart},
                             {0x188, kCtxFov, kChFov, &kNumberPart},
                             {0x1d0, kCtxDistance, kChDistance, &kNumberPart},
                             {0x218, kCtxPitchLimits, kChPitchLimits, &kPitchLimitsPart},
                             {0x270, kCtxDynamicPitch, kChDynamicPitch, &kNumberPart},
                             {0x128, kCtxBoom, kChBoomWhole, &kBoomPart},
                             {0x2b8, kCtxZoom, kChZoomWhole, &kZoomPart}};

// 0x9ce780: a fade starts in: by the spring of the context's GainIn, or over its TimeIn.
void FadeIn(uint8_t* fade) {
  if (fade[kFadeSpring]) {
    FadeSpring(fade, rd<float>(fade, kFadeGainIn));
    wr<float>(fade, kFadeTimer, -1.0f);
  } else {
    wr<uint32_t>(fade, kFadeTimer, rd<uint32_t>(fade, kFadeIn));
  }
  wr<float>(fade, kFadeTarget, 1.0f);
}
// 0x9c4840(fade, context, kind): the fade a put of the context leaves waiting.
void FadeOf(uint8_t* fade, const uint8_t* ctx, uint32_t kind) {
  std::memset(fade, 0, 0x48);
  wr<uint32_t>(fade, kFadeKind, kind);
  wr<uint32_t>(fade, kFadeClock, rd<uint32_t>(ctx, kCtxDurationType));
  wr<uint32_t>(fade, kFadeDuration, rd<uint32_t>(ctx, kCtxDuration));
  fade[kFadeSpring] = rd<uint32_t>(ctx, kCtxBlendType) == 0;
  wr<uint32_t>(fade, kFadeGainIn, rd<uint32_t>(ctx, kCtxGainIn));
  wr<uint32_t>(fade, kFadeGain, rd<uint32_t>(ctx, kCtxGainOut));
  wr<uint32_t>(fade, kFadeIn, rd<uint32_t>(ctx, kCtxTimeIn));
  wr<uint32_t>(fade, kFadeOut, rd<uint32_t>(ctx, kCtxTimeOut)), wr<uint32_t>(fade, kFadeOutTime, rd<uint32_t>(ctx, kCtxTimeOut));
  if (kind == 0) {
    FadeIn(fade);
    wr<uint32_t>(fade, kFadeHold, rd<uint32_t>(fade, kFadeDuration));
  } else if (kind == 1) {
    FadeIn(fade);
    wr<float>(fade, kFadeHold, -1.0f);
  } else {
    if (fade[kFadeSpring]) {
      FadeSpring(fade, rd<float>(ctx, kCtxGainOut));
      wr<float>(fade, kFadeTimer, -1.0f);
    } else {
      wr<uint32_t>(fade, kFadeTimer, rd<uint32_t>(ctx, kCtxTimeOut));
    }
    wr<uint32_t>(fade, kFadeTarget, 0);
  }
}
// 0x9cd730 (BaseCameraDistance; the same code for the other seven parts: 0x9cd8d0, 0x9cdc20, 0x9cdf60, 0x9ce100, 0x9cddc0, 0x9cda70, 0x9ce2b0)
// (channel, name, layer, priority, requestor, part, fade, add, byName, byRequestor, two texts): leaves a put waiting in the channel's layer unless
// the layer refuses it. add: the part's value is taken (a put on); else the request is a take-off.
bool PartPut(uint8_t* channel, const ContextPart& p, uint32_t name, int layer, int priority, uint32_t requestor, const uint8_t* part, const uint8_t* fade, bool add, bool byName,
             bool byRequestor, BlenderWorld& world) {
  const size_t v = p.size;
  uint8_t* const waiting = channel + v * size_t(layer);
  const uint8_t* const asked = channel + ChannelAsked(v, layer);
  const bool isWaiting = waiting[p.modified] != 0;
  const float target = rd<float>(channel, ChannelFade(v, layer) + kFadeTarget);
  const bool held = asked[p.modified] != 0 && !(target < 1.0f || target > 1.0f);  // vucomiss / jne
  if (!add) {
    if (byName && name != 0) {
      if (isWaiting && rd<uint32_t>(waiting, p.name) == name) channel[ChannelWaiting(v)] = 0;
      if (!held || rd<uint32_t>(asked, p.name) != name) return false;
    }
    if (byRequestor) {
      if (isWaiting && rd<uint32_t>(waiting, p.requestor) != 0 && rd<uint32_t>(waiting, p.requestor) == requestor) channel[ChannelWaiting(v)] = 0;
      if (held && rd<uint32_t>(asked, p.requestor) != 0 && rd<uint32_t>(asked, p.requestor) != requestor) return false;
    }
  }
  if (isWaiting && requestor != rd<uint32_t>(waiting, p.requestor) && priority < rd<int32_t>(waiting, p.priority)) return false;
  if (held && requestor != rd<uint32_t>(asked, p.requestor) && priority < rd<int32_t>(asked, p.priority)) return false;
  channel[ChannelWaiting(v)] = 1;
  if (add) p.copy(waiting, part, world);
  wr<int32_t>(waiting, p.priority, add ? priority : 0);
  waiting[p.modified] = 1;
  wr<uint32_t>(waiting, p.name, name), wr<uint32_t>(waiting, p.requestor, requestor);
  Mark(waiting, p.priorityBit | p.modifiedBit | p.nameBit | p.requestorBit);
  std::memcpy(channel + ChannelWaitingFade(v, layer), fade, 0x48);
  return true;
}
// 0x9c7090(fade, waiting fade): a layer takes a take-off's fade but keeps where it is (its weight, peak, hold time, timer and spring velocity);
// a take-off that came without a fade of its own leaves the layer's alone.
void FadeTake(uint8_t* fade, const uint8_t* waiting) {
  if (waiting[kFadeKeep]) return;
  uint32_t kept[5];
  const size_t at[5] = {kFadeWeight, kFadePeak, kFadeHold, kFadeTimer, kFadeSpringVel};
  for (int q = 0; q < 5; q++) kept[q] = rd<uint32_t>(fade, at[q]);
  std::memcpy(fade, waiting, 0x48);
  for (int q = 0; q < 5; q++) wr<uint32_t>(fade, at[q], kept[q]);
}
// 0x9c58e0 (BaseCameraDistance; the same code at 0x9c5b70 BasePivot, 0x9c5e00 CollisionSource, 0x9c6320 FOV, 0x9c65b0 PitchLimits, 0x9c6090
// DynamicPitch)(channel, the blended part or null, blender): starts a blended part's waiting puts, from the top layer down.
void PartStart(uint8_t* channel, const ContextPart& p, const uint8_t* result, bool active, bool snap, uint32_t frame, BlenderWorld& world) {
  const size_t v = p.size;
  if (!channel[ChannelWaiting(v)]) return;
  channel[ChannelWaiting(v)] = 0;
  bool top = true;  // no layer above has a weight
  for (int layer = 4; layer >= 0; layer--) {
    uint8_t* const waiting = channel + v * size_t(layer);
    if (!waiting[p.modified]) continue;
    if (layer == 4 && !active) {
      waiting[p.modified] = 0, Mark(waiting, p.modifiedBit);
      continue;
    }
    uint8_t* const asked = channel + ChannelAsked(v, layer);
    uint8_t* const fade = channel + ChannelFade(v, layer);
    const uint8_t* const waitingFade = channel + ChannelWaitingFade(v, layer);
    const size_t weightAt = ChannelWeight(v, layer);
    if (rd<uint32_t>(waitingFade, kFadeKind) <= 1) {
      wr<uint32_t>(channel, ChannelStamp(v, layer), frame);
      p.copy(asked, waiting, world);
      asked[p.modified] = 1, Mark(asked, p.modifiedBit);
      const uint32_t velocity = rd<uint32_t>(fade, kFadeSpringVel);
      std::memcpy(fade, waitingFade, 0x48);
      if (!top && !(sf(0.0f) >= rd<float>(channel, weightAt))) {  // the layer goes on from where it is
        p.copy(channel + ChannelFrom(v, layer), channel + ChannelNow(v, layer), world);
        wr<uint32_t>(fade, kFadeSpringVel, velocity);
      } else {
        if (result) p.copy(channel + ChannelFrom(v, layer), result, world);
        else wr<float>(fade, kFadeWeight, 1.0f);
        wr<float>(channel, weightAt, 1.0f);
      }
      if (layer == 0 && snap) wr<uint32_t>(fade, kFadeTimer, 0), wr<float>(fade, kFadeWeight, 1.0f);
    } else if (asked[p.modified]) {
      FadeTake(fade, waitingFade);
      if (fade[kFadeSpring]) {
        FadeSpring(fade, rd<float>(fade, kFadeGain));
        wr<float>(fade, kFadeTimer, -1.0f);
      } else {
        const sf out = sf(rd<float>(fade, kFadePeak)) * rd<float>(fade, kFadeOutTime);
        wr<float>(fade, kFadeOut, float(out)), wr<float>(fade, kFadeTimer, float(out));
      }
      wr<uint32_t>(fade, kFadeTarget, 0);
    }
    waiting[p.modified] = 0, Mark(waiting, p.modifiedBit);
    if (!(sf(0.0f) >= rd<float>(channel, weightAt))) top = false;  // vcomiss / cmovb: a NaN weight counts
  }
}
// The same for BoomMod and ZoomToFitEnemiesByName (inline in 0x9c6c40), from layer 0 up: a layer put on is at once the waiting part, a layer taken
// off is free at once.
void PickStart(uint8_t* channel, const ContextPart& p, bool active, uint32_t frame, BlenderWorld& world) {
  const size_t v = p.size;
  if (!channel[ChannelWaiting(v)]) return;
  channel[ChannelWaiting(v)] = 0;
  for (int layer = 0; layer < 5; layer++) {
    uint8_t* const waiting = channel + v * size_t(layer);
    if (!waiting[p.modified]) continue;
    if (layer == 4 && !active) {
      waiting[p.modified] = 0, Mark(waiting, p.modifiedBit);
      break;
    }
    uint8_t* const asked = channel + ChannelAsked(v, layer);
    uint8_t* const fade = channel + ChannelFade(v, layer);
    const uint8_t* const waitingFade = channel + ChannelWaitingFade(v, layer);
    if (rd<uint32_t>(waitingFade, kFadeKind) <= 1) {
      wr<uint32_t>(channel, ChannelStamp(v, layer), frame);
      asked[p.modified] = 1, Mark(asked, p.modifiedBit);
      std::memcpy(fade, waitingFade, 0x48);
      p.copy(channel + ChannelFrom(v, layer), waiting, world), p.copy(asked, waiting, world);
      wr<float>(fade, kFadeWeight, 1.0f), wr<float>(fade, kFadePeak, 1.0f);
    } else if (asked[p.modified]) {
      FadeTake(fade, waitingFade);
      if (fade[kFadeSpring]) {
        FadeSpring(fade, rd<float>(fade, kFadeGain));
        wr<float>(fade, kFadeTimer, -1.0f);
      } else {
        const uint32_t out = rd<uint32_t>(fade, kFadeOutTime);
        wr<uint32_t>(fade, kFadeOut, out), wr<uint32_t>(fade, kFadeTimer, out);
      }
      wr<uint32_t>(fade, kFadeTarget, 0);
      asked[p.modified] = 0, Mark(asked, p.modifiedBit);
      wr<uint32_t>(fade, kFadeWeight, 0);
    }
    waiting[p.modified] = 0, Mark(waiting, p.modifiedBit);
  }
}
}  // namespace

const uint8_t* FindContext(const uint8_t* blender, const uint8_t* config, uint32_t name, bool custom, BlenderWorld& world) {
  if (name == 0) return nullptr;
  if (custom)
    for (uint64_t mask = rd<uint64_t>(blender, kBlenderCustomMask); mask; mask &= mask - 1) {
      const size_t entry = kBlenderCustom + 0x328 * size_t(__builtin_ctzll(mask));
      if (rd<uint32_t>(blender, entry) == name) return blender + entry + 8;
    }
  const uint32_t base[] = {kBaseGround, kBaseAirWithGroundBias, kBaseGroundWithAirBias, kBaseAir, kBasePerch, kBaseBeam};
  for (size_t q = 0; q < std::size(base); q++)
    if (name == base[q]) return config + 0x30 + kContextSize * q;
  return world.NamedContext(name);
}

void ContextPut(uint8_t* blender, const ContextRequest& r, uint32_t hero, BlenderWorld& world) {
  const uint8_t* const ctx = r.context;
  if (r.layer >= 5 || r.layer < 0) return;  // the exe tests -1 alone: no caller passes another negative layer
  const uint32_t modify = rd<uint32_t>(ctx, kCtxModifyType);
  if (modify == 4) return;
  int priority = r.priority > 0 ? r.priority : rd<int32_t>(ctx, kCtxPriority);
  if (!(priority < 6)) priority = 0;
  if (priority == 0) priority = hero == r.requestor ? 4 : 2;
  const uint32_t kind = r.takeOff ? 2 : modify;
  const bool add = !r.takeOff && modify <= 1;
  const bool every = r.every || kind == 3;
  uint8_t fade[0x48];
  FadeOf(fade, ctx, kind);
  // The fade of a part the context does not modify, taken off because `every` says so: the layer keeps its own (kFadeKeep).
  uint8_t keep[0x48];
  std::memset(keep, 0, sizeof keep);
  wr<uint32_t>(keep, kFadeKind, 3);
  wr<uint32_t>(keep, kFadeClock, rd<uint32_t>(ctx, kCtxDurationType)), wr<uint32_t>(keep, kFadeDuration, rd<uint32_t>(ctx, kCtxDuration));
  wr<uint32_t>(keep, kFadeIn, rd<uint32_t>(ctx, kCtxTimeIn)), wr<uint32_t>(keep, kFadeOut, rd<uint32_t>(ctx, kCtxTimeOut)), wr<uint32_t>(keep, kFadeOutTime, rd<uint32_t>(ctx, kCtxTimeOut));
  wr<uint32_t>(keep, kFadeGainIn, rd<uint32_t>(ctx, kCtxGainIn)), wr<uint32_t>(keep, kFadeGain, rd<uint32_t>(ctx, kCtxGainOut));
  keep[kFadeSpring] = rd<uint32_t>(ctx, kCtxBlendType) == 0, keep[kFadeKeep] = 1;
  if (keep[kFadeSpring]) {
    FadeSpring(keep, rd<float>(ctx, kCtxGainOut));
    wr<float>(keep, kFadeTimer, -1.0f);
  } else {
    wr<uint32_t>(keep, kFadeTimer, rd<uint32_t>(ctx, kCtxTimeOut));
  }
  if (kind == 0) {  // a put on for no time
    const float hold = rd<float>(fade, kFadeHold);
    if (!(hold < 0.0f || hold > 0.0f)) return;
  }
  bool put = false;
  for (const PutPart& q : kPutParts) {
    const bool zoom = q.layout == &kZoomPart;  // the two bytes change places in the last call
    const bool byName = zoom ? r.byRequestor : r.byName, byRequestor = zoom ? r.byName : r.byRequestor;
    if (ctx[q.modify]) {
      if (PartPut(blender + q.channel, *q.layout, r.name, r.layer, priority, r.requestor, ctx + q.part, fade, add, byName, byRequestor, world)) put = put || add;
    } else if (every) {
      PartPut(blender + q.channel, *q.layout, r.name, r.layer, priority, r.requestor, ctx + q.part, keep, false, byName, byRequestor, world);
    }
  }
  wr<uint32_t>(blender, kBlenderPutLayers, rd<uint32_t>(blender, kBlenderPutLayers) | uint32_t(put) << r.layer);
}

void PutsStart(uint8_t* blender, uint32_t frame, BlenderWorld& world) {
  const bool active = blender[kBlenderActive] != 0, snap = blender[kBlenderSnap] != 0;
  const uint8_t* const result = blender + kBlenderResult;
  // The first three start from the blended part only when the blended context modifies it (its Modify byte).
  PartStart(blender + kChPivot, kPivotPart, result[kCtxPivot - 4] ? result + kCtxPivot : nullptr, active, snap, frame, world);
  PartStart(blender + kChCollisionSource, kCollisionSourcePart, result[kCtxCollisionSource - 8] ? result + kCtxCollisionSource : nullptr, active, snap, frame, world);
  PartStart(blender + kChFov, kNumberPart, result[kCtxFov - 8] ? result + kCtxFov : nullptr, active, snap, frame, world);
  PartStart(blender + kChDistance, kNumberPart, result + kCtxDistance, active, snap, frame, world);
  PartStart(blender + kChPitchLimits, kPitchLimitsPart, result + kCtxPitchLimits, active, snap, frame, world);
  PartStart(blender + kChDynamicPitch, kNumberPart, result + kCtxDynamicPitch, active, snap, frame, world);
  PickStart(blender + kChBoomWhole, kBoomPart, active, frame, world);
  PickStart(blender + kChZoomWhole, kZoomPart, active, frame, world);
  wr<uint32_t>(blender, kBlenderPutLayers, 0);
}

void BaseContextStep(uint8_t* blender, const uint8_t* config, const UpdateInput& in, BlenderWorld& world) {
  const uint32_t before = rd<uint32_t>(blender, kBlenderBase);
  const uint32_t airborne = rd<uint32_t>(in.mover, 0xcc0), count = rd<uint32_t>(in.mover, 0xcb8);
  uint32_t flagged = 0;
  for (uint32_t q = 0; q < count; q++) flagged += (rd<uint32_t>(in.mover, 0x580 + 0x24 * size_t(q) + 0x1c) & 0x800) != 0;
  uint32_t base = before;
  if (in.flag400) {
    base = kBasePerch;
  } else if (in.flag200) {
    base = kBaseBeam;
  } else if (in.flag2 || (in.flag8 && !(in.stateY >= 0.0f))) {
    if (in.clock - rd<double>(blender, kBlenderBaseClock) > 0.5) base = airborne > 0 ? kBaseGroundWithAirBias : kBaseGround;  // .rdata 0x5326520
  } else if (!(in.clock - rd<double>(in.mover, 0xcb0) > double(0.2f))) {  // .rdata 0x5367220
    base = airborne > 0 || flagged == count ? kBaseAir : kBaseAirWithGroundBias;
  }
  if (before == base && !blender[kBlenderBaseAgain]) return;
  for (uint32_t name : {before, base})
    if (const uint8_t* ctx = FindContext(blender, config, name, true, world)) ContextPut(blender, {ctx, name, 0, 2, in.requestor, false, false, false, false}, in.hero, world);
  wr<uint32_t>(blender, kBlenderBase, base);
  wr<double>(blender, kBlenderBaseClock, in.clock);
  blender[kBlenderBaseAgain] = 0;
}

void ExternalStateStep(uint8_t* blender, const uint8_t* config, const UpdateInput& in, BlenderWorld& world) {
  if (rd<uint32_t>(blender, kBlenderExternal) == kExternalLastStand && in.clock - rd<double>(blender, kBlenderExternalClock) > 0.5 && !(in.externalScale < 1.0f || in.externalScale > 1.0f))
    wr<uint32_t>(blender, kBlenderExternalAsked, 0);
  const uint32_t on = rd<uint32_t>(blender, kBlenderExternal);
  if (rd<uint32_t>(blender, kBlenderExternalAsked) == on && !blender[kBlenderExternalAgain]) return;
  if (on != 0)
    if (const uint8_t* ctx = FindContext(blender, config, on, true, world)) ContextPut(blender, {ctx, on, 2, 1, in.requestor, true, false, true, true}, in.hero, world);
  const uint32_t asked = rd<uint32_t>(blender, kBlenderExternalAsked);
  wr<uint32_t>(blender, kBlenderExternal, asked);
  if (asked != 0)
    if (const uint8_t* ctx = FindContext(blender, config, asked, true, world)) ContextPut(blender, {ctx, asked, 2, 0, in.requestor, false, false, false, false}, in.hero, world);
  wr<double>(blender, kBlenderExternalClock, in.clock);
  blender[kBlenderExternalAgain] = 0;
}

void BlenderUpdate(uint8_t* blender, const uint8_t* config, const UpdateInput& in, BlenderWorld& world) {
  blender[kBlenderActive] = in.active;
  const float scale = float(in.timeScale);
  const float unscaled = scale > 0.0f ? float(sf(float(in.frameTime)) / scale) : 0.0f;
  if (in.active) {
    BaseContextStep(blender, config, in, world);
    ExternalStateStep(blender, config, in, world);
  }
  PutsStart(blender, in.frame, world);
  ContextsBlend(blender, rd<float>(in.mover, 0x55c), unscaled, in.dt, in.frame, world);
  if (blender[kBlenderActive]) CeilingMix(blender, config, in.ceiling, in.ceilingDistance, unscaled, world);
}

}  // namespace msm2::combatcam
