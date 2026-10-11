// TimeScaleSystem's request / set / resolve and the TimeScaleRamped component (msm2/timescale.h), from the disassembly.
#include "msm2/timescale.h"

#include <cstring>

namespace msm2::timescale {

namespace {
constexpr float kOne = FloatFromBits(0x3f800000);  // .rdata 0x52f5cb8
constexpr float kNone = FloatFromBits(kNoRequestBits);
constexpr float kDefaultRate = FloatFromBits(0x41f00000);  // 30.0, .rdata 0x530cc60
constexpr float kEps = FloatFromBits(0x38d1b717);           // 0.0001, .rdata 0x52f7dd4
constexpr float kMinActorScale = FloatFromBits(0x3d4ccccd);  // 0.05, .rdata 0x52f9954
constexpr float kSmoothCap = FloatFromBits(0x41200000);     // 10.0, .rdata 0x52f9bec

// vucomiss a, b ; je: taken when equal or unordered.
bool EqOrUnordered(float a, float b) { return a == b || !(a == a) || !(b == b); }

// 0x30822a0(dest, 0x18, src): at most 23 characters and a terminator; a null source gives an empty name.
void CopyName(uint8_t* dest, const char* src) {
  if (!src) {
    dest[0] = 0;
    return;
  }
  size_t n = std::strlen(src);
  if (n > 0x17) n = 0x17;
  std::memmove(dest, src, n);
  dest[n] = 0;
}

// 0x2dafa60: the bitmask of slowing channels and the callbacks when the first channel slows / the last one is released.
void ChannelChange(System& s, uint32_t channel, float delta, SystemEnv& e) {
  if (delta > kEps) {
    const uint32_t bit = 1u << (channel & 31);
    if (s.at<uint32_t>(System::kMask) == bit && s.at<uint64_t>(System::kLastRestore) != 0) e.CallLastRestore(s);
    s.at<uint32_t>(System::kMask) &= ~bit;
    return;
  }
  if (!(delta >= -kEps)) {
    if (s.at<uint32_t>(System::kMask) == 0 && s.at<uint64_t>(System::kFirstSlow) != 0) e.CallFirstSlow(s);
    s.at<uint32_t>(System::kMask) |= 1u << (channel & 31);
  }
}
}  // namespace

void Request(System& s, uint32_t channel, float scale, uint32_t handle, const char* name, int32_t type) {
  if (channel > 0x1b) return;
  uint8_t* r = s.b + System::kRequests + 0x24 * channel;
  if (scale >= *reinterpret_cast<float*>(r + 4)) return;  // vcomiss ; jae: a larger scale or an equal one keeps the slot, a NaN replaces it
  *reinterpret_cast<int32_t*>(r + 8) = type;
  *reinterpret_cast<float*>(r + 4) = scale;
  *reinterpret_cast<uint32_t*>(r + 0) = handle;
  CopyName(r + 0xc, name);
}

void Set(System& s, uint32_t channel, float scale, float rate, const char* name, int32_t type, SystemEnv& e) {
  if (channel > 0x1b) return;
  if (s.at<uint8_t>(System::kEnabled + channel) == 0) return;
  ChannelChange(s, channel, float(sf(scale) - sf(s.at<float>(System::kScale + 4 * channel))), e);
  s.at<int32_t>(System::kType + 4 * channel) = type;
  const float r = rate < 0.0f ? kDefaultRate : rate;  // vcmpltss ; vblendvps: a NaN rate stays
  s.at<float>(System::kScale + 4 * channel) = scale;
  s.at<float>(System::kRate + 4 * channel) = r;
  CopyName(s.b + System::kName + 0x18 * channel, name);
}

void Resolve(System& s, SystemEnv& e) {
  // The requests of the frame become channel scales (rate -1: the default).
  for (uint32_t c = 0; c < uint32_t(kChannels); c++) {
    const uint8_t* r = s.b + System::kRequests + 0x24 * c;
    const float scale = *reinterpret_cast<const float*>(r + 4);
    if (EqOrUnordered(scale, kNone)) continue;
    Set(s, c, scale, -1.0f, reinterpret_cast<const char*>(r + 0xc), *reinterpret_cast<const int32_t*>(r + 8), e);
  }
  // The strongest channel: the smallest scale, the higher priority (a signed int compare) first.
  const float oldGlobal = s.at<float>(System::kGlobal);
  bool slowing1 = false, slowing3 = false;
  int32_t bestPrio = 0;
  float best = kNone;
  for (int c = 0; c < kChannels; c++) {
    const float cur = s.at<float>(System::kScale + 4 * c);
    if (!EqOrUnordered(cur, kOne)) {
      const int32_t prio = s.at<int32_t>(System::kPriority + 4 * c);
      bool take;
      if (prio != bestPrio) take = prio > bestPrio;
      else take = !(cur >= best);  // vcomiss ; jae: an unordered compare takes it
      if (take) {
        bestPrio = prio;
        s.at<int32_t>(System::kActive) = c;
        best = cur;
      }
    }
    if (!(cur >= kOne)) {
      int32_t type = s.at<int32_t>(System::kType + 4 * c);
      if (type == 0) type = s.at<int32_t>(System::kDefaultType + 4 * c);
      if (type == 1) slowing1 = true;
      else if (type == 3) slowing3 = true;
    }
    const float prev = s.at<float>(System::kPrevScale + 4 * c);
    if (EqOrUnordered(kOne, prev)) {
      if (!EqOrUnordered(cur, kOne) && e.HasOwner()) e.PostEvent(kEventChannelStart, c);
    } else if (EqOrUnordered(cur, kOne) && e.HasOwner()) {
      e.PostEvent(kEventChannelStop, c);
    }
    s.at<float>(System::kPrevScale + 4 * c) = cur;
  }
  // The global scale moves toward the strongest channel's scale at that channel's rate.
  const int active = s.at<int32_t>(System::kActive);
  float target = best;
  if (active == 0x12) target = float(sf(target) * sf(s.at<float>(0x54)));
  const float rate = s.at<float>(System::kRate + 4 * size_t(active));
  const float realDt = float(e.RealDt());
  if (target == kNone) target = kOne;  // vcmpeqss: ordered
  const float newGlobal = MoveTowards(oldGlobal, target, rate, realDt);
  s.at<float>(System::kGlobal) = newGlobal;
  e.SetGlobalDouble(double(newGlobal));
  if (s.at<uint8_t>(System::kFlags) & 1) {
    const float v = MoveTowards(s.at<float>(System::kSmoothed), newGlobal, fmin_sse(rate, kSmoothCap), realDt);
    s.at<float>(System::kSmoothed) = v;
    e.Smoothed(v, s);
  }
  for (int c = 0; c < kChannels; c++) s.at<uint32_t>(System::kRequests + 0x24 * c + 4) = kNoRequestBits;
  if (!EqOrUnordered(s.at<float>(System::kGlobal), oldGlobal)) {
    e.LogChange(s.at<float>(System::kGlobal));
    if (EqOrUnordered(oldGlobal, kOne)) {
      if (e.HasOwner()) e.PostSystemStart(s.at<int32_t>(System::kActive));
    } else if (EqOrUnordered(kOne, s.at<float>(System::kGlobal))) {
      if (e.HasOwner()) e.PostSystemStop();
    }
  }
  if (slowing1 && !slowing3) {
    if (s.at<uint8_t>(System::kSlowed) == 0) {
      if (!(oldGlobal >= kOne)) {  // vcomiss ; jae
        if (e.HasOwner()) e.PostSlowEntered();
        s.at<uint8_t>(System::kSlowed) = 1;
      }
    }
  } else if (s.at<uint8_t>(System::kSlowed) != 0) {
    e.ClearSlowed(s);
    s.at<uint8_t>(System::kSlowed) = 0;
  }
}

float ClockDelta(const Ramped& c, const System& s, float dt, RampedEnv& e) {
  const int32_t units = c.at<int32_t>(Ramped::kUnits);
  if (units == 1) {
    const float g = s.at<float>(System::kGlobal);
    if (g > 0.0f) return float(sf(dt) / sf(g));
    return float(sf(dt) / sf(float(e.RealDt())));
  }
  if (units == 2) {
    float scale;
    if (e.ActorScale(c.at<uint32_t>(Ramped::kActor), &scale)) return float(sf(dt) * sf(fmax_sse(scale, kMinActorScale)));
  }
  return dt;
}

void RampedRelease(const Ramped& c, System& s) { Request(s, c.at<uint32_t>(Ramped::kChannel), kOne, c.at<uint32_t>(Ramped::kHandle), nullptr, 0); }

void RampedUpdate(Ramped& c, System& s, float dt, RampedEnv& e) {
  const sf zero = 0.0f, one = kOne;
  sf step = ClockDelta(c, s, dt, e);  // xmm6
  sf scale = one;                     // xmm8
  auto clamp01 = [&](sf w) { return fmin_sse(fmax_sse(w, zero), one); };
  auto request = [&] {
    Request(s, c.at<uint32_t>(Ramped::kChannel), float(scale), c.at<uint32_t>(Ramped::kHandle), reinterpret_cast<const char*>(c.b + Ramped::kName), 0);
  };
  int32_t& state = c.at<int32_t>(Ramped::kState);
  float& clock = c.at<float>(Ramped::kClock);
  bool hold = false;  // reaches the state-1 code (0x2dadedf)
  if (state == 0) {
    const float blendIn = c.at<float>(Ramped::kBlendIn);
    scale = c.at<float>(Ramped::kTimeScale);
    if (EqOrUnordered(blendIn, 0.0f)) {
      state = 1;
      hold = true;
    } else {
      const sf t = sf(step) + sf(clock);
      clock = float(t);
      const sf w = clamp01(t / sf(blendIn));
      const sf p = crt_powf(float(w), c.at<float>(Ramped::kExpIn));
      scale = float((sf(scale) - one) * p + one);
      if (!(t >= sf(blendIn))) {  // vcomiss ; jb: an unordered compare takes it
        request();
        return;
      }
      step = t - sf(blendIn);
      c.at<uint64_t>(Ramped::kState) = 1;  // the qword store clears the clock too
      hold = true;
    }
  } else if (state == 1) {
    hold = true;
  }
  if (hold) {
    const sf t = step + sf(clock);
    clock = float(t);
    scale = c.at<float>(Ramped::kTimeScale);
    const float dur = c.at<float>(Ramped::kDuration);
    if (t >= sf(dur)) {  // vcomiss ; jb skips it (and a NaN)
      step = t - sf(dur);
      c.at<uint64_t>(Ramped::kState) = 2;
      e.PostBlendOut(e.ChannelTable(c.at<int32_t>(Ramped::kChannel)), c.at<float>(Ramped::kBlendOut));
    }
    // falls into the state-2 test below
  }
  if (state == 2) {
    const float blendOut = c.at<float>(Ramped::kBlendOut);
    if (!EqOrUnordered(blendOut, 0.0f)) {
      const sf t = step + sf(clock);
      clock = float(t);
      const sf w = clamp01(t / sf(blendOut));
      const sf p = crt_powf(float(w), c.at<float>(Ramped::kExpOut));
      const sf ts = c.at<float>(Ramped::kTimeScale);
      scale = p * (one - ts) + ts;
      if (!(t >= sf(blendOut))) {
        request();
        return;
      }
    }
    state = 3;
    e.Disable();
    return;
  }
  if (state == 3) {
    e.Disable();
    return;
  }
  request();
}

}  // namespace msm2::timescale
