// The bot react graph (docs/re/enemy-react.md "The react graph and BehaviorBotReactGraph"): a NodeGraph asset
// (the hunter's nodegraph/botreact/Enm_kraven_melee_reacts.botreact.nodegraph, gta/plugin/tools/wam_graph.py builds it)
// run on MSM2's generic NodeGraph runtime (msm2/wam_graph.h) with the BotReact node handlers. A hit runs its
// DamageIncoming starts (0x4c7390) when the packet arrives and its DamageImpact starts (0x4c76e0) when the hero's synced
// manager lets the guest join; each run fires the start nodes' signals in priority order and queues the reaction nodes
// its checks reach (the Queue handler 0x4dc2c0: node id and data into the context's candidates +0x8d8, at most 32);
// 0x4c9c90 then keeps the first queued node of each kind: BotReactSyncedNodeBaseDef (the synced reaction),
// BotReactFullBodyNodeBaseDef (the attack reaction), BotReactAttackResponseNodeBaseDef, the partials and the damage mods.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "msm2/math.h"
#include "msm2/wam_graph.h"

namespace msm2::bot {

// The context a run reads (0xbe0 bytes, MSM2's layout; BotReactGraphComponent vf12 0x4c58c0 builds it). The fields
// the ported handlers read are named; the rest stay as MSM2 left them.
struct ReactContext {
  alignas(16) uint8_t b[0xbe0];
  template <class T> T& at(size_t off) { return *reinterpret_cast<T*>(b + off); }
  template <class T> const T& at(size_t off) const { return *reinterpret_cast<const T*>(b + off); }
  enum : size_t {
    kBot = 0x20,            // u32 the bot's actor id
    kPacket = 0x28,         // the DamagePacket image (0x298): +0x138 damager, +0x150 knockback, +0x1cc damage hash
    kDamager = 0x160,       // u32 = packet +0x138
    kKnockback = 0x178,     // i32 = packet +0x150 (KnockbackLevel)
    kDamageHash = 0x1f4,    // u32 = packet +0x1cc
    kFlags2c0 = 0x2c0,      // u32: bits 0 / 1 movement state, 2 aware, 4 hit reacting, 5 attack response, 6 wants panic,
                            // 7 vaulting
    kMovePhase = 0x2c4,     // i32 (CheckMovePhase: 1, 2, 3, else the first output)
    kReactName = 0x2cc,     // u32 the current reaction's name (0: not reacting; CheckAlreadyReacting, CheckReactName)
    kComboName = 0x2d8,     // u32 (CheckComboName)
    kLastComboName = 0x2dc, // u32 (CheckLastComboName)
    kDamagerState = 0x2e4,  // u32 the damager's WAM state bits (CheckDamagerWAMState)
    kComboTags = 0x2e8,     // u64[] the combo tag bits (CheckWAMComboTag)
    kHeight = 0x2e0,        // f32 the bot's height off the ground (CheckHeightOffGround)
    kAngle = 0x328,         // f32 (CheckMaxAngle: |angle| < the def's)
    kReactingToMove = 0x348,// u32 the move the bot reacts to (CheckReactingTo)
    kReactingToName = 0x34c,// u32
    kHitHistory = 0x350,    // 8 x {u32 move, f32 game time} (0x692ab0)
    kSpecialHistory = 0x3d8,// 8 x {u32 special react, f32 game time, u32} (0x692b60)
    kMeters = 0x4f0,        // 11 x {u32 name, u8 full} stagger meters, count +0x548
    kMeterCount = 0x548,
    kTargetFlags = 0x4d8,   // u32 the WAM target flags (CheckWAMTargetFlags)
    kPose = 0x4dc,          // i32 1 ground on the back, 2 prone, 3 airborne (CheckGroundBack / CheckProne / CheckAir)
    kFlags8d4 = 0x8d4,      // u8: bit 0 skills (CheckSkillEquipped), bit 2 wants a synced react
    kCandidates = 0x8d8,    // 32 x {u64 node id, u64 data, u32 -1, u32 0}; count +0xbd8
    kCandidateCount = 0xbd8,
  };
};
static_assert(sizeof(ReactContext) == 0xbe0);

// What the handlers ask outside the context and the graph.
class ReactWorld {
 public:
  virtual ~ReactWorld() = default;
  // The packet's move: its custom data kCdMove 0xf74cf9d6 (0x3426610) as a WAM move (0xfbe2c0); null without one.
  virtual const uint8_t* PacketMove(const ReactContext& ctx) = 0;
  // 0xfbe2c0 on a move handle the context keeps (CheckReactingTo, the hit history); null for none.
  virtual const uint8_t* Move(uint32_t handle) = 0;
  // 0xbe08d0(packet): the packet's special react, -1 without one.
  virtual int32_t SpecialReact(const ReactContext& ctx) = 0;
  // 0x3426850(packet, hash): the packet holds custom data `hash`.
  virtual bool CustomData(const ReactContext& ctx, uint32_t hash) = 0;
  // The hero's inventory vf+0x178(item, 1) (0xf06f50 +0xc8, 0x14b4290); false without it.
  virtual bool HeroHasItem(int64_t item) = 0;
  // The damager's SyncedAnimManagerGame holds the bot as a guest that has not started (0x36a0db0(m, bot, 4) and not
  // 0x36a0d30(m, bot)).
  virtual bool GuestWaiting(const ReactContext& ctx) = 0;
  // 0x693620(bot): the bot's WAM hit count cleared (ResetWAMHitCount; the hit history the context's +0x350 copies).
  virtual void ResetHitCount(const ReactContext& ctx) = 0;
  // The game clock 0xc10e6e0 as a float (vcvtpd2ps).
  virtual float Now() = 0;
};

// A run's result: the first queued node of each kind (null: none), as 0x4c9c90 with its last argument 0 keeps them.
struct ReactResult {
  const wam::GraphNode* synced = nullptr;    // BotReactSyncedNodeBaseDef
  const wam::GraphNode* attack = nullptr;    // BotReactFullBodyNodeBaseDef
  const wam::GraphNode* response = nullptr;  // BotReactAttackResponseNodeBaseDef
};

class ReactGraph {
 public:
  explicit ReactGraph(const wam::Graph& g);
  ~ReactGraph();
  // 0x4c76e0: the DamageImpact starts' run on ctx.
  ReactResult Impact(ReactContext& ctx, ReactWorld& w);
  // 0x4c7390: the DamageIncoming starts' run on ctx.
  ReactResult Incoming(ReactContext& ctx, ReactWorld& w);
  // 0x4c88f0: the run of one output signal of a reaction node (its plug id: a synced reaction's OnRelease, def +0x60,
  // at its release; its OnDone, +0x80, at its end) on ctx; later candidates win.
  ReactResult Output(uint64_t plugId, ReactContext& ctx, ReactWorld& w);
  enum : size_t { kSyncedOnRelease = 0x60, kSyncedOnDone = 0x80 };  // the synced node def's output plugs
  // Handler entries the last run ran (node index, handler rva), for replays.
  std::vector<wam::Instance::Step> trace;

