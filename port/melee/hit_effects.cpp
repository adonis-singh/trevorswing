// The melee impact's vibration and camera shake words and Camera2::CombatCameraHitEffects (msm2/hit_effects.h, docs/re/hit-effects.md). Every
// comparison follows the instruction the exe uses (vcomiss with jb / jae / ja / jbe: an unordered compare sets CF and ZF); the oracle
// tests/melee/hit_effects_oracle.cpp checks the words against the exe.
#include "msm2/hit_effects.h"

#include <cstring>

#include "msm2/math.h"

namespace msm2::hitfx {

namespace {
template <class T> T rd(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void wr(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

constexpr float kEps = __builtin_bit_cast(float, 0x38d1b717u);       // .rdata 0x52f7dd4: 0.0001
constexpr float kDegToRad = __builtin_bit_cast(float, 0x3c8efa35u);  // .rdata 0x52f850c: 0.0174533
constexpr float kFovGain = -20.0f;                                   // .rdata 0x52fc0c4
constexpr float kIdleGain = -2.0f;                                   // .rdata 0x530d7d0
inline float Abs(float v) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, v) & 0x7fffffffu); }  // vandps 0x52f5ab0

// 0x3676910 on the StateValue at c + off: {u8 value, u8 previous, u8 flags, f32 time at +4}.
void SetState(uint8_t* c, size_t off, uint8_t v, Env& e) {
  const float t = e.Clock(c[off + 2]);
  if (c[off] != v) c[off + 1] = c[off];
  c[off + 2] |= 1;
  wr<float>(c, off + 4, t);
  c[off] = v;
}
// 0x3676890: max(now - since, 0).
float Elapsed(const uint8_t* c, size_t off, Env& e) { return fmax_sse(e.Clock(c[off + 2]) - rd<float>(c, off + 4), 0.0f); }
}  // namespace

Receiver GateReceiver(const Gate& g) {
  if (!g.enabled) return Receiver::None;
  if (g.ownerLocalHero) return g.owner ? Receiver::Owner : Receiver::None;
  return g.target && g.targetLocalHero ? Receiver::Target : Receiver::None;
}

Vibration ImpactVibration(const Gate& g, const uint8_t* payload, const uint8_t* def) {
  Vibration v;
  const Receiver r = GateReceiver(g);
  if (r == Receiver::None) return v;
  if (payload && payload[0xc8] != 0) {
    v.level = rd<uint32_t>(payload, 0xcc);
  } else {
    v.moveRead = true;
    if (!def) return v;
    v.level = rd<uint32_t>(def, 0x420);
  }
  if (v.level != 0) v.to = r;
  return v;
}

Shake ImpactShake(const Gate& g, const uint8_t* payload) {
  Shake s;
  if (GateReceiver(g) == Receiver::None || !payload) return s;
  s.spawn = true;
  s.asset = rd<uint64_t>(payload, 0xdc);
  if (int64_t(s.asset) >= 0) {
    const uint32_t level = rd<uint32_t>(payload, 0x4c);
    if (level >= 1 && level <= 4) s.level = level, s.asset = 0;
  }
  return s;
}

const FovEntry* Fov(const Config& c, uint32_t name) {
  if (name == 0) return nullptr;
  for (const FovEntry& e : c.fov)
    if (e.name == name) return &e;
  return nullptr;
}

const JointEntry* Joint(const Config& c, uint32_t name) {
  if (name == 0) return nullptr;
  for (const JointEntry& e : c.joint)
    if (e.name == name) return &e;
  return nullptr;
}

