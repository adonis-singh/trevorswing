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
  wr<uint64_t>(c, kTrackPitch, 0);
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
  wr<float>(c, kTrackPitch, ExpDecay(rd<float>(c, kTrackPitch), 0.0f, gain, dt));
  wr<float>(c, kTrackYaw, ExpDecay(rd<float>(c, kTrackYaw), 0.0f, gain, dt));
  if (c[kJointState] != 0) {
    FovUpdate(c, dt, in, e);
    return;
  }
  const float roll = ExpDecay(rd<float>(c, kRoll), 0.0f, rd<float>(c, kRollGain), dt);
  wr<float>(c, kRoll, roll);
  const auto returned = [](float v) { return !(Abs(v) >= kEps); };  // vcomiss |v|, 1e-4; jae: not returned
  const bool settled = returned(rd<float>(c, kTrackYaw)) && returned(rd<float>(c, kTrackPitch)) && returned(roll);
  if (FovUpdate(c, dt, in, e) && settled) Reset(c, e);
}

void End(uint8_t* c, Env& e) {
  wr<uint32_t>(c, kMove, 0);
  SetState(c, kJointState, 0, e);
}

float Lens(const uint8_t* c, float base) { return base + rd<float>(c, kFov); }

}  // namespace msm2::hitfx
