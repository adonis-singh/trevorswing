#include "input.h"

#include <cstring>

namespace msm2 {

namespace {

// Inline horizontal normalisation: m = max(max(|z|, 0), |x|); if 0 < m: (x, z) *= 1/m, then *= 1/sqrt(z² + x²).
Vec3 NormXZ(float x, float z) {
  float m = fmax_sse(fmax_sse(fabs_bits(z), 0.0f), fabs_bits(x));
  if (m > 0.0f) {
    float s = 1.0f / m;
    x = s * x;
    z = s * z;
    float k = 1.0f / __builtin_sqrtf(z * z + x * x);
    x = k * x;
    z = k * z;
  }
  return {x, 0.0f, z};
}

Vec3 Xyz(const Vec4& v) { return {v.x, v.y, v.z}; }

// 0xf30200(trk, &stick): when trk+0x76e has bit 0x20, stick = (trk+0x3a0) * BasisFromDirY((0,1,0), camera Z row).
void TrackerStick(const TraversalTracker& trk, SwingInputWorld& w, Vec3* stick) {
  if (!(trk.flags76e & 0x20)) return;
  Mat4 cam = w.CameraMatrix();
  Mat3 b = BasisFromDirY(Vec3{0.0f, 1.0f, 0.0f}, Xyz(cam.r[2]));
  Vec3 v;
  std::memcpy(&v, reinterpret_cast<const uint8_t*>(&trk) + 0x3a0, 12);
  *stick = {(v.x * b.r[0].x + v.y * b.r[1].x) + v.z * b.r[2].x, (v.x * b.r[0].y + v.y * b.r[1].y) + v.z * b.r[2].y,
            (v.x * b.r[0].z + v.y * b.r[1].z) + v.z * b.r[2].z};
}

}  // namespace

void Swing_UpdateInputAndConfig(SwingDriver& d, SwingEnv& e, SwingInputWorld& w, float dt) {
  const HeroSwingConfig& cfg = *e.cfg;
  TraversalTracker& trk = *e.trk;
  d.cam_xf = w.CameraMatrix();
  d.actor_xf = **static_cast<const Mat4* const*>(d.actor);
  d.stick_mag = 0.0f;
  d.stick_dir = w.StickWorldDirection(&d.stick_mag, &d.stick_angle);

  if (d.stick_turn) {
    Vec3 dir = NormXZ(d.cam_xf.r[2].x, d.cam_xf.r[2].z);
    float dot = (dir.y * d.stick_dir.y + dir.x * d.stick_dir.x) + dir.z * d.stick_dir.z;
    if (0.05f > d.stick_mag || dot > 0.5f) {
      d.stick_turn = 0;
    } else {
      d.stick_dir = w.StickTurn(d.stick_dir, d.cam_xf, 0.7853982f);
      Mat3 inv = Inverse(Mat3{{Xyz(d.cam_xf.r[0]), Xyz(d.cam_xf.r[1]), Xyz(d.cam_xf.r[2])}});
      const Vec3& s = d.stick_dir;
      float lx = (s.x * inv.r[0].x + inv.r[1].x * s.y) + s.z * inv.r[2].x;
      float lz = (s.x * inv.r[0].z + inv.r[1].z * s.y) + s.z * inv.r[2].z;
      d.stick_angle = Atan2(lx, lz);
      d.stick_ref = d.stick_angle;
    }
  }
  if (0.05f > d.stick_mag) {
    d.stick_dir = NormXZ(d.cam_xf.r[2].x, d.cam_xf.r[2].z);
    TrackerStick(trk, w, &d.stick_dir);
  }

  if (d.loop && !d.loop_done) {
    const Vec3& ref = d.loop_stick_ref;
    d.loop_stick = ref;
    float ang = AngleBetween(d.stick_dir, ref) * 57.295776f;
    if (ang > 0.5f) {
      float c = ref.z * d.stick_dir.x - d.stick_dir.z * ref.x;
      float sign = 0.0f <= c ? 0.017453292f : -0.017453292f;
      float rad = sign * fmin_sse(fmax_sse(ang, 0.0f), 12.0f);
      d.loop_stick = Rotate(ref, AxisAngle(Vec3{0.0f, 1.0f, 0.0f}, rad));
      d.stick_dir = d.loop_stick;
    }
    d.stick_mag = 1.0f;
  }

  w.StickObject(d.stick_obj, &d.stick_dir);
  if (w.StickOverride(&d.stick_dir)) w.StickClamp(&d.stick_dir, 500.0f, true);

  Vec3 n = Norm(Vec3{d.vel.x, 0.0f, d.vel.z});
  float along = (n.y * d.stick_dir.y + n.x * d.stick_dir.x) + n.z * d.stick_dir.z;
  float mag = d.stick_mag;
  if (!(along >= -0.707f)) {
    d.input_filt = -mag;
    d.input = -mag;
  } else {
    float target;
    float mid = cfg.SpeedInputMid;
    if (mag > mid) {
      float t = Ramp(mag, mid, cfg.SpeedInputMax);
      target = t * (1.0f - cfg.SpeedInputMidValue) + cfg.SpeedInputMidValue;
    } else {
      target = Ramp(mag, cfg.SpeedInputMin, mid) * cfg.SpeedInputMidValue;
    }
    float filt = d.input_filt;
    if (!(target < filt)) {
      d.input_filt = target;
      d.input_hold = 0.2f;
      filt = target;
    } else {
      float h = fmax_sse(d.input_hold - dt, 0.0f);
      d.input_hold = h;
      if (!(h >= 0.0001f)) {
        filt = MoveTowards(filt, target, 2.0f, dt);
        d.input_filt = filt;
      }
    }
    d.input = (fmax_sse(along, 0.0f) * 0.25f + 0.75f) * filt;
  }

  d.turn = &trk.turn;
  d.speed = &trk.speed;
  d.gravity = &trk.gravity;
  d.autobreak = &trk.autobreak;
  d.floor_offset = trk.FloorOffset;
  d.drag = &trk.drag;
  float assist = w.GameSetting(0x5b);
  d.assist = assist;
  d.trk400 = trk.f400;
  if (!(assist >= 0.0001f)) {
    d.floor_weight = 1.0f - Sat((trk.f400 - 1.0f) * 0.5f) * 0.5f;
  } else {
    float a = Sat((trk.f400 - 1.0f) * 0.5f);
    float b = Sat((assist - 0.1f) * 2.5f);
    d.floor_weight = 1.0f - ((1.0f - b) * a) * 0.100000024f;
  }
  d.floor_offset = ((Sat(assist + assist) + 1.0f) * 0.5f) * d.floor_offset;
  if (!(assist >= 0.71f)) {
    float k = 1.0f - Sat((assist - 0.4f) * 2.5f);
    d.engage_t0 = k * 0.25f;
    d.engage_t1 = k * 0.4f;
    d.engage = 0.0f;
  }
}

}  // namespace msm2
