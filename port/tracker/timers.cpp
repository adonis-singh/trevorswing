// HeroTraversalTracker timers 0xf35280.
#include <cstring>

#include "msm2/math.h"
#include "msm2/tracker_timers.h"

namespace msm2::tracker {

namespace {

float G(const uint8_t* p, uint32_t off) {
  float v;
  std::memcpy(&v, p + off, 4);
  return v;
}
void S(uint8_t* p, uint32_t off, float v) { std::memcpy(p + off, &v, 4); }

bool Expires(float t, float dt) { return !(t > dt) && dt >= 0.0f; }

// A lock timer: when it expires it becomes -1 and releases its lock if the flag is set.
void LockTimer(uint8_t* trk, TimersHost& h, uint32_t off, uint32_t flagOff, uint8_t bit, uint32_t index, float dt) {
  const float t = G(trk, off);
  if (!(t > 0.0f)) return;
  if (!Expires(t, dt)) return S(trk, off, t - dt);
  if (trk[flagOff] & bit) {
    h.LockRelease(index);
    trk[flagOff] &= uint8_t(~bit);
  }
  S(trk, off, -1.0f);
}

}  // namespace

void Timers(uint8_t* trk, TimersHost& h, bool cacheA0, float dt) {
  if (!cacheA0) return;
  for (uint32_t off = 0x340; off < 0x370; off += 4) S(trk, off, fmax_sse(G(trk, off) - dt, 0.0f));
  if (!h.Bit802_5() && G(trk, 0x3cc) > 0.0f) trk[0x770] |= 1;
  const uint8_t f = trk[0x770];
  const float end = (f & 1) ? G(trk, 0x3c8) : G(trk, 0x3cc);
  const float blend = dt + G(trk, 0x3bc);
  S(trk, 0x3bc, blend);
  S(trk, 0x3cc, end);
  S(trk, 0x3c0, (f & 8) ? 0.0f : dt + G(trk, 0x3c0));
  if (end > 0.0f && blend >= end) {
    if (trk[0x76e] & 0x40) {
      h.LockRelease(0x1f);
      trk[0x76e] &= 0xbf;
    }
    S(trk, 0x3cc, -1.0f);
  }
  LockTimer(trk, h, 0x3d0, 0x76e, 0x80, 0x1c, dt);
  LockTimer(trk, h, 0x3d4, 0x76f, 4, 0xe, dt);
  LockTimer(trk, h, 0x3d8, 0x76f, 8, 0x2b, dt);
  LockTimer(trk, h, 0x3dc, 0x76f, 2, 0x3e, dt);
  const float e4 = G(trk, 0x3e4);
  if (e4 > 0.0f) S(trk, 0x3e4, Expires(e4, dt) ? -1.0f : e4 - dt);
  const float e0 = G(trk, 0x3e0);
  if (e0 > 0.0f) {
    if (Expires(e0, dt)) {
      if (trk[0x76f] & 1) {
        h.LockRelease(0x16);
        trk[0x76f] &= 0xfe;
      }
      S(trk, 0x3e0, -1.0f);
      S(trk, 0x3e4, -1.0f);
    } else {
      S(trk, 0x3e0, e0 - dt);
    }
  }
}

void SetF3d0(uint8_t* trk, TimersHost& h, float x) {
  S(trk, 0x3d0, fmax_sse(x, 0.0f));
  if (int8_t(trk[0x76e]) < 0) return;
  h.LockAdd(0x1c);
  trk[0x76e] |= 0x80;
}

void SetF3d4(uint8_t* trk, TimersHost& h, float x) {
  S(trk, 0x3d4, fmax_sse(x, 0.0f));
  if (trk[0x76f] & 4) return;
  h.LockAdd(0xe);
  trk[0x76f] |= 4;
}

void SetF3d8(uint8_t* trk, TimersHost& h, float x) {
  S(trk, 0x3d8, fmax_sse(x, 0.0f));
  if (trk[0x76f] & 8) return;
  h.LockAdd(0x2b);
  trk[0x76f] |= 8;
}

void SetF3dc(uint8_t* trk, TimersHost& h, float x) {
  const float eps = FloatFromBits(0x38d1b717);
  S(trk, 0x3dc, fmax_sse(x, eps));
  if ((trk[0x76f] & 2) || !(x > eps)) return;
  h.LockAdd(0x3e);
  trk[0x76f] |= 2;
}

void SetJumpBlend(uint8_t* trk, TimersHost& h, float a, float b) {
  S(trk, 0x3e0, a);
  S(trk, 0x3e4, b);
  if (!(a > 0.0f) || (trk[0x76f] & 1)) return;
  h.LockAdd(0x16);
  trk[0x76f] |= 1;
}

void SetF3f0(uint8_t* trk, float x) { S(trk, 0x3f0, x); }

void OnEnableSwingEvent(uint8_t* trk, TimersHost& h, int32_t enableType) {
  if (enableType == int32_t(EnableType::kRePressOnly)) {
    for (uint32_t off : {0x3c8u, 0x3d0u, 0x3d4u, 0x3d8u}) {
      const float t = G(trk, off);
      if (!(t < 0.0f)) S(trk, off, 0.001f);
    }
    return;
  }
  S(trk, 0x3bc, 100.0f);
  for (uint32_t off : {0x3c8u, 0x3ccu, 0x3d0u, 0x3d4u, 0x3d8u, 0x3e0u, 0x3e4u}) S(trk, off, -1.0f);
  if (trk[0x76e] & 0x40) h.LockRelease(0x1f);
  if (trk[0x76e] & 0x80) h.LockRelease(0x1c);
  if (trk[0x76f] & 1) h.LockRelease(0x16);
  if (trk[0x76f] & 4) h.LockRelease(0xe);
  if (trk[0x76f] & 8) h.LockRelease(0x2b);
  trk[0x76e] &= 0x3f;
  trk[0x76f] &= 0xf2;
}

float ZipLockTime(const uint8_t* trk, const abilitylock::Lock& lock) {
  const bool own = int8_t(trk[0x76e]) < 0;
  bool free = true;
  for (int32_t set = 0; set < 4; set++) {
    const uint8_t n = abilitylock::Count(lock, 0x1c, set);
    if (set == 2 && n == 1 && own) continue;
    if (n != 0) free = false;
  }
  if (!free) return FloatFromBits(0x7149f2ca);
  return own ? G(trk, 0x3d0) : -1.0f;
}

}  // namespace msm2::tracker
