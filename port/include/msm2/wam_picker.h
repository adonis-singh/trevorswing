// WAM::WAMGraphAttackPicker ([cache+0x208], vtable from 0xfc4d70; constructor 0xfc6590, 0x7a0 bytes, ClassInfo 0xb216b50)
// and the WAMGraphSystem move pool it allocates moves from (docs/re/wam-picker.md). The picker updates its input buffer
// every frame (0xfcb280), answers attack queries (0xfc7740: the melee driver's CheckTransitions 0x1249e80, TM +0x170
// 0x1108b50 and the anim transition windows 0x11a0420 / 0x119fb80) by running the hero's WAM graph (msm2/wam_graph.h)
// and building a move (0xfbdc20), and starts the chosen move (0xfca200). The picker, the query result (0x90) and the
// move (0x1c0) keep MSM2's byte layouts; a move's +0x90 is its action node's def image from the graph snapshot.
// Everything outside the picker, the move pool and the graph is asked through WamPickerEngine (one virtual per MSM2
// call): the target side (HeroWAMTargetPicker, msm2/wam_target.h) and the user side (HeroWAMUser, msm2/wam_user.h)
// answer there.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/buttons.h"
#include "msm2/math.h"
#include "msm2/melee_swing_hunter.h"
#include "msm2/transition_window.h"
#include "msm2/wam_graph.h"

