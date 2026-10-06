// HeroButtonCache (docs/re/abilities/buttons.md).
#include <cmath>

#include "msm2/buttons.h"

namespace msm2::input {
namespace {

constexpr uint32_t kSlots = 0x9d8, kStride = 0x78;
constexpr uint32_t kMask = 0x08, kHash = 0x20, kCtx = 0x28, kBound = 0x3c, kSupp = 0x40, kDown = 0x48, kPress = 0x50,
                   kRel = 0x58, kHold = 0x60, kDelay = 0x64, kFlags = 0x68, kOverlap = 0x70;
constexpr uint64_t kHeld = 0x46293e5940000000ull;  // 1e30
constexpr uint64_t kMsb = 0x8000000000000000ull;

uint32_t slot(uint32_t i) { return kSlots + i * kStride; }
uint32_t count(const ButtonCache& c) { return c.get<uint32_t>(0x27e8); }

bool blocked(const ButtonCache& c, uint32_t hash) {
  const uint32_t n = c.get<uint32_t>(0x27fc);
  for (uint32_t i = 0; i < n; i++)
    if (c.get<uint32_t>(0x27ec + i * 4) == hash) return true;
  return false;
}

// The hash -> slot map (+0x48) holds every registered slot.
int lookup(const ButtonCache& c, uint32_t hash) {
  if (hash == 0 || blocked(c, hash) || c.get<uint32_t>(0x58) == 0) return -1;
  const uint32_t n = count(c);
  for (uint32_t i = 0; i < n; i++)
    if (c.get<uint32_t>(slot(i) + kHash) == hash) return c.get<uint32_t>(slot(i)) < 0x40 ? int(i) : -1;
  return -1;
}

bool sameMasks(const ButtonCache& c, uint32_t a, uint32_t b) {
  for (uint32_t k = 0; k < 3; k++)
    if (c.get<uint64_t>(slot(a) + kMask + k * 8) != c.get<uint64_t>(slot(b) + kMask + k * 8)) return false;
  return true;
}

bool allZero(const uint64_t m[3]) { return m[0] == 0 && m[1] == 0 && m[2] == 0; }

// 0x1056c30's bit walk: a button of slot j's binding shares a physical input with one of slot i's.
bool shareAny(const ButtonCache& c, uint32_t j, uint32_t i, ButtonCacheEnv& env) {
  uint64_t jm[3];
  for (uint32_t k = 0; k < 3; k++) jm[k] = c.get<uint64_t>(slot(j) + kMask + k * 8);
  for (uint32_t a = 0; a < 0x8f; a++) {
    const uint64_t abit = kMsb >> (a & 63);
    if (!(jm[a >> 6] & abit)) continue;
    uint64_t im[3];
    for (uint32_t k = 0; k < 3; k++) im[k] = c.get<uint64_t>(slot(i) + kMask + k * 8);
    for (uint32_t b = 0; b < 0x8f; b++) {
      const uint64_t bbit = kMsb >> (b & 63);
      if (!(im[b >> 6] & bbit)) continue;
      if (env.ShareInput(a, b)) return true;
      im[b >> 6] &= ~bbit;
      if (allZero(im)) break;
    }
    jm[a >> 6] &= ~abit;
    if (allZero(jm)) return false;
  }
  return false;
}

}  // namespace

void ButtonCacheUpdate(ButtonCache& c, double now, double inputDt, ButtonCacheEnv& env) {
  if (c.b[0x2800]) return;
  const float dt = static_cast<float>(inputDt);
  const uint32_t n = count(c);
  uint64_t down = 0;
  for (uint32_t i = 0; i < n; i++) {
    const uint32_t s = slot(i);
    const uint32_t hash = c.get<uint32_t>(s + kHash);
    if (c.get<uint32_t>(s + kBound) != hash) __builtin_trap();  // rebinding: engine input context
    if (hash == 0) continue;
    const uint16_t w = c.get<uint64_t>(s + kCtx) ? env.State(i).value_or(0) : 0;
    const bool edge = (w & 0xff) != 0, held = (w >> 8) != 0;
    uint32_t f = c.get<uint32_t>(s + kFlags);
    f = held ? (f | 4) : (f & ~4u);
    c.set(s + kFlags, f);
    if (!(f & 2)) {
      if (edge && now > c.get<double>(s + kSupp)) {
        c.set<uint32_t>(s + kHold, 0);
        c.set(s + kPress, -1.0);
        f |= 2;
        c.set(s + kFlags, f);
        c.set(s + kDown, now);
        c.set(s + kRel, kHeld);
        c.set(0x27e0, now);
        c.set(0x27dc, i);
      }
    } else {
      c.set(s + kHold, dt + c.get<float>(s + kHold));
      if (!held) {
        f &= ~2u;
        c.set(s + kFlags, f);
        c.set(s + kRel, now);
      }
    }
    const double p = c.get<double>(s + kPress);
    if ((p == -1.0 || std::isnan(p)) &&
        now - c.get<double>(s + kDown) >= static_cast<double>(c.get<float>(s + kDelay))) {
      const double r = c.get<double>(s + kRel);
      c.set(s + kRel, r > now ? r : now);
      c.set(s + kPress, now);
    }
    if (f & 2) down |= 1ull << i;
  }
  if (!down) return;
  for (uint32_t j = 0; j < n; j++) {
    if (!(c.get<uint64_t>(slot(j) + kOverlap) & down)) continue;
    if (j < 0x40)
      for (uint32_t k = 0; k < n; k++)
        if (sameMasks(c, j, k)) {
          const double sp = c.get<double>(slot(k) + kSupp);
          c.set(slot(k) + kSupp, now > sp ? now : sp);
        }
    c.set(slot(j) + kPress, -2.0);
  }
}

bool ButtonPressed(const ButtonCache& c, uint32_t hash, float window, bool evenConsumed, bool sinceDown,
                   double now) {
  const int i = lookup(c, hash);
  if (i < 0) return false;
  const uint32_t s = slot(uint32_t(i));
  const double supp = c.get<double>(s + kSupp), dn = c.get<double>(s + kDown);
  if (!evenConsumed && supp >= dn) return false;
  if (sinceDown) {
    float t = evenConsumed ? window : static_cast<float>(now - supp) - 1e-4f;
    t = t < window ? t : window;
    return !(now - static_cast<double>(t) > dn);
  }
  const double p = c.get<double>(s + kPress);
  if (!(p >= 0.0)) return false;
  return p >= now - static_cast<double>(window);
}

bool ButtonHeld(const ButtonCache& c, uint32_t hash, float minHold, float maxAge, bool evenConsumed, bool inputHeld,
                double now) {
  const int i = lookup(c, hash);
  if (i < 0) return false;
  const uint32_t s = slot(uint32_t(i));
  if (!evenConsumed && c.get<double>(s + kSupp) >= c.get<double>(s + kDown)) return false;
  const double p = c.get<double>(s + kPress);
  if (!inputHeld && 0.0 > p) return false;
  const uint32_t f = c.get<uint32_t>(s + kFlags);
  const bool down = f >> 1 & 1, held = inputHeld && (f & 4);
  const bool recent = static_cast<double>(maxAge) >= now - c.get<double>(s + kRel);
  const bool pressedNow = !(now < p || now > p);
  if (!(down || held || recent || pressedNow)) return false;
  return !(minHold > c.get<float>(s + kHold));
}

bool ButtonTapped(const ButtonCache& c, uint32_t hash, float window, float maxHold, bool evenConsumed, bool anyPress,
                  double now) {
  const int i = lookup(c, hash);
  if (i < 0) return false;
  const uint32_t s = slot(uint32_t(i));
  if (!evenConsumed && c.get<double>(s + kSupp) >= c.get<double>(s + kDown)) return false;
  if (!anyPress && 0.0 > c.get<double>(s + kPress)) return false;
  if (c.get<uint32_t>(s + kFlags) & 2) return false;
  if (!(maxHold >= c.get<float>(s + kHold))) return false;
  return !(now - static_cast<double>(window) > c.get<double>(s + kRel));
}

float ButtonHoldTime(const ButtonCache& c, uint32_t hash, double now) {
  const int i = lookup(c, hash);
  if (i < 0) return 0.0f;
  return static_cast<float>(now - c.get<double>(slot(uint32_t(i)) + kSupp));
}

double ButtonDownTime(const ButtonCache& c, uint32_t hash) {
  const int i = lookup(c, hash);
  return i < 0 ? 0.0 : c.get<double>(slot(uint32_t(i)) + kDown);
}

float ButtonHoldFor(const ButtonCache& c, uint32_t hash, float window, bool anyPress, double now) {
  const int i = lookup(c, hash);
  if (i < 0) return 0.0f;
  const uint32_t s = slot(uint32_t(i));
  if (!anyPress && c.get<double>(s + kSupp) >= c.get<double>(s + kDown)) return 0.0f;
  if (!(c.get<uint32_t>(s + kFlags) & 2) && now - c.get<double>(s + kRel) > static_cast<double>(window)) return 0.0f;
  return c.get<float>(s + kHold);
}

bool ButtonPendingHeld(const ButtonCache& c, uint32_t hash) {
  const int i = lookup(c, hash);
  if (i < 0) return false;
  const uint32_t s = slot(uint32_t(i));
  const double p = c.get<double>(s + kPress);
  return (c.get<uint32_t>(s + kFlags) >> 2 & 1) && !(p < -1.0 || p > -1.0);
}

bool ButtonDown(const ButtonCache& c, uint32_t hash, bool downOnly) {
  const int i = lookup(c, hash);
  if (i < 0) return false;
  return (c.get<uint32_t>(slot(uint32_t(i)) + kFlags) & (downOnly ? 2u : 6u)) != 0;
}

void ButtonConsume(ButtonCache& c, uint32_t hash, float window, uint32_t skipHash, bool shared, bool g50cf8,
                   double now, ButtonCacheEnv& env) {
  const int ii = lookup(c, hash);
  if (ii < 0) return;
  const uint32_t i = uint32_t(ii), n = count(c);
  const double until = static_cast<double>(window) + now;
  for (uint32_t j = 0; j < n; j++) {
    if (skipHash != 0 && c.get<uint32_t>(slot(j) + kHash) == skipHash) continue;
    const bool same = sameMasks(c, i, j);
    const bool hit = g50cf8 && shared ? same || shareAny(c, j, i, env) : same;
    if (!hit) continue;
    const double sp = c.get<double>(slot(j) + kSupp);
    c.set(slot(j) + kSupp, until > sp ? until : sp);
  }
}

void ButtonBlock(ButtonCache& c, uint32_t hash, bool on) {
  if (on) {
    const uint32_t n = c.get<uint32_t>(0x27fc);
    if (n >= 4) return;
    c.set(0x27ec + n * 4, hash);
    c.set(0x27fc, n + 1);
    return;
  }
  for (int32_t k = 0; k < c.get<int32_t>(0x27fc); k++) {
    if (c.get<uint32_t>(0x27ec + k * 4) != hash) continue;
    const int32_t n = c.get<int32_t>(0x27fc) - 1;
    c.set(0x27fc, n);
    c.set(0x27ec + k * 4, c.get<uint32_t>(0x27ec + n * 4));
    k--;
  }
}

void ButtonForce(ButtonCache& c, uint32_t hash, float t, double now) {
  const int i = lookup(c, hash);
  if (i < 0) return;
  const uint32_t s = slot(uint32_t(i));
  const double v = now - static_cast<double>(t);
  c.set(s + kFlags, c.get<uint32_t>(s + kFlags) | 2);
  c.set(s + kHold, t);
  c.set(s + kDown, v);
  c.set(s + kPress, v);
  c.set(s + kRel, kHeld);
}

}  // namespace msm2::input
