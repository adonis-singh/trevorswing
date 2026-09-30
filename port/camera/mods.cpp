// FollowModifier driver: FollowCameraMover vf 0xe8 0x999ae0 and the basis update 0x3347190.
#include "camutil.h"
#include "msm2/camera.h"

namespace msm2::camera {
using namespace detail;

void FollowCameraMover_UpdateBasis(FollowCameraMover& mv, uint32_t frame, const Quat& q) {
  if (mv.basis_frame == frame) return;
  mv.basis = MulMat3(mv.basis, QuatToMat(q));
  mv.basis_frame = frame;
}

FollowModView FollowCameraMover_ModView(const FollowCameraMover& mv, const Vec3& pivot, float tx, float ty, float dt) {
  FollowModView v{};
  v.basis = mv.basis;
  v.pt = mv.mod_pt;
  v.pivot = pivot;
  v.stick_x = mv.stick_x;
  v.stick_y = mv.stick_y;
  v.yaw = mv.yaw;
  v.tx = tx;
  v.pitch = mv.pitch;
  v.ty = ty;
  v.dt = dt;
  v.pitch_min = mv.pitch_min;
  v.pitch_max = mv.pitch_max;
  v.flags = 0;
  return v;
}

void FollowCameraMover_Modifiers(FollowCameraMover& mv, float tx, float ty, float dt, const FollowModsGame& g,
                                 FollowModifier* const* mods, int n) {
  FollowModCtx ctx{};
  ctx.camobj = g.camobj;
  ctx.in = ctx.out = FollowCameraMover_ModView(mv, g.pivot, tx, ty, dt);
  const float zero = 0.0f;
  if (n > 0) {
    FollowCameraMover_UpdateBasis(mv, g.frame, g.basis_q);
    ctx.out.basis = mv.basis;
    bool active = false;
    float fade_time = zero;
    for (int i = 0; i < n; i++) {
      active |= mods[i]->Update(ctx, i == n - 1);
      fade_time = fmax_sse(mods[i]->FadeTime(), fade_time);
    }
    if (active) {
      float time = ctx.out.dt;
      float dpw = WrapAngle(ctx.out.pitch - mv.pitch);
      float dy = ctx.out.yaw - mv.yaw;
      bool pos = time > zero;
      mv.mod_vx = pos ? WrapAngle(dy) / time : zero;
      mv.mod_vy = pos ? dpw / time : zero;
      mv.mod_keep = ctx.out.flags & 1;
      mv.mods_blocked = 0;
      mv.mod_time = fade_time;
      mv.mod_w = F(0x3f800000);
      mv.mod_fade = F(0x3f800000);
      return;
    }
  }
  const float eps = F(0x38d1b717);
  float m = fmax_sse(fabs_bits(mv.stick_x), fabs_bits(mv.stick_y));
  if (m >= eps && mv.mod_time >= eps) {
    mv.mod_fade = MoveTowards(mv.mod_fade, zero, F(0x3f800000) / mv.mod_time, dt);
    mv.mod_w = crt_powf(mv.mod_fade, F(0x3fa00000));
  } else {
    mv.mod_w = zero;
    mv.mod_fade = zero;
  }
}

}  // namespace msm2::camera