void MoveStart(uint8_t* c, const Config& cfg, uint32_t move, const uint8_t* def, uint64_t selector, uint32_t popUp, uint32_t comboEnder, StartIn* in) {
  wr<uint32_t>(c, kMove, move);
  const uint8_t* cam = def + 0x348;
  in->fovLevel = cam[0x28] ? rd<int32_t>(cam, 0x2c) : -1;   // OverrideImpactFOV, FOVLevel
  in->rollLevel = cam[0x30] ? rd<int32_t>(cam, 0x34) : -1;  // OverrideImpactRoll, RollLevel
  in->jointLevel = cam[0x38] ? in->rollLevel : 0;           // EnableCameraJointTracking: cmovne r15d, esi
  const uint32_t name = rd<uint32_t>(def, 0x34);
  const FovEntry* f = Fov(cfg, name);
  if (!f && ((selector >> 9) & 1)) f = Fov(cfg, popUp);
  if (!f && ((selector >> 3) & 1)) f = Fov(cfg, comboEnder);
  in->fovEntry = f;
  in->jointEntry = Joint(cfg, name);
  in->fromMove = true;
}

void Start(uint8_t* c, const Config& cfg, const StartIn& in, Env& e) {
  wr<uint32_t>(c, kAnimController, in.animController);
  float time = -1.0f;  // .rdata 0x52f5cbc
  int32_t level = -1;
  uint32_t name = in.fromMove ? 0 : in.clipName;
  if (in.trackEvent) {
    if (in.useNamedEntry) name = in.trackName ? in.trackName : in.clipName;
    else level = in.trackLevel;
    time = in.eventTime;
  } else if (in.impactEvent) {
    if (in.impactPayload) level = in.impactLevel;
    time = in.eventTime;
  }
  std::memset(c + 0x7c, 0, 0xae - 0x7c);  // the joint tracking's samples +0x7c .. +0xad
  wr<uint32_t>(c, kClip, in.clipId);
  wr<uint32_t>(c, kNode, in.cameraNode);
  wr<float>(c, kImpactTime, time);

  // The named entry of a level, of the clip's event, or none: 0x9d39c5.
  const auto pick = [&](int32_t arg, uint32_t* hash) {
    if (arg != -1) *hash = in.levelName[arg];
    else if (level != -1) *hash = in.levelName[level];
    else if (name != 0) *hash = name;
    else return false;
    return true;
  };

  const FovEntry* f = in.fovEntry;
  if (!f && in.fovLevel != 0) {
    uint32_t h;
    if (pick(in.fovLevel, &h)) f = Fov(cfg, h);
  }
  if (f && !(time < 0.0f) && time == time) {  // vcomiss time, 0; jb: below or unordered leaves
    wr<uint32_t>(c, kFovName, f->name);
    float to = kDegToRad * f->change;
    wr<float>(c, kFovTo, to);
    wr<uint32_t>(c, kFovFrom, rd<uint32_t>(c, kFov));
    wr<float>(c, kPhase, 1.0f);
    wr<float>(c, kBlendIn, f->custom ? f->blendIn : cfg.blendIn);
    wr<float>(c, kBlendOut, f->custom ? f->blendOut : cfg.blendOut);
    wr<float>(c, kRelStart, f->custom ? f->relStart : cfg.relStart);
    wr<float>(c, kRelEnd, f->custom ? f->relEnd : cfg.relEnd);
    if (!(to >= 0.0f) && in.mover) {  // vcomiss to, 0; jae skips: a narrower lens (or NaN) is phased out near the hero
      const float u = Ramp(in.distance, cfg.phaseStart, cfg.phaseFull - kEps);
      const float phase = u * (cfg.phasePercent - 1.0f) + 1.0f;
      wr<float>(c, kPhase, phase);
      wr<float>(c, kFovTo, phase * rd<float>(c, kFovTo));
    }
  } else {
    wr<uint32_t>(c, kFovFrom, rd<uint32_t>(c, kFov));
    wr<uint32_t>(c, kFovTo, 0);
  }
  if (in.fovOn) SetState(c, kFovState, 1, e);

  const JointEntry* j = in.jointEntry;
  if (!j && in.jointLevel != 0) {
    uint32_t h;
    if (pick(in.jointLevel, &h)) j = Joint(cfg, h);
  }
  if (j) {
    wr<uint32_t>(c, kJointName, j->name);
    wr<float>(c, kYawScale, j->yaw);
    wr<float>(c, kPitchScale, j->pitch);
    c[0xae] = j->cameraSpace;
    wr<uint32_t>(c, kRollName, j->name);
    wr<float>(c, kRollScale, j->roll);
    wr<float>(c, kMaxRoll, kDegToRad * j->maxRoll);
    if (j->overrideReset) {
      wr<float>(c, kTrackGain, -Abs(j->resetGain));  // vandps, vxorps: -|x|
      wr<float>(c, kRollGain, -Abs(j->resetRollGain));
    } else {
      wr<float>(c, kTrackGain, cfg.resetGain);
      wr<float>(c, kRollGain, cfg.resetRollGain);
    }
    if (in.jointOn) SetState(c, kJointState, 2, e);
  } else {
    wr<uint32_t>(c, kJointName, 0);
    wr<uint64_t>(c, kYawScale, 0);
    wr<uint32_t>(c, kRollName, 0);
    wr<uint64_t>(c, kRollScale, 0);
  }
  if (!in.jointEntry) {
    if (in.rollLevel == 0) {
      wr<uint32_t>(c, kRollName, 0);
      wr<uint64_t>(c, kRollScale, 0);
    } else if (in.rollLevel != -1) {
      if (const JointEntry* r = Joint(cfg, in.levelName[in.rollLevel])) {
        wr<uint32_t>(c, kRollName, r->name);
        wr<float>(c, kRollScale, r->roll);
        wr<float>(c, kMaxRoll, kDegToRad * r->maxRoll);
      }
    }
  }
  if (!in.rollOn) wr<uint32_t>(c, kRollScale, 0);
}

