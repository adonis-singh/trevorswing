#include <cstring>

#include "internal.h"

namespace msm2::attach {
using namespace detail;

namespace {

Vec3 row(const float m[4][4], int r) { return {m[r][0], m[r][1], m[r][2]}; }

// Horizontal unit direction (x, 0, z) from dir_xz.
Vec3 flat(float x, float z) {
  float ox, oz;
  dir_xz(x, z, &ox, &oz);
  return {ox, 0.0f, oz};
}

// 0xf4a6d0: velDir (fallback hero forward), velDirH, velPerpH.
void velocity_directions(Hunter& h) {
  h.velDir = Len(h.vel) >= F(0x3a83126f) ? Norm(h.vel) : row(h.hero, 2);
  const Vec3 d = h.velDir;
  h.velDirH = d.x * d.x + d.z * d.z >= F(0x3c23d70a) ? flat(d.x, d.z) : row(h.hero, 2);
  h.velPerpH = flat(h.velDirH.z, fneg_bits(h.velDirH.x));
}

// 0xf415c0 StickTurnDirection: the stick, bent away from reversing against the camera/travel blend.
Vec3 stick_turn_direction(const Vec3& camFwd, const Vec3& velDir, const Vec3& stick, uint8_t* reversed) {
  const Vec3 mid = SlerpDir(camFwd, velDir, Sat(AngleBetween(camFwd, velDir) * F(0x3ff47645) - 1.0f));
  const float ang = AngleBetween(stick, mid) * F(0x42652ee0);
  *reversed = 0;
  if (!(ang > 90.0f)) return stick;
  if (ang >= 135.0f) {
    const Vec3 neg = {fneg_bits(mid.x), fneg_bits(mid.y), fneg_bits(mid.z)};
    *reversed = 1;
    return SlerpDir(stick, neg, Sat((ang - 135.0f) * F(0x3cea0ea1)) * F(0x3f266666) + F(0x3eb33333));
  }
  const float d = (stick.x * mid.x + stick.y * mid.y) + stick.z * mid.z;
  return Norm({stick.x - d * mid.x, stick.y - d * mid.y, stick.z - d * mid.z});
}

}  // namespace

// UpdateInputState 0xf41830.
void update_input_state(Hunter& h, float dt, InputHost& host) {
  h.cfg = host.params();
  h.flagC6 = host.flag_c6();
  host.tweaks(&h.lenTweak, &h.angTweak);
  h.setting5b = host.setting_5b();
  if (h.velOverrideOn) {
    h.velOverride = {0.0f, 0.0f, 0.0f};
    h.velOverrideOn = 0;
  }
  std::memcpy(h.cam, h.hero, sizeof h.cam);
  float turn = 0.0f;
  float cam[4][4];
  if (!h.syncHunt && host.camera(cam)) {
    std::memcpy(h.cam, cam, sizeof h.cam);
    if (host.camera_turn_active() > F(0x3c23d70a)) turn = fabs_bits(host.camera_turn_rate() * dt);
  }
  h.camFwd = Norm({h.cam[2][0], 0.0f, h.cam[2][2]});
  h.camTurnRing[h.camTurnIdx] = turn;
  h.camTurnIdx = uint32_t((int32_t(h.camTurnIdx) + 1) % 60);

  if (!h.syncHunt) h.stick = host.stick(&h.stickMag);
  if (host.stick_assist_enabled()) h.stick = host.stick_assist(h.stick, h.cam);
  if (F(0x3d4ccccd) > h.stickMag) {
    h.stick = Norm({h.cam[2][0], 0.0f, h.cam[2][2]});
    host.stick_idle(h.stick);
  }
  host.stick_override(h.stick);
  float sum = h.camTurnRing[1] + h.camTurnRing[0];
  for (int i = 2; i < 60; i++) sum = sum + h.camTurnRing[i];
  const float camAvg = Sat(sum * F(0x403758b3) - 1.5f);

  if (!h.syncHunt) {
    host.hero(h.hero);
    Vec3 v;
    bool fa, fb;
    float fay, fby;
    if (host.mover(&v, &fa, &fay, &fb, &fby)) {
      h.vel = v;
      h.floorY = -10000.0f;
      if (fa) h.floorY = fay;
      if (fb) h.floorY = fmax_sse(fby, h.floorY);
    }
  }
  const float ov[3] = {h.velOverride.x, h.velOverride.y, h.velOverride.z};
  if (!zero3(ov)) h.vel = h.velOverride;
  velocity_directions(h);

  // Velocity turned toward the stick.
  const Vec3 tmp = stick_turn_direction(h.camFwd, h.velDirH, h.stick, &h.stickReversed);
  const float hs = len_ab(h.vel.x, h.vel.z);
  const Vec3 src = hs >= F(0x3a83126f) ? h.velDirH : tmp;
  const float w1 = Sat(AngleBetween(src, tmp) * F(0x3ff47645) - F(0x3f2aaaab));
  const float w2 = Sat((hs - 10.0f) * F(0x3dcccccd));
  const float w3 = Sat((h.stickMag - F(0x3dcccccd)) * F(0x40555555));
  const float kk = h.stickReversed ? 1.0f : (w1 * (1.0f - w2)) * w3;
  h.camTurnBlend = (1.0f - Sat(AngleBetween(h.camFwd, h.stick) * F(0x403758b3) - 0.5f)) * camAvg;
  const float t = h.stickReversed ? 1.0f : kk + (1.0f - kk) * h.camTurnBlend;
  const Vec3 rot = SlerpDir(src, tmp, t);
  h.vel = {hs * rot.x, hs * rot.y + h.vel.y, hs * rot.z};
  velocity_directions(h);

  // Ideal horizontal direction.
  uint8_t unused;
  const Vec3 d = stick_turn_direction(h.camFwd, h.velDirH, h.stick, &unused);
  const float ang = AngleBetween(h.velDirH, d) * F(0x42652ee0);
  const float p = crt_powf(Sat((ang - 5.0f) * F(0x3ccccccd)), F(0x3f333333));
  const float ti = h.stickReversed ? 0.0f : fmax_sse(1.0f - p, F(0x3da3d70a));
  h.ideal = Norm(SlerpDir(d, h.velDirH, ti));
  if (ang > 155.0f) h.ideal = {fneg_bits(h.velDirH.x), fneg_bits(h.velDirH.y), fneg_bits(h.velDirH.z)};
  h.idealPerp = flat(h.ideal.z, fneg_bits(h.ideal.x));

  // Floor.
  const Vec3 A = host.floor_probe(16.0f), B = host.floor_probe(8.0f);
  const float a3[3] = {A.x, A.y, A.z}, b3[3] = {B.x, B.y, B.z};
  const float fl = h.floorY;
  const float fa = zero3(a3) ? fl : A.y, fbv = zero3(b3) ? fl : B.y;
  h.floorY = fmax_sse(fmax_sse(fa, fl), fbv);
  const float Hy = h.hero[3][1];
  const float ground = host.ground_height({h.hero[3][0], 10.0f + Hy, h.hero[3][2]});
  h.floorY = fmax_sse(fmin_sse(Hy - 4.0f, ground), h.floorY);
  h.heightAboveFloor = Hy - h.floorY;

  const Vec3& s = h.stick;
  const Vec3& v = h.velDirH;
  h.W = 1.0f - Sat((((s.y * v.y + s.x * v.x) + s.z * v.z) - 0.5f) * F(0x40200001));
  h.minDy = fmax_sse(fmin_sse(h.vel.y * F(0x3eb33333) - F(0x401ccccc), 0.0f), -12.0f) - 15.0f;
  bool dive = false;
  if (host.dive(&dive)) {
    h.dive = dive;
    h.fastFall = dive && -40.0f > h.vel.y;
  } else {
    h.dive = 0;
    h.fastFall = 0;
  }
  h.disabled = 0;
  bool disabled = false;
  if (host.transition(&disabled)) h.disabled = disabled;
}

// SlopeBounds 0xf4a9b0.
void slope_bounds(Hunter& h) {
  const float a = 1.0f - Sat((h.vel.y - -28.0f) * F(0x3d4ccccd));
  const float p = Len(h.vel) > F(0x38d1b717) ? NegElev(h.vel) * F(0x4012ad5c) : 0.0f;
  const float b = Sat(p - F(0x3f199999));
  const Vec3& s = h.stick;
  const Vec3& c = h.camFwd;
  const float cs = Sat((((s.y * c.y + s.x * c.x) + s.z * c.z) - F(0x3f59999a)) * F(0x41200004));
  const float hf = Sat((h.heightAboveFloor - 4.0f) * 0.125f);
  const float m = fmin_sse(fmin_sse(hf, cs), fmin_sse(b, a));
  h.slopeMinAhead = ((3.0f - m * 13.0f) - 20.0f) * hf + 20.0f;
  h.slopeMinBehind = 0.0f * hf + 25.0f;
  h.slopeMin90 = -7.0f * hf + 25.0f;
  h.slopeMax = 70.0f - (1.0f - Sat((h.vel.y - -30.0f) * F(0x3d888889))) * 10.0f;
}

// CommitHistory 0xf4a070.
void commit_history(Hunter& h) {
  std::memcpy(h.prevLog, h.log, sizeof h.prevLog);
  h.prevLogCount = h.logCount;
  h.histIdx = uint32_t((int32_t(h.histIdx) + 1) % 8);
  const uint32_t i = h.histIdx;
  h.histStick[i] = h.stick;
  h.histIdeal[i] = h.ideal;
  h.histVelDir[i] = h.velDir;
  h.histVelDirH[i] = h.velDirH;
  h.histPos[i] = row(h.hero, 3);
  h.histSel[i] = {h.selected.p[0], h.selected.p[1], h.selected.p[2]};
  h.histCam[i] = h.camFwd;
  h.histW[i] = h.W;
}

// HuntNow 0xf4a1f0.
void hunt_now(Hunter& h, const float m[4][4], InputHost& host, const VolumeDatabase& db, LineTestService& lines) {
  std::memcpy(h.hero, m, sizeof h.hero);
  std::memcpy(h.cam, h.hero, sizeof h.cam);
  h.camFwd = flat(h.cam[2][0], h.cam[2][2]);
  h.stick = flat(h.cam[2][0], h.cam[2][2]);
  h.stickMag = 1.0f;
  h.syncHunt = 1;
  if (h.pending) select_best(h, lines);
  std::memset(h.log, 0, sizeof h.log);
  h.logCount = 0;
  update_input_state(h, 0.0f, host);
  slope_bounds(h);
  const SwingVolume* found[0x600];
  gather_volumes(h, found, query_volumes(h, db, found));
  generate_candidates(h);
  issue_line_tests(h, lines);
  h.syncHunt = 0;
}

}  // namespace msm2::attach
