// Hero::HeroJustFrameTracker (vtable 0x541f5b0, the melee manager's +0x54 component; docs/re/just-frame.md): MSM2's "perfect hit". A move whose
// WAMDamageProperties.AllowJustFrame is set opens a window at its impact; an attack, dodge or jump press inside it (still held when it is judged) is a timed
// impact: HeroTimedImpactEvent to the hero (its Conduits play Play_FOL_Hero_Combat_PerfectHit_Swtnr), the impact marked for extra meter, a suit flash.
// The functions work on the component's own image, as the exe does.
#pragma once
#include <cstddef>
#include <cstdint>

namespace msm2::justframe {

inline constexpr size_t kSize = 0x258;
inline constexpr int kButtons = 3;                          // .data 0x99c9b30: kMelee 0x2221b6d3, kRoll 0x5f911068, kJump 0xd69724b0
inline constexpr uint32_t kTimedImpactEvent = 0xee9870fd;   // HeroTimedImpactEvent
// A ring of presses per button at +0x58 + 0x18 b: {u16 head, u16 capacity (8), u16 count, u32 stride (0x10), pointer}; its records {f64 time, i32 state}
// (0 not judged, 1 timed, 2 missed) are in the component at +0xa0 + 0x80 b (0xfabb30).
inline constexpr size_t kRing = 0x58, kRingSize = 0x18, kRecords = 0xa0, kRecordSize = 0x10, kRingCapacity = 8;
inline constexpr size_t kMove = 0x220;        // u32 the move's handle
inline constexpr size_t kStart = 0x228;       // f64 presses count from here: the move's start (0.25 s earlier out of a web line fire)
inline constexpr size_t kUpdated = 0x230;     // f64 the last update's time
inline constexpr size_t kTimer = 0x238;       // f32 the window's rest, -1 closed
inline constexpr size_t kImpact = 0x23c;      // i32 the last fired impact seen, -1 none
inline constexpr size_t kFlash = 0x240;       // f32 the suit flash's rest
inline constexpr size_t kJudged = 0x248;      // the record judged in this update (a pointer), 0 none
inline constexpr size_t kButton = 0x250;      // u32 its button
inline constexpr size_t kFromWebLine = 0x254; // u8 HeroStateWebLineFire's mark for the next start
inline constexpr size_t kEnabled = 0x255;     // u8 the move allows it

struct Env {
  virtual ~Env() = default;
  virtual double Now() = 0;                    // f64 0xc10e6f8
  virtual double FrameDt() = 0;                // f64 0xc10e6e8
  virtual double TimeScale() = 0;              // f64 0xc10e6a0
  virtual bool Pressed(int button) = 0;        // 0x1056720(input, id, 0, 1, 1): the press is this frame's
  virtual float SinceConsumed(int button) = 0;  // 0x1056290(input, id): now - the time the button was last consumed (slot +0x40; 0 for an unbound or blocked one)
  virtual const uint8_t* Move(uint32_t handle) = 0;  // 0xfbe2c0: the WamMove, nullptr when the handle is stale
  virtual const uint8_t* ImpactComponent() = 0;      // the melee manager's +0x60 (0x29bd7b0): its +0x1184 is the last fired impact
  virtual float WindowTime() = 0;              // HeroMeleeConfig.JustFrameWindowTime (+0x6f4)
};

void Init(uint8_t* c);                           // 0xfabb30's words of the tracker (the Component base's are not the port's)
void Start(uint8_t* c, uint32_t move, Env& e);   // 0xfac120, at the melee manager's move start
void Update(uint8_t* c, Env& e);                 // 0xfac310, each frame: the presses and the judgement
// 0xfac790's decision, each frame after the update: a timed impact was judged. impact: the index 0xaf8410 marks (the impact component's +0x1144 + index,
// when the move has one target that resolves); webStrike: 0xfc2f60(component 0xb216920, 18) on the hero and the target (a kWebStrike move, the melee
// button); both only when the move's one target resolves (0x28a8970), which is the caller's to know. The suit flash (WAMUserConfig.JustFrameMaterial for JustFrameMaterialDuration, +0x240) is not the port's.
struct Timed {
  bool timed = false;
  bool oneTarget = false;
  int32_t impact = -1;
  bool webStrike = false;
};
Timed Tick(const uint8_t* c, Env& e);
// 0xfac0a0, the tracker's handler of AttackFailedEvent (FailedType +0x138, ActionHandleData +0x13c): the tracker's own move failed as kImmune 0, kDodged 3,
// kMissed 4 or kNoReaction 5 (not kTanked 1 or kBlocked 2): true when it closes the tracker (0xfac250 then takes the web strike's mark off).
bool AttackFailed(uint8_t* c, uint32_t move, int32_t failedType);

}  // namespace msm2::justframe
