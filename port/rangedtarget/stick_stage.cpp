// Stage 3 (0x10e3bd0): the move stick (docs/re/ranged-target.md). The stick's magnitude and angle (+0x9ff4 / +0x9ff8) drive the hold timer at +0x9fe0 (state 0 neutral,
// 1 held, 2 turning; the timer helpers 0x3676910 / 0x3676890 below), which latches the held direction (+0xa008) and its recent-press bits (+0xa064); the target's
// direction (+0xa04c), the input object's bits (+0xa068), the turned directions of the stick, the hero's forward and the velocity (+0xa028 / +0xa034 / +0xa040, through the
// ported stick turn 0x10d9780) and the latched velocity direction (+0xa000 .. +0xa060) follow. Comparisons are the original's vcomiss branches.
#include "msm2/ranged_target.h"
#include "internal.h"

namespace msm2::rt {
namespace detail {
// The timer object (0x3676910 / 0x3676890): byte +0 state, +1 previous state, +2 flags (2: the unscaled clock 0x34588b0, 4: the second game clock, 8: the clock of the
// actor whose handle is at +8), float +4 the clock when the state was set. With no flag it reads the game clock narrowed to float.
sf TimerNow(const uint8_t* t, Engine& e) {
  const uint8_t flags = t[2];
  if (flags & 2) return sf(e.UnscaledClock());
  if (flags & 4) return narrow(sd(e.ClockB()));
  if (flags & 8)
    if (const uint64_t actor = e.ActorFromHandle(rd<uint32_t>(t, 8))) return narrow(sd(e.ActorClock(actor)));
  return narrow(sd(e.GameClock()));
}
void TimerSet(uint8_t* t, uint8_t state, Engine& e) {
  const sf now = TimerNow(t, e);
  if (t[0] != state) t[1] = t[0];
  t[2] |= 1;
  wrf(t, 4, now);
  t[0] = state;
}
}  // namespace detail

namespace {
using detail::Abs;
using detail::C;
using detail::NonZero;
using detail::TimerNow;
using detail::TimerSet;
sf TimerElapsed(const uint8_t* t, Engine& e) { return fmax_sse(TimerNow(t, e) - rdf(t, 4), sf(0.0f)); }
}  // namespace

void StickStage(uint8_t* p, Engine& e) {
  const sf zero(0.0f);
  p[0xa068] = uint8_t((p[0xa068] | 2) & 0xfe);
  const uint8_t macro = p[0x9fd8];
  uint8_t* const timer = p + 0x9fe0;
  const uint8_t* cache = rd<const uint8_t*>(p, 0x48);
  const uint8_t* sel = rd<const uint8_t*>(p, off::kSelection);

  if (macro & 1) {
    wr<uint64_t>(p, 0x9fec, 0), wr<uint64_t>(p, 0xa008, 0), wr<uint32_t>(p, 0xa010, 0);
  } else {
    const Vec3 stick = e.StickWorldDirection(rd<uint64_t>(p, 0x10), reinterpret_cast<float*>(p + 0x9ff4), reinterpret_cast<float*>(p + 0x9ff8), (macro >> 5) & 1);
    const sf mag = rdf(p, 0x9ff4), step = C(0x3dcccccd);
    const auto to = [&](uint8_t state) {
      if (timer[0] != state) TimerSet(timer, state, e);
    };
    if (!(mag < zero || mag > zero)) {
      to(0);
    } else if (mag > C(0x3f666666)) {
      to(1);
    } else {
      const sf prev = rdf(p, 0x9fec);
      if (mag >= prev + step)
        to(1);
      else if (!(mag >= prev - step))
        to(2);
    }
    if (timer[0] == 2) {
      if (TimerElapsed(timer, e) >= C(0x3e4ccccd)) {
        to(1);
      } else if (Abs(sf(WrapPi(float(rdf(p, 0x9ff8) - rdf(p, 0x9ff0))))) > C(0x41c80000)) {
        to(1);
      } else if (C(0x3f000000) > rdf(p, 0x9ff4)) {
        to(0);
      }
    }
    if (timer[0] == 1) {
      wr<uint32_t>(p, 0x9fec, rd<uint32_t>(p, 0x9ff4));
      wr<uint32_t>(p, 0x9ff0, rd<uint32_t>(p, 0x9ff8));
      wr<float>(p, 0xa008, stick.x), wr<float>(p, 0xa00c, stick.y), wr<float>(p, 0xa010, stick.z);
    } else if (timer[0] == 0) {
      const sf elapsed = TimerElapsed(timer, e);
      if (!(elapsed < zero || elapsed > zero)) {  // just entered the neutral state
        wr<uint32_t>(p, 0xa064, 0);
        if (!(zero >= rdf(sel, 0x100))) {
          const sd short_(__builtin_bit_cast(double, uint64_t(0x3fa99999a0000000ull))), long_(__builtin_bit_cast(double, uint64_t(0x3fd6666660000000ull)));
          const uint64_t buttons = rd<uint64_t>(cache, 0x68);
          const sd held1 = sd(e.ButtonHoldTime(buttons, 0x775e96e1));
          const sd held2 = sd(e.ButtonHoldTime(buttons, 0x9d43c80f));
          if (!(held1 > short_) || held1 > long_) wr<uint32_t>(p, 0xa064, rd<uint32_t>(p, 0xa064) | 0x1102);
          if (!(held2 > short_) || held2 > long_) wr<uint32_t>(p, 0xa064, rd<uint32_t>(p, 0xa064) | 8);
        }
      }
      if (TimerElapsed(timer, e) >= rdf(sel, 0x100))
        wr<uint64_t>(p, 0x9fec, 0), wr<uint64_t>(p, 0xa008, 0), wr<uint32_t>(p, 0xa010, 0);
    }

    // the direction to the target the hero has (the handle at +0x9fa0), unit length
    if (const uint64_t target = e.ActorFromHandle(rd<uint32_t>(p, 0x9fa0))) {
      const Vec3 at = e.ActorPosition(target);
      sf x = sf(at.x) - rdf(p, 0x9ef0), z = sf(at.z) - rdf(p, 0x9ef8), y = sf(at.y) - rdf(p, 0x9ef4);
      const sf m = fmax_sse(fmax_sse(Abs(z), Abs(y)), Abs(x));
      if (m > zero) {
        const sf inv = C(0x3f800000) / m;
        y = inv * y, z = inv * z, x = inv * x;
        const sf len = sqrt_ss((y * y + x * x) + z * z);
        const sf k = C(0x3f800000) / len;
        x = k * x, y = k * y, z = k * z;
      }
      wrf(p, 0xa04c, x), wrf(p, 0xa050, y), wrf(p, 0xa054, z);
      const uint8_t bits = uint8_t(e.ComponentWord(rd<uint64_t>(cache, 0x1a8), 0x9b));
      if (bits & 1)
        p[0xa068] = uint8_t((p[0xa068] & 0xfd) | 1);
      else if (bits & 2)
        p[0xa068] |= 3;
    }
  }

  const bool turn = e.Globals().stickTurnEnabled;
  wr<Vec3>(p, 0xa028, StickTurn(p, rd<Vec3>(p, 0xa008), turn));
  wr<Vec3>(p, 0xa034, StickTurn(p, rd<Vec3>(p, 0x9ee0), turn));

  // remember the held direction with the hero's facing and the clock when the stick is held
  const sf held = rdf(p, 0x9fec);
  if (held > zero && NonZero(p + 0xa008)) {
    std::memcpy(p + 0xa014, p + 0xa008, 12);
    wr<uint32_t>(p, 0xa024, rd<uint32_t>(p, 0x9ff0));
    wrf(p, 0xa020, held);
    wr<double>(p, 0xa000, e.ClockB());
    wr<uint64_t>(p, 0xa058, rd<uint64_t>(p, 0xa028));
    wr<uint32_t>(p, 0xa060, rd<uint32_t>(p, 0xa030));
  }

  // the velocity direction: the hero's velocity (+0x9f88, +0x9f90) scaled by its speed (+0x9f94), compared with the latched direction
  const sf speed = rdf(p, 0x9f94);
  sf x4 = speed * rdf(p, 0x9f88), z5 = speed * rdf(p, 0x9f90);
  const sd clock(e.ClockB());
  const sf m = fmax_sse(Abs(x4), fmax_sse(Abs(z5), zero));
  const sf x11 = x4 / m, z12 = z5 / m;
  const sf len13 = sqrt_ss(x11 * x11 + z12 * z12);
  const sf length = zero < m ? len13 * m : zero;
  const sf dot = (z5 * rdf(p, 0xa01c)) + (x4 * rdf(p, 0xa014));
  Vec3 dir = rd<Vec3>(p, 0x9ee0);
  const Vec3 latched = rd<Vec3>(p, 0xa014);
  const sd age = clock - sd(rd<double>(p, 0xa000));
  if (macro & 0xc) {
    dir = rd<Vec3>(p, 0x9f20);
  } else if (!(age >= sd(0.5))) {
    dir = latched;
  }  // else the hero's own forward: the original also tests two dot products against 0.707 and ends on that same vector every way
  if (length > C(0x40a00000)) {
    if (dot > C(0x3f34fdf4) && !(age >= sd(1.0))) {
      dir = latched;
    } else if (p[0x1000c] & 1) {
      if (m > zero) {
        const sf k = C(0x3f800000) / len13;
        x4 = k * x11, z5 = k * z12;
      }
      dir = {float(x4), float(zero), float(z5)};
    }
  }
  wr<Vec3>(p, 0xa040, StickTurn(p, dir, turn));
}
}  // namespace msm2::rt
