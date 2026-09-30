// SwingPointHunter: attach-point query, scoring and selection (docs/re/attach-points.md).
//
// Every struct mirrors the MSM2 memory layout byte for byte (offsets are the game's), so recorded
// memory loads directly and the original machine code can run on these objects in tests.
// Coordinates: Y up, row-vector matrices (rows X, Y, Z axes, then translation).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::attach {

// Baked swing volume, 116 bytes. Same layout in the zone files (SwingVolumes asset, section 0x6A2F8294)
// and in memory (the sphere database payload the hunter reads).
struct SwingVolume {
  float m[4][4];      // +0x00 rows X, Y, Z axes, translation (box center)
  float half[3];      // +0x40 half extents along local X, Y, Z
  float center[3];    // +0x4c sphere database center (= m[3])
  float radius;       // +0x58 sphere database radius (= |half|)
  uint32_t u0;        // +0x5c
  float anchor[3];    // +0x60 CustomLineAttach target in volume-local coordinates (0 in baked data)
  uint32_t id;        // +0x6c 0 in baked data; actor id for component volumes
  uint32_t flags;     // +0x70 VolumeFlag bits (only the low byte is read)
};
static_assert(sizeof(SwingVolume) == 116);

// Flag bits, confirmed in code (0x42ee3c0 packs SwingHintVolumePrius; 0x1007460, 0x42ee450).
enum VolumeFlag : uint32_t {
  kAttachToBottom = 0x01,     // face 4 (underside) is a candidate face
  kZFaceAttachOnly = 0x02,    // only face 1 (+Z); disables kAttachToBottom and kAttachToInterior
  kComponentVolume = 0x04,    // set on volumes owned by a SwingHintVolume component (not read by the hunter)
  kCustomLineAttach = 0x08,   // the line attaches to `anchor` (checked with CheckAttach again)
  kAttachToInterior = 0x10,   // side faces two-sided, top plane (face 5) enabled, no self-occlusion
};

// SwingPointParameters (reflection names, docs/re/config.md). Layout of HeroTraversalTracker+0x418.
struct SwingPointParameters {
  uint64_t _vtable;
  float BroadSearchRadius;          // +0x08
  float NarrowSearchRadius;         // +0x0c
  float IdealLineLengthForward;     // +0x10
  float IdealLineLengthTurn;        // +0x14
  float IdealAngleForward;          // +0x18
  float IdealAngleTurn;             // +0x1c
  float IdealAngleTurnSpeedMin;     // +0x20
  float IdealAngleTurnSpeedMax;     // +0x24
  float IdealAngleFall;             // +0x28
  float IdealAngleFallSpeedMin;     // +0x2c
  float IdealAngleFallSpeedMax;     // +0x30
  float IdealAngleDive;             // +0x34
  float IdealAngleDiveSpeedMin;     // +0x38
  float IdealAngleDiveSpeedMax;     // +0x3c
  float NearGroundDistanceMin;      // +0x40
  float NearGroundDistanceMax;      // +0x44
  float NearGroundAngle;            // +0x48
  float LineLengthFallTweak;        // +0x4c
  float LineLengthDiveTweak;        // +0x50
  float LineLengthTweakSpeedMin;    // +0x54
  float LineLengthTweakSpeedMax;    // +0x58
  uint32_t _pad5c;
};
static_assert(sizeof(SwingPointParameters) == 0x60);

// Gathered volume (0xb4), built by GatherVolumes from a SwingVolume.
struct VolumeRecord {
  uint32_t id;            // +0x00
  uint32_t index;         // +0x04
  float m[4][4];          // +0x08 rows X, Y (unit, up), Z, translation
  float inv[4][4];        // +0x48 inverse of m
  float half[3];          // +0x88 half extents (hy scaled by |row Y|)
  float half2[3];         // +0x94 copy, used by PointNearOtherVolume
  float anchor[3];        // +0xa0 anchor in world space
  uint8_t bottomFace;     // +0xac kAttachToBottom and not kZFaceAttachOnly
  uint8_t sixFaces;       // +0xad kAttachToInterior and not kZFaceAttachOnly
  uint8_t onlyFace1;      // +0xae kZFaceAttachOnly
  uint8_t component;      // +0xaf kComponentVolume
  uint8_t anchorMode;     // +0xb0 kCustomLineAttach
  uint8_t _pad[3];
};
static_assert(sizeof(VolumeRecord) == 0xb4);