bool FovUpdate(uint8_t* c, float dt, const UpdateIn& in, Env& e) {
  if (!in.hasConfig) return false;
  bool idle = c[kFovState] == 0 || !in.clip;
  if (!idle && in.context && in.contextCustom != 0) {
    wr<uint32_t>(c, kFovTo, 0);
    SetState(c, kFovState, 0, e);
    idle = true;
  }
  if (idle) {
    const float v = ExpDecay(rd<float>(c, kFov), 0.0f, kIdleGain, dt);
    wr<float>(c, kFov, v);
    return !(Abs(v) > kEps);  // vcomiss |v|, 1e-4; setbe
  }
  const float t = in.clipTime;
  const float from = rd<float>(c, kFovFrom), out = rd<float>(c, kBlendOut), to = rd<float>(c, kFovTo);
  float target = from;
  bool third = true;  // the code at 0x9d41fc runs
  const uint8_t state = c[kFovState];
  if (uint8_t(state - 1) <= 1) {
    third = false;
    const float impact = rd<float>(c, kImpactTime);
    const float start = fmax_sse(impact + rd<float>(c, kRelStart), 0.0f);
    const float end = start + rd<float>(c, kBlendIn);
    if (t < start || t != t || start != start) {  // vcomiss t, start; jb
    } else if (!(t > end)) {                      // vcomiss t, end; ja leaves
      target = Ramp(t, start, end) * (to - from) + from;
    } else if (t < impact + rd<float>(c, kRelEnd) || impact + rd<float>(c, kRelEnd) != impact + rd<float>(c, kRelEnd)) {  // jae leaves
      if (state != 2) SetState(c, kFovState, 2, e);
      target = to;
    } else {
      SetState(c, kFovState, 3, e);
      third = true;
    }
  }
  if (third) {
    target = 0.0f;
    if (c[kFovState] == 3) {
      const float age = Elapsed(c, kFovState, e);
      if (!(age > out)) {  // vcomiss age, out; jbe
        const float u = Ramp(age, 0.0f, out);
        const float s = ((u * 6.0f - 15.0f) * u + 10.0f) * u * (u * u);  // .rdata 0x5308310, 0x5307108, 0x52f9bec
        target = (1.0f - s) * to;
      } else {
        SetState(c, kFovState, 0, e);
      }
    }
  }
  wr<float>(c, kFov, ExpDecay(rd<float>(c, kFov), target, kFovGain, dt));
  return false;
}

