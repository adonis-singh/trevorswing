// WebZipExitVelocity 0x1395cd0: exit jump velocity and gravities (docs/re/webzip.md section 2.2).
#include "msm2/zip.h"

namespace msm2::zip {
namespace {

bool ne_zf(float a, float b) { return a < b || a > b; }  // ucomiss + je taken when equal or unordered

}  // namespace

ExitResult ExitVelocity(const WebZipSetupConfig& c, const ExitParams& p, const Vec3& dirIn, const Vec3& pos,
                        const Vec3& hv) {
  ExitResult out{};
  // Arc mode: always unless aimed; aimed zips use the arc when the target is barely above the hero, the
  // aim points down more than 20 degrees, or the aim is off the target direction.
  bool arc = !p.aimed;
  if (p.aimed) {
    float dx = p.target.x - pos.x, dy = p.target.y - pos.y, dz = p.target.z - pos.z;
    arc = !(dy >= 0.25f);
    const Vec3 n = Norm({dx, dy, dz});
    dx = n.x;
    dy = n.y;
    dz = n.z;
    if (p.dir) {
      float d = (dy * dirIn.y + dx * dirIn.x) + dz * dirIn.z;
      if (!(d >= FloatFromBits(0x3f6b851f))) arc = true;
    } else {
      const float l = float(LenXZ_MaxZX(dx, dz));
      if (!(Atan2(dy, l) >= FloatFromBits(0xbeb2b8c2))) arc = true;
    }
  }

  const WebZipReZipData* R = nullptr;
  out.lockout_set = true;
  switch (p.rezip_count) {
    case 0:
      out.lockout = c.ReZipTime;
      out.fall_gravity = c.GravityFall;
      break;
    case 1:
      R = &c.ReZip[0];
      break;
    case 2:
      R = &c.ReZip[1];
      break;
    default:
      if ((int32_t)p.rezip_count >= 3)
        R = &c.ReZip[2];
      else
        out.lockout_set = false;
  }
  if (R) {
    out.lockout = R->ZipLockoutTime;
    out.fall_gravity = R->FallGravity;
  }

  Vec3 D;
  if (p.dir) {
    D = dirIn;
  } else {
    float dx = p.target.x - pos.x, dz = p.target.z - pos.z;
    const XZ n = NormXZ_MaxZ0X(dx, dz);
    D = {float(n.x), 0.0f, float(n.z)};
  }

  const float vx = p.vin.x, vz = p.vin.z;
  const XZ vn = NormXZ_MaxZ0X(vx, vz);
  const float nx = float(vn.x), nz = float(vn.z);
  const float dotF = D.x * nx + D.z * nz;
  bool back = false;
  if (!(dotF >= FloatFromBits(0xbf333333))) {
    back = float(LenXZ_MaxXZ(vx, vz)) > 7.0f;
  }
  const float dotC = fmin_sse(fmax_sse(dotF, 0.0f), 1.0f);
  const float proj = (D.x * hv.x + D.y * hv.y) + D.z * hv.z;
  const float tIn = Ramp(proj, c.SpeedInMin, c.SpeedInMax);
  float fwd = (c.SpeedBoostForwardMax - c.SpeedBoostForwardMin) * (1.0f - tIn) + c.SpeedBoostForwardMin;
  float want = (fwd - c.SpeedBoostLeft) * dotC + c.SpeedBoostLeft;
  const float scale = R ? R->BoostScale : 1.0f;
  const float boost = fmin_sse(fmax_sse(c.BoostSpeedCap - proj, 0.0f), scale * want);
  const float floor = R ? R->OutSpeedFloor : c.OutSpeedFloor;
  float speed = fmax_sse(boost + proj, floor);
  if (back) speed = fmin_sse(c.OutSpeed180Max, speed);
  float tO;
  if (!(speed >= c.TTPOutSpeedMin))
    tO = 0.0f;
  else
    tO = c.TTPOutSpeedMin < speed ? 1.0f : 0.5f;
  float TTP = (c.TimeToPeakMax - c.TimeToPeakMin) * tO + c.TimeToPeakMin;
  float H = (c.OutHeightMax - c.OutHeightMin) * tO + c.OutHeightMin;
  if (R) {
    TTP = TTP * R->PeakScale;
    H = H * R->PeakScale;
  }
  if (arc && !(proj >= 24.0f)) {
    float far = (TTP + TTP) * speed;
    float lim = c.SpeedScaleLimit;
    float dW = fmax_sse(p.wall_dist, 1.0f);
    float s = Ramp(dW - 1.0f, fmin_sse(far * FloatFromBits(0x3f666666), c.SpeedScaleRange), far);
    float k = s * (1.0f - lim) + lim;
    float reach = fmin_sse(far, dW);
    TTP = TTP * k;
    speed = reach * (0.5f / TTP);
    if (!back) speed = fmax_sse(speed, floor);
  }
  out.ttp = TTP;
  out.vel.x = D.x * speed;
  out.vel.z = D.z * speed;
  const float invT = 1.0f / TTP;
  out.vel.y = (H + H) * invT + speed * D.y;
  out.rise_gravity = invT * out.vel.y;
  if (R && !(p.vin.y >= 0.0f)) {
    float old = out.vel.y;
    float nv = p.vin.y * R->ZipLockoutTime + old;
    out.vel.y = nv;
    if (nv > 0.0f) {
      TTP = TTP * (nv / old);
      out.rise_gravity = nv / TTP;
    }
  }
  if (arc) {
    if (ne_zf(p.ceiling, FloatFromBits(0x7149f2ca))) {
      float vy = out.vel.y, g = out.rise_gravity;
      float t = vy / g;
      float apex = vy * t - t * t * (0.5f * g);
      if (pos.y + apex > p.ceiling) {
        float v2 = fmax_sse(p.ceiling - pos.y, 0.5f) / apex * vy;
        out.vel.y = v2;
        out.rise_gravity = v2 / t;
      }
    }
  } else if (p.aimed) {
    float dy = p.target.y - pos.y, dx = p.target.x - pos.x, dz = p.target.z - pos.z;
    float m = fmax_sse(fabs_bits(dz), fabs_bits(dx));
    float z = dz / m, x = dx / m;
    float r = float(SqrtSS(z * z + x * x)) * m;
    float l = 0.0f < m ? r : 0.0f;
    if (!(Atan2(dy, l) * FloatFromBits(0xc2652ee0) >= 30.0f)) {
      float v2 = (dy + 1.5f) * speed / l + out.vel.y;
      out.vel.y = v2;
      out.rise_gravity = v2 / TTP;
    }
  }
  return out;
}

ExitResult LaunchVelocity(const SlingshotData& a, const SlingshotData& b, float w, const Vec3& dir) {
  auto lerp = [w](float x, float y) { return (y - x) * w + x; };
  const float dh = b.jump_height - a.jump_height;
  const float ttp_level = lerp(a.ttp_level, b.ttp_level);
  const float ttp_up = lerp(a.ttp_up, b.ttp_level);
  const float ttp_down = lerp(a.ttp_down, b.ttp_down);
  const float speed_level = lerp(a.speed_level, b.speed_level);
  const float speed_up = lerp(a.speed_up, b.speed_up);
  const float speed_down = lerp(a.speed_down, b.speed_down);
  Vec3 d = dir;
  float pitch = Atan2(d.y, float(LenXZ_MaxZX(d.x, d.z))) * FloatFromBits(0xc2652ee0);
  if (pitch > 0.0f && pitch < 10.0f) {
    d = Norm(Vec3{d.x, 0.0f, d.z});
    pitch = Atan2(d.y, float(LenXZ_MaxZX(d.x, d.z))) * FloatFromBits(0xc2652ee0);
  }
  const float k = crt_sinf(fabs_bits(pitch * FloatFromBits(0x3c8efa35)));
  const bool down = pitch > 0.0f;
  const float T = ((down ? ttp_down : ttp_up) - ttp_level) * k + ttp_level;
  const float speed = ((down ? speed_down : speed_up) - speed_level) * k + speed_level;
  ExitResult r{};
  r.vel.x = speed * d.x;
  r.vel.z = d.z * speed;
  const float inv = 1.0f / T;
  const float h = (((w + w) * dh + a.jump_height) + a.jump_height) * inv;
  r.vel.y = d.y * speed + h;
  r.rise_gravity = inv * (down ? h : r.vel.y);
  r.fall_gravity = 22.0f;
  r.lockout = 1.0f;
  r.ttp = T;
  r.lockout_set = true;
  return r;
}

}  // namespace msm2::zip
