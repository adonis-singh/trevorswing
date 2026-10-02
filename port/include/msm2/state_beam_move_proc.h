// HeroStateBeamMove processor (class 0xb237d90, size 0x1b8, vtable 0x5445858): plays the walk clips the Local's
// messages ask for and moves the hero mover by the Local's move vector.
#pragma once

#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::state {

struct BeamMoveProc {
  uint8_t base[0x160];
  uint8_t footIkOn;       // +0x160 (HeroStateBeamBase) set by FootIk
  uint8_t f161[7];
  float landTime;         // +0x168 clip event 0x305e5717 kind 0: 0xf2f3e0(actor) once the phase time reaches it, then 1e30
  float turnFrom;         // +0x16c kind 1 (-1 without)
  float turnTo;           // +0x170 kind 2 (1e30 when only kind 1)
  float steps[2];         // +0x174 clip events 0x372bbe14 (1e30 without)
  int32_t stepKinds[2];   // +0x17c
  float rate;             // +0x184 wanted clip rate: |speed| / root speed in [0.1, 2], 1 off the walk clip
  float rateNow;          // +0x188 clip rate, toward rate at 8 per second (-1 unset)
  float gaitHold;         // +0x18c clock before which the gait pair stays (0.15 s after a change)
  int32_t clip;           // +0x190 message clip (0: the walk 0xc3cac8ca)
  int32_t variant;        // +0x194 message variant (negative: the playing one)
  float pitch;            // +0x198 graph float 0xe656b7c
  int32_t gait;           // +0x19c (-1 none)
  uint8_t turnStart;      // +0x1a0
  uint8_t f1a1[3];
  uint32_t played;        // +0x1a4 the clip playing
  int32_t playedVariant;  // +0x1a8 graph var 0xbcb74ebf
  float speed;            // +0x1ac
  uint8_t started;        // +0x1b0 a clip was requested
  uint8_t f1b1[7];
};
static_assert(offsetof(BeamMoveProc, landTime) == 0x168 && offsetof(BeamMoveProc, steps) == 0x174 &&
              offsetof(BeamMoveProc, rate) == 0x184 && offsetof(BeamMoveProc, clip) == 0x190 &&
              offsetof(BeamMoveProc, gait) == 0x19c && offsetof(BeamMoveProc, played) == 0x1a4 &&
              offsetof(BeamMoveProc, started) == 0x1b0 && sizeof(BeamMoveProc) == 0x1b8);

struct BeamClipEvent {
  float t;       // the event's +8
  int32_t kind;  // the event's parsed kind
};

// The engine calls of the processor functions, each in the order its function makes them. graph = [cache+0x50];
// an instance is an anim graph instance (0 none).
struct BeamMoveProcEnv {
  // ---- vf11 0x120b720, OnEnter 0x120b7f0, OnExit 0x120b820
  virtual void BaseInit() = 0;                 // HeroStateBeamBase 0x1202d00
  virtual void MoverBit2(bool on) = 0;         // mover +0x154 bit 2 (OnExit: when there is a mover)
  virtual void Q115ca20(uint8_t v) = 0;        // 0x115ca20([cache+0xd0], v)
  virtual void CameraHint(uint32_t hash) = 0;  // [cache+0x98] +0x6c = hash (when present)
  virtual void BaseEnter() = 0;                // HeroStateBeamBase vf11 0x1202d90(proc, request)
  virtual void FootIk() = 0;                   // 0x12031f0(proc), see state_beam.h
  virtual void AnimRemove(uint32_t hash) = 0;  // 0x28cae60(graph, hash)
  virtual void BaseExit() = 0;                 // 0x1202e50
  // ---- the messages vf16 0x120b8c0 (graph) and 0x120c410 (from the Local)
  // 0x3093b20(msg def + 0x10, hash) and 0x35051c0(msg, index, out, size): false when the var is missing or unread.
  virtual bool Read(uint32_t hash, void* out, uint32_t size) = 0;
  virtual Vec3 MoverFacing() = 0;              // mover +0x680
  virtual void MoverMove(const Vec3& move, const Vec3& facing, uint8_t turn) = 0;  // 0x35145b0(mover, &m, &f, turn, 0)
  virtual uint32_t LayerClass() = 0;           // layer 0's instance (Handle_Get(graph+0x70), 0x28b6720) u32 +0, 0 without
  virtual int32_t GraphInt(uint32_t hash) = 0;  // 0x28d2a10(graph+0x70, &v, hash, 0) with v = 0 before the call: v
  // ---- clip play 0x120c860
  virtual void GraphReset() = 0;               // 0x28cb150(graph, 0)
  virtual double Clock() = 0;                  // f64 .data 0xc10e6e0
  virtual float TimeInState() = 0;             // 0x3673d70(proc)
  virtual uint32_t GraphVarU(uint32_t hash) = 0;  // 0x28cc260(graph, hash)
  virtual uint32_t GaitState(int32_t gait) = 0;   // [[0x9e9ba70]+0x20][gait]
  virtual void GraphPair(uint32_t hash, uint32_t to, uint32_t from) = 0;  // 0x28ce990(graph, hash, to, from)
  virtual float AnimTime() = 0;                // 0x28cc750(graph, 0)
  virtual void SetGraphVar(uint32_t hash, int32_t v) = 0;   // 0x28ceaf0(graph, hash, v)
  virtual void SetGraphFloat(uint32_t hash, float v) = 0;   // 0x28cebc0(graph, hash, v)
  virtual void SetAnimRate(float rate) = 0;    // 0x28ce590(graph, rate, 0)
  virtual void ActorEvent() = 0;               // 0xf2f3e0(actor)
  virtual void ActorF328e0() = 0;              // 0xf328e0(actor, graph)
  virtual uint64_t RequestClip(uint32_t clip) = 0;  // AnimGraph_Request 0x28c7080(graph, &h, clip, 0, -1, 0), 0x28b6720
  // 0x28d7820(inst, &list, actor's +0x80, 0, inst +0x400, tag, 0, 0, kind): the clip's events of tag, each with its
  // time and parsed kind.
  virtual int ClipEvents(uint64_t inst, uint32_t tag, uint32_t kind, BeamClipEvent* out, int max) = 0;
  virtual bool InstanceLooping(uint64_t inst) = 0;  // instance +4 bit 2
  virtual void InstancePhase(uint64_t inst, uint16_t loops, float phase) = 0;  // +0x3fc, +8 |= 1, +0x3f4 = +0x3f0
  virtual float RootSpeed() = 0;               // 0x28cc530(graph): layer 0's clip root distance / duration
  virtual float Dt() = 0;                      // State_Dt 0x29ba820(proc)
  // ---- update 0x120cc40 (batch driver 0x120bc60) and the rates 0x120ccd0
  virtual void BaseUpdate(float dt) = 0;       // 0x1218f10(proc, dt)
  virtual bool MoverF150() = 0;                // mover +0x150
  virtual void MoverF3514aa0() = 0;            // 0x3514aa0(mover)
  virtual float TimeInPhase() = 0;             // State_TimeInPhase 0x3673d20(proc, 0)
  virtual uint64_t Instance(uint32_t hash) = 0;  // 0x28cc1a0(graph, hash)
  virtual float InstanceTime(uint64_t inst) = 0;  // instance +0x400 * +0x3f4
  virtual void InstanceRate(uint64_t inst, float rate) = 0;  // instance +8 |= 1, +0x404 = rate
  // ---- vf24 0x120bb00
  virtual uint64_t LayerInstance() = 0;        // Handle_Get(graph+0x70) and 0x28b6720
  virtual void InstanceVar(uint64_t inst, uint32_t hash, bool on) = 0;   // 0x28db0d0
  virtual void InstanceFlag(uint64_t inst, uint32_t hash, bool on) = 0;  // 0x28daca0
};

