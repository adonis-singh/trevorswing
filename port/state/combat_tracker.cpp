// CombatTracker's update 0xa596f0 (msm2/combat_tracker.h).
#include "msm2/combat_tracker.h"

#include "msm2/math.h"

namespace msm2::combat {

namespace {

void Refresh(CombatTracker& t, CombatTrackerEnv& e) {
  int32_t n;
  if (!e.Attackers(&n)) return;
  t.f94 = n;
  t.f8c = n ? (t.f8c | 1) : (t.f8c & ~1u);
}

// 0xa59803: the countdown x against dt.
void Count(CombatTracker& t, sf x, sf dt) {
  if (x > dt || dt < sf(0.0f) || !(dt >= sf(0.0f))) {
    t.f84 = float(x - dt);
    return;
  }
  t.f84 = 0.0f;
  if (t.fb0) return;
  t.f80 = 0;
}

}  // namespace

void CombatTrackerUpdate(CombatTracker& t, float dtIn, CombatTrackerEnv& e) {
  const sf dt = dtIn;
  const sf zero = 0.0f;
  const uint32_t bit0 = t.f8c & 1;
  if ((t.f8c & 2) || (e.Mode() == 1 && bit0)) {
    if (!(t.f80 & 8)) e.Enter3();
  } else if (!bit0 && !(t.f90 > 0) && e.Mode() != 3) {
    if (!(t.f80 & 2)) e.Enter1();
  } else {
    if (!(t.f80 & 4)) e.Enter2();
  }
  switch (t.state) {
    case 3: {
      if ((t.f8c & 2) || (e.Mode() == 1 && (t.f8c & 1))) {
        t.f84 = -1.0f;
        Refresh(t, e);
        return;
      }
      Refresh(t, e);
      sf x = t.f84;
      if (!(x >= zero)) x = t.f88;
      Count(t, x, dt);
      return;
    }
    case 2: {
      Refresh(t, e);
      if ((t.f8c & 1) || t.f90 > 0 || e.Mode() == 3) {
        t.f84 = -1.0f;
        return;
      }
      sf x = t.f84;
      if (!(x >= zero)) {
        x = t.f88;
        t.f84 = t.f88;
      }
      Count(t, x, dt);
      return;
    }
    case 1: {
      Refresh(t, e);
      bool r;
      if (!e.Near(t.f98, &r)) return;
      const bool held = (t.fa8 & 2) != 0;
      if (r) {
        if (held) {
          const sf x = t.f9c;
          if (x > dt || dt < zero || !(dt >= zero)) {
            t.f9c = float(x - dt);
            return;
          }
          t.fa8 &= 0xfd;
        }
        t.f9c = t.fa4;
        return;
      }
      if (held) {
        t.f9c = t.fa0;
        return;
      }
      const sf x = t.f9c;
      if (x > dt || dt < zero || !(dt >= zero)) {
        t.f9c = float(x - dt);
        return;
      }
      t.fa8 |= 2;
      t.f9c = t.fa0;
      return;
    }
    default:
      return;
  }
}

}  // namespace msm2::combat
