// Hero::Attitude: native f09960 initialization, f0a0e0/f09cf0 phase A,
// f0a370 phase B. HeroEnvironmentManager1094d38 creates this component.
#pragma once
#include <cstdint>
#include <optional>

namespace msm2::hero {
struct Attitude {
  int32_t mode, baseMode;                   // component+50/+54
  float modeTime;                          // +58
  int32_t count5c, count60, count64;
  float time68, time6c, time70, time74, time78, time7c, time80, time84;
  uint8_t flags88, flags89, pad[2];
};
static_assert(sizeof(Attitude) == 0x3c);
// Inputs are native component/query results, not inferred from movement or animation.
struct AttitudeInputs {
  bool controlActive;                      // cache+a0 exists and its +134 == 0
  bool tmPresent;
  bool tmStateResets68;                    // 11377b0 -> IsA(b23b0c0 or b23f190)
  uint32_t tmFlags7d0;
  bool component220Bit0;                   // cache+220 -> +90 bit0
  bool component120Active;                 // cache+120 -> +68 != 0
  bool combatTimerPresent;                 // 115bac0 + vf120 succeeds
  float combatTimer;
  std::optional<int32_t> profileMode;       // cache+80 -> 107e0a0 -> +550
  int32_t component2c8Count;                // cache+2c8 -> +184
  std::optional<int8_t> mode148;            // cache+148 -> +48
  bool combat770, combat720;               // 115c770/115c720
  bool tmVf258;                            // TM vf258(0,0,0)
  bool tmMode801, tmMode802;                // 11387c0/11387f0
  bool moverActorComponent;                // mover+716==0, actor has ba06920
  double frameTime;                        // global c10e6e8, distinct from scaled dt
};
// The frame time 0xc10e6e8 as the two phases read it: phase A runs before the frame's update of it and reads the frame before's, phase B the frame's
// (dev/hitfx-6: the 5 s countdown of +0x70, attitude_replay). Before any phase B, phase A gets the frame's own.
struct AttitudeFrameTime {
  double before = 0;
  bool any = false;
  double PhaseA(double frame) const { return any ? before : frame; }
  void PhaseB(double frame) { before = frame, any = true; }
};
void AttitudeInit(Attitude& state);
void AttitudePrepare(Attitude& state, float dt, const AttitudeInputs& input);
int32_t AttitudeSelect(Attitude& state, const AttitudeInputs& input);
void AttitudePhaseA(Attitude& state, float dt, const AttitudeInputs& input);
// Native phase B graph write precedes the timer/flag update. currentTag=nullopt
// means no graph object; an existing graph with no tag returns0. Empty result means no write.
std::optional<uint32_t> AttitudeGraphTag(const Attitude& state, std::optional<uint32_t> currentTag);
void AttitudePhaseB(Attitude& state, float dt, const AttitudeInputs& input);
}  // namespace msm2::hero
