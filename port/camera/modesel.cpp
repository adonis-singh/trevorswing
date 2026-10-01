// FollowController mode selection 0xf7cd10 and the mode change 0xf7da10 it calls.
#include <string>
#include <stdexcept>
#include <cstdlib>

#include "camutil.h"
#include "msm2/camera.h"

namespace msm2::camera {
using namespace detail;

namespace {

[[noreturn]] void unported(const char* what) {
  throw std::runtime_error(std::string("FollowController_ModeSelect: ") + what + " not ported");
}

// Config getter of each mode (jump table 0xf7d6a0): offset in the HeroConfigManager holder, 0 = weapon vf 0x388.
uint32_t config_offset(int32_t mode) {
  switch (mode) {
    case 2: case 3: return 0xbc0;
    case 4: return 0xc00;
    case 6: case 7: return 0xc80;
    case 8: return 0xc40;
    case 0xa: return 0xd00;
    case 0xb: return 0xd40;
    case 0x10: return 0xd60;
    case 0x11: return 0xd80;
    case 0x12: return 0xda0;
    case 0x13: return 0xdc0;
    case 0x14: return 0;
    case 0x15: return 0xca0;
    case 0x16: return 0xce0;
    case 0x17: return 0xcc0;
    case 0x18: return 0xde0;
    case 0x1b: return 0xd20;
    default: return 0xb20;
  }
}

// 0xf7da10 for modes other than the weapon mode 0x14 (whose aim context blender it creates and releases).
void ModeChange(FollowController& c, int32_t from, int32_t to, const ModeBlendTable* t) {
  if (from == 0x14 || to == 0x14) unported("weapon aim context blend (mode change to or from 0x14)");
  float gain = F(0xc0400000), damp = F(0xc2b40000), speed = F(0x40400000);
  if (t) {
    gain = t->gain;
    damp = t->damp;
    speed = t->speed;
  }
  if (c.e50) {
    gain = c.e40.x;
    damp = c.e40.y;
    speed = c.e40.z;
    c.e50 = 0;
  } else if (t) {
    uint32_t best = 0;
    for (const ModeBlend& e : t->e) {
      if (!(e.from == 0 || e.from == from) || !(e.to == 0 || e.to == to)) continue;
      uint32_t score = e.from == from && e.to == to ? 2 : 1;
      if (score <= best) continue;
      best = score;
      gain = e.gain;
      damp = e.damp;
      speed = e.speed;
    }
  }
  const float k = c.e4c, one = F(0x3f800000);
  c.blend_gain = k * gain;
  c.blend_damp = damp / (one - (one - k) * F(0x3f000000));
  c.blend_speed = k * speed;
  c.e4c = one;
  c.h_dd0 = 0;
  c.h_dd4 = 0;
}

}  // namespace

bool FollowController_ModeSelect(FollowController& c, float dt, bool hold, const ModeSelectGame& g) {
  const int32_t old = c.mode;
  auto mac = [&](uint32_t mask) { return (g.macro & mask) != 0; };
  const bool perch = mac(0x10000), crawl = mac(0x4000), beam = mac(0x80000), wall = mac(4), beam2 = mac(0x100000),
             m40000 = mac(0x40000), beams = beam || beam2;

  bool air;
  if (c.eb9) {
    air = mac(0x10003024) || (g.trk_3ec && beams) || g.state_8;
  } else {
    uint32_t mask = (uint32_t(g.trk_3f0) << 5) + 0x10001004;
    if (g.indoor) mask &= ~0x1000u;
    air = mac(mask) || g.state_8;
  }
  const float zero = 0.0f;
  if (c.eb0 > zero) {
    if (c.eb0 > dt || !(dt >= zero)) {
      c.eb0 = c.eb0 - dt;
    } else {
      c.eb0 = F(0xbf800000);
      c.ebb = 0;
    }
  }
  air = air || c.ebb;
  const uint8_t latch = c.ebc ? air : 0;
  c.eb9 = latch;
  const bool aim = g.aim || mac(0x18000);

  int32_t m = c.forced_mode;
  if (m == -1) {
    if (c.e68) m = 0x1c;
    else if (g.weapon && g.weapon_aim) unported("weapon camera mode 0x14");
    else if (g.drag == 1) m = 0x16;
    else if (g.drag == 2) m = 0x17;
    else if (perch) m = 3;
    else if (m40000) m = aim ? 0xf : 4;
    else if (crawl) m = 2;
    else if (old == 8 && g.trk_3ec && beams) m = 8;
    else if (beam2 || beam) m = 6 + aim;
    else if (aim) m = 0xf;
    else if (wall || mac(0x1000) || (latch && old == 1)) m = 8;
    else if (uint32_t(old - 2) <= 1) m = 1;
    else if ((g.transition || g.weapon_a) && g.cfg_554 && g.weapon_b) m = 0x1b;
    else if (latch) m = 8;
    else if (g.anim == 0x248b72be) m = 0x11 + g.indoor;
    else m = g.trk_770 & 2 ? 0x13 : 1;
  }
  if (c.pos_on) {
    if (c.pos_release && m == c.pos_mode) c.pos_on = 0;
    else m = old;
  }
  const uint32_t off = config_offset(m);
  if (!off) unported("weapon camera config (vf 0x388)");
  uint64_t cfg = g.holder[(off - 0xb00) / 8];
  if (g.volume) unported("camera volume mode 9");
  if (c.cfg_e) {
    m = 0xe;
    cfg = c.cfg_e;
  } else if (c.cfg_d) {
    m = 0xd;
    cfg = c.cfg_d;
  } else if (c.cfg_c) {
    m = 0xc;
    cfg = c.cfg_c;
  } else if (!cfg) {
    cfg = g.default_cfg;
    m = 1;
  }

  bool changed = m != old || cfg != c.cfg;
  if (c.z_scale_req < c.z_scale || c.z_scale_req > c.z_scale) {
    c.z_scale = c.z_scale_req;
    changed = true;
  }
  bool apply;
  if (c.height_req < c.height_add || c.height_req > c.height_add) {
    c.height_add = c.height_req;
    apply = true;
  } else {
    apply = changed || c.ebd;
  }
  c.ebd = 0;
  if (m == 9 || old == 9) unported("camera volume mode 9");
  if (g.weapon && (m == 0x14 || (old == 0x14 && !c.e50))) unported("weapon camera mode 0x14");
  if (!apply || hold) return false;
  ModeChange(c, old, m, g.blend);
  c.mode = m;
  c.cfg = cfg;
  return true;
}

}  // namespace msm2::camera