namespace msm2::state {

// An input slot of the picker's buffer (+0x100 + 0x38 i; the update runs slots 1..8: 1 press, 2..8 the other action
// kinds; slot 0 is the "no slot" the buffered index can hold).
struct WamSlot {
  uint32_t action;   // +0x00 the input action hash the button queries use (0x381260 of +0x2c when +0x2c is set)
  uint32_t pad04;
  double taken;      // +0x08 when the slot's buffered action was last taken (a press older than this is spent)
  double down;       // +0x10 the press's down time (0x10563c0), or the update's time
  double held;       // +0x18 how long it is held (0x10560e0, or summed per update)
  uint32_t pad20;
  int32_t linked;    // +0x24 a slot whose buffered action counts as taken with this one
  uint32_t fired;    // +0x28 1: this update buffered the slot's action
  uint32_t input;    // +0x2c the input id (0x381260 maps it to the action hash), 0 none
  uint8_t flags;     // +0x30 bit 0 a hold slot, bit 1 down (latched), bit 2 restart the hold (bit 1 follows it)
  uint8_t pad31[7];
};
static_assert(sizeof(WamSlot) == 0x38);

// The lock-on entry (+0x2f8, 0x14 bytes): set by 0xfc5e30 / 0xfc6630, cleared by 0xfc5da0 and 0xfca200.
struct WamLockOn {
  uint32_t move;   // +0x00 the move handle it belongs to (0 none)
  float from;      // +0x04 the window in the anim's time (0x28cc750)
  float to;        // +0x08
  float time;      // +0x0c (0xfc8c30's result points here)
  uint8_t follow;  // +0x10 the entry follows the transition window's start[1]
  uint8_t pad11[3];
};
static_assert(sizeof(WamLockOn) == 0x14);

// A move filter (+0x348 + 0x88 i, 8; 0xfc6100 via 0xfbd980): a move passes or is refused by name and selector tags.
struct WamMoveFilter {
  uint8_t pad00[0x2c];
  uint32_t name;     // +0x2c the action name crc32 (def +0x34) it applies to, 0 any
  int32_t mode;      // +0x30 0 any tag, 1 all tags, 2 no tag, 3 not all tags (of +0x78 in the move's selector mask)
  uint8_t pad34[0x60 - 0x34];
  uint32_t tagCount; // +0x60 0: every move matches
  uint8_t pad64[0x78 - 0x64];
  uint64_t tags;     // +0x78
  uint8_t allow;     // +0x80 1: the move must match one of these; 0: a match refuses the move
  uint8_t pad81[3];
  uint32_t active;   // +0x84
};
static_assert(sizeof(WamMoveFilter) == 0x88);

struct WamPicker {
  uint8_t pad0[0x10];
  uint64_t actor;            // +0x10 the hero actor
  uint8_t pad18[0x48 - 0x18];
  uint64_t cache;            // +0x48 the hero component cache (HeroPointerCache)
  uint32_t targetPickerC;    // +0x50 component handles: HeroWAMTargetPicker
  uint32_t hunterC;          // +0x54 MeleeSwingPointHunter
  uint32_t graphsC;          // +0x58 WAMGraphInstanceManager
  uint32_t lockC;            // +0x5c the lock-on component (0xfab200 / 0xfab2f0)
  uint32_t comp60;           // +0x60 the component whose graph joins the follow-up graphs (0xfc9600)
  uint32_t target;           // +0x64 the current move's target handle
  uint32_t move;             // +0x68 the current move handle (0xfbe2c0), 0 from the constructor
  uint32_t lastMove;         // +0x6c the last started move
  uint32_t hitMove;          // +0x70 the last ended move whose impact fired (0xfca0b0; held)
  uint32_t prevMove;         // +0x74 the move before (0xfc5da0)
  uint32_t tagMove;          // +0x78 the move whose combo tags are applied (0xfc57a0 / 0xfca5c0)
  Vec3 stick;                // +0x7c stick direction (0x1136c70, then 0xf31670)
  float stickAmount;         // +0x88 (0x1136cb0)
  Vec3 aim;                  // +0x8c the aim direction used instead of the stick when +0xf0 bit 2
  uint8_t pad98[8];
  double started;            // +0xa0 when the current move started
  double startClock;         // +0xa8 the actor clock (0x28a5340) then
  double comboTime;          // +0xb0
  TransitionWindow window;   // +0xb8 the melee window 0xfcabf0 copies in
  uint32_t queryFlags;       // +0xe8 or'd into every query's flags
  uint32_t resultTag;        // +0xec (0xe819c15e from a start)
  uint8_t flags;             // +0xf0 bit 0 / 4 set by a start, bit 1 move locked on (0xfc6630), bit 2 aim, bit 3 the
                             //       0x83646ce7 action held, bit 5 target records without a target, bit 6 record flag
  uint8_t padF1[3];
  float aimF4;               // +0xf4 record +0xc when >= 0 (0xfbfb60)
  float aimF8;               // +0xf8 record +0x10 when >= 0 (0xfbfb30)
  uint8_t padFC[4];
  WamSlot slot[9];           // +0x100
  WamLockOn lock;            // +0x2f8 the lock-on entry
  uint8_t pad30c[4];
  int32_t buffered;          // +0x310 the buffered slot (-1..8)
  int32_t kind;              // +0x314 its action kind (slot 7 -> 3, 8 -> 6)
  double bufferedAt;         // +0x318
  uint8_t isBuffered;        // +0x320
  uint8_t lockWindow;        // +0x321 the buffered action came inside the lock-on window
  uint8_t forced;            // +0x322 set by 0xfc67c0
  uint8_t pad323[5];
  uint8_t saved[0x18];       // +0x328 0xfc67c0's copy of +0x310..+0x327, restored by the query
  int32_t lastKind;          // +0x340 the started move's kind
  uint8_t pad344[4];
  WamMoveFilter filter[8];   // +0x348
  uint32_t filterCount;      // +0x788 (0xfc6100 checks the filters when nonzero)
  uint8_t pad78c[0x7a0 - 0x78c];
};
static_assert(offsetof(WamPicker, move) == 0x68 && offsetof(WamPicker, window) == 0xb8 &&
              offsetof(WamPicker, flags) == 0xf0 && offsetof(WamPicker, slot) == 0x100 &&
              offsetof(WamPicker, lock) == 0x2f8 && offsetof(WamPicker, buffered) == 0x310 &&
              offsetof(WamPicker, isBuffered) == 0x320 && offsetof(WamPicker, saved) == 0x328 &&
              offsetof(WamPicker, lastKind) == 0x340 && offsetof(WamPicker, filter) == 0x348 &&
              offsetof(WamPicker, filterCount) == 0x788 && sizeof(WamPicker) == 0x7a0);

// 0xfc9d20: a move is current.
bool WamPickerActive(const WamPicker& p);
// 0xfc8c30: the lock-on entry's time (+0x304), null without a lock-on entry.
const float* WamPickerLockOn(const WamPicker& p);
// 0xfcabf0(p, w, follow): the window copied in; with +0x308 or follow the entry's time becomes start[1].
void WamPickerWindow(WamPicker& p, const TransitionWindow& w, bool follow);

}  // namespace msm2::state