void Reset(uint8_t* c, Env& e) {
  std::memset(c + 0x74, 0, 0xac - 0x74);
  wr<uint64_t>(c, kTrackYaw, 0);
  wr<uint64_t>(c, kYawScale, 0);
  wr<uint16_t>(c, 0xac, 0);
  c[kTrackHold] = 0;
  c[0xae] = 0;
  SetState(c, kJointState, 0, e);
  wr<float>(c, kImpactTime, -1.0f);
  wr<uint32_t>(c, kFovName, 0);
  std::memset(c + kFov, 0, kPhase - kFov);
  wr<float>(c, kPhase, 1.0f);
  SetState(c, kFovState, 0, e);
  wr<uint64_t>(c, kRollName, 0);
  wr<uint64_t>(c, kRollScale, 0);
  wr<uint32_t>(c, kTrackGain, 0);
  wr<uint32_t>(c, kRollGain, 0);
}

void Update(uint8_t* c, float dt, const UpdateIn& in, Env& e) {
  if (!in.clip || ((in.clipFlags >> 21) & 1)) {
    SetState(c, kJointState, 0, e);
    SetState(c, kFovState, 0, e);
  }
  if (!in.hasConfig || c[kTrackHold] != 0) {
    FovUpdate(c, dt, in, e);
    return;
  }
  const float gain = rd<float>(c, kTrackGain);
  wr<float>(c, kTrackYaw, ExpDecay(rd<float>(c, kTrackYaw), 0.0f, gain, dt));
  wr<float>(c, kTrackPitch, ExpDecay(rd<float>(c, kTrackPitch), 0.0f, gain, dt));
  if (c[kJointState] != 0) {
    FovUpdate(c, dt, in, e);
    return;
  }
  const float roll = ExpDecay(rd<float>(c, kRoll), 0.0f, rd<float>(c, kRollGain), dt);
  wr<float>(c, kRoll, roll);
  const auto returned = [](float v) { return !(Abs(v) >= kEps); };  // vcomiss |v|, 1e-4; jae: not returned
  const bool settled = returned(rd<float>(c, kTrackPitch)) && returned(rd<float>(c, kTrackYaw)) && returned(roll);
  if (FovUpdate(c, dt, in, e) && settled) Reset(c, e);
}

void End(uint8_t* c, Env& e) {
  wr<uint32_t>(c, kMove, 0);
  SetState(c, kJointState, 0, e);
}

float Lens(const uint8_t* c, float base) { return base + rd<float>(c, kFov); }

// ---- joint tracking and roll -----------------------------------------------------------------------------------------------------------------------
namespace {
// vmaxss / vminss dst, a, b: the second operand when either is NaN or both are equal.
inline sf MaxSS(sf a, sf b) { return float(a) > float(b) ? a : b; }
inline sf MinSS(sf a, sf b) { return float(a) < float(b) ? a : b; }
inline sf Neg(sf v) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, float(v)) ^ 0x80000000u); }  // vxorps 0x52f8d60
// The angle differences wrap as x - floor(x / 2pi + 0.5) * 2pi (.rdata 0x52fb118, 0x52f7df0, 0x5308778; vroundss mode 1): WrapPi.
inline sf Wrap(sf x) { return WrapPi(float(x)); }
}  // namespace

