// Wall run CheckTransitions 0x1422150.
#include "msm2/wallrun.h"

namespace msm2::wallrun {

namespace {

// The exits that end at 0x1422eed clear exit_blend.
bool Leave(WallRunMove& d) {
  d.exit_blend = 0.0f;
  return true;
}

}  // namespace

bool CheckTransitions(WallRunMove& d, const WallRunProbe& p, WallRunExits& x, WallRunWorld& w) {
  const bool locked = w.AssistLocked();
  const bool up_half = !(sf(0.5f) >= sf(d.vel_dir.y));
  bool base_ok = true;
  if (!d.f2f2 && (d.anim.value == 1 || d.anim.value == 4)) base_ok = sf(w.TimeInPhase()) >= sf(d.anim_range3);

  // Height below the wall top while running up.
  x.ProbeCollect();
  float top = 1e30f;
  bool near_top = false;
  if (!(sf(0.71f) >= sf(d.vel_dir.y)) && p.has_top && !d.side_active) {
    top = float(sf(p.top_y) - sf(w.Position().y));
    near_top = !(sf(top) >= sf(2.5f));
  }

  const bool tm_bit8 = (x.Tm7d0() >> 8) & 1;
  const bool t220 = !(sf(0.0001f) >= sf(d.timer220));
  const bool rel = d.released && !t220;
  bool fresh, ledge_path;
  if (!tm_bit8 && !d.f42c && rel && sf(0.0001f) > sf(d.timer238)) {
    ledge_path = true;
    fresh = !(sf(0.15f) >= sf(d.nostick_time));
  } else {
    ledge_path = false;
    const bool idle = sf(0.15f) >= sf(d.nostick_time);
    fresh = tm_bit8 ? !(idle && !rel) : !idle;
  }

  bool top_exit = false;
  if (((!d.f42c && !d.side_active && !t220 && fresh && sf(w.TimeInState()) > sf(0.4f)) || near_top) &&
      sf(0.0001f) > sf(d.timer238) && sf(0.0001f) > sf(d.reverse_time)) {
    if (d.f22a)
      top_exit = true;
    else
      d.dist_check = 1;
  }
  if (w.HasVolume()) {
    float up = 0.0f;
    if (w.VolumeUpSpeed(&up) && sf(up) > sf(0.0f)) top_exit = false;
  }
  x.MoverVelocityWithPlatform();

  if (sf(-0.0001f) > sf(d.vel_dir.y) && x.TrySwim()) return true;
  if (x.TryWallRunJump(d.normal, d.vel_dir, d.speed)) return Leave(d);
  if (base_ok) {
    if (x.LaneJump() || x.LaneJumpDodge() || (up_half && x.TryWallRunLeap())) return Leave(d);
    if (x.TryPointLaunch()) return true;
  }
  const Vec3 vent = {float(sf(4.0f) * sf(d.normal.x)), float(sf(4.0f) * sf(d.normal.y)),
                     float(sf(4.0f) * sf(d.normal.z))};
  if (base_ok) {
    if (x.TryVent(vent)) return true;
    if (x.TryJump(d.vel_dir, d.normal, false, false)) {
      d.exit_blend = 0.4f;
      d.jump_exit = 1;
      return true;
    }
  }
  if (x.TryAnimToVaultable(d.point, d.normal, d.wall_handle, d.vel_dir)) return true;

  const Vec4* W = d.to_world.r;
  if (d.dist_check) {
    if (!(sf(w.TimeInState()) > sf(0.5f)) && !((x.Tm7c0() >> 25) & 1) && HeadOn(d)) {
      sf cx = d.enter_cam.r[2].x, cz = d.enter_cam.r[2].z;
      sf m = fmax_sse(fmax_sse(fabs_bits(cz), sf(0.0f)), fabs_bits(cx));
      if (m > sf(0.0f)) {
        sf s = sf(1.0f) / m;
        sf zs = s * cz, xs = s * cx;
        sf k = sf(1.0f) / sqrt_ss(zs * zs + xs * xs);
        cx = k * xs;
        cz = k * zs;
      }
      sf lx = d.l3a4.x, ly = d.l3a4.y, lz = d.l3a4.z;
      WallRunCornerHookRequest q;
      q.point = d.w3d4;
      q.dir = {float((ly * sf(W[1].x) + lx * sf(W[0].x)) + lz * sf(W[2].x)),
               float((lx * sf(W[0].y) + ly * sf(W[1].y)) + lz * sf(W[2].y)),
               float((lx * sf(W[0].z) + ly * sf(W[1].z)) + lz * sf(W[2].z))};
      q.vel_dir = d.vel_dir;
      q.cam_dir = {float(cx), 0.0f, float(cz)};
      q.f54 = 15.0f;
      if (x.RequestCornerHook(q)) return Leave(d);
    }
    // The mean of the last two local normals, rotated by the wall frame.
    sf a = (sf(d.l3a4.x) + sf(d.l398.x)) * sf(0.5f);
    sf b = (sf(d.l3a4.y) + sf(d.l398.y)) * sf(0.5f);
    sf c = (sf(d.l3a4.z) + sf(d.l398.z)) * sf(0.5f);
    Vec3 mid = {float((b * sf(W[1].x) + a * sf(W[0].x)) + c * sf(W[2].x)),
                float((b * sf(W[1].y) + a * sf(W[0].y)) + c * sf(W[2].y)),
                float((b * sf(W[1].z) + a * sf(W[0].z)) + c * sf(W[2].z))};
    if (sf(0.8f) > sf(d.vel_dir.y) && !d.action_latch && x.TryCornerSling(d.vel_dir, mid, d.w3bc)) return Leave(d);
    if (x.TryJump(d.vel_dir, d.normal, true, false)) {
      d.exit_blend = 0.15f;
      d.jump_exit = 1;
      return true;
    }
  }

  if (!locked) {
    if (!up_half && sf(0.2f) > sf(x.MoverF6e0()) && sf(w.TimeInState()) > sf(0.1f)) {
      if (x.TryRun()) return true;
      if (x.TryIdle()) return true;
    }
    const Vec3 v = d.w374;
    if (x.Try7a0(v)) return true;
  }
  if (x.TryTopMount(d.normal, d.vel_dir, d.speed, !(sf(top) >= sf(6.0f)))) {
    d.exit_blend = 0.15f;
    return true;
  }
  if (x.TryToLedge(d.normal, d.vel_dir)) return true;
  {
    const float t = w.TimeInState();
    if (x.TryAnimToWallRun(d.normal, d.vel_dir, d.wall_handle, d.speed, t)) return true;
  }
  if (x.TryFallReact(d.point, d.normal)) return Leave(d);
  if (x.TryTunnel()) return true;
  if (ledge_path) {
    if (x.LedgeCheck()) return true;
    d.f234 = float(sf(float(w.GameDt())) + sf(d.f234));
  } else {
    d.f234 = 0.0f;
  }

  // The jump off the wall.
  const bool tapped = base_ok && x.JumpButton();
  const bool timers = !(sf(0.0001f) >= sf(d.timer224)) && !(sf(0.0001f) >= sf(d.release_time));
  const bool long_run = !locked && !(sf(0.2f) >= sf(d.f234));
  const bool tap = !locked && tapped;
  const bool tim = !locked && timers;
  if ((rel && !d.f42c && long_run) || d.exit || tap || tim) {
    const bool strong = rel && !(sf(0.7f) >= sf(d.stick_mag)) && !w.AssistSelector() && long_run &&
                        !(sf(10.0f) >= sf(d.speed));
    if (x.TryJump(d.vel_dir, d.normal, true, !tim && !strong)) {
      if (tap) x.JumpButtonConsume();
      d.jump_exit = 1;
      d.exit_blend = tap ? 0.66f : 0.4f;
      return true;
    }
  }
  if (x.TryYankCollectible()) return true;
  if (x.TryWallRunMove(d.normal, d.vel_dir, d.run_dist)) return true;

  // Over the top: the probe's ledge is near the wall point and its three slots lie within 2 of the wall plane.
  if (top_exit) {
    x.ProbeCollect();
    if (p.valid && (p.flags & 0x80)) {
      sf nx = d.normal.x, ny = d.normal.y, nz = d.normal.z;
      sf px = d.point.x, py = d.point.y, pz = d.point.z;
      sf e = ((py - sf(p.point.y)) * ny + (px - sf(p.point.x)) * nx) + (pz - sf(p.point.z)) * nz;
      if (!(e >= sf(1.25f))) {
        const uint8_t ok[3] = {p.valid, p.f11fd, p.f11fe};
        bool all = true;
        for (int i = 0; i < 3 && all; ++i) {
          if (!ok[i]) {
            all = false;
          } else {
            const Vec3& s = p.slot[i];
            sf f = ((px - sf(s.x)) * nx + (py - sf(s.y)) * ny) + (pz - sf(s.z)) * nz;
            if (f > sf(2.0f)) all = false;
          }
        }
        if (all) {
          Vec3 at = p.point;
          at.y = w.Position().y;
          if (x.RequestIdle(d.wall_handle, at, p.normal, d.vel_dir)) return Leave(d);
        }
      }
    }
  }
  Vec3 from, to;
  if (x.PortalTarget(&from, &to) && x.RequestPortal(from, to)) return Leave(d);
  return false;
}

}  // namespace msm2::wallrun
