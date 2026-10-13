// How Camera2::CombatCameraMover starts (msm2/combat_enter.h, docs/re/combat-camera.md section 7d). Every comparison follows the instruction the exe
// uses; tests/camera/combat_enter_oracle.cpp checks the words against the exe.
#include "msm2/combat_enter.h"

#include <cstring>

namespace msm2::combatcam {

namespace {
template <class T> T rd(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void wr(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
void zero(uint8_t* p, size_t off, size_t n) { std::memset(p + off, 0, n); }

constexpr float kDegToRad = __builtin_bit_cast(float, 0x3c8efa35u);  // .rdata 0x52f850c
constexpr float kFltMax = __builtin_bit_cast(float, 0x7f7fffffu);
}  // namespace

void Construct(uint8_t* m) {
  // Three asset references (pointer, entry, callback ids -1, a held byte): the config's and two more.
  for (size_t at : {size_t(0x3d8), size_t(0x3f8), size_t(0x418)}) {
    wr<uint64_t>(m, at, 0);
    wr<uint64_t>(m, at + 8, 0);
    wr<uint64_t>(m, at + 0x10, ~0ull);
    m[at + 0x18] = 0;
  }
  wr<int32_t>(m, kFramePointCount, 0);
  for (int i = 0; i < 32; i++) zero(m, kTargets + size_t(i) * 0x24, 0x22);  // the framing targets, but each one's last two bytes
  for (int i = 0; i < 32; i++) zero(m, kSources + size_t(i) * 0x14, 0x13);  // 0x991e00: the source list's entries, but each one's last byte
  wr<uint32_t>(m, kLastTarget, 0);
  wr<uint32_t>(m, kTargetActor, 0);
  wr<uint64_t>(m, 0xcd0, 0);
  for (int i = 0; i < 48; i++) wr<uint32_t>(m, 0xcd8 + 0x18c + size_t(i) * 4, 0xffff);  // 0x992140 on +0xcd8
  wr<uint32_t>(m, 0xcd8 + 0x270, 0);
  wr<uint32_t>(m, kTargetHold, 0);
  wr<uint32_t>(m, 0xf84, 0xffff);
  wr<uint32_t>(m, 0xf88, 0xffff);
  zero(m, kHeroGround, 0x1018 - kHeroGround);  // the twelve component handles +0xfec .. +0x1017
  wr<uint32_t>(m, 0x1084, 0);
  wr<uint32_t>(m, kCloseCount, 0);
}

void Init(uint8_t* m, const InitIn& in) {
  wr<uint64_t>(m, 0x3e8, ~0ull);
  wr<uint64_t>(m, kConfig, in.config);
  wr<uint64_t>(m, 0x408, ~0ull);
  wr<uint64_t>(m, 0x3f8, in.second);
  wr<uint64_t>(m, 0x428, ~0ull);
  wr<uint64_t>(m, 0x418, in.third);
  std::memcpy(m + kFrameMatrix, &in.actorMatrix, sizeof(Mat4));
  wr<Vec3>(m, kTarget, in.actorPosition);
  wr<Vec3>(m, kWanted, in.actorPosition);
  zero(m, kTrackOffset, 12);
  zero(m, kTurned, 12);
  wr<double>(m, kDistanceTime, -100.0);
  wr<uint64_t>(m, kZoomEntry, 0);
  wr<uint64_t>(m, kZoomSpeed, 0);
  wr<uint32_t>(m, kZoomName, 0);
  wr<float>(m, kHeldDistance, 5.0f);
  wr<float>(m, kHeldBlend, 5.0f);
  wr<float>(m, kFitDistance, 5.0f);
  wr<float>(m, kDistanceGain, -3.0f);
  wr<float>(m, kDistance, 5.0f);
  wr<float>(m, kDistanceGoal, 5.0f);
  wr<int32_t>(m, kDistanceDir, 0);
  m[kDistanceSnap] = 1;
  wr<double>(m, kTargetTime, 0.0);
  wr<uint64_t>(m, kTargetCount, 0);  // with +0xcbc
  wr<uint32_t>(m, kTargetAir, 0);
  wr<uint64_t>(m, kBoomOffset, 0);   // with +0x105c
  wr<uint64_t>(m, kBoomExtra, 0);    // with +0x1064
  wr<float>(m, kCollisionScale, 1.0f);
  wr<uint16_t>(m, kShortened, 0);    // with +0x1079
  wr<uint64_t>(m, kGroundY, 0);      // with +0xfcc
  wr<float>(m, kGroundOffset, 0.0f);
  wr<double>(m, kTargetStamp, 0.0);
  wr<double>(m, kLastTargetTime, 0.0);
  m[kCloseMode] = 0;
  wr<double>(m, kCloseModeStart, 0.0);
  wr<double>(m, kCloseModeEnd, 0.0);
  m[kFraming] = 1;
  wr<uint64_t>(m, kStickScale, 0x3f800000ull);  // 1.0, and +0xcd0 cleared
  m[0x1068] = 0;
  wr<uint32_t>(m, kSourceFrame, 0);
  wr<uint32_t>(m, kSourceCount, 0);
  wr<uint32_t>(m, kBlender, in.blender);
  wr<uint32_t>(m, kAutoRotate, in.autoRotate);
  wr<uint32_t>(m, kPreRotate, in.preRotate);
  wr<uint32_t>(m, kPivotBlend, in.pivotBlend);
  wr<uint32_t>(m, kOffsetComponent, in.offsetComponent);
  wr<uint32_t>(m, kFramer, in.framer);
  wr<uint32_t>(m, kHitEffects, in.hitEffects);
}

void Enter(uint8_t* m, const EnterIn& in, EnterWorld& world) {
  if (in.node && in.hero) {
    wr<uint32_t>(m, kHeroComponentA, in.heroHandles[0]);
    wr<uint32_t>(m, kHeroComponentB, in.heroHandles[1]);
    wr<uint32_t>(m, kHeroAttack, in.heroHandles[2]);
    wr<uint32_t>(m, kHeroStick, in.heroHandles[3]);
    wr<uint32_t>(m, kHeroGround, in.heroHandles[4]);
  } else {
    wr<uint32_t>(m, kHeroComponentA, 0);
    wr<uint64_t>(m, kHeroComponentB, 0);  // with +0x1000
    wr<uint32_t>(m, kHeroStick, 0);
    wr<uint32_t>(m, kHeroGround, 0);
  }
  m[kDistanceSnap] = 1;
  m[kSourcesOn] = 1;
  world.BlenderEnter(in.blending);
  world.Distance(m);
  world.PickZoom(m);
  wr<int32_t>(m, kDistanceDir, 0);
  wr<uint64_t>(m, kZoomSpeed, 0);
  world.ComponentsEnter(in.blending);
  if (in.blending) return;

  if (in.node) {
    world.CollisionSource(m);
    world.Pivot(m);
  }
  const uint32_t flags = in.request ? in.flags : 0;  // the exe reads the request's byte without a test where it has no camera left
  const bool own = (flags & 0x10) != 0;
  const Mat4 view = world.ViewMatrix(in.from && !own ? EnterWorld::kFrom : in.node && (flags & 2) ? EnterWorld::kNode : EnterWorld::kOwn);
  const Vec3 forward{view.r[2].x, view.r[2].y, view.r[2].z};
  const float yaw = Atan2(forward.x, forward.z);
  float pitch = NegElev(forward);
  const float idle = in.hero && in.stick ? in.stickIdle : 0.0f;
  if (idle > in.noTurnTime) {
    float lo = 0, hi = 0;
    world.PitchLimits(lo, hi);
    lo = kDegToRad * lo;
    hi = kDegToRad * hi;
    const float atLeast = lo > pitch ? lo : pitch;  // vmaxss: a NaN pitch stays
    pitch = atLeast < hi ? atLeast : hi;            // vminss
  }
  const float distance = rd<float>(m, kDistance), boom = rd<float>(m, kBoomOffset);
  const Vec3 d = FromYawNegPitch(yaw, pitch, 1.0f);
  const sf length = sf(boom) + distance;  // the operands' order as the exe has it: it is what a NaN of two keeps
  const Vec3 target = rd<Vec3>(m, kTarget);
  const Vec3 position{float(sf(target.x) - length * d.x), float(sf(target.y) - length * d.y), float(sf(target.z) - length * d.z)};
  const Mat4 placed = BasisFromDirPos(position, d, {view.r[1].x, view.r[1].y, view.r[1].z});
  if (in.actorNode) world.SetActor(placed);
  wr<Vec3>(m, kWanted, position);
  world.HitEffectsReset();
  wr<float>(m, kCollisionScale, 1.0f);
  wr<uint16_t>(m, kShortened, 0);
  const Mat4 frame = world.ActorMatrix();
  std::memcpy(m + kFrameMatrix, &frame, sizeof frame);
  world.FramePoints(m);
}

void FramerEnter(uint8_t* c, bool blending) {
  if (blending) return;
  wr<uint64_t>(c, 0x70, 1);
  wr<float>(c, 0x78, -1.0f);
  wr<float>(c, 0x80, kFltMax);
}

void PreRotateEnter(uint8_t* c, double now, float stateClock) {
  if (now - 0.100000001490116 > rd<double>(c, 0x60)) {  // .rdata 0x532b4b0
    uint8_t* state = c + 0x54;
    if (state[0] != 0) state[1] = state[0];
    state[2] |= 1;
    wr<float>(state, 4, stateClock);
    state[0] = 0;
  }
  c[0x6c] = 0;
}

void FrameStart(uint8_t* m, const FrameStartIn& in, FrameStartWorld& world) {
  m[kSourcesOn] = in.active ? 1 : 0;
  if (in.node) wr<Vec3>(m, kTurned, Rotate(rd<Vec3>(m, kTurned), in.nodeTurn));
  wr<uint32_t>(m, kBoomOffset, rd<uint32_t>(in.blender, 0x1c8 + 0x28));
  wr<uint32_t>(m, kSideOffset, rd<uint32_t>(in.blender, 0x1c8 + 0x44));
  wr<uint32_t>(m, kBoomExtra, rd<uint32_t>(in.blender, 0x4e8 + 0x28));
  wr<uint32_t>(m, kSideHold, rd<uint32_t>(in.blender, 0x4e8 + 0x44));
  world.Base(in.dt);
  if (!m[kSourcesOn]) return;
  world.Framer(in.dt);
  world.Offset();
  world.AutoRotate(in.dt);
}

}  // namespace msm2::combatcam