void Track(uint8_t* c, const TrackIn& in) {
  wr<uint64_t>(c, kStep, 0);
  wr<uint32_t>(c, kStep + 8, 0);
  if (!in.clip || c[kJointState] == 0) return;
  c[kTrackHold] = uint8_t((in.animFlags >> 12) & 1);
  const sf x = in.joint.x, y = in.joint.y, z = in.joint.z;
  Mat4 a = QuatToMat4(in.qa), b = QuatToMat4(in.qb);
  a.r[3] = {in.pa.x, in.pa.y, in.pa.z, 1.0f};
  b.r[3] = {in.pb.x, in.pb.y, in.pb.z, 1.0f};
  const Mat4 p = Mul(a, b);
  // The joint through p's rotation (the translation is added and taken off again).
  const sf cy = ((y * sf(p.r[1].y) + x * sf(p.r[0].y)) + (z * sf(p.r[2].y) + sf(p.r[3].y))) - sf(p.r[3].y);
  const sf cz = ((y * sf(p.r[1].z) + x * sf(p.r[0].z)) + (z * sf(p.r[2].z) + sf(p.r[3].z))) - sf(p.r[3].z);
  const sf cx = ((y * sf(p.r[1].x) + x * sf(p.r[0].x)) + (z * sf(p.r[2].x) + sf(p.r[3].x))) - sf(p.r[3].x);
  wr<float>(c, kSample, float(cx));
  wr<float>(c, kSample + 4, float(cy));
  wr<float>(c, kSample + 8, float(cz));
  wr<float>(c, kJoint, in.joint.x);
  wr<float>(c, kJoint + 4, in.joint.y);
  wr<float>(c, kJoint + 8, in.joint.z);
  if (c[kSampled] == 0) {
    std::memcpy(c + kSampleLast, c + kSample, 12);
    c[kStepSet] = 0;
    c[kSampled] = 1;
    return;
  }
  const sf dx = cx - sf(rd<float>(c, kSampleLast)), dy = cy - sf(rd<float>(c, kSampleLast + 4)), dz = cz - sf(rd<float>(c, kSampleLast + 8));
  const Mat4 i = InverseAffine(p);
  const sf sy = (dy * sf(i.r[1].y) + dx * sf(i.r[0].y)) + dz * sf(i.r[2].y);
  const sf sz = (dy * sf(i.r[1].z) + dx * sf(i.r[0].z)) + dz * sf(i.r[2].z);
  const sf sx = (dy * sf(i.r[1].x) + dx * sf(i.r[0].x)) + dz * sf(i.r[2].x);
  wr<float>(c, kStep, float(sx));
  wr<float>(c, kStep + 4, float(sy));
  wr<float>(c, kStep + 8, float(sz));
  std::memcpy(c + kSampleLast, c + kSample, 12);
  const float small = __builtin_bit_cast(float, 0x3c23d70au);  // .rdata 0x5301270: 0.01
  c[kStepSet] = Abs(float(sx)) > small || Abs(float(sy)) > small || Abs(float(sz)) > small;
}