// Candidate point on a face (0x5c).
struct Candidate {
  float p[3];             // +0x00 world point, includes lift
  float n[3][3];          // +0x0c face normal, edge normal, corner normal
  float offset[3];        // +0x30 edge push, removed before occlusion and line tests
  float Lc;               // +0x3c candidate line length
  float slope;            // +0x40 candidate slope, degrees
  float lift;             // +0x44 vertical offset included in p.y
  float u, uExt, v, vExt; // +0x48 face coordinates and half extents
  uint8_t edge;           // +0x58 clamped past a u edge
  uint8_t behind;         // +0x59
  uint8_t _pad[2];
};
static_assert(sizeof(Candidate) == 0x5c);

// Candidate log record (0x5c), one per evaluated candidate.
struct LogRecord {
  float p[3];             // +0x00
  float n[3][3];          // +0x0c
  float anchor[3];        // +0x30
  float term[6];          // +0x3c T1..T5, total
  int32_t facingIdx;      // +0x54 normal index chosen by FacingIdeal
  uint8_t blocked;        // +0x58
  uint8_t zero59;         // +0x59
  uint8_t anchorMode;     // +0x5a
  uint8_t _pad;
};
static_assert(sizeof(LogRecord) == 0x5c);

// Queued (and selected) attach point, 100 bytes.
struct QueueRecord {
  uint32_t handle;        // +0x00 async line test handle
  uint8_t _unk04[0x20];
  uint32_t volId;         // +0x24
  float p[3];             // +0x28 attach point (lift removed)
  float n[3];             // +0x34 normal[0]
  float anchor[3];        // +0x40 volume anchor (world)
  float offset[3];        // +0x4c
  float lift;             // +0x58
  float score;            // +0x5c
  uint8_t clear;          // +0x60 line test clear (selected: valid)
  uint8_t anchorMode;     // +0x61
  uint8_t reject;         // +0x62
  uint8_t _unk63;
};
static_assert(sizeof(QueueRecord) == 100);