namespace msm2::wam {

using state::WamPicker;

// The query result 0xfc7740 fills (0x90 bytes).
struct WamQuery {
  uint32_t move;          // +0x00 the chosen move's handle
  float time;             // +0x04 when to start it (-1: now)
  uint32_t tag;           // +0x08 the picker's +0xec when the lock-on window took it
  uint32_t targets[2];    // +0x0c the move's targets (+0x60)
  int32_t targetCount;    // +0x14
  uint8_t record[0x68];   // +0x18 the target picker's record +0xa0..+0x107 of the target (one-target hero states)
  uint32_t flags;         // +0x80 bit 0: the lock-on window
  uint32_t aim;           // +0x84 the target pick's +0x24 answer (or the move's +0x34)
  uint8_t pad88[8];
};
static_assert(offsetof(WamQuery, record) == 0x18 && offsetof(WamQuery, flags) == 0x80 && sizeof(WamQuery) == 0x90);

// A move (0x1c0, WAMGraphSystem's pool).
struct WamMove {
  uint32_t cacheHandle;   // +0x00 the hero's HeroPointerCache component handle
  uint32_t hero;          // +0x04 the hero actor handle
  uint32_t handle;        // +0x08 its own handle
  uint32_t graph;         // +0x0c its graph instance's handle
  uint8_t query[0x50];    // +0x10 the query block it was built for (+0x10 its target, kept when the first)
  uint32_t targets[2];    // +0x60
  int32_t targetCount;    // +0x68
  uint32_t pad6c;
  uint64_t defId;         // +0x70 the action node's def id
  uint32_t refs;          // +0x78 holders (0xfbe290 / 0xfbe260); 0xfda130 reuses a move without
  uint32_t pad7c;
  uint8_t* node;          // +0x80 the WAMActionNode runtime object
  uint64_t f88;           // +0x88
  const uint8_t* def;     // +0x90 the action node's def image
  const uint8_t* variety; // +0x98 the WAMAnimVarietyPlug picked (0xfdb4d0)
  uint64_t fa0;           // +0xa0
  float weight;           // +0xa8 the variety pick's +0x18
  int32_t kind;           // +0xac the query's action kind (ctx +0x24)
  uint64_t targetTags;    // +0xb0 0xfd6b50: the TargetTags inputs' tags
  uint64_t heroTags;      // +0xb8 0xfd6cb0: the HeroTags inputs' tags
  uint64_t targetCombo;   // +0xc0 the target's combo tags (ctx +0x90)
  uint64_t heroCombo;     // +0xc8 the hero's combo tags (ctx +0x28)
  uint64_t selector;      // +0xd0 the node's selector tag mask (+0xd8)
  int32_t comboDepth;     // +0xd8 def +0x1dc, or the current move's
  uint32_t comboName;     // +0xdc def +0x1ec, or the current move's
  int32_t fe0;            // +0xe0 -1 from the pool
  uint32_t comp60;        // +0xe4 the context's +0x40 component's handle (selector tag 18)
  uint32_t cbHandle;      // +0xe8 a target callback's component (0xfbdb50)
  uint32_t padEc;
  uint64_t cbFn;          // +0xf0 the callback (0xfc8c70 calls it with the component + cbOffset)
  int64_t cbOffset;       // +0xf8
  uint64_t f100;          // +0x100 0xffffffff, +0x104 the variety pick's word
  uint32_t perchActor;    // +0x108 the perch's actor handle (selector tag 7)
  uint32_t pad10c;
  uint8_t perch[0x28];    // +0x110 the FindPerch node's result (candidate list +0x268)
  uint8_t anim[0x80];     // +0x138 the move's anim request (0xfbe120 / 0xfbd620)
  uint8_t flags;          // +0x1b8 bit 0 a multi-target pass candidate, bit 1 from 0xfc8c70, bit 2 anim request
                          //       live, bit 3 the variety pick's +0x1c
  uint8_t pad1b9[7];
};
static_assert(offsetof(WamMove, refs) == 0x78 && offsetof(WamMove, def) == 0x90 && offsetof(WamMove, kind) == 0xac &&
              offsetof(WamMove, selector) == 0xd0 && offsetof(WamMove, perch) == 0x110 &&
              offsetof(WamMove, anim) == 0x138 && offsetof(WamMove, flags) == 0x1b8 && sizeof(WamMove) == 0x1c0);

// WAMGraphSystem (global 0x1499c9ba0; constructor 0xfd93e0): the move pool (256 moves, handles generation << 8 | slot),
// the anim variety pick's random words and cooldowns.
struct WamSystem {
  struct Entry {
    WamMove* move;
    uint32_t generation;  // 24 bits, never 0
    uint16_t index;
    uint8_t live;         // the slot was handed out (0xfbd620 releases the move's anim request on reuse)
    uint8_t pad;
  };
  Entry entry[256];        // +0x10
  WamMove moves[256];      // +0x1010
  uint32_t cursor;         // +0x1d010 the next slot 0xfda130 tries
  uint32_t random[2];      // +0x1d060 / +0x1d064: Xorshift128 words drawn after each start (0xfdba60, 0xfbe010)
  // +0x1d068: variety id -> the game time (0xc10e6e0) it was last started (0x3093350 map, capacity 512).
  struct Cooldown {
    uint32_t key;
    double time;
  };
  Cooldown cooldown[512];  // MSM2's linear-probing map (0x3093b20): slot (k * 0x9e3779b1 folded) % 512
  int32_t cooldownCount;
  // +0x1d098 + 0x1c i: per variety category the ring of the last started variety ids, its write index, its size and
  // how long a variety stays in it.
  struct Category {
    uint32_t recent[3];
    int32_t count;     // +0x0c
    int32_t next;      // +0x10
    int32_t size;      // +0x14
    float cooldown;    // +0x18
  };
  Category category[2];