void Solve(uint8_t* c, const Config& cfg, float dt, const SolveIn& in) {
  if (!in.node || !(dt > 0.0f) || c[kStepSet] == 0) return;  // vcomiss dt, 0; jbe
  c[kStepSet] = 0;
  const sf px = rd<float>(c, kJoint), py = rd<float>(c, kJoint + 4), pz = rd<float>(c, kJoint + 8);
  const sf ex = rd<float>(c, kStep), ey = rd<float>(c, kStep + 4), ez = rd<float>(c, kStep + 8);
  const Mat4& h = in.hero;
  // The joint and its step in the world.
  const sf wx = (sf(h.r[1].x) * py + sf(h.r[0].x) * px) + (sf(h.r[2].x) * pz + sf(h.r[3].x));
  const sf wy = (sf(h.r[1].y) * py + sf(h.r[0].y) * px) + (sf(h.r[2].y) * pz + sf(h.r[3].y));
  const sf wz = (sf(h.r[1].z) * py + sf(h.r[0].z) * px) + (sf(h.r[2].z) * pz + sf(h.r[3].z));
  const sf gx = (sf(h.r[0].x) * ex + sf(h.r[1].x) * ey) + sf(h.r[2].x) * ez;
  const sf gy = (sf(h.r[0].y) * ex + sf(h.r[1].y) * ey) + sf(h.r[2].y) * ez;
  const sf gz = (sf(h.r[0].z) * ex + sf(h.r[1].z) * ey) + sf(h.r[2].z) * ez;
  const sf minDistance = cfg.minDistance;
  sf yaw, pitch;
  if (c[kCameraSpace] != 0) {
    // In the camera's frame, the camera pulled back along its Z row until the joint is minDistance ahead.
    Mat4 m = in.camera;
    const sf fx = m.r[2].x, fy = m.r[2].y, fz = m.r[2].z;
    const sf ahead = ((wx - sf(m.r[3].x)) * fx + (wy - sf(m.r[3].y)) * fy) + (wz - sf(m.r[3].z)) * fz;
    if (!(float(ahead) >= float(minDistance))) {
      const sf k = minDistance - ahead;
      m.r[3] = {float(sf(m.r[3].x) - fx * k), float(sf(m.r[3].y) - fy * k), float(sf(m.r[3].z) - fz * k), 1.0f};
    }
    const Mat4 i = InverseAffine(m);
    const sf lx = (wx * sf(i.r[0].x) + wy * sf(i.r[1].x)) + (wz * sf(i.r[2].x) + sf(i.r[3].x));
    const sf ly = (wx * sf(i.r[0].y) + wy * sf(i.r[1].y)) + (wz * sf(i.r[2].y) + sf(i.r[3].y));
    const sf lz = (wx * sf(i.r[0].z) + wy * sf(i.r[1].z)) + (sf(i.r[2].z) * wz + sf(i.r[3].z));
    const sf qx = lx - ((sf(i.r[1].x) * gy + sf(i.r[0].x) * gx) + gz * sf(i.r[2].x));
    const sf qy = ly - ((sf(i.r[0].y) * gx + sf(i.r[1].y) * gy) + gz * sf(i.r[2].y));
    const sf qz = lz - ((sf(i.r[0].z) * gx + sf(i.r[1].z) * gy) + sf(i.r[2].z) * gz);
    const sf a1 = Atan2(float(lx), float(lz));
    const sf e1 = NegElev({float(lx), float(ly), float(lz)});
    const sf a0 = Atan2(float(qx), float(qz));
    yaw = Wrap(a1 - a0);
    const sf e0 = NegElev({float(qx), float(qy), float(qz)});
    pitch = Wrap(e1 - e0);
  } else {
    // In a level frame at the camera (0x311dec0 with +Y and the camera's Z row): the step's part along +Y is the pitch, the rest the yaw.
    const Mat3 basis = BasisFromDirY({0.0f, 1.0f, 0.0f}, {in.camera.r[2].x, in.camera.r[2].y, in.camera.r[2].z});
    sf ox = in.camera.r[3].x, oy = in.camera.r[3].y, oz = in.camera.r[3].z;
    const sf fx = basis.r[2].x, fy = basis.r[2].y, fz = basis.r[2].z;
    const sf ahead = ((wy - oy) * fy + (wx - ox) * fx) + (wz - oz) * fz;
    if (!(float(ahead) >= float(minDistance))) {
      const sf k = minDistance - ahead;
      ox = ox - fx * k;
      oz = oz - fz * k;
      oy = oy - fy * k;
    }
    const sf ry = wy - oy, rz = wz - oz, rx = wx - ox;
    const sf ux = basis.r[1].x, uy = basis.r[1].y, uz = basis.r[1].z;
    const sf s = (uy * sf(in.camera.r[1].y) + ux * sf(in.camera.r[1].x)) + uz * sf(in.camera.r[1].z);
    const sf t = (ux * gx + uy * gy) + uz * gz;
    const sf vy = uy * t, vx = ux * t, vz = uz * t;
    const Vec3 before{float(rx - vx * s), float(ry - vy * s), float(rz - vz * s)};
    const sf e1 = NegElev({float(rx), float(ry), float(rz)});
    const sf e0 = NegElev(before);
    pitch = Wrap(e1 - e0);
    const sf hx = (gx - vx) * s, hz = (gz - vz) * s;
    const sf bz = rz - hz, bx = rx - hx;
    const sf a1 = Atan2(float(rx), float(rz));
    const sf a0 = Atan2(float(bx), float(bz));
    yaw = Wrap(a1 - a0);
  }
  const sf limit = sf(dt) * sf(cfg.maxDegreesPerFrame) * sf(__builtin_bit_cast(float, 0x3f060a92u));  // .rdata 0x532508c: 0.523599
  const sf low = Neg(limit);
  const sf turned = MinSS(MaxSS(yaw * sf(rd<float>(c, kYawScale)), low), limit);
  wr<float>(c, kTrackYaw, float(turned + sf(rd<float>(c, kTrackYaw))));
  const sf tilted = MinSS(MaxSS(pitch * sf(rd<float>(c, kPitchScale)), low), limit);
  wr<float>(c, kTrackPitch, float(tilted + sf(rd<float>(c, kTrackPitch))));
  if (c[kTrackHold] != 0) return;
  // The roll leans against the yaw's speed.
  const sf maxRoll = rd<float>(c, kMaxRoll);
  const sf lean = turned / sf(dt) * sf(cfg.yawSpeedToRoll) * sf(rd<float>(c, kRollScale));
  const sf target = MinSS(maxRoll, MaxSS(Neg(lean), Neg(maxRoll)));
  wr<float>(c, kRoll, ExpDecay(rd<float>(c, kRoll), float(target), float(Neg(sf(Abs(cfg.resetRollGain)))), dt));
}