// SwingPointHunter component state (size 0x10278). Offsets are the game's.
struct Hunter {
  uint8_t _engine[0x48];                  // component header (vtable, owning actor), unused by the port
  const SwingPointParameters* cfg;        // +0x48
  const void* _cache;                     // +0x50
  VolumeRecord vol[128];                  // +0x58
  uint32_t volCount;                      // +0x5a58
  uint32_t _pad5a5c;
  VolumeRecord* grid[16][128];            // +0x5a60 XZ grid cells (xCell*4 + zCell)
  uint32_t gridCount[16];                 // +0x9a60
  float planeX[3], planeZ[3];             // +0x9aa0
  LogRecord log[128];                     // +0x9ab8
  uint32_t logCount;                      // +0xc8b8
  LogRecord prevLog[128];                 // +0xc8bc
  uint32_t prevLogCount;                  // +0xf6bc
  Vec3 histStick[8], histIdeal[8], histVelDir[8], histVelDirH[8], histPos[8], histSel[8], histCam[8];  // +0xf6c0
  float histW[8];                         // +0xf960
  uint32_t histIdx;                       // +0xf980
  float camTurnRing[60];                  // +0xf984
  uint32_t camTurnIdx;                    // +0xfa74
  Vec3 velOverride;                       // +0xfa78
  uint8_t velOverrideOn, _pad85[3];       // +0xfa84
  float hero[4][4];                       // +0xfa88 (H = hero[3])
  float cam[4][4];                        // +0xfac8
  Vec3 camFwd;                            // +0xfb08 flattened camera forward
  Vec3 stick;                             // +0xfb14 stick world direction
  Vec3 ideal;                             // +0xfb20 ideal horizontal direction
  Vec3 idealPerp;                         // +0xfb2c
  Vec3 velDir;                            // +0xfb38
  Vec3 velDirH;                           // +0xfb44
  Vec3 velPerpH;                          // +0xfb50
  Vec3 vel;                               // +0xfb5c
  float stickMag;                         // +0xfb68
  float _fb6c;
  float W;                                // +0xfb70 stick misalignment weight
  float floorY;                           // +0xfb74
  float heightAboveFloor;                 // +0xfb78
  float _fb7c;
  float minDy;                            // +0xfb80 lowest allowed attach dy
  float camTurnBlend;                     // +0xfb84
  float setting5b;                        // +0xfb88
  float slopeMinAhead, slopeMinBehind, slopeMin90, slopeMax;  // +0xfb8c
  float workSlope, workMinSlope, workReach;                   // +0xfb9c
  float idealH, idealV, idealLen, idealSlope, angTravelIdeal; // +0xfba8
  float lenTweak, angTweak;                                   // +0xfbbc
  uint8_t noNearVolume;                   // +0xfbc4
  uint8_t syncHunt;                       // +0xfbc5
  uint8_t flagC6;                         // +0xfbc6
  uint8_t stickReversed;                  // +0xfbc7
  uint8_t dive;                           // +0xfbc8 selects the Dive angle and line-length parameters
  uint8_t fastFall;                       // +0xfbc9
  uint8_t disabled;                       // +0xfbca
  uint8_t _fbcb;
  QueueRecord selected;                   // +0xfbcc
  QueueRecord queue[16];                  // +0xfc30
  uint32_t queueCount;                    // +0x10270
  uint8_t pending, _pad[3];               // +0x10274
};
static_assert(offsetof(Hunter, vol) == 0x58);
static_assert(offsetof(Hunter, grid) == 0x5a60);
static_assert(offsetof(Hunter, log) == 0x9ab8);
static_assert(offsetof(Hunter, prevLog) == 0xc8bc);
static_assert(offsetof(Hunter, histW) == 0xf960);
static_assert(offsetof(Hunter, hero) == 0xfa88);
static_assert(offsetof(Hunter, vel) == 0xfb5c);
static_assert(offsetof(Hunter, noNearVolume) == 0xfbc4);
static_assert(offsetof(Hunter, selected) == 0xfbcc);
static_assert(offsetof(Hunter, queueCount) == 0x10270);
static_assert(sizeof(Hunter) == 0x10278);

// ---- World interface (implemented by the host: MSM2 recordings in tests, GTA in the plugin).

// Sphere database over swing volumes (MSM2 0x1499e9dc0, query 0x3159a10). Entries keep insertion order;
// a removed entry leaves a hole (radius < 0) that a later insert may reuse.
struct VolumeDatabase {
  // Returns up to `cap` volumes whose sphere touches the query sphere, in storage order.
  virtual int query(const float center[3], float radius, const SwingVolume** out, int cap) const = 0;
  virtual ~VolumeDatabase() = default;
};

// Engine queries UpdateInputState 0xf41830 makes, called in this order (MSM2 source in brackets).
struct InputHost {
  virtual const SwingPointParameters* params() = 0;  // [HeroTraversalTracker+0x418]
  virtual bool flag_c6() = 0;                         // [0x14543b0(actor)]
  virtual void tweaks(float* len, float* ang) = 0;    // [tracker +0x37c, +0x380]
  virtual float setting_5b() = 0;                     // [GetGameSetting(0x5b)], stored only
  // Skipped during HuntNow. False when there is no camera: the camera is then last frame's hero matrix.
  virtual bool camera(float out[4][4]) = 0;           // [camera virtual 0x88]
  virtual float camera_turn_active() = 0;             // [camera virtual 0xa0], rate used when > 0.01
  virtual float camera_turn_rate() = 0;               // [camera virtual 0x90], stored as |rate*dt|
  virtual Vec3 stick(float* magnitude) = 0;           // [StickWorldDirection 0x144e060], skipped in HuntNow
  virtual bool stick_assist_enabled() = 0;            // [0xf310d0(tracker, 0)]
  virtual Vec3 stick_assist(const Vec3& stick, const float cam[4][4]) = 0;  // [0x1457950(stick, cam, pi/4)]
  // Called when the stick magnitude is below 0.05, after the stick was set to the flat camera forward.
  virtual void stick_idle(Vec3& stick) = 0;           // [0xf30200(tracker, &stick)]
  virtual void stick_override(Vec3& stick) = 0;       // [0x145e9d0(actor, &stick)]
  virtual void hero(float out[4][4]) = 0;             // [actor world matrix], skipped in HuntNow
  // False without a mover (velocity and floor keep their values). floorA/floorB: mover floor candidates.
  virtual bool mover(Vec3* vel, bool* floorA, float* floorAY, bool* floorB, float* floorBY) = 0;
  virtual Vec3 floor_probe(float dist) = 0;           // [0xf0bb50], dist 16 then 8; zero vector = none
  virtual float ground_height(const Vec3& p) = 0;     // [0x145eda0] at H + (0, 10, 0)
  virtual bool dive(bool* on) = 0;                    // [component 0x14b244fa0 +0x3a8], false if absent
  virtual bool transition(bool* disabled) = 0;        // [transition manager +0x7c0 < 0 || 0x11387c0()]
  virtual ~InputHost() = default;
};