  // 0xfd93e0's state with the two random words given (it draws them from Xorshift128).
  void Init(uint32_t r0, uint32_t r1);
  const double* FindCooldown(uint32_t key) const;  // 0x3093b20 on +0x1d068
  double* InsertCooldown(uint32_t key);            // 0x3093350 on +0x1d068 (null when full)
};

// 0xfbe2c0: the move of a handle, null for a stale or 0 handle.
WamMove* MoveOf(WamSystem& s, uint32_t handle);
// 0xfbe290 / 0xfbe260: a holder more / fewer.
void MoveAddRef(WamSystem& s, uint32_t handle);
void MoveRelease(WamSystem& s, uint32_t handle);
// 0xfda130: the next free move (refs 0) from the cursor, reset by 0xfbd5d0 (and its anim request released, 0xfbd620);
// 0 when all 256 are held.
uint32_t MoveAlloc(WamSystem& s, class WamPickerEngine& e);
// 0xfbe010 / 0xfdba60: the started move's variety enters its category's ring and the cooldown map; the random words are
// redrawn (two Random() calls).
void VarietyStarted(WamSystem& s, const uint8_t* variety, class WamPickerEngine& e);

// WAMAttackTiming (0x40): a move's timing as its AttackTiming graph picks it (0xfd7350) for the lock-on request 0xfc5a00.
struct WamAttackTiming {
  uint64_t vtable;          // +0x00
  uint64_t set;             // +0x08 the fields set (bit 0 Distance .. bit 4 Recovery), also +0x18
  uint64_t f10;
  uint64_t set2;            // +0x18
  uint64_t f20;
  float distance;           // +0x28
  float anticipation;       // +0x2c
  float action;             // +0x30
  float toCombo;            // +0x34
  float recovery;           // +0x38
  uint32_t pad3c;
};
static_assert(sizeof(WamAttackTiming) == 0x40 && offsetof(WamAttackTiming, anticipation) == 0x2c);

class WamPickerEngine;

// The AttackTiming run 0xfcca00 (the WAMGraphInstance's +0xb8 and +0xc0 while it runs): the graph runtime's context
// bytes hold it during that run; WAMAttackTimingNode 0xfd7350 (port/wam/nodes.cpp) reads it.
struct AttackTimingRun {
  const uint32_t* who;      // {hero handle, move handle}
  uint8_t* result;          // +0 set to 1 when a timing was picked, +8 the WamAttackTiming it fills
  WamPickerEngine* engine;  // AnimParam
};

// Everything outside the picker, the move pool and the graph, one virtual per MSM2 call. Pointers to other components
// are their MSM2 byte images (the other agents' ports keep those layouts).
class WamPickerEngine : public World {
 public:
  // Globals the code reads (the host's frame clock and settings).
  double now = 0;            // 0xc10e6f8
  double gameTime = 0;       // 0xc10e6e0 (variety cooldowns)
  double rate = 0;           // 0xc10e6a0 (with dt: the per-update hold step dt / rate)
  double dt = 0;             // 0xc10e6e8
  float holdLimit = 0;       // 0x99c9b84 (WAMGraphSystem static: the press-and-hold limit)
  float facingLimit = 0;     // 0x99c9b90 (the lock-on facing dot limit)
  int32_t forcedVariety = 0; // 0xba9ba1c (a debug variety id, 0 off)
  uint8_t noAttackTiming = 0;// 0xb216100 (skips the move's AttackTiming graph at a start)
  int32_t gameMode = 0;      // 0x9efc0e4 (3 or 4 with recordsOff: no target records, 0xfbec00)
  uint8_t recordsOff = 0;    // 0xba9d9b0

