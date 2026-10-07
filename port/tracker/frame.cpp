// HeroTraversalTracker second frame update 0xf348e0 with UpdateAudio 0xf33910 and the wall run time 0xf376e0.
#include <cstring>

#include "msm2/tracker_frame.h"

namespace msm2::tracker {

namespace {

float G(const uint8_t* p, uint32_t off) {
  float v;
  std::memcpy(&v, p + off, 4);
  return v;
}
void S(uint8_t* p, uint32_t off, float v) { std::memcpy(p + off, &v, 4); }
uint32_t U32(const uint8_t* p, uint32_t off) {
  uint32_t v;
  std::memcpy(&v, p + off, 4);
  return v;
}
Vec3 V(const uint8_t* p, uint32_t off) {
  Vec3 v;
  std::memcpy(&v, p + off, 12);
  return v;
}
void SetBit(uint8_t& b, uint8_t bit, bool on) { b = uint8_t((b & ~bit) | (on ? bit : 0)); }

// 0xf33910 UpdateAudio: its tracker fields, events and values (the host sets the sound parameters and switches).
void UpdateAudio(uint8_t* trk, FrameHost& h, const FrameIn& in) {
  const float dt = in.dt;
  const uint32_t m = U32(in.tm, 0x7d0);
  const uint32_t cls = h.StateClass();
  uint8_t& f770 = trk[0x770];
  SetBit(f770, 0x40, (m >> 8) & 1);
  SetBit(f770, 4, (m >> 12) & 1);
  SetBit(f770, 8, (m >> 28) & 1);
  SetBit(f770, 0x20, cls == kClassHeroStateAirDrag);

  const bool zip = 1e-4f < G(trk, 0x3ec);
  const float f3f0 = G(trk, 0x3f0);
  const bool landing = cls && h.StateFlag(8);
  const bool flag10 = cls && h.StateFlag(0x10);
  const bool air = (m & 0x10001020) || landing || (zip && (m & 0x180000));
  bool exert = false;
  uint8_t d = trk[0x76f];
  if (d & 0x20) {
    exert = (m & (zip ? 0x10183024u : 0x10003024u)) || landing;
  } else if (!flag10) {
    const uint32_t base = (f3f0 > 1e-4f ? 0x20u : 0u) + 0x10001004u;
    exert = (m & (in.webSwingMode3 ? base : base | 0x2000u)) || landing;
  }
  const bool b6 = ((d & 0x40) ? (m & 0x10003020) : (m & 0x10001000)) || (d & 0x80);
  SetBit(d, 0x40, b6);
  trk[0x76f] = d;
  if ((d & 0x20) && !exert) {
    h.AudioEvent(0x945a6d89, G(trk, 0x408));
    S(trk, 0x408, fmin_sse(G(trk, 0x408), G(in.swingCfg, 0x1008)));
    S(trk, 0x40c, fmax_sse(G(trk, 0x40c), G(in.swingCfg, 0x100c)));
  }
  if (bool((trk[0x76f] >> 4) & 1) != air) h.AudioEvent(air ? 0xd032e07 : 0xd9a1849, 0.0f);
  SetBit(trk[0x76f], 0x10, air);
  if (bool((trk[0x76f] >> 5) & 1) != exert) h.AudioEvent(exert ? 0xac90a9e2 : 0x4f8e83e8, 0.0f);
  SetBit(trk[0x76f], 0x20, exert);

  float diveTime;
  bool dive;
  if (h.FallLocal(&diveTime, &dive)) {
    SetBit(f770, 0x80, dive);
    S(trk, 0x3f8, diveTime);
  } else {
    f770 &= 0x7f;
  }
  if (cls == kClassHeroStateAirTrick2) {
    f770 |= 0x10;
    S(trk, 0x3c4, 0.0f);
  } else {
    f770 &= 0xef;
    S(trk, 0x3c4, dt + G(trk, 0x3c4));
  }
  S(trk, 0x330, cls && h.StateFlag(0x20) ? dt + G(trk, 0x330) : 0.0f);

  const uint8_t* ex = in.swingCfg + 0xfa8;
  S(trk, 0x40c, fmax_sse(G(trk, 0x40c) - dt, 0.0f));
  const float cur = G(trk, 0x408), target = G(trk, 0x338);
  if (!(G(trk, 0x40c) > 1e-4f) || cur >= target)
    S(trk, 0x408, MoveTowards(cur, target, target > cur ? G(ex, 0x58) : G(ex, 0x5c), dt));
  const uint32_t exertion = (f770 & 8) ? 3 : ((trk[0x76f] & 0x20) || in.webSwingMode3) ? 2 : 1;
  h.AudioUpdate(G(trk, 0x408), G(trk, 0x338), exertion);
}

// 0xf376e0: wall run time +0x128 and distance +0x12c (HTM +0x7d0 bit 2), the +0x3ec / +0x3f0 / +0x3f4 timers and
// the exertion time +0x400.
void WallRun(uint8_t* trk, FrameHost& h, const FrameIn& in) {
  const float dt = in.dt;
  const bool on = (U32(in.tm, 0x7d0) >> 2) & 1;
  S(trk, 0x128, on ? dt + G(trk, 0x128) : 0.0f);
  uint8_t& f = trk[0x76c];
  SetBit(f, 0x10, on);
  if (f & 0x10) {
    S(trk, 0x12c, Len(V(in.tm, 0x7a8)) * dt + G(trk, 0x12c));
    if (!(f & 0x20)) SetBit(f, 0x20, !h.SwingStateIsWallRunIdle());
  } else {
    f &= 0xdf;
    S(trk, 0x12c, 0.0f);
  }
  for (uint32_t off = 0x3ec; off <= 0x3f4; off += 4) S(trk, off, fmax_sse(G(trk, off) - dt, 0.0f));
  S(trk, 0x400, (trk[0x76f] & 0x20) ? dt + G(trk, 0x400) : 0.0f);
}

// 0xf33370(trk, show): +0x76e bit 2. Showing needs the debug byte .data 0x99c9701, 1 in the shipped image.
void WingsMesh(uint8_t* trk, FrameHost& h, bool show) {
  if (show == bool((trk[0x76e] >> 2) & 1)) return;
  h.WingsMesh(show);
  SetBit(trk[0x76e], 4, show);
}

}  // namespace

void WingsMeshRequest(uint8_t* trk, FrameHost& h, bool show, float delay) {
  if (!(delay < 0.0f || delay > 0.0f)) {
    WingsMesh(trk, h, show);
    S(trk, 0x30c, -1.0f);
    return;
  }
  SetBit(trk[0x76e], 2, show);
  S(trk, 0x30c, delay);
}

void SetTimer308(uint8_t* trk, float t) { S(trk, 0x308, t); }

void Frame(uint8_t* trk, FrameHost& h, TrackerHost& th, TimersHost& lock, const FrameIn& in) {
  const float dt = in.dt;
  h.Effects(dt);

  const float t3e8 = G(trk, 0x3e8);
  if (t3e8 > dt || !(dt >= 0.0f)) {
    S(trk, 0x3e8, t3e8 - dt);
  } else {
    S(trk, 0x3e8, 0.0f);
    if ((!(0.05f >= in.mover6dc) || ((U32(in.tm, 0x7d0) >> 11) & 1)) && !trk[0x146])
      SetFallMode(*reinterpret_cast<Tracker*>(trk), th, 3, 0, false);
  }

  UpdateAudio(trk, h, in);
  Timers(trk, lock, in.cacheA0, dt);
  WallRun(trk, h, in);

  if (h.TmStateIsBeamEnter() && !((U32(in.tm, 0x7d0) >> 20) & 1)) trk[0x1bc] = 0;
  SetBit(trk[0x771], 1, h.JumpLocalDive());
  h.Charge(dt);

  S(trk, 0x308, G(trk, 0x308) - dt);
  const float wings = G(trk, 0x30c);
  if (wings > 0.0f) {
    const bool show = (trk[0x76e] >> 1) & 1;
    bool done = true;
    if (bool((trk[0x76e] >> 2) & 1) != show) {
      S(trk, 0x30c, wings - dt);
      done = !(wings - dt > 0.0f);
      if (done) WingsMesh(trk, h, show);
    }
    if (done) S(trk, 0x30c, -1.0f);
  }

  float hold = G(trk, 0x328);
  if (hold > 0.0f) {
    hold = in.cache128 ? fmax_sse(hold - dt, 0.0f) : 0.0f;
    S(trk, 0x328, hold);
  }
  const bool held = hold > 1e-4f;
  if (held != bool((trk[0x76e] >> 3) & 1)) {
    if (held) lock.LockAdd(0x2a);
    else lock.LockRelease(0x2a);
    SetBit(trk[0x76e], 8, held);
  }

  if (G(in.tm, 0x7d4) > 0.5f) {
    const Vec3 s = V(in.tm, 0x760);
    const Mat3 b = BasisFromDirY(Vec3{0.0f, 1.0f, 0.0f}, h.CameraZ());
    const sf x = sf(s.x), y = sf(s.y), z = sf(s.z);
    const sf ox = (y * b.r[0].y + sf(b.r[0].x) * x) + z * b.r[0].z;
    const sf oy = (sf(b.r[1].x) * x + y * b.r[1].y) + z * b.r[1].z;
    const sf oz = (sf(b.r[2].x) * x + y * b.r[2].y) + z * b.r[2].z;
    S(trk, 0x3a0, float(ox));
    S(trk, 0x3a4, float(oy));
    S(trk, 0x3a8, float(oz));
  }
}

}  // namespace msm2::tracker