// UpdateInputState 0xf41830: hero, camera, stick, velocity, ideal direction, floor, flags.
void update_input_state(Hunter& h, float dt, InputHost& host);
// SlopeBounds 0xf4a9b0: fb8c..fb98.
void slope_bounds(Hunter& h);
// CommitHistory 0xf4a070: previous log copy and the 8-entry history rings.
void commit_history(Hunter& h);

// ---- Pipeline (per frame: select previous results, update input state, gather, generate, issue).

// GatherVolumes 0xf423e0: builds vol[], grid from `found` (the sphere query result, in order).
void gather_volumes(Hunter& h, const SwingVolume* const* found, int count);
// The query GatherVolumes makes: center H, radius BroadSearchRadius + 3, capacity 0x600.
int query_volumes(const Hunter& h, const VolumeDatabase& db, const SwingVolume** out);
// GenerateCandidates 0xf43170: candidates on every face, scores, top-16 queue, log.
void generate_candidates(Hunter& h);

constexpr uint32_t kNoLineTest = 0xffff;

// IssuePotentialValidationTests 0xf49a60: one line test per queued record. The host starts an async
// segment test from `from` to `to` (collision profile 10, the hero excluded) and returns its handle.
// Handles are (generation << 16) | slot. Records whose target is not finite get no test and keep handle 0.
struct LineTestService {
  virtual uint32_t issue(const float from[3], const float to[3]) = 0;
  // True if the finished test with this handle hit something (MSM2 0x2beea10 returned non-null). The
  // result is consumed: SelectBest then sets the handle to kNoLineTest.
  virtual bool hit(uint32_t handle) const = 0;
  virtual ~LineTestService() = default;
};
void issue_line_tests(Hunter& h, LineTestService& lines);
// SelectBest 0xf4a540: highest score among queued records whose line test is clear.
void select_best(Hunter& h, const LineTestService& lines);

// HuntNow 0xf4a1f0: synchronous hunt from matrix `m` (hero and camera), stick = flat forward.
void hunt_now(Hunter& h, const float m[4][4], InputHost& host, const VolumeDatabase& db, LineTestService& lines);

// ---- Per-frame entry point (docs/re/attach-points.md section 2).

// Constructor 0xf40a30 on zero-filled component memory: everything 0, line test handles kNoLineTest.
void init_hunter(Hunter& h);

// One game frame of an active hunter, in the game's order: SelectBest on the line tests issued last frame
// (when `pending`), clear the candidate log, UpdateInputState, SlopeBounds, then the job: GatherVolumes
// (queries `db` unless disabled), GenerateCandidates, IssueLineTests. `dt` = frame dt times the
// component time scale (component +0x18, 1 normally). Result for this frame: `h.selected` (valid when
// `selected.clear` is 1: point `p`, normal `n`, `anchor`, `volId`, `score`), chosen from the queries of the
// previous frame. Call commit_history when a swing starts from `h.selected`.
void hunter_frame(Hunter& h, float dt, InputHost& host, const VolumeDatabase& db, LineTestService& lines);

}  // namespace msm2::attach