  virtual WamSystem& System() = 0;  // the WAMGraphSystem 0x1499c9ba0

  // Hero components and reads.
  virtual input::ButtonCache& Buttons() = 0;          // [cache+0x68] HeroButtonCache
  virtual float StickAmount() = 0;                     // 0x1136cb0([cache+0xb8])
  virtual Vec3 StickDirection() = 0;                   // 0x1136c70([cache+0xb8], &out)
  virtual void StickAdjust(Vec3* dir, float* amount) = 0;  // 0xf31670(actor, dir, amount, 1, 0.7f, 0, 0)
  virtual float InputWindow() = 0;                     // 0x1137d30([cache+0xb8], 0, -1.0f)
  virtual float AnimTime() = 0;                        // 0x28cc750([cache+0x50], 0)
  virtual uint32_t InputAction(uint32_t input) = 0;    // 0x381260(0x14ac3d400, input)
  virtual bool AbilityLocked(uint32_t lock) = 0;       // HeroAbilityLock [cache+0x60] vf14 0x33cf2b0
  virtual const uint8_t* HeroMatrix() = 0;             // [actor]: the world matrix (+0x20 forward, +0x78), null none
  virtual uint32_t HeroHandle() = 0;                   // 0x29ba730(picker): the actor's handle
  virtual Vec3 HeroPosition() = 0;                     // Driver_ActorPosition 0x29ba760(picker)
  virtual uint8_t TraversalMode() = 0;                 // [[cache+0x148]+0x48] (1 aims the swing hunter, 2/3 perch)
  virtual const Vec3* HeroMotion() = 0;                // 0x10a1170([cache+0x240]): its +0x50, null without
  virtual bool HeroZipLaunching() = 0;                 // Actor_FindComponent(actor, HeroStateZipToPointLaunch 0xb255bb0)
  virtual uint32_t HeroCacheHandle() = 0;              // Actor_FindComponent(hero, HeroPointerCache 0xb1f26d0) +0x1c
  virtual const uint8_t* HeroComponentAe905c0() = 0;   // Actor_FindComponent(actor, 0xae905c0): +0x1078 / +0x1150 /
                                                       // +0x1164 / +0x1178 (null none)
  virtual double ActorClock() = 0;                     // 0x28a5340(actor)
  virtual float ComboResetTime() = 0;                  // 0x10b7370([cache+0x178]) +0x710
  virtual uint32_t Random() = 0;                       // Xorshift128 0x307ec20

  // The lock-on component (picker +0x5c) and the swing point hunter (+0x54).
  virtual uint8_t* LockComponent() = 0;                // 0x29bd7b0(picker+0x5c), null none
  virtual void LockComponentUpdate(uint8_t* c) = 0;    // 0xfab2f0(c)
  virtual hunter::Hunter* SwingHunter() = 0;           // 0x29bd7b0(picker+0x54)
  virtual hunter::HunterEngine& HunterEngine() = 0;
  virtual bool SwingAttachPoint(const Vec3& from) = 0; // SPH_GetAttachPoint 0xf475b0([cache+0x280], from, ...)