Mat3 TurnY(const Mat3& m, float angle) {
  float sn, cs;
  SinCos(&sn, &cs, angle);
  const sf s = sn, k = cs;
  Mat3 out;
  for (int r = 0; r < 3; r++) {
    out.r[r].z = float(k * sf(m.r[r].z) - s * sf(m.r[r].x));
    out.r[r].x = float(k * sf(m.r[r].x) + s * sf(m.r[r].z));
    out.r[r].y = m.r[r].y;
  }
  return out;
}

Mat3 TurnAxis(const Mat3& m, const Vec3& axis, float angle) {
  const Vec3 n = Norm(axis);
  float sn, cs;
  SinCos(&sn, &cs, angle);
  const sf s = sn, k = cs, nx = n.x, ny = n.y, nz = n.z;
  const sf rest = sf(1.0f) - k;
  Mat3 out;
  for (int r = 0; r < 3; r++) {
    const sf vx = m.r[r].x, vy = m.r[r].y, vz = m.r[r].z;
    const sf cx = vz * ny - vy * nz, cy = vx * nz - vz * nx, cz = vy * nx - vx * ny;
    const sf along = rest * ((vx * nx + vy * ny) + vz * nz);
    if (r == 0) {
      out.r[r] = {float((cx * s + vx * k) + nx * along), float((cy * s + vy * k) + along * ny), float((cz * s + vz * k) + nz * along)};
    } else {
      out.r[r] = {float(nx * along + (cx * s + vx * k)), float(along * ny + (cy * s + vy * k)), float(nz * along + (cz * s + vz * k))};
    }
  }
  return out;
}

Mat4 Turn(uint8_t* c, const Config& cfg, float dt, const SolveIn& in) {
  Solve(c, cfg, dt, in);
  Mat3 r;
  for (int i = 0; i < 3; i++) r.r[i] = {in.camera.r[i].x, in.camera.r[i].y, in.camera.r[i].z};
  r = TurnY(r, rd<float>(c, kTrackYaw));
  r = TurnAxis(r, r.r[0], rd<float>(c, kTrackPitch));
  r = TurnAxis(r, r.r[2], rd<float>(c, kRoll));
  Mat4 out;
  for (int i = 0; i < 3; i++) out.r[i] = {r.r[i].x, r.r[i].y, r.r[i].z, 0.0f};
  out.r[3] = {in.camera.r[3].x, in.camera.r[3].y, in.camera.r[3].z, 1.0f};
  return out;
}

}  // namespace msm2::hitfx