 private:
  struct Impl;
  Impl* m_;
};

// The node def type hash's base chain holds `base` (the reflect descriptors' +0x10 links of the react node defs).
bool ReactDefIsA(uint32_t cls, uint32_t base);

// ---- a synced reaction that does not start, and the generic death (docs/re/enemy-react.md "A hit that kills") ----

// What 0x69dae0(bot, move handle, manager) reads through its callees.
struct UnsyncedIn {
  const uint8_t* move = nullptr;     // 0xfbe2c0(handle): the WAM move (+0x90 its def, +0x1b8 bit 2 its own flag copies)
  const uint8_t* synced = nullptr;   // 0x699ec0(move): its WAMDamageApplicationType_Synced; null for another type
  const uint8_t* target = nullptr;   // the bot's WAMTarget (0x29bd7b0 of bot +0x334): its state flags +0x108 / +0x10c
  bool dead = false;                 // 0x34712c0 of the bot's actor: none, or its Health's vf10
  const uint8_t* manager = nullptr;  // the SyncedAnimManagerGame (the argument, else the hero's): +0xbc0 its mode
  bool guest = false;                // 0x36a0db0(manager, bot, 4): it holds the bot as a guest
  bool guestFlag20 = false;          // 0x36a0d70(manager, bot): the participant's flags +0x340 bit 5
};
// 0x69dae0: the bot does not take the move's synced reaction (BotReactSyncedNodeDef's start 0x4ba8e0 asks it for a
// node whose OnRelease and OnDone plugs have no connection, then fails and allows the generic reaction). Never for a move with NoIgnore (WAMDamageProperties +0x5d, def +0x2c5) or def +0x1f2;
// else for a target that is down (flag 4) unless IsProneTargeter (+0x5f), for a dead bot with the application's
// AllowUnsyncedDeathReaction (+0x28), for a target off the ground (no flag 0x1000) unless IsAirTargeter (+0x60), and
// for a guest of a mode 1 manager whose participant has flag 0x20.
bool Unsynced(const UnsyncedIn& in);

// ---- BotReactSyncedNodeDef's start 0x4ba8e0(behavior, the result's synced slot, hit, node def, &genericOnFail) ----

// The BotStateSyncedHitReact params it fills (0x4c bytes, constructor 0x887a50).
inline constexpr size_t kSyncedParamsSize = 0x4c;
enum : size_t {
  kSpDamager = 0x24,    // u64 the damager's entity handle (0x34d2ae0 of the slot's +0x298)
  kSpClass = 0x30,      // u32 the guest class
  kSpAirMode = 0x40,    // i32 1 / 2 (the node's +0xb4, else the move's IsAirTargeter + 1), 0 without a move
  kSpWallOff = 0x46,    // u16 1 with the packet's custom data 0x96f689f2 holding 1 or 3
  kSpFlag4a = 0x4a,     // u8 1 with the node's +0xba
};
// What the start asks outside itself, in its order.
class SyncedStartEnv {
 public:
  virtual ~SyncedStartEnv() = default;
  // The damager's SyncedAnimManagerGame: 0x28a8970 of the slot's +0x298, then its component 0xb87e080 (0x29bd860 /
  // 0x29bea20); null without either. Its +0xbc0 (mode) is read.
  virtual const uint8_t* DamagerManager(const uint8_t* slot) = 0;
  virtual bool Guest(const uint8_t* manager) = 0;                     // 0x36a0db0(manager, the bot's handle, 4)
  virtual bool ManagerAction(const uint8_t* manager, uint32_t hash) = 0;  // 0x16ed4d0(manager, the slot's +0x1cc)
  // The node's output plug (def +0x60 OnRelease, +0x80 OnDone) has a connection in the graph: its entry (0x45b580 on
  // the graph instance of 0x4aea40), its plug id (0x2bc5e80), the count in the graph's source map (0x3091c80 on
  // [0x4c6e80 of the component 0x29bd7b0(behavior +0x84)] +0x108).
  virtual bool Connected(const uint8_t* plug) = 0;
  // 0x4b0400(behavior) is not null and 0x69dae0(it, move handle, manager) (msm2::bot::Unsynced).
  virtual bool Unsynced(uint32_t move, const uint8_t* manager) = 0;
  virtual void ParamsInit(uint8_t* params) = 0;                       // 0x887a50
  virtual uint64_t DamagerHandle(const uint8_t* slot) = 0;            // 0x34d2ae0(out, slot +0x298)
  virtual uint32_t ManagerClass(const uint8_t* manager) = 0;          // 0x369f1c0(manager, the bot's handle)
  virtual bool HasClass(uint32_t cls) = 0;                            // 0x3258070(the bot's actor, cls, 1)
  virtual bool Custom(const uint8_t* slot, uint32_t hash, uint8_t* out, uint32_t size) = 0;  // 0x3426610(out, size, slot, hash)
  virtual const uint8_t* Move(uint32_t handle) = 0;                   // 0xfbe2c0
  // The state change to BotStateSyncedHitReact (class 0x3f6410): 0x327c590 at once or the deferred list 0xc1e3d78.
  virtual void SetState(const uint8_t* params) = 0;
  virtual void Started(const uint8_t* slot, uint32_t hit, uint8_t b0) = 0;  // 0x4b1a50(behavior, 1, slot, hit, node +0xb0)
  // 0x4aecf0(behavior, slot, node +0xc0, the type, 0, 0, 0.0): the wall reaction, WallHitReactionTypeNone (none true)
  // for a node with a follow-up, else WallHitReactionTypeLight.
  virtual void WallReaction(const uint8_t* slot, uint64_t nodeC0, bool none) = 0;
};
// 0x4ba8e0. False without starting the reaction: no manager of the damager that holds the bot as a guest in mode 1
// for the slot's action; the bot stays out (Unsynced, asked only for a node whose OnRelease and OnDone have no
// connection: *genericOnFail = true); the bot's graph lacks the guest class. *genericOnFail is the node's +0xb9
// otherwise. slot: the result's synced slot (the packet image; +0x298 the damager, +0x29c the move handle).
bool SyncedStart(const uint8_t* slot, uint32_t hit, const uint8_t* node, bool* genericOnFail, SyncedStartEnv& env);

// The launch 0x4bc180 (the generic death: BotStateRagdollGame for a dead bot no death animation took, 0x4b4fa0) gives
// the ragdoll: none unless the mover is within 0.1 m of the ground (+0x6dc), the bot's +0x3dd bit 1 and the
// behavior's +0x498 bit 4 are clear and its phase (+0x34) is not 0x13 (blocked: any of them); then the last packet's
// HitDirection (behavior +0x270) times a speed drawn between 3 and 6 m/s for its knockback level (+0x1d8) 2 or 3,
// between 12 and 16 for 4 and above (0x38b4f0: min + (max - min) u, u = float(Xorshift128 >> 8) * 0x33800001; draw: the
// generator's word, read only when a speed is drawn). False without a launch.
bool GenericDeathLaunch(int32_t knockback, float groundDistance, bool blocked, const Vec3& hitDirection, uint32_t (*draw)(void*), void* rng, Vec3* velocity);
// 0x4bc180's dead test: asked without force (dl 0), a bot whose Health is not dead (vf10 0x43e030: 0 >= its health +0xd0) and has no +0x100 bit 1 keeps its state
// and the function answers 0 (BehaviorBotReactGraph's per-frame probes: dev/kill-1 frame 3941, a hunter at 420.5 of 437.5).
bool GenericDeathDue(bool forced, float health, uint8_t healthFlags);
// 0x16ed4d0(manager, hash): the SyncedAnimManagerGame's damage hash (+0xc98) is none or the slot's.
bool ManagerAction(const uint8_t* manager, uint32_t hash);
// 0x369f1c0(manager, handle): the guest class (+0x3c) of the manager's participant (0x344 each from +0x4c, their count +0xa18) with that handle; 0 without it.
uint32_t ManagerClass(const uint8_t* manager, uint32_t handle);

// ---- the death animation 0x4b4fa0(behavior, the reaction's slot, hit, class, forced, wait) ----
// What BehaviorBotReactGraph vf15 0x4a9080 tries first for a dead bot whose synced reaction did not start (then the generic death 0x4bc180), and
// BotReactDeathAnimNodeDef's executor. It picks an anim class the bot's graph has and changes the state to BotStateDeathAnimGame (class 0x3f5330, params of
// 0x823380, 0x84 bytes), reaction phase 9.
inline constexpr size_t kDeathParamsSize = 0x84;
enum : size_t {
  kDpDir = 0x24,       // 3 f32: the hit direction block of 0x32cf5c0 (the packet's HitDirection); +0x40 its flags (the constructor 0x32f0ea0: bit 0)
  kDpClass = 0x44,     // u32 the anim class (the constructor's default: Death)
  kDpTurn = 0x58,      // u8 the packet's vf15(0x22)
  kDpFlag5c = 0x5c,    // u8
  kDpWait = 0x5d,      // u8 the function's last argument (the state is not done until its animation is: slot 7 0x32f15f0)
  kDpFlag60 = 0x60,    // u8
  kDpDamager = 0x68,   // u64 0x34d2ae0 of the damager's handle
  kDpTime = 0x74,      // f32 a knock-back node's +0xb4 .. +0xb8 by the packet's +0x158; +0x78 u8 0 with it
  kDpFlag7a = 0x7a,    // u8 1 for a behavior in reaction phase 2
};
inline constexpr uint32_t kClassProneGroundKnockback = 0x05b47e80, kClassReactKnockdown = 0x41b07f54, kClassDeath = 0xfe1419ef,
                          kClassReactWebZapDeath = 0x23a898f8;
class DeathAnimEnv {
 public:
  virtual ~DeathAnimEnv() = default;
  virtual const uint8_t* Lock() = 0;                    // 0x29bd7b0(behavior +0x80): its +0x29a bit 0 stops the function
  virtual const uint8_t* Health() = 0;                  // [[behavior +8] +0xd8]
  virtual bool Dead(const uint8_t* health) = 0;         // its vf10 (0x43e030)
  virtual void ParamsInit(uint8_t* params) = 0;         // 0x823380
  virtual bool HasClass(uint32_t cls) = 0;              // 0x3258070(the bot's actor, cls, 1)
  // The bot's last packet: the HitReactGame's component ([[behavior +8] +0xe8] +0x1c, IsA 0xadf08f0) +0x70. Used when the slot is not valid.
  virtual const uint8_t* LastPacket() = 0;
  virtual bool Valid(const uint8_t* slot) = 0;          // 0x696ea0
  virtual void ParamsPacket(uint8_t* params, const uint8_t* packet) = 0;  // 0x32f1da0(params, the bot's actor, packet)
  virtual uint32_t TargetFlags() = 0;                   // the WAMTarget (0x29bd7b0(behavior +0x70)): +0x108 | +0x10c
  virtual const uint8_t* Damager(const uint8_t* slot) = 0;  // 0x28a8970(slot +0x298)
  virtual void BotPosition(float out[3]) = 0;           // 0x378800 of the bot's actor (zero without one)
  virtual void Position(const uint8_t* actor, float out[3]) = 0;  // 0x378800
  virtual bool IsKnockback(const uint8_t* node) = 0;    // the slot's attack reaction node (+0x2c8): its vf8(0x1e0ba6c3 BotReactKnockbackNodeDef)
  virtual bool PacketFlag(const uint8_t* packet, uint32_t n) = 0;  // the packet's vf15(n)
  virtual const uint8_t* Actor(uint32_t handle) = 0;    // 0x28a8970 of the damager's handle
  virtual bool ActorHas(const uint8_t* actor, uint32_t componentRva) = 0;  // 0x29bd860 / 0x29bea20 on an actor (null: the bot's) with the key at that rva
  virtual uint64_t Handle(uint32_t handle) = 0;         // 0x34d2ae0
  virtual void SetState(const uint8_t* params) = 0;     // 0x4ac790(behavior, params): BotStateDeathAnimGame
  virtual void Phase() = 0;                             // 0x4b1ad0(behavior, 9, 1, 6)
};
// 0x4b4fa0. False without a state change: the lock; a bot that is not forced, not dead and without the Health's +0x100 bit 1; no class. The class, first
// that holds: cls when the graph has it; with a valid slot that names a move (+0x29c) and a target that is down (flag 4), ProneGround_Knockback; then only
// for a target on the ground (flag 0x1000): 0x8ee0a6de for a damager with component 0xaeadbc0 (the function then FAILS all the same, as the exe does),
// 0x5eb70501 for the packet's +0x13c == 4, React_WebZap_Death for a bot with component 0xb8792d0 or 0xb87a210, 0x756eae73 with component 0xb877d70,
// React_Knockdown for knockback level 5, Death for a level above 1. A valid slot with a move raises the level to 5: a melee hit that kills gives
// React_Knockdown where the graph has it. phase: the behavior's +0x34.
bool DeathAnim(const uint8_t* slot, uint32_t cls, bool forced, uint8_t wait, uint8_t phase, DeathAnimEnv& env);

// 0x32cf830: the kHitDirection tag (0xd2af81f0) of a hit direction against the bot's forward, both taken in the ground plane (x, z) and normalized. A
// direction shorter than 1e-4 on both axes: Front. twoWay (the direction block's flag bit 0, set by the death animation's params): Front when the dot
// product is below 0, else Back. Otherwise Front below -0.707 and Back above 0.707 unless sides (bit 1), else Left / Right by the cross product's sign
// (mirror turns it). BotStateHitReact's anim start 0x32f1e70 sets it through 0x32ceed0 before it requests the class.
inline constexpr uint32_t kTagHitDirection = 0xd2af81f0, kHitDirectionFront = 0x85e3862c, kHitDirectionBack = 0xcb6bc5db, kHitDirectionLeft = 0xdcc2e384,
                          kHitDirectionRight = 0xcfd291ce;
uint32_t HitDirection(const float dir[3], const float facing[3], bool twoWay, bool sides, bool mirror);

}  // namespace msm2::bot