  // Target side (HeroWAMTargetPicker [cache+0x1e8] / picker +0x50, claude-wam-targets).
  virtual void TargetPickerUpdate() = 0;               // 0xfb7c80([cache+0x1e8])
  virtual void TargetPickerPost() = 0;                 // 0xfada70([cache+0x1e8])
  virtual uint8_t* TargetPickerComponent() = 0;        // 0x29bd7b0(picker+0x50): records +0x50 (8 x 0x1b0)
  // 0xfc8320(picker, out, dir, o4, o5, o6, o7, a8): the target pick; returns out (its handle).
  virtual uint32_t* TargetPick(WamPicker* p, uint32_t* out, const uint8_t* dir, uint32_t* o4, uint8_t* o5,
                               uint8_t* o6, uint64_t* o7, uint64_t a8) = 0;
  // 0xfc97e0(picker, ctx + 0x70, block): the context's target part.
  virtual void TargetContext(WamPicker* p, uint8_t* tctx, const uint8_t* block) = 0;
  virtual void TargetList1(uint8_t* list, uint32_t target) = 0;  // 0xfb2930([cache+0x1e8], ctx+0xcc, target)
  virtual void TargetList2(uint8_t* list, uint32_t target) = 0;  // 0xfb3600(.., ctx+0xd8, ..)
  virtual void TargetList3(uint8_t* list, uint32_t target) = 0;  // 0xfb31c0(.., ctx+0xe4, ..)
  virtual uint64_t TargetGraph(const uint8_t* targetComp) = 0;   // 0xfddd50(target ctx +0x10, &out)
  virtual bool HasTargetRecords() = 0;                           // [cache+0x210] != 0
  virtual const float* TargetRecord190(uint32_t target) = 0;     // 0xfbe9c0([cache+0x210], target)
  virtual bool TargetReachable(uint32_t move, uint64_t targetActor) = 0;  // 0xfc6100's 0xfb8d00 + 0x69a3d0 block
  // 0xfc8c70: the move's target callback (move +0xf0, on component +0xe8 at +0xf8) with the query block.
  virtual bool MoveTargetCallback(const WamMove& m, uint8_t* block) = 0;

  // User side (HeroWAMUser [cache+0x1f0], claude-wam-user).
  virtual void UserContext(WamPicker* p, uint8_t* ctx, const uint8_t* block) = 0;  // 0xfc9460(picker, ctx, block)
  virtual bool UserState(uint32_t mask) = 0;           // 0xfb94e0(user, mask): user +0xec & mask (0xfda640: false
                                                       // without a user, where MSM2 skips the call)
  virtual bool UserFba430() = 0;                       // 0xfba430(user): not ability locks 0x38 / 3
  virtual bool UserFba480() = 0;                       // 0xfba480(user)
  virtual uint64_t UserGraph() = 0;                    // 0xfb9cb0(user, &out)
  virtual bool UserKillingBlow(uint32_t move, uint64_t targetActor) = 0;  // 0xfbcc30(user, move, target)
  virtual void ComboTagsAdd(const uint64_t* tags) = 0;     // 0xfc30f0([cache+0x200], tags)
  virtual void ComboTagsRemove(const uint64_t* tags) = 0;  // 0xfc37c0([cache+0x200], tags)
  // The same on the target's combo component (its WAMTarget 0xb2173d0 +0x68 handle), skipped without one.
  virtual void TargetComboTagsAdd(uint64_t targetActor, const uint64_t* tags) = 0;
  virtual void TargetComboTagsRemove(uint64_t targetActor, const uint64_t* tags) = 0;

  // The graphs.
  virtual uint64_t GraphManager() = 0;                 // 0x29bd7b0(picker+0x58) (context +0xf0)
  // [[0x2bbed00(node)]+8]+8: the handle of the graph instance an action node belongs to (a move's +0xc).
  virtual uint32_t GraphInstanceHandle(const Instance& in) = 0;
  virtual Instance* GraphInstance(uint64_t id) = 0;    // 0xfcd320(manager, id), null without
  virtual bool Comp60HasGraph(uint32_t target) = 0;    // 0x29bd7b0(picker+0x60) vf 0x4b0(target), false without
  virtual uint64_t Comp60Graph() = 0;                  // 0x8b45b0(comp, &out)

