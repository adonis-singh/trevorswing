// Concrete FollowCameraMover per-frame entry points: vf 0x68 0x9999c0 (0x99ab50, 0x3345320, camera FOV) and
// vf 0x70 0x999a50 (0x33454b0). The camera transform object [[mv+0x10]] takes the rotation through 0x2cf64f0
// (rows 0-2, w lanes kept) and the position through 0x2cf6a30 (row 3, w = 1). The activation's snap: vf 0xb0
// 0x33433e0, vf 0xb8 0x3343510.
#include <stdexcept>
#include <cstdlib>
#include <cstring>

#include "camutil.h"
#include "msm2/camera.h"

namespace msm2::camera {
using namespace detail;
namespace {

void set_rotation(Mat4& cam, const Mat3& r) {
  for (int i = 0; i < 3; i++) {
    cam.r[i].x = r.r[i].x;
    cam.r[i].y = r.r[i].y;
    cam.r[i].z = r.r[i].z;
  }
}

void place(FollowCameraMover& mv, float dt, bool snap, bool collide, Mat4& cam, float& lens_fov,
           const MoverPosGame& pg) {
  MoverPosGame g = pg;
  g.look = cam;
  Vec3 pos;
  if (!FollowCameraMover_Position(mv, dt, snap, collide, g, lens_fov, &pos)) return;
  cam.r[3] = Vec4{pos.x, pos.y, pos.z, F(0x3f800000)};
}

}  // namespace

void Camera_SetFov(float& lens_fov, float fov) {
  uint32_t b;
  std::memcpy(&b, &fov, 4);
  if ((b & 0x7f800000) == 0x7f800000) return;
  if (!(fov > F(0x38d1b717))) return;
  if (fov >= F(0x40490fdb)) return;
  lens_fov = fmax_sse(fov, F(0x3a83126f));
}

void FollowCameraMover_FrameA(FollowCameraMover& mv, Mat4& cam, float& lens_fov, const MoverFrameAGame& g) {
  if (mv.up_custom || !mv.up_default) {
    throw std::runtime_error("FollowCameraMover_FrameA: up change 0x99ab50 not ported");
  }
  mv.clock = mv.clock_b ? g.clkb : g.clk;
  FollowCameraMover_UpdateBasis(mv, g.clkb, g.cam_q);
  FollowCameraMover_Input(mv, g.input);
  if (g.gyro_setting) {
    throw std::runtime_error("FollowCameraMover_FrameA: gyro input vf 0x90 0x3342920 not ported");
  }
  set_rotation(cam, FollowCameraMover_Rotation(mv));
  place(mv, F(0x3a83126f), mv.pos_snap != 0, false, cam, lens_fov, g.pos);
  if (mv.fov_comp) {
    throw std::runtime_error("FollowCameraMover_FrameA: FOV component 0x9d3df0 not ported");
  }
  Camera_SetFov(lens_fov, lens_fov + mv.fov_add);
}

void FollowCameraMover_FrameB(FollowCameraMover& mv, float dt, bool collide, Mat4& cam, float& lens_fov,
                              const MoverFrameBGame& g) {
  set_rotation(cam, FollowCameraMover_Step(mv, dt, lens_fov, g.step));
  place(mv, dt, mv.pos_snap != 0, collide, cam, lens_fov, g.pos);
  if (collide && mv.fov_comp) {
    throw std::runtime_error("FollowCameraMover_FrameB: FOV component matrix adjust 0x9d3e00 not ported");
  }
}

void FollowCameraMover_Snap(FollowCameraMover& mv, Mat4& cam, float& lens_fov, const MoverPosGame& g) {
  set_rotation(cam, FollowCameraMover_Rotation(mv));
  place(mv, 0.0f, true, true, cam, lens_fov, g);
}

}  // namespace msm2::camera
