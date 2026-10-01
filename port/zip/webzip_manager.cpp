#include "msm2/math.h"
#include "msm2/zip_manager.h"

namespace msm2::zip {

namespace {

// One timer of 0x1161e50: counts down by x while positive (and below zero when x is negative or NaN); true when
// it reached 0 this update.
bool Countdown(float& t, sf x, sf& out) {
  const sf v = t;
  if (!(v > sf(0.0f))) {
    out = v;
    return false;
  }
  if (v > x || !(x >= sf(0.0f))) {
    out = v - x;
    t = out.v;
    return false;
  }
  t = 0.0f;
  out = 0.0f;
  return true;
}

}  // namespace

void ManagerUpdate(WebZipManager& m, uint8_t flags25, float scale, float dt) {
  if ((flags25 & 2) || !(flags25 & 1)) return;
  const sf x = sf(dt) * sf(scale);
  const sf l = m.lockout;
  m.lockout = (l > x || !(x >= sf(0.0f))) ? (l - x).v : 0.0f;
  sf a, b;
  const bool ra = Countdown(m.reset, x, a);
  const bool rb = Countdown(m.reset_b, x, b);
  if (fmax_sse(a, b) >= sf(FloatFromBits(0x38d1b717u))) return;
  if (!ra && !rb) return;
  m.c48 = m.c4c = m.c50 = 0;
  m.lockout = 0.0f;
  m.reset = m.reset_b = -1.0f;
}

void ManagerStateChange(WebZipManager& m, StateClass& cls) {
  uint32_t r9 = m.c48 > m.c50 ? m.c48 : m.c50;
  uint32_t r8 = m.c4c;
  if ((int64_t)(int32_t)r9 > (int64_t)r8) r8 = r9;
  if (r8 == 0) return;
  if (cls.rva == kCiHeroStateSwing) {
    m.reset = FloatFromBits(0x3ea8f5c3u);
    m.reset_b = -1.0f;
    return;
  }
  if (cls.IsA(kCiHeroStateJump) || cls.IsA(kCiHeroStateWebZip) || cls.rva == 0xb23c3e0 || cls.rva == 0xb23f190 ||
      cls.rva == 0xb244c70 || cls.rva == 0xb2472b0) {
    m.reset = -1.0f;
    return;
  }
  m.reset = FloatFromBits(0x38d1b717u);
}

float ManagerSetLockout(WebZipManager& m, float lockout, bool inc) {
  if (inc) m.c48++;
  m.lockout = lockout;
  return m.c48 > 4 ? fmax_sse(lockout, 1.0f) : 0.0f;
}

void ManagerReZip4(WebZipManager& m) { m.reset_b = (int64_t)m.c48 < 3 ? 3.0f : 4.0f; }

void ManagerDodge(WebZipManager& m) {
  m.c4c++;
  if (m.c50 + m.c48 + m.c4c >= 2) m.lockout = fmax_sse(m.lockout, FloatFromBits(0x3f19999au));
}

}  // namespace msm2::zip