  // Other components of actors (Actor_FindComponent 0x29bd860 / 0x29bea20), null without.
  virtual const uint8_t* WamTargetOf(uint64_t actor) = 0;   // WAMTarget 0xb2173d0
  virtual const uint8_t* MoverOf(uint64_t actor) = 0;       // MoverStandard 0xc22b320
  virtual const uint8_t* MatrixOf(uint64_t actor) = 0;      // [actor] (+0x34 the height)
  virtual bool DriverCheck(uint64_t actor, uint32_t hash) = 0;  // 0x3258070(actor, hash, 1)
  // The variety filters' hero checks: 0x1613060(0x14b6c2978), 0x1069210 / 0x10699a0([cache+0x78]),
  // 0x10ede10([cache+0x180], &out, 1, mask), 0xef6830 / 0xef6860([cache+0x70]).
  virtual bool Setting6c2978() = 0;
  virtual int32_t Web1069210() = 0;
  virtual bool Web10699a0() = 0;
  virtual bool HasWeb78() = 0;                         // [cache+0x78] != 0
  virtual bool Web10ede10(uint32_t mask) = 0;          // false when [cache+0x180] is null (MSM2 skips the call)
  virtual bool HasEf70() = 0;                          // [cache+0x70] != 0
  virtual bool Ef6830() = 0;
  virtual bool Ef6860() = 0;

