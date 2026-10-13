// WeaponWebShooter vf92 0x1886a60 (msm2/weapon_web_shooter.h), from the disassembly.
#include "msm2/weapon_web_shooter.h"

namespace msm2::weapon {

void WebShooterReadInputs(WebShooterTap& w, uint32_t input8, uint32_t* out, WebShooterInputEnv& env) {
  if (w.tapHold != 0) {
    if (const uint64_t user = env.User()) {
      if (const uint64_t comp = env.ManagerComponent(user))
        if (!env.ComponentVf108(comp)) w.tapHold = 0;
    }
    // vcomisd (now - tapTime), 0.25; jbe: an unordered difference keeps the hold
    if (env.Now() - w.tapTime > 0.25) w.tapHold = 0;
  }
  if (w.tapHold != 0) {
    *out = ((input8 & 0xfffffff6u) == 0 && input8 != 8) ? 0x1000001u : 0u;
    return;
  }
  env.BaseReadInputs(out);
}

}  // namespace msm2::weapon