// vf11 0x120b720: base init, the events and rates reset, gait hold and clip 0, mover +0x154 bit 2, 0x115ca20(1),
// camera hint 0x78d96fd9.
void BeamMoveProcInit(BeamMoveProc& p, BeamMoveProcEnv& env);
// 0x120b7f0(proc, request): base enter; the foot IK unless request +0x42.
void BeamMoveProcEnter(BeamMoveProc& p, bool f42, BeamMoveProcEnv& env);
// 0x120b820: mover +0x154 bit 2 off, camera hint 0, the anims 0x184c2554 / 0x6908b4a removed, base exit.
void BeamMoveProcExit(BeamMoveProc& p, BeamMoveProcEnv& env);

// 0x120bec0(proc + 0x168, actor, inst): the clip's events (0x305e5717 kinds 0 / 1 / 2 into landTime / turnFrom /
// turnTo; 0x372bbe14 in order into steps / stepKinds).
void BeamMoveProcEvents(BeamMoveProc& p, uint64_t inst, BeamMoveProcEnv& env);
// 0x120c860(proc, restart): the gait pair 0xe2e03384 follows the gait (not on clips 0x38f6e792 / 0x3311fa8, only in
// the first 0.101 s of the state or after gaitHold); variant and pitch to the graph; on a new clip (or restart or a
// gait change) the clip is requested from the playing one's time when it is the same clip, with its events; the
// clip rate follows |speed| / root speed.
void BeamMoveProcPlay(BeamMoveProc& p, bool restart, BeamMoveProcEnv& env);
// vf16 0x120b8c0: the graph message: move (with facing, default mover +0x680, and graph turn) to MoverMove, then
// gait, clip, variant, pitch, turnStart, speed; BeamMoveProcPlay.
void BeamMoveProcGraphMessage(BeamMoveProc& p, BeamMoveProcEnv& env);
// 0x120c410: the Local's message: the playing clip and variant, speed (0 unless sent), gait, clip, variant, pitch,
// turnStart and 0x5263ab89 (walking: restart); BeamMoveProcPlay; started.
void BeamMoveProcMessage(BeamMoveProc& p, BeamMoveProcEnv& env);
// 0x120ccd0: anims 0x184c2554 / 0x6908b4a at rate |speed| / 3 (at least 0.5 once the first is 0.4 s in) within
// +/-20 when finite.
void BeamMoveProcRates(const BeamMoveProc& p, BeamMoveProcEnv& env);
// 0x120cc40(proc, dt): base update, mover 0x3514aa0 unless +0x150, foot IK after 0.2 s unless footIkOn, rates, the
// landing event once the phase time reaches landTime.
void BeamMoveProcUpdate(BeamMoveProc& p, float dt, BeamMoveProcEnv& env);
// vf24 0x120bb00: layer 0's instance gets vars 0x65df552d, 0xbcb74ebf, 0xb9381d66, 0x9de5bef1, 0x18f48f09,
// 0x2be47be1 and flags 0x6341694, 0xe2e03384.
void BeamMoveProcVf24(BeamMoveProcEnv& env);
// 0x120c230: the stop clip, by which foot step (0x372bbe14) the phase time has passed.
int32_t BeamMoveProcStopClip(const BeamMoveProc& p, BeamMoveProcEnv& env);

}  // namespace msm2::state