  // The start's anim requests (the hero's anim component 0xba9e3a0 and its configs, 0x14ba9da60).
  virtual uint32_t CurrentAnim() = 0;                      // Handle_Get 0x28d2480(anim comp +0x70)
  virtual uint32_t AcquireAnim(uint32_t anim) = 0;         // 0x28ce180(comp, &out, anim, 0)
  virtual void ReleaseAnim(uint32_t h) = 0;                // 0x28cc150(comp, h)
  virtual uint64_t AnimAsset(uint32_t h) = 0;              // 0x28b6720(0x14ba9da60, h), 0 none
  virtual float AnimLength(uint64_t asset) = 0;            // asset +0x400
  // EntityConfig_Begin 0x3256630(cfg, actor, asset, 0, 1e30) then EntityConfig_Float 0x3256e90(cfg, hash) per call,
  // in the order the code asks (each Begin starts a new sequence: AnimConfigBegin).
  virtual void AnimConfigBegin(uint64_t asset) = 0;
  virtual float AnimConfigFloat(uint32_t hash) = 0;
  virtual float AnimConfigRange(uint64_t asset, uint32_t hash) = 0;  // EntityConfig_Range 0x3257000(actor, asset, hash)
  virtual void AnimRequest(const uint8_t* request) = 0;    // 0x3b5da0(actor, request)
  // WAMAttackTimingNode 0xfd7350: Actor_FindComponent(actor, anim component 0xba9e3a0) and 0x28d2a10(comp +0x70, &out,
  // hash, 1): the actor's float anim parameter (0 without it).
  virtual float AnimParam(uint64_t actor, uint32_t hash) = 0;
  virtual void AnimPlay(uint32_t anim) = 0;                // 0x3b5ec0(actor, anim)
};

// 0xfcb280: the per-frame update (input slots, buffered action, the target records, the swing hunter's aim).
void PickerUpdate(WamPicker& p, WamPickerEngine& e);
// 0xfc7740(p, q, kind, button, a5, flags, graph): the attack query; true with a move in q.
bool PickerQuery(WamPicker& p, WamQuery& q, int32_t kind, int32_t button, uint64_t a5, uint32_t flags,
                 const uint64_t* graph, WamPickerEngine& e);
// 0xfca200(p, move): starts the move.
void PickerStart(WamPicker& p, uint32_t move, WamPickerEngine& e);

// Sub-functions (exe oracles run them on their own).
bool PickerPick(WamPicker& p, WamQuery& q, int32_t kind, int32_t button, uint64_t a5, uint32_t flags,
                const uint64_t* graph, WamPickerEngine& e);  // 0xfc7b30
void BufferAction(WamPicker& p, int32_t slot, WamPickerEngine& e);  // 0xfc67c0
uint32_t NextMove(WamPicker& p, uint32_t move, WamPickerEngine& e);  // 0xfc8c70
void FillResult(WamPicker& p, WamQuery& q, WamPickerEngine& e);  // 0xfc68a0
bool ValidMove(WamPicker& p, const Context& ctx, uint32_t move, WamPickerEngine& e);  // 0xfc6100
uint8_t ButtonKind(WamPicker& p, int32_t kind, WamPickerEngine& e);  // 0xfca4b0
void GraphIds(WamPicker& p, Context& ctx, const uint8_t* block, WamPickerEngine& e);  // 0xfc9600
bool CollectCandidates(WamPicker& p, Candidates& out, Context& ctx, const uint8_t* block, WamPickerEngine& e);  // 0xfc6bc0
void Evaluate(WamPicker& p, Candidates& out, Context& ctx, const uint8_t* block, uint64_t graph,
              WamPickerEngine& e);  // 0xfca810
void BuildMove(WamMove& m, Candidates& c, const uint8_t* block, const Context& ctx, WamPickerEngine& e);  // 0xfbdc20
uint32_t FollowUps(WamPicker& p, Context& ctx, const uint8_t* block, uint32_t move, WamPickerEngine& e);  // 0xfc6f40
// 0xfdb4d0(system, out, candidates, count, who): the anim variety; out: {i32 candidate, u64 variety, u64, f32 weight,
// u8}. who: {hero handle, target handle, u64 cache, u64 &ctx+0x70}.
bool PickVariety(WamSystem& s, uint8_t out[0x20], const Candidates& c, int32_t count, const uint8_t* who,
                 WamPickerEngine& e);
// 0xfbec00(target picker component, target, flags, aim): the target's record (+0x50 + 0x1b0 i); none while gameMode
// (0x9efc0e4) is 3 or 4 with recordsOff (0xba9d9b0).
void TargetRecord(uint8_t* tp, uint32_t target, uint32_t flags, const uint8_t* aim, int32_t gameMode, uint8_t recordsOff);
bool LockOnClosed(const WamPicker& p, float t);  // 0xfc9d30
bool InLockOn(const WamPicker& p, int32_t kind, float t);  // 0xfc9d50
bool ComboWindow(WamPicker& p, WamPickerEngine& e);  // 0xfc9d90
void ClearBuffered(WamPicker& p, float window, double now);  // 0xfc6450
void LockOnEntry(state::WamLockOn* lock, WamPicker& p, uint32_t move, uint32_t anim, WamPickerEngine& e);  // 0xfc5e30
// 0xfc5a00(p, timing, move): the move's anim request with up to four timed sections from the timing; false without a
// timing, a move, a positive anticipation / action / recovery or the anim's config.
bool LockOnRequest(WamPicker& p, const WamAttackTiming* timing, uint32_t move, WamPickerEngine& e);
void ApplyTags(WamPicker& p, uint32_t move, uint64_t targetActor, WamPickerEngine& e);  // 0xfc57a0
void RemoveTags(WamPicker& p, uint64_t targetActor, WamPickerEngine& e);  // 0xfca5c0
// 0xfca0b0 (HeroWAMUser 0xfbabf0 at a move's end): +0x74 / +0x70 take the move by the AnimImpactEventManager's last
// fired impact (+0x1184), the lock-on component's +0x58 cleared (0xfab1e0), the target's combo tags removed, the move
// and the last move released, the lock-on entry, the window (-1) and the combo time cleared.
void PickerMoveEnd(WamPicker& p, WamPickerEngine& e);
void LockComponentStart(uint8_t* c, uint32_t move, WamSystem& s);  // 0xfab200
bool MoveFilterMatch(const WamMove& m, const state::WamMoveFilter& f, const uint64_t* tags);  // 0xfbd980
// 0x307f6a0 (via 0x3080580): MSM2's qsort (Bentley-McIlroy) on n elements of es bytes.
void Qsort(uint8_t* a, size_t n, size_t es, int64_t (*cmp)(const uint8_t*, const uint8_t*));
// 0xfd6cb0 / 0xfd6b50: an action node's HeroTags / TargetTags inputs as a mask (cached in the node +0xc8 / +0xd0).
uint64_t HeroTagsOf(Instance& in, uint8_t* node);
uint64_t TargetTagsOf(Instance& in, uint8_t* node);

}  // namespace msm2::wam
