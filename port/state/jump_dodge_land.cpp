#include "msm2/state_jump_dodge_land.h"
#include <cstring>

namespace msm2::state {

void JumpDodgeLandProcOnEnter(JumpDodgeLandProc &p,
                              const JumpDodgeLandRequest &data,
                              JumpDodgeLandProcEnv &e) {
  p.type = data.type;
  p.anim = data.clip;
  p.target = e.HandleValue(data.handle40);
  p.focusTarget = data.f69[0];
  p.activeTarget = 0;
  e.IdleOnEnter(data);
  if (auto *t = e.Traversal2d8())
    std::memset(t + 0x240, 0, 4);
  e.ActorAnim(e.Anim(p.idle.mode));
  e.SetMacro(0x40);
  e.MoverLimits(-8, -10, FloatFromBits(0x40490fdb));
  if (data.f69[1]) {
    const uint32_t anim = e.Layer0Class();
    const uint32_t self = e.ComponentHandle();
    const uint64_t entity = e.Entity(p.target);
    p.activeTarget = e.TargetStart(entity, self, anim);
  }
  if (p.focusTarget)
    e.TargetFocus(p.target);
}

void JumpDodgeLandProcOnExit(JumpDodgeLandProc &p, JumpDodgeLandProcEnv &e) {
  e.IdleOnExit();
  e.ClearMacro(0x40);
  e.DodgeContinue();
  if (const uint64_t entity = e.Entity(p.target)) {
    if (auto *target = e.TargetComponent(entity)) {
      uint32_t flags;
      std::memcpy(&flags, target + 0x108, 4);
      flags &= ~0x200u;
      std::memcpy(target + 0x108, &flags, 4);
      e.TargetMode(target, 2);
    }
  }
  if (p.focusTarget && e.HasTargetControl())
    e.TargetUnfocus();
  if (p.activeTarget && e.HasTargetControl())
    e.TargetEnd();
}

uint32_t JumpDodgeLandProcAnim(const JumpDodgeLandProc &p,
                               JumpDodgeLandProcEnv &e) {
  if (p.anim)
    return p.anim;
  if (p.type == 0x21)
    return 0x821d6807;
  uint32_t anim;
  std::memcpy(&anim, e.Entry(p.type).landAnimName + 12, 4);
  return anim;
}

void JumpDodgeLandDriverOnEnter(JumpDodgeLandDriver &d,
                                const JumpDodgeLandRequest &data,
                                JumpDodgeLandDriverEnv &e) {
  e.IdleOnEnter(data);
  d.f1cc = 0;
  d.type = data.type;
  d.dir = data.dir;
  std::memcpy(&d.align, data.align, sizeof d.align);
  d.alignOn = 1;
  d.hold = reinterpret_cast<const uint8_t *>(&e.Entry(data.type))[0x19];
  if (const uint64_t entity = e.ResolveEntity(data.handle40))
    e.AimTarget(entity);
}

bool JumpDodgeLandDriverCheck(const JumpDodgeLandDriver &d,
                              JumpDodgeLandDriverEnv &e) {
  const float time = e.GraphTime();
  // COMISS/JAE: unordered time also holds the land animation.
  const bool held = d.hold && !(sf(time) >= sf(d.landEnd));
  return e.BeamMove() ||
         e.AnimTransition(d.window, held ? 0xfffffdfau : 0xffffffffu);
}

void JumpDodgeLandDriverOnExit(JumpDodgeLandDriverEnv &e) {
  e.IdleOnExit();
  e.EndCache208();
  e.ReleaseAim();
  if (auto *c = e.Mark138())
    c[0x1000c] &= ~1u;
}

void JumpDodgeLandDriverMotion(const JumpDodgeLandDriver &d,
                               JumpDodgeLandDriverEnv &e) {
  const auto *actor = e.ActorMatrix();
  const Mat4 identity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  const Mat4 &a = actor ? *actor : identity;
  const RootMotion root = e.FrameRoot();
  Vec3 facing = Rotate({a.r[2].x, a.r[2].y, a.r[2].z}, root.rot);
  const auto &t = root.disp;
  Vec3 motion{
      float((sf(a.r[1].x) * t.y + sf(a.r[0].x) * t.x) + sf(a.r[2].x) * t.z),
      float((sf(a.r[1].y) * t.y + sf(a.r[0].y) * t.x) + sf(a.r[2].y) * t.z),
      float((sf(a.r[1].z) * t.y + sf(a.r[0].z) * t.x) + sf(a.r[2].z) * t.z)};
  if (d.alignOn && (fabs_bits(sf(d.align.x)) > sf(0.0001f) ||
                    fabs_bits(sf(d.align.y)) > sf(0.0001f) ||
                    fabs_bits(sf(d.align.z)) > sf(0.0001f) ||
                    fabs_bits(sf(d.align.w)) > sf(1.0001f)))
    facing = RotateInverse(facing, d.align);
  e.DropoffClamp(motion);
  if (e.MotionBlocked())
    motion = {};
  const int32_t facingIndex = e.MessageField(0xb37847ee);
  e.MessageSet(facingIndex, facing);
  const int32_t motionIndex = e.MessageField(0xcb86ef8f);
  e.MessageSet(motionIndex, motion);
}

void JumpDodgeLandInitWindow(JumpDodgeLandDriver &d) {
  TransitionWindowInit(d.window, FloatFromBits(0x7149f2ca));
  d.window.lockFrom = d.window.lockTo = d.window.combo = -1;
}

void JumpDodgeLandLoadWindow(JumpDodgeLandDriver &d, JumpDodgeLandFrameEnv &e) {
  if (d.f1cc)
    return;
  e.FillWindow(d.window);
  d.landEnd = e.ActorValue(0xad0aa0d9);
  // COMISS/JAE preserves nonnegative values; unordered also uses clip length.
  if (!(sf(d.landEnd) >= sf(0)))
    d.landEnd = e.LayerLength();
}

void JumpDodgeLandPhaseA(JumpDodgeLandDriver &d, float dt, float minTime,
                         JumpDodgeLandFrameEnv &e) {
  e.SetMinTime(minTime);
  JumpDodgeLandLoadWindow(d, e);
  e.IdlePhaseA(dt);
  d.alignOn = 0;
}

void JumpDodgeLandBatchA(JumpDodgeLandDriver &d, float dt, float minTime,
                         JumpDodgeLandFrameEnv &e) {
  const uint8_t active = d.idle.base[0x25];
  if ((active & 3) != 1)
    return;
  float scale;
  std::memcpy(&scale, d.idle.base + 0x18, 4);
  JumpDodgeLandPhaseA(d, float(sf(dt) * scale), minTime, e);
}

void JumpDodgeLandBatchB(JumpDodgeLandDriver &d, float dt,
                         JumpDodgeLandFrameEnv &e) {
  const uint8_t active = d.idle.base[0x25];
  if ((active & 3) != 1)
    return;
  float scale;
  std::memcpy(&scale, d.idle.base + 0x18, 4);
  e.IdlePhaseB(float(sf(dt) * scale));
}

} // namespace msm2::state
