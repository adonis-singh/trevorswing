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

// ---- BotStateDeathAnimGame (vtable 0x5302ce8, 0x120 bytes) and BotStateDeathAnimLocal (0x5367e70): the state 0x4b4fa0 starts ----
// docs/re/enemy-react.md "Round twenty". The ports work on the state's image (MSM2's offsets) and ask the engine through DeathStateEnv.
inline constexpr size_t kDeathStateSize = 0x120;
enum : size_t {
  kDsAnim = 0x60,       // i32 the anim instance's handle (<= 0: none)
  kDsScaleFrom = 0x64,  // f32, f32 +0x68: the clip times a knock-back distance is scaled between (0x823410)
  kDsParams = 0x78,     // the params' first 0x68 bytes (state +0x78 + n = params +n)
  kDsRagdoll = 0xe0,    // u32 the handle of the actor's component 0xc1e7f60 (the ragdoll's; the local state's gate asks it)
  kDsScaler = 0xe4,     // u32 the handle of the root motion scaling component (params +0x63)
  kDsPause = 0xe8,      // u32 the hit pause's handle
  kDsImpacted = 0xf0,   // u8 set by the state's impact handler
  kDsScaled = 0xf1,     // u8 the root motion is scaled by +0xf4 (y) and +0xf8 (x, z)
  kDsScaleY = 0xf4,
  kDsScaleXZ = 0xf8,
  kDsScaleOff = 0xfc,   // f32 the clip's AnimScaleTranslationOffEvent (-1: none): past it the scaling ends
  kDsBlend = 0x100,     // f32 the class request's blend time
  kDsPop = 0x104,       // u8 PopMotionToHitDirection
  kDsDeleteOnImpact = 0x105,
  kDsStill = 0x106,     // u8: the Update moves the bot by nothing
  kDsDamager = 0x108,   // u32
  kDsBlanketA = 0x114,  // u32 (-1: none), u32 +0x118: the WebBlanketActivateEvent's words; +0x11c u8 sent
};
inline constexpr uint32_t kEventAnimRagdoll = 0x8b8bf08f, kEventScaleTranslationOff = 0xa2db0e32, kEventSyncedAnimImpact = 0x5c8c0ec0,
                          kTagHitLocation = 0xd7569c2c, kHitLocationTorso = 0x7553f95f, kTagIndex = 0x6db5aa73;
class DeathStateEnv {
 public:
  virtual ~DeathStateEnv() = default;
  // Engine calls the ports make in MSM2's order without reading a result.
  enum What : uint32_t {
    kBaseEnter = 1,    // BotStateBase's OnEnter 0x32e8060
    kMoverVf46,        // [cache +0x98] vf46(0), for params +0x5c
    kAnimSetVf10,      // [cache +0x130] vf10 (the env's: when there is one)
    kConfigVf65,       // the death config ([cache +0x78]) vf65; kConfigVf71: its vf71(-1.0), for params +0x62
    kConfigVf71,
    kVf29,             // the state's vf29 0x32f1040, for params +0x61
    kActor351fd40,     // 0x351fd40(actor), for params +0x5f; kObj118: 0x354e070 of [cache +0x118] (the env's: when there is one)
    kObj118,
    kRegisterRagdoll,  // 0x367ac10: the handler 0x32f1530 on the event of 0xc26b830 (the ragdoll component arrived)
    kRegisterDamageA,  // the handler 0x32f13f0 on the events of 0xc26b818 and (kRegisterDamageB) 0xc26b858, for params +0x60
    kRegisterDamageB,
    kDeathStart,       // the messages BotDeathStartEvent, DeathFinishedEvent (params +0x5d), BotDeathCompleteEvent
    kDeathFinished,
    kDeathComplete,
    kDestroy,          // 0x28a4cf0(actor): the bot is deleted
    kFlag100,          // [cache +0x100] +0x98 |= 1, for params +0x79
    kAttacker,         // 0xa27300(actor, the damager's actor)
    kMover3534390,     // 0x3534390(0x35139d0(mover), params +0x70, 1, 0)
  };
  virtual void Note(uint32_t what, uint32_t arg) = 0;
  virtual bool Machine() = 0;                          // 0x36751d0: the state machine's component (the events' and messages' target)
  virtual bool HitPaused() = 0;                        // 0x342a180(actor)
  virtual uint32_t Xorshift() = 0;                     // 0x307ec20
  virtual bool Config() = 0;                           // the bot's BotConfigDeath [cache +0x78] is there
  // Its DeathReactionMods (vf38: the entries of +0x60, 0x40 bytes each, their count +0x68); null without the list.
  virtual const uint8_t* DeathMods(uint32_t* count) = 0;
  virtual uint8_t* Mover() = 0;                        // [cache +0xf8]: its flags +0x154 and +0x77c are written
  virtual bool Movable() = 0;                          // [cache +0xe8] is not null (0x32f1720 stops before the mover without it)
  virtual void AnimStart() = 0;                        // the state's vf28 (DeathAnimStart)
  virtual uint32_t DamagerId(const uint8_t* handle) = 0;  // 0x34d2e50 of the params' +0x68
  // The hit react component (0xadf08f0): 0x69cb80(c, 0x69acb0(c), 1), 0x69cfd0(c, direction, 0), 0x69caf0(c, damager).
  virtual void HitReactPose(const float direction[3], uint32_t damager) = 0;
  virtual const uint8_t* Component(uint32_t keyRva) = 0;  // 0x29bd860 / 0x29bea20 on the bot's actor
  virtual const uint8_t* Instance(int32_t handle) = 0;    // 0x28b6720(0xba9da60, handle): +0 its class, +0x3f4 its phase, +0x400 its duration
  virtual float EventRange(const uint8_t* instance, uint32_t event) = 0;  // 0x3257000(actor, instance, event): -1 without the event
  virtual float EventTime(uint32_t event) = 0;            // 0x3256ed0(actor, event, 0)
  // 0x28cbdd0(anim, instance, out, t0, t1): the root's motion between two clip times; out +0x14 the translation.
  virtual void RootBetween(const uint8_t* instance, float t0, float t1, float translation[3]) = 0;
  virtual const uint8_t* Transform() = 0;                 // [actor]: 3 rows and the position (0x40), the scale +0x70; null without one
  virtual bool CanScale(const uint8_t* instance) = 0;     // 0x336d760(actor, instance)
  virtual uint32_t AddScaler(int32_t handle, float xz, float y, float rate) = 0;  // 0x28a42c0(actor, 0xc204020, {handle, xz, y, rate, 0}) +0x1c
  virtual uint32_t HitPause(float duration, const float shake[3]) = 0;  // 0x342a450(&h, actor, duration, shake, 0)
  virtual void PauseShare() = 0;                          // 0xaf6010(the damager's actor, the bot's handle): the bot's share of the damager's hit pause
  virtual void DirectionTags() = 0;                       // 0x32ceed0(state +0x9c, anim, the actor's component 0xc1e8aa0)
  virtual void SetTag(uint32_t tag, uint32_t value) = 0;  // 0x28ce990
  virtual uint32_t Tag(uint32_t tag) = 0;                 // 0x28f3ac0(anim +0x158, tag)
  virtual int32_t Request(uint32_t cls, float blend) = 0; // 0x28c7080(anim, &h, cls, 0, blend, 0)
  virtual void SetRate(float rate) = 0;                   // 0x28ce590(anim, rate, 0)
  virtual void SetTime(float time) = 0;                   // 0x28ce660(anim, time, 0)
  virtual bool NearEnd(float time) = 0;                   // 0x28cb900(anim, time, 0)
  virtual void PopToMotion(const uint8_t* instance) = 0;  // 0x32cf790(actor, state +0x9c, instance)
  virtual void Turn(uint32_t tag) = 0;                    // 0x32cf730(actor, state +0x9c, tag, 0)
  virtual void SetTransform(const Mat4& m) = 0;           // 0x2cf6980([actor], m)
  virtual void WebBlanket(uint32_t a, uint32_t b) = 0;    // the message WebBlanketActivateEvent with +0x160 a, +0x164 b
  virtual bool Scaler() = 0;                              // 0x29bd7b0(state +0xe4): the scaling component is there
  virtual void ScalerDelta(float delta[3]) = 0;           // 0x336d540(the scaling component, delta, state +0x60)
  virtual void RootDelta(float quat[4], float translation[3]) = 0;  // 0x425ee0(anim, block): the frame's root delta (block +4 the rotation, +0x14 the translation)
  virtual void Move(const float delta[3], const float facing[3], float dt) = 0;  // the state's vf21 0x32e85d0(state, delta, facing, dt, 1)
  virtual void DefaultMove(float dt) = 0;                 // the state's vf18 0x32e8260(state, dt)
};
// 0x823380 (with 0x32f0ea0 and the TransitionData base 0x3674cd0): BotStateDeathAnimGame's params. Bytes +0x1d .. +0x23 are not written.
void DeathParamsInit(uint8_t* params);
// 0x823410 with BotStateDeathAnim's 0x32f1720: OnEnter. The params are copied to +0x78; the blend is 0.05 s (0 with a hit pause time, params +0x54); the
// config's DeathReactionModifier of the class (else its last entry without a name) draws the translation scales and, for a rate of 1, the rate; the mover's
// flags; vf28; the hit pause of params +0x54 with the shake 0.05 x the direction; and for a knock-back distance (params +0x74 > 0) on a playing
// instance the x, z scale that makes the clip's travel up to its AnimScaleTranslationOffEvent that distance.
void DeathAnimEnter(uint8_t* st, const uint8_t* params, DeathStateEnv& env);
// 0x8238a0 with 0x32f1e70 and 0x823c20: vf28, the animation's start. The bot's share of the damager's hit pause first: a bot that is paused then requests
// its class without a blend. The direction tags, kHitLocation Torso for type 1 or 4, kIndex for params +0x5e; the class of params +0x48, else +0x44, else
// (params +0x5b) Death; the rate; the turn (PopMotionToHitDirection, else with params +0x58 by the kHitDirection tag; mover: [cache +0xe8]) and, for
// params +0x58 with the tag Back on React_Knockdown and the component 0xae511e0, the actor turned about; the clip starts at its SyncedAnimImpactEvent.
void DeathAnimStart(uint8_t* st, bool mover, DeathStateEnv& env);
// 0x823d50 with 0x32f20e0: Update. A paused bot moves by nothing and nothing else happens. Else by +0x106, the scaling component, +0xf1 (the root delta
// on the actor's rows, y times +0xf4, x and z times +0xf8, until the clip passes +0xfc) or vf18; then the bot is deleted when params +0x5a and the
// clip is within two frames of its end, or DeleteOnImpact and an impact.
void DeathAnimUpdate(uint8_t* st, float dt, DeathStateEnv& env);

// BotStateDeathAnimLocal: what holds the next state (BotStateRagdollGame, asked at once by the phase 9 handler) until the clip's AnimRagdollEvent.
struct DeathLocal {
  float delay = 0.0f;       // +0xe0: 0.05 .. 0.15 s, drawn at the entry
  float eventTime = -1.0f;  // +0xe4: the clip's AnimRagdollEvent, 1e30 without one, -1 until read
};
class DeathLocalEnv {
 public:
  virtual ~DeathLocalEnv() = default;
  virtual bool Component(uint32_t keyRva) = 0;  // the actor has it (0xbae3b20)
  virtual const uint8_t* Game() = 0;            // 0x3675a30: the game state (its +0xf0 is read); null without one
  virtual bool Gone() = 0;                      // the game state's vf8 0x32e8240: its anim instance is gone
  virtual const uint8_t* Health() = 0;          // [cache +0xd8]: its +0x100 bit 1
  virtual bool Dead() = 0;                      // its vf10
  virtual float AnimTime() = 0;                 // 0x28cc750(anim, 0)
  virtual bool NearEnd(float time) = 0;         // 0x28cb900(anim, time, 0)
  virtual bool Ragdoll() = 0;                   // 0x29bd7b0(game +0xe0): the ragdoll component
  virtual const uint8_t* Transform() = 0;       // [actor]: +0x5f, +0x8e bit 0
  virtual bool RagdollReady() = 0;              // 0x32bef40(component), then 0x32beec0(component)
};
void DeathLocalEnter(DeathLocal& l, uint32_t draw);  // 0x32f24e0 (after the base 0x367dbb0): draw = Xorshift128
void DeathLocalUpdate(DeathLocal& l, float (*eventTime)(void*), void* ctx);  // 0x32f2530: eventTime = 0x3256ed0(actor, AnimRagdollEvent, 0), asked once
// 0x32f2590, the local state's vf16: the next state may start. At once for an actor with component 0xbae3b20, without a game state, with its instance
// gone, or for a bot that is not dead. Else when the clip's time has reached the AnimRagdollEvent; before it (or without the event) when the clip is
// within the delay of its end or the game state saw an impact; and then only with a ragdoll component that is ready, on an actor whose transform has
// not +0x8e bit 0 (with +0x5f clear).
bool DeathLocalGate(const DeathLocal& l, DeathLocalEnv& env);

// ---- BotReactFlyBackNodeDef's executor 0x4b30c0(behavior, the reaction's slot, hit, node def, phase) ----
// docs/re/enemy-react.md "Round twenty-one". It builds BotStateFlung's params (0xa0 bytes, constructor 0x832d70) and changes the state: the launch
// velocity from the node's ModifyDirectionData by its kind, gravity, drag, the time the default gravity comes back, the flight driver class.
inline constexpr size_t kFlungParamsSize = 0xa0;
enum : size_t {
  kFpDamager = 0x24,   // u64 EntityHandle_FromEntity of the damager
  kFpDamage = 0x2c,    // u32 the slot's damage hash (+0x1cc)
  kFpTarget = 0x30,    // u64 the handle of the actor the flight is aimed at (BaseDirectionType 0: the damager's)
  kFpPoint = 0x38,     // 3 f32 the point it is aimed at, when there is no actor
  kFpAimed = 0x44,     // u8 the velocity was turned to the target
  kFpVelocity = 0x48,  // 3 f32
  kFpGravity = 0x54,   // f32 |gravity| (the constructor: 9.8)
  kFpDrag = 0x58,      // f32 (<= 0)
  kFpRestore = 0x5c,   // f32 RestoreDefaultGravityTime (the constructor: -1)
  kFpKinetic = 0x64,   // f32 the kinetic component's +0x4c (else 1) times the node's +0x128
  kFpNode134 = 0x6c,   // f32 the node's +0x134
  kFpRailing = 0x70,   // f32 FlyBackOverRailing: the railing's height over the bot + 0.25, in 0 .. 1.5
  kFpDriver = 0x78,    // u32 the flight driver class: 0 for a fly back that continues the synced reaction
  kFpNode110 = 0x84,   // u32 the node's +0x110
  kFpBlock = 0x88,     // the node's +0x160 .. +0x16c when +0x160 > 0, then +0x98 = 100
  kFpFlags = 0x9c,     // u8: bit 0 the damager has component 0xb1e7120, 1 and 7 the hit react data's +0xa2 is clear, 2 ApplyDragToY, 3 the node's +0x170,
                       // 5 the node's +0xc0, 6 the node's +0x172 (with the config's 0x3eeea0)
};
inline constexpr uint32_t kFlybackSpeedBased = 0x27a01fab, kFlybackDistanceBased = 0xfec8a114, kFlybackSpeedFromPitch = 0x2926d795,
                          kFlybackImpactBiased = 0x719da14d, kFlyBackOverRailing = 0xf1c83d9a;
class FlyBackEnv {
 public:
  virtual ~FlyBackEnv() = default;
  enum What : uint32_t {
    kAbilityUsed = 1,  // 0x4ac730(behavior), after the damager's ability scaled the speed
    kAttacker,         // 0xa27300(the bot's actor, the damager's actor), for a fly back that does not continue the synced reaction
  };
  virtual void Note(uint32_t what) = 0;
  // After the state change: the behavior's vf31(0, phase), 0x3676910(behavior +0x34, phase), 0x4b1810(behavior, slot, hit), 0x4b25a0(behavior, 1),
  // 0x4b1350(behavior, 0).
  virtual void Started(const uint8_t* slot, uint32_t hit, uint32_t phase) = 0;
  virtual const uint8_t* SyncedState() = 0;                  // 0x327c1c0(behavior, BotStateSyncedHitReact's class, 0): its +0xed is read; null when not in it
  virtual const uint8_t* Damager(const uint8_t* slot) = 0;   // 0x28a8970(slot +0x298): only passed on
  virtual const uint8_t* Mover() = 0;                        // [[behavior +8] +0xf8]: +0x6dc its clock on the ground (above 0) or in the air (below), +0x6b0 (read unchecked first, as the exe)
  virtual const uint8_t* Move(uint32_t handle) = 0;          // 0xfbe2c0
  virtual void ParamsInit(uint8_t* params) = 0;              // 0x832d70 (FlungParamsInit)
  // [the HitReactGame's component +0x310] (0x69ade0; the exe reads it unchecked): its +0xa2.
  virtual const uint8_t* HitReactData() = 0;
  virtual const uint8_t* Component(uint32_t keyRva) = 0;     // 0x29bd860 / 0x29bea20 on the bot's actor
  virtual const uint8_t* DamagerComponent(const uint8_t* damager, uint32_t keyRva) = 0;
  virtual bool PacketFlag(const uint8_t* slot, uint32_t n) = 0;  // the slot's vf15(n)
  virtual void BaseDirection(uint32_t type, const uint8_t* damager, const uint8_t* slot, float out[3]) = 0;  // 0x4afdd0
  virtual uint64_t DamagerHandle(const uint8_t* damager) = 0;    // 0x34d2b10
  // The hit react component's impact record (0x29bd7b0 of its +0x358; null without either): +0x48 its target's handle (with +0x74 set), +0x70 bit 0.
  virtual const uint8_t* Impact() = 0;
  virtual const uint8_t* ImpactTarget(const uint8_t* impact) = 0;      // 0x28a8970 of 0x609980: +8 and +0xc are read for its handle
  virtual void Position(const uint8_t* actor, float out[3]) = 0;       // 0x378800
  virtual void ImpactPoint(const uint8_t* impact, float out[3]) = 0;   // 0x609940 (asked with null too, as the exe)
  virtual void ImpactDirection(const uint8_t* impact, float out[3]) = 0;  // 0x6097f0
  virtual void BotPosition(float out[3]) = 0;                // 0x378800 of the bot's actor, zero without one
  virtual const uint8_t* DamagerAbility(const uint8_t* damager) = 0;   // 0x4abe30
  virtual float AbilityScale(const uint8_t* component) = 0;  // [0x157ff60(component) +0x58]
  virtual uint32_t Xorshift() = 0;                           // 0x307ec20 (inside 0x38b4f0)
  virtual const uint8_t* Array(const uint8_t* field) = 0;    // 0x3098730: an array field's elements
  virtual bool FlungVelocity(float out[3]) = 0;              // 0x327c1c0(behavior, BotStateFlung's class, 0), then its velocity (+0xc0, 0x8333d0)
  virtual uint32_t Custom(const uint8_t* slot, uint32_t hash) = 0;  // 0x3426610(out, 4, slot, hash); 0 without the data
  // 0x4af390(behavior, direction, damager, base, the node's TargetBias, grounded, distance): true with the direction written. grounded: the mover's
  // clock +0x6dc above 0.1 s (rounds twenty-one to twenty-three named this flag "in the air", taking +0x6dc for a height).
  virtual bool TargetBias(float direction[3], const uint8_t* damager, const float base[3], const uint8_t* bias, bool grounded, float distance) = 0;
  virtual uint64_t Handle(uint32_t handle) = 0;              // 0x34d2ae0
  virtual uint64_t Entity(const uint8_t* damager) = 0;       // 0x34d2ea0
  virtual bool ConfigFlag() = 0;                             // [[behavior +8] +0x78] is there and 0x3eeea0 of it
  virtual void ParamsActor(uint8_t* params) = 0;             // 0x833490(params, the bot's actor)
  virtual void RailingPoint(float out[3]) = 0;               // 0xfb9f20(behavior +0x388)
  virtual void SetState(const uint8_t* params) = 0;          // BotStateFlung (class 0x3f5600): 0x327c590 at once or the deferred list 0xc1e3d78
  virtual void Effect(const uint8_t* elements, uint32_t count, uint32_t damager, uint32_t type) = 0;  // 0x4aeac0(behavior, the node's +0x118 array, +0x120, the damager's handle, slot +0x2a0)
  virtual void WallReaction(const uint8_t* slot, const float velocity[3], float gravity) = 0;  // 0x4aecf0(behavior, slot, WallHitReactionTypeHeavy, 0, velocity, velocity, -|gravity|)
  virtual void Predict(const uint8_t* params, float height) = 0;  // 0x832ff0(params, the bot's height over the mover's +0x6b0, out)
  virtual int32_t FlagIndex(uint32_t i) = 0;                 // the i32 at 0x991f460 + 4 i (the file's: 1, 16, 32, 110, 101, 140, 3): a bit of behavior +0x370
};
// 0x832d70 (with the TransitionData base 0x3674cd0): BotStateFlung's params. Bytes +0x1d .. +0x23, +0x45 .. +0x47 and +0x9e .. +0x9f are not written; +0x9d
// gets bit 0.
void FlungParamsInit(uint8_t* params);
// 0x4b1b70(behavior, slot, plug): the reaction continues the bot's synced reaction: the bot is in BotStateSyncedHitReact and the slot's +0x2d0 is the plug
// with +0x2dc set, or the state's +0xed has (& 6) == 6.
bool FlyBackContinues(const uint8_t* slot, uint64_t plug, const uint8_t* syncedState);
// 0x4b30c0. behavior: its image (+0x370 flag bits, +0x388, +0x3b4, +0x3bc, +0x3c0, +0x3cc the repeat count, +0x3d0 the last fly back's damage hash, +0x3d4,
// +0x498 are read and written). node: BotReactFlyBackNodeDef (nodeCls its vf1: kFlyBackOverRailing for the railing kind). The launch by the kind of the
// node's ModifyDirectionData (+0xd0, its type +0xd8): none: zero velocity, gravity 9.8, drag -0.5. SpeedBased: OutgoingSpeed (lerped to OutgoingSpeedMax by
// the kinetic multiplier) along the base direction pitched to OutgoingPitch from the hit's own pitch. DistanceBased: the speed and gravity that carry it
// HorizontalDistance and VerticalDistance in FlightTime under FlightDrag. SpeedFromPitch: the entries around the hit's pitch, lerped. ImpactBiased: BasePitch
// inside PitchMin .. PitchMax, eased to the hit's pitch outside. Then RetainPreviousVelocityOnRepeatedDamage, the target bias, the aim at the impact's target.
void FlyBack(uint8_t* behavior, const uint8_t* slot, uint32_t hit, const uint8_t* node, uint32_t nodeCls, uint32_t phase, FlyBackEnv& env);

// ---- The generic hit reacts (docs/re/enemy-react.md "Round twenty-two") ----
// BehaviorBotReactGraph vf15 0x4a9080, after a synced start that failed with "generic react on fail" and an empty re-pick: a bot that is not dead (or
// whose death animation and generic death both answered no) gets 0x4b5c70 when 0x4b1060(behavior, 1.0, 1) says it is near the ground, else 0x4b55e0.
inline constexpr uint32_t kClassReactKnockback = 0x30812e58;  // React_Knockback
inline constexpr uint32_t kClassAirHit = 0x346fbd90;          // the class 0x4b55e0 plays (its name is not in the hash list)
// BotStateHitReactGame's params (0x94 bytes; constructor 0x843850 on BotStateHitReact's 0x32ff1d0).
inline constexpr size_t kHitReactParamsSize = 0x94;
enum : size_t {
  kHpDir = 0x24,          // 3 f32: the hit direction block (0x32cf5c0 from the packet; the constructor: (0, 0, 1)); tags +0x34 .. +0x3c (kAny)
  kHpDirFlags = 0x40,     // u8 the block's flags: bit 0 the two-way tag (set by the constructor, cleared by 0x4b5c70, set again for a hit of type 1)
  kHpCustomClass = 0x44,  // u32 the packet's custom data 0x9af9d386
  kHpClass = 0x48,        // u32 the class: React_Knockback, React_Knockdown at level 5, or the move's own react class
  kHpType = 0x4c,         // u32 the slot's +0x13c
  kHpLevel = 0x50,        // i32 the slot's level (+0x2a4)
  kHpPause = 0x60,        // f32 the packet's custom HitPauseTime 0xa0fb18ac
  kHpFlags = 0x64,        // u32 (the constructor: 0xc)
  kHpShake = 0x68,        // f32 (the constructor: 0.05; 0 with a hit pause time; 1 for a light hit; 0.1 for a parried one)
  kHpDamager = 0x7c,      // u64 the damager's handle
  kHpFlags84 = 0x84,      // u32 bit 0: a parried hit with a hit pause time
};
// BotStateKnockUp's params (0x8c bytes; constructor 0x847d70). The node's executor 0x4b89b0 fills the same fields from BotReactKnockUpNodeDef.
inline constexpr size_t kKnockUpParamsSize = 0x8c;
enum : size_t {
  kKpDamager = 0x24,        // u64 the damager's handle
  kKpClass = 0x38,          // u32 the class played
  kKpDamage = 0x3c,         // u32 the slot's damage hash (+0x1cc)
  kKpDir = 0x40,            // 3 f32 the travel direction
  kKpPeak = 0x58,           // f32 PeakHeight (the constructor: 4)
  kKpTimeToPeak = 0x5c,     // f32 TimeToPeak (1)
  kKpDescend = 0x60,        // f32 DescendHeight (0.25)
  kKpTimeToDescend = 0x64,  // f32 TimeToDescend (0.2)
  kKpTravel = 0x68,         // f32 TravelDistance (-1)
  kKpDrag = 0x70,           // f32 -|Drag|
  kKpFlags = 0x88,          // u8 (the constructor: 8)
};
class GenericReactEnv {
 public:
  virtual ~GenericReactEnv() = default;
  enum Wall : uint32_t {
    kWallHeavy,     // WallHitReactionTypeHeavy
    kWallLight,     // WallHitReactionTypeLight
    kWallLightAir,  // WallHitReactionTypeLight with its second member set to 0 (the object's +8 and +0x18 bit 1)
  };
  virtual void HitReactInit(uint8_t* params) = 0;  // 0x843850 (HitReactParamsInit)
  virtual void KnockUpInit(uint8_t* params) = 0;   // 0x847d70 (KnockUpParamsInit)
  virtual void PacketDirection(uint8_t* block, const uint8_t* slot) = 0;  // 0x32cf5c0(params +0x24, the bot's actor, slot)
  // 0x3426610(out, 4, slot, hash): the packet's custom data of that hash, 4 bytes; out is left as it is without the data.
  virtual void Custom(const uint8_t* slot, uint32_t hash, uint8_t* out) = 0;
  virtual const uint8_t* Move(uint32_t handle) = 0;         // 0xfbe2c0(slot +0x29c)
  virtual bool MoveSynced(const uint8_t* move) = 0;         // 0x4b0f80: the move's damage application is a WAMDamageApplicationType_Synced
  virtual const uint8_t* Damager(uint32_t handle) = 0;      // 0x28a8970(slot +0x298)
  virtual void Position(const uint8_t* actor, float out[3]) = 0;  // 0x378800
  virtual void BotPosition(float out[3]) = 0;               // 0x378800 of the bot's actor, zero without one (0x401700)
  virtual const uint8_t* Transform(const uint8_t* actor) = 0;     // [actor]: +0x20 its forward, +0x78 its scale
  virtual const uint8_t* Target() = 0;                      // 0x29bd7b0(behavior +0x70), the WAMTarget: +0x108, +0x10c
  virtual bool TargetNearGround(const uint8_t* target, float limit, bool* answer) = 0;  // 0x29bd7b0(target +0x70)'s vf11(limit); false without that object
  virtual bool HasClass(uint32_t cls) = 0;                  // 0x3258070(the bot's actor, cls, 1)
  virtual bool Parry(const uint8_t* slot, bool* flag) = 0;  // 0xbe0880(a CustomDamageHeroParry, slot); flag its +0x28
  virtual uint64_t Handle(uint32_t handle) = 0;             // 0x34d2ae0
  virtual const uint8_t* Mover() = 0;                       // [[behavior +8] +0xf8]: +0x6e0 its height above the ground, +0x6dc its clock (seconds on the ground, below 0 in the air)
  virtual void MoverVelocity(float out[3]) = 0;             // the mover's vf16(out, 1)
  virtual float ActorRate() = 0;                            // the bot's actor +0x90 (read unchecked)
  virtual double FrameTime() = 0;                           // the f64 at 0xc10e6e8
  virtual uint32_t Xorshift() = 0;                          // 0x307ec20
  virtual bool ConfigFlag() = 0;                            // [[behavior +8] +0x78] is there and 0x3eeea0 of it
  virtual void SetState(bool knockUp, const uint8_t* params) = 0;  // BotStateHitReactGame (class 0x3f59c0) or BotStateKnockUp (0x3f5ba0)
  // After the state change: the behavior's vf31(0, phase), 0x3676910(behavior +0x34, phase), 0x4b1810(behavior, slot, hit).
  virtual void Started(const uint8_t* slot, uint32_t hit, uint32_t phase) = 0;
  // For behavior +0x498 bit 5: 0x29bd7b0(behavior +0x7c); with that object 0x29ba570(it, 0) and 0x327c470(behavior, [0xc26b838]) and true.
  virtual bool ReleaseHeld() = 0;
  virtual void Settled() = 0;                               // 0x4b1350(behavior, 0)
  virtual void WallReaction(const uint8_t* slot, Wall type) = 0;  // 0x4aecf0(behavior, slot, the type, 0, 0, 0, 0.0)
  virtual int32_t FlagIndex(uint32_t i) = 0;                // the i32 at 0x991f460 + 4 i: a bit of behavior +0x370
};
void HitReactParamsInit(uint8_t* params);  // bytes +0x1d .. +0x23, +0x41 .. +0x43 and +0x91 .. +0x93 are not written
void KnockUpParamsInit(uint8_t* params);
// 0x4b1060(behavior, limit, withVelocity): the bot is within the limit of the ground. A negative limit: 2 m for a WAMTarget that is down, else 0.5 m.
// The WAMTarget's own object answers when it has one; else the mover's ground distance (+0x6e0; false below 0) plus, with withVelocity, this frame's
// fall (the mover's vertical velocity times the actor's rate and the frame time, when it is downward) is at most the limit.
bool GenericReactNearGround(float limit, bool withVelocity, GenericReactEnv& env);
// 0x4b5c70(behavior, slot, hit): BotStateHitReactGame. The class is React_Knockback (React_Knockdown at the slot's level 5), or, for a move with a
// synced application (or a slot +0x13c of 1) without def +0x1f2 at level <= 3 on a target that is not down, the move's own react class when the bot's
// graph has it; then the direction is from the damager to the bot on the ground plane. Wall reaction: Heavy at levels 4, 5, 7; Light at 3, 6 and above 7.
bool GenericHitReact(uint8_t* behavior, const uint8_t* slot, uint32_t hit, GenericReactEnv& env);
// 0x4b55e0(behavior, slot, hit): BotStateKnockUp with the class kClassAirHit (false, nothing done, when the bot's graph lacks it): a rise of 0.4 m in
// 0.2 s (both times one draw in 0.85 .. 1.15), a descent of 0.4 m in 0.45 s, 0.5 m of travel away from the damager, no drag.
bool GenericAirReact(uint8_t* behavior, const uint8_t* slot, uint32_t hit, GenericReactEnv& env);
// vf15's choice between the two (read at 0x4a9277; not run against the exe as a whole).
bool GenericReact(uint8_t* behavior, const uint8_t* slot, uint32_t hit, GenericReactEnv& env);

// ---- BotStateKnockUp (vtable 0x5303538, class info 0x3f5ba0): the state 0x4b89b0 and 0x4b55e0 start ----
// docs/re/enemy-react.md "Round twenty-four". The ports work on the state's image (MSM2's offsets) and ask the engine through KnockUpEnv.
inline constexpr size_t kKnockUpStateSize = 0x170;
inline constexpr size_t kKuParams = 0x78;  // the params' 0x8c bytes (state +0x78 + n = params +n)
enum : size_t {
  kKuStart = 0x20,      // f64 the state's start time (BotStateBase)
  kKuAnim = 0x60,       // i32 the anim instance's handle
  kKuPhase = 0x104,     // the phase, a value of 0x3676910: u8 the phase, +1 the one before, +2 flags (bit 0 set by every set), +4 f32 the set's time
  kKuComm = 0x110,      // u32 the handle of the BotStateKnockUpCommunicator the entry adds to the actor
  kKuAir = 0x114,       // u32 the handle of the actor's AirCombatMotion (0 without one)
  kKuLoop = 0x118,      // i32 the instance of the descent's class (params +0x34)
  kKuBase = 0x11c,      // u32 the handle of the object the mover stands on
  kKuEvent = 0x120,     // f32 the clip time of the event 0x4ca735f3, or, without the event, its estimate
  kKuUpLeft = 0x124,    // f32 the time left to the peak
  kKuDownLeft = 0x128,  // f32 the time left of the descent
  kKuGravUp = 0x12c,    // f32 -2 PeakHeight / TimeToPeak^2
  kKuGravDown = 0x130,  // f32 -2 |DescendHeight| / TimeToDescend^2
  kKuRootScale = 0x134, // f32 TravelDistance over the clip's own travel; 0: the travel is the state's velocity
  kKuVy = 0x138,        // f32 the vertical velocity
  kKuVel = 0x13c,       // 3 f32 the travel's velocity
  kKuFacing = 0x148,    // 3 f32
  kKuOrigin = 0x154,    // 3 f32 the bot's place at the entry
  kKuGrav = 0x160,      // f32 the gravity of the last step
  kKuPull = 0x164,      // f32 the height still to make up to the damager (params +0x89 bit 0)
  kKuPullLeft = 0x168,  // f32 counts down from params +0x7c
};
// The phases: 0 the rise, 1 the rise while the communicator's +0x4c is 2 or 3 (the hero coming for the bot), 2 the descent, 3 over (vf7).
// More of BotStateKnockUp's params (the first names are with the generic air react's).
enum : size_t {
  kKpShaderTarget = 0x2c,  // u64; its high word below 0: the entry sends the ActorApplyShader message with it
  kKpLoopClass = 0x34,     // u32 the class requested when the descent begins (0: none)
  kKpPush = 0x4c,          // 3 f32 a velocity added to the travel, capped at 20 m/s, decaying at -8 /s
  kKpRisen = 0x6c,         // f32 the height already risen (the executor: the synced state's +0xdc): the rise is shortened by it
  kKpPullRateA = 0x74,     // f32, f32 +0x78: the pull's decay rates (the constructor: -6, -6), lerped by the pull's time
  kKpPullTime = 0x7c,      // f32
  kKpStartTime = 0x80,     // f32 the clip's start time (> 0)
  kKpBlend = 0x84,         // f32 the class request's blend
  kKpFlagsB = 0x89,        // u8: bit 0 pulled to the damager's height, 1 the facing is the actor's forward and the clip does not turn it, 2 mover +0x154 bit 23,
                           // 3 0x351f9a0 with the damager, 4 0xf6cc40(actor, 0x8000), 5 keeps the mover's limits and is vf21's last argument, 6 the message 0x4584b172
};
// kKpFlags (+0x88): bit 0 keeps the playing clip, 1 the clip's rate follows the phase and the travel is not the clip's, 2 the travel is not the clip's,
// 3 the travel stays in the ground plane, 4 over when 0xae1dd0(actor, damager) is below 0, 5 the rate is capped by that time, 6 the AirCombatMotion
// gives the height, 7 the bot is never moved down.
inline constexpr uint32_t kEventKnockUpPeak = 0x4ca735f3;
class KnockUpEnv {
 public:
  virtual ~KnockUpEnv() = default;
  // Engine calls the ports make in MSM2's order without reading a result.
  enum What : uint32_t {
    kBaseEnter = 1,   // BotStateBase's OnEnter 0x32e8060
    kCushionOn,       // 0xafa480(actor): the CeilingCushioner is added
    kTargetTags,      // 0xfde140(the WAMTarget, anim): its graph tags by its new flags
    kHitReactDamager, // 0x69caf0(the HitReactGame, arg: 0x34d2e50 of the damager)
    kMoverVf46,       // [cache +0x98] vf46(0)
    kShaderOff,       // 0x29ba570(the actor's ActorApplyShader, 0)
    kActorFlag,       // 0xf6cc40(actor, arg)
    kAttacker,        // 0xa27300(actor, the damager's actor)
    kMoverLimits,     // 0x3514e50(mover, -10, -10, 4 pi)
    kIgnoreDamager,   // 0x351f9a0(actor, the damager's actor)
    kMessage,         // the state machine's message arg (0x4584b172, at the entry)
    kLanded,          // the state machine's message 0x46ec60fc with arg, the mover's +0x400 (what it landed on)
    kFast,            // 0x3520520(actor)
    kSlow,            // 0x351fd90(actor)
  };
  virtual void Note(uint32_t what, uint32_t arg) = 0;
  virtual float Clock(uint8_t flags) = 0;                 // 0x3676910's time by the value's flags: bit 1 0x34588b0(), bit 2 the f64 0xc10e6f8, bit 3 its object's 0x28a5340, else the f64 0xc10e6e0
  virtual void BotPosition(float out[3]) = 0;             // 0x378800(actor)
  virtual const uint8_t* Transform() = 0;                 // [actor]: +0x20 the forward, +0x70 the scale's three, +0x78 the forward's scale; null without one
  virtual uint32_t AirMotionHandle() = 0;                 // the actor's AirCombatMotion (0xb215ce0): its +0x1c, 0 without
  virtual uint8_t* AirMotion() = 0;                       // 0x29bd7b0(state +0x114): its +0xe4 is set at the entry
  virtual const uint8_t* LauncherModifier() = 0;          // the actor's AirLauncherDamageModifier (0xad93410): +0x64 the time to descend
  virtual uint8_t* AddCommunicator() = 0;                 // 0x28a42c0(actor, BotStateKnockUpCommunicator 0xae3caf0, 0): +0x1c its handle, +0x60 its value
  virtual uint8_t* Communicator() = 0;                    // 0x29bd7b0(state +0x110): +0x4c its state, +0x58, +0x5c with +0x6c the bot's peak
  virtual uint8_t* Target() = 0;                          // the actor's WAMTarget (0xb2173d0): +0x10c gets bit 3 (0xfdd410)
  virtual void SetTag(uint32_t tag, uint32_t value) = 0;  // 0x28ce990
  virtual int32_t Request(uint32_t cls, float blend) = 0; // the state's vf26 0x32e8b20(state, cls, 0, blend): it leaves the instance in +0x60
  virtual float EventTime(uint32_t event) = 0;            // 0x3256ed0(actor, event, 0)
  virtual void SetTime(float time) = 0;                   // 0x28ce660(anim, time, 0)
  virtual int32_t Playing() = 0;                          // Handle_Get 0x28d2480(anim +0x70)
  virtual void PauseShare() = 0;                          // 0xaf6010(the damager's actor, the bot's handle)
  virtual uint8_t* Instance(int32_t handle) = 0;          // 0x28b6720(0xba9da60, handle): +0x3f4 its phase, +0x400 its duration
  virtual void ClipFacing(const float dir[3], const uint8_t* instance, float out[3]) = 0;  // 0x32cf230(out, dir, the transform or the identity, instance, 1, 0.5)
  virtual bool Movable() = 0;                             // [cache +0xe8] is not null
  virtual bool HitReact() = 0;                            // 0x29bd7b0([cache +0xe8] +0x1c) is a HitReactGame (0xadf08f0)
  virtual uint32_t DamagerId() = 0;                       // 0x34d2e50(state +0x9c)
  virtual uint8_t* Mover() = 0;                           // [cache +0xf8]: +0x154, +0x77c written; +0x400, +0x40c, +0x420, +0x440 (its height), +0x6dc (its clock: above 0 on the ground) read
  virtual float AnimTime() = 0;                           // 0x28cc750(anim, 0)
  virtual float AnimEnd() = 0;                            // 0x28cc330(anim, 0)
  virtual void RootBetween(float t0, float t1, float translation[3]) = 0;  // 0x28cbd60(anim, out, t0, t1): out +0x14
  virtual bool Shader() = 0;                              // the actor has an ActorApplyShader (0xae88ed0)
  virtual void ApplyShader(uint64_t target, float a, float b) = 0;  // 0x28a42c0(actor, 0xae88ed0, {+8 target, +0x10 a, +0x14 b, +0x18 1.0})
  virtual bool MoverBase(uint32_t* handle) = 0;           // 0x29bd7b0(0x35139d0(mover) +0x8c): its +0x1c; false without either
  virtual bool Machine() = 0;                             // 0x36751d0(state)
  virtual bool HitPaused() = 0;                           // 0x342a180(actor)
  virtual void Paused(float dt) = 0;                      // the state's vf19 0x32e8520(state, dt, 1)
  virtual float DamagerTime() = 0;                        // 0xae1dd0(actor, 0x34d2e50 of the damager)
  virtual int32_t RequestLoop(uint32_t cls) = 0;          // AnimGraph_Request 0x28c7080(anim, &h, cls, 0, -1.0, 0)
  virtual uint32_t Xorshift() = 0;                        // 0x307ec20
  virtual float Setting() = 0;                            // 0x2daf300(0x9f97420, 0xb)
  virtual bool Floating() = 0;                            // the actor's FloatInAirReactMarker (0xad97e60) with +0x48 set
  virtual bool AirMotionStep(float* dy) = 0;              // 0x29bd7b0(state +0x114) and its 0xfaa950(it, dy)
  virtual const uint8_t* RootBlock() = 0;                 // anim +0x538: the frame's root delta (+4 the rotation, +0x14 the translation)
  virtual bool Damager() = 0;                             // 0x34d2d20(state +0x9c) is there
  virtual void DamagerPosition(float out[3]) = 0;         // 0x378800 of it
  virtual bool Cushion(float delta[3], float dt) = 0;     // the actor's CeilingCushioner (0xae90720): delta = 0xafa230(it, out, dt, delta); false without one
  virtual float Speed() = 0;                              // 0x351feb0(actor)
  virtual void Move(const float delta[3], const float facing[3], float dt, bool flag) = 0;  // the state's vf21 0x32e85d0
  virtual const uint8_t* Other(uint32_t handle) = 0;      // 0x28a8970(&handle)
  virtual bool Carrier(uint32_t* handle) = 0;             // [cache +0xc0]: 0x351f0e0(it), then 0x351f070(it)
  virtual void MoverVelocity(float out[3]) = 0;           // the mover's vf16(out, 0)
  // 0x849190(state, other, (0, 1, 0), velocity, arg): the state's impact (not ported).
  virtual void Impact(const uint8_t* other, const float velocity[3], uint32_t arg) = 0;
  virtual double Now() = 0;                               // 0x28a5340(actor)
  virtual void SetRate(float rate) = 0;                   // 0x28ce590(anim, rate, 0)
};
// 0x8484f0, OnEnter (vf2). The params to +0x78; the actor's AirCombatMotion; a zero direction becomes the actor's backward; the time to descend from
// the AirLauncherDamageModifier; the communicator; **the WAMTarget's +0x10c gets bit 3** and its tags are set; kHitDirection Back when the travel is
// along the actor's forward, else Front; without flag bit 0 the class is requested (blend params +0x84) and the clip put at its SyncedAnimImpactEvent
// and at params +0x80, each when above 0, with it only the playing instance is taken; the share of the damager's hit pause; the facing; the mover's
// flags; a rise the bot already made (params +0x6c) shortens the rise; vf28; the peak event's time; the shader message; phase 0.
void KnockUpEnter(uint8_t* st, const uint8_t* params, KnockUpEnv& env);
// 0x847f00, vf28: the flight's plan. The times left (each at least 0.033 s), the two gravities, the vertical velocity 2 PeakHeight / TimeToPeak; for
// a TravelDistance of 0 or more either the clip's root travel over both times scales to it (+0x134; without flags 2 and 4, a clip that travels more
// than 1e-4) or the velocity along the direction covers it in both times (under the drag: d drag / (exp(drag T) - 1)).
void KnockUpPlan(uint8_t* st, KnockUpEnv& env);
// 0x8496e0: in phases 0 and 1 the communicator gets the point the bot will be at the top of the rise (+0x6c, +0x5c set).
void KnockUpAim(uint8_t* st, KnockUpEnv& env);
// 0x84a6b0: the phase. 0 -> 1 when the communicator's +0x4c is 2 or 3; 1 -> 0 (2 with no time left) when it is 4; 0 and 1 -> 2 when the time to
// the peak is out; 2 -> 3 when the time of the descent is out or the mover's +0x6dc is above 0. On the first frame of 2 the loop class is requested.
void KnockUpPhase(uint8_t* st, KnockUpEnv& env);
// 0x849a60: the frame's motion, handed to vf21. Gravity on the vertical velocity (trapezoid), the travel (the clip's root travel scaled, or the
// velocity under the drag), the push, the pull to the damager's height, the CeilingCushioner; then the landing: falling with the mover's +0x6dc
// above 0 or about to pass its +0x440 sends the message 0x46ec60fc and the state's impact 0x849190.
void KnockUpMotion(uint8_t* st, float dt, KnockUpEnv& env);
// 0x8494b0: the clip's rate (0.5 .. 2): with flag 2 the clip reaches the peak event when the rise ends and its end when the descent ends.
void KnockUpRate(uint8_t* st, float dt, KnockUpEnv& env);
// 0x8497e0, Update (vf10): a hit-paused bot only runs vf19; else the phase, the motion, the rate, the communicator's point.
void KnockUpUpdate(uint8_t* st, float dt, KnockUpEnv& env);
// vf7 0x848440: the state is over (phase 3).
inline bool KnockUpOver(const uint8_t* st) { return st[kKuPhase] == 3; }

// ---- BotReactKnockUpNodeDef's executor 0x4b89b0(behavior, the reaction's slot, hit, node def) ----
// The node's fields it reads: +0x88 the ContinueSyncedReact plug, +0xa0 BaseDirectionType, +0xb4 the class, +0xc4 the descent's class, +0xc8 .. +0xcc
// and +0xf0, +0xf1, +0x100, +0x111, +0x112, +0x115 the flags (below), +0xd0 PeakHeight, +0xd4 TimeToPeak, +0xd8 DescendHeight, +0xdc TimeToDescend,
// +0xe0 / +0xe4 and +0xe8 / +0xec the drawn spread of the height and of the time, +0xf4 TravelDistance, +0xf8 its value at a KineticMultiplier of 1,
// +0xfc Drag, +0x104 / +0x108 / +0x10c the pull's rates and time, +0x110 interrupts the playing clip, +0x113 the bot's velocity is kept as the push,
// +0x114 params +0x89 bit 4, +0x118 / +0x120 the effects, +0x134 the shader target, +0x140 0x4b25a0's argument, +0x148 the wall reaction's argument.
// Params +0x88: bit 1 = node +0xca, 2 = +0xf0, 3 = +0xf1, 4 = +0xcc, 5 = +0xcb; bit 0 the continue test, 6 the move's +0xd0 bit 2, 7 the config's
// 0x3eeea0. Params +0x89: bit 0 = node +0x100, 1 = +0xc8 (and +0x110), 2 = +0x111, 3 = +0x112, 4 = +0x114 or a slot type 0x4e, 5 = +0xc9, 6 = +0x115.
class KnockUpNodeEnv {
 public:
  virtual ~KnockUpNodeEnv() = default;
  virtual void ParamsInit(uint8_t* params) = 0;              // 0x847d70 (KnockUpParamsInit)
  virtual uint64_t Handle(uint32_t handle) = 0;              // 0x34d2ae0
  virtual const uint8_t* Move(uint32_t handle) = 0;          // 0xfbe2c0(slot +0x29c): +0xd0 bit 2, [+0x98] +0x24 its react class
  virtual const uint8_t* SyncedState() = 0;                  // 0x327c1c0(behavior, BotStateSyncedHitReact's class, 0): +0xdc, +0xed; null when not in it
  virtual bool SyncedClass(uint32_t* cls) = 0;               // the class of the synced state's instance (0x32e9060, 0x28b6720); false without one
  virtual bool PacketFlag(const uint8_t* slot, uint32_t n) = 0;  // the slot's vf15(n)
  virtual uint32_t Xorshift() = 0;                           // 0x307ec20
  virtual const uint8_t* Damager(uint32_t handle) = 0;       // 0x28a8970(slot +0x298)
  virtual void BaseDirection(uint32_t type, const uint8_t* damager, const uint8_t* slot, float out[3]) = 0;  // 0x4afdd0
  // The hit react component's impact record (0x29bd7b0 of its +0x358): its direction 0x6097f0; false, out left, without the record.
  virtual bool ImpactDirection(float out[3]) = 0;
  virtual void MoverVelocity(float out[3]) = 0;              // [[behavior +8] +0xf8] vf16(out, 1)
  virtual void BotPosition(float out[3]) = 0;                // 0x378800 of 0x28a8970(behavior +0x48), zero without the actor
  virtual void Position(const uint8_t* actor, float out[3]) = 0;  // 0x378800
  virtual bool ConfigFlag() = 0;                             // [[behavior +8] +0x78] is there and 0x3eeea0 of it
  virtual const uint8_t* PlayingInstance() = 0;              // [[behavior +8] +0x50]'s playing instance (0x28d2480 of its +0x70, 0x28b6720): +0x3f4, +0x400
  // For node +0x110: 0x2991bd0 of the bot's component 0xbae3b20, 0x28caf40(anim, 0), the message 0xae5b1092 with the damager.
  virtual void Interrupt(uint32_t damager) = 0;
  virtual void SetState(const uint8_t* params) = 0;          // BotStateKnockUp (class 0x3f5ba0): 0x327c590 at once or the deferred list 0xc1e3d78
  // After the state change: the behavior's vf31(0, 3), 0x3676910(behavior +0x34, 3), 0x4b1810(behavior, slot, hit), 0x4b25a0(behavior, held),
  // 0x4b1350(behavior, 0).
  virtual void Started(const uint8_t* slot, uint32_t hit, uint8_t held) = 0;
  virtual void Effect(const uint8_t* node, uint32_t damager, uint32_t type) = 0;  // 0x4aeac0(behavior, the node's +0x118 array, +0x120, damager, type)
  // 0x4aecf0(behavior, slot, arg, the type, 0, 0, 0.0): WallHitReactionTypeHeavy, or WallHitReactionTypeLight with its second member off.
  virtual void WallReaction(const uint8_t* slot, bool heavy, uint64_t arg) = 0;
  virtual int32_t FlagIndex(uint32_t i) = 0;                 // the i32 at 0x991f460 + 4 i: a bit of behavior +0x370
};
// 0x4b89b0. The class is the node's (+0xb4), the playing synced reaction's when the knock up continues it (flag bit 0, with the height that clip
// already rose in params +0x6c), else the move's react class. One draw scales PeakHeight by 1 + a value between the node's +0xe0 and +0xe4 and
// TimeToPeak by 1 + one between +0xe8 and +0xec. The direction: the node's base direction, the impact record's when it has one, else from the
// damager to the bot on the ground plane. The wall reaction is Heavy for a travel of 4 m or more. Always true.
bool KnockUpNode(uint8_t* behavior, const uint8_t* slot, uint32_t hit, const uint8_t* node, KnockUpNodeEnv& env);

// ---- BotStateHitReactGame (vtable 0x5303418, class info 0x3f59c0, 0xf8 bytes): the state 0x4b5c70 and 0x4b93b0 start ----
// docs/re/enemy-react.md "Round twenty-six". Its Update, vf12 and most of its OnEnter are the base class's (BotStateHitReact); the ports work on the
// state's image (MSM2's offsets) and ask the engine through HitReactEnv.
inline constexpr size_t kHitReactStateSize = 0xf8;
enum : size_t {
  kHrStart = 0x20,      // f64 the state's start time (BotStateBase)
  kHrAnim = 0x60,       // i32 the anim instance's handle
  kHrScaleOn = 0x64,    // f32 the clip's AnimScaleTranslationOnEvent (0 without), +0x68 its AnimScaleTranslationOffEvent (the clip's length without)
  kHrScaleOff = 0x68,
  kHrTurnOn = 0x6c,     // f32 AnimScaleRotationOnEvent (0), +0x70 AnimScaleRotationOffEvent (the length)
  kHrTurnOff = 0x70,
  kHrEnded = 0x78,      // u8 cleared at the entry; vf7 is true with it
  kHrArc = 0x7c,        // u32 the handle of the AnimArcFollower the entry adds (params flag bit 11)
  kHrPause = 0x80,      // u32 the hit pause the entry starts (params +0x60 above 0)
  kHrDir = 0x84,        // 3 f32 the hit direction (params +0x24)
  kHrScaleY = 0x90,     // f32 the root travel's vertical scale inside the scale window (1)
  kHrScaleXZ = 0x94,    // f32 its horizontal scale: params +0x5c, or by Distance (params +0x58)
  kHrDirTag = 0x98,     // u32 the anim's kHitDirection tag after the start
  kHrFace = 0x9c,       // u8 params flag bit 12: the facing is turned to the bot's target point
  kHrReReacted = 0x9d,  // u8 the AnimReReactEvent was passed
  kHrAlong = 0x9e,      // u8 flag bit 4: inside the scale window the travel goes along the hit direction
  kHrBit6 = 0x9f,       // u8 flag bit 6
  kHrStill = 0xa0,      // u8 flag bit 7: the bot is moved by nothing
  kHrSpeedUp = 0xa1,    // u8 flag bit 15: 0x3520520 with the entry's speed each frame
  kHrOver = 0xa2,       // u8 the clip passed its AllowEarlyTransitionEvent, or the abort event's time came
  kHrBlend = 0xa4,      // f32 the class request's blend (params +0x68)
  kHrEarly = 0xa8,      // f32 the clip's AllowEarlyTransitionEvent (its length without), +0xac its AnimReReactEvent (the same)
  kHrReReact = 0xac,
  kHrLength = 0xb0,     // f32 params +0x74: the time the clip up to its scale window's end is played in (above 0)
  kHrTail = 0xb4,       // f32 params +0x78: the time the clip after its scale window's end is played in (above 0)
  kHrClock = 0xb8,      // f32 the seconds updated
  kHrY = 0xbc,          // f32 the bot's height at the entry
  kHrLift = 0xc0,       // f32 the mover manager's +0xd98 at the entry
  kHrSpeed = 0xc4,      // f32 0x351feb0 at the entry
  kHrPush = 0xc8,       // i32 params +0x54: above 0, vf12 runs vf29 0x3300480
  kHrEnd = 0xd0,        // f32 params +0x70 when it cuts the clip short: vf7 is true that long after the start
  kHrDamager = 0xd4,    // u64 the damager's handle (written AFTER the base's OnEnter: vf28's share of the hit pause reads the one before)
  kHrBreakout = 0xdc,   // f32 the clip's ReactBreakoutAvailableEvent
  kHrAbortDelay = 0xe0, // f32 params +0x88
  kHrAbortAt = 0xe8,    // f64 -1; the abort event's time
  kHrFlagsF0 = 0xf0,    // u8 bit 0 = params +0x84 bit 1
};
// More of BotStateHitReactGame's params (the first names are with the generic hit react's; kHpShake, +0x68, is the class request's blend).
enum : size_t {
  kHpPush = 0x54,        // i32 state +0xc8
  kHpDistance = 0x58,    // f32 above 0: the anim's Distance, and the root travel to the clip's AnimScaleTranslationToDistanceEndMarkerEvent is scaled to it
  kHpScale = 0x5c,       // f32 else the root travel's horizontal scale in the scale window (1: none)
  kHpStartTime = 0x6c,   // f32 the clip's start time (above 0)
  kHpPlayTime = 0x70,    // f32 above 0: the clip is played in this time
  kHpLength = 0x74,      // f32, f32 +0x78: state +0xb0, +0xb4
  kHpAbortDelay = 0x88,  // f32
  kHpAbortEvent = 0x8c,  // u32 the abort event's hash
  kHpAbort = 0x90,       // u8 the abort event is on
};
// kHpFlags (+0x64): bit 0 the facing turns by the kHitDirection tag, 2 React_Knockback when no class started, 3 the mover keeps +0x154 bits 10 .. 12,
// 4 kHrAlong, 6 kHrBit6 (and 0x32cfef0 of [cache +0x130]), 7 kHrStill, 8 the facing turns to the hit direction, 9 away from it, 10 [cache +0x78]
// vf71(-1), 11 the AnimArcFollower, 12 kHrFace, 14 the playing clip is kept (no class request, no SyncedAnimImpactEvent), 15 kHrSpeedUp.
inline constexpr uint32_t kEventScaleTranslationOn = 0x3425fd39, kEventScaleRotationOn = 0x7452c742, kEventScaleRotationOff = 0x654cd1bc,
                          kEventAllowEarlyTransition = 0x3bff28c9, kEventAnimReReact = 0xaeb43c1f, kEventScaleToDistanceEnd = 0xff3aaef6,
                          kEventReactBreakout = 0x271fa183, kTagDistance = 0xe69327f1, kEventBase = 0xbedf127a;
class HitReactEnv {
 public:
  virtual ~HitReactEnv() = default;
  // Engine calls the ports make in MSM2's order without reading a result.
  enum What : uint32_t {
    kBaseEnter = 1,   // BotStateBase's OnEnter 0x32e8060
    kReactBegin,      // 0x69cb80(the actor's HitReactGame, 0x69acb0(it), 1)
    kReactDamager,    // 0x69caf0(the HitReactGame, arg: 0x34d2e50 of the damager)
    kAbortRefused,    // the message "Hit React Abort Event is being used with EventBase" (0x3c6900)
    kAttacker,        // 0xa27300(actor, the damager's actor)
    kMoverVf46,       // [cache +0x98] vf46(0), when it is there
    kDirTags,         // 0x32ceed0(params +0x24, anim, the actor's BodyPartToFilter): the hit direction block's tags
    kLevel,           // [cache +0xe8] vf10(arg: the params' level)
    kAnimSettle,      // 0x28cb150(anim, 0)
    kVf71,            // [cache +0x78] vf71(-1.0), when it is there
    kObj130,          // 0x32cfef0([cache +0x130], 0), when it is there
    kStartEvent,      // the message BotStateHitReactStartEvent 0xe95628ac with the state machine's handle
    kBreakoutSetup,   // 0x3b5fd0(actor, the instance; arg: it is there)
    kManagerTouch,    // 0x29ba9f0([cache +0x98], 1)
    kReReact,         // 0x28cba40(anim, 0)
    kMovableVf11,     // [cache +0xe8] vf11()
    kPush,            // the state's vf29 0x3300480 (not ported)
  };
  virtual void Note(uint32_t what, uint32_t arg) = 0;
  virtual uint32_t DamagerId(uint64_t handle) = 0;        // 0x34d2e50(&handle)
  virtual uint8_t* Target() = 0;                          // the actor's WAMTarget (0xb2173d0): +0x10c gets bit 6 (0xfdd410)
  // 0x2a3d8f0(0xbb51c20, event) and 0x36751d0(state): with both, 0x367ae10(the machine, the event, the handler 0x843bb0 (HitReactAbort), state +0x10).
  virtual void AbortOn(uint32_t event) = 0;
  virtual float Speed() = 0;                              // 0x351feb0(actor)
  virtual bool Anim() = 0;                                // [cache +0x50] is there
  virtual bool Movable() = 0;                             // [cache +0xe8] is there
  virtual void SetFloat(uint32_t tag, float v) = 0;       // 0x28cebc0(anim, tag, v)
  virtual uint32_t Tag(uint32_t tag) = 0;                 // 0x28f3ac0(anim +0x158, tag)
  virtual uint8_t* Instance(int32_t handle) = 0;          // 0x28b6720(0xba9da60, handle): +8 bit 0 with +0x404 its rate, +0x3f4 its phase, +0x400 its length
  virtual void Turn(const float dir[3], const uint8_t* instance) = 0;  // 0x32cf790(actor, dir, instance)
  virtual void TurnByTag(const float dir[3], uint32_t tag) = 0;        // 0x32cf730(actor, dir, tag, 0)
  virtual void StartAt(const uint8_t* instance, float t) = 0;          // 0x32564a0(actor, instance, 0.0, t, 0), then 0x28ce660(anim, t, 0)
  virtual float EventOf(const uint8_t* instance, uint32_t event) = 0;  // 0x3257000(actor, instance, event): -1 without (the instance may be null)
  // 0x3256630(ctx, actor, instance, 0.0, 1e30) once, then 0x3256e90(ctx, event) for each: -1 without.
  virtual float Marker(const uint8_t* instance, uint32_t event) = 0;
  virtual void RootBetween(const uint8_t* instance, float t0, float t1, float translation[3]) = 0;  // 0x28cbdd0(anim, instance, out, t0, t1): out +0x14
  virtual const uint8_t* Transform() = 0;                 // [actor]: its rows, +0x70 the scale; null without one
  virtual uint8_t* Mover() = 0;                           // [cache +0xf8]: +0x154, +0x77c
  virtual void BotPosition(float out[3]) = 0;             // 0x378800(actor)
  virtual bool ArcWanted(const uint8_t* instance) = 0;    // 0x336d760(actor, instance)
  // 0x28a42c0(actor, AnimArcFollower 0xc204020, {the instance's handle, scaleXZ, scaleY, the instance's rate, flag}): its +0x1c.
  virtual uint32_t AddArc(int32_t handle, float scaleXZ, float scaleY, float rate, bool flag) = 0;
  virtual uint32_t HitPause(float time, const float shake[3]) = 0;  // 0x342a450(out, actor, time, shake, 0): the pause's handle
  virtual bool Machine() = 0;                             // 0x36751d0(state)
  virtual void PauseShare(uint64_t damager) = 0;          // 0xaf6010(0x34d2d20 of the handle, the bot's handle)
  virtual bool HitPaused() = 0;                           // 0x342a180(actor)
  virtual float EventTime(uint32_t event) = 0;            // 0x3256ed0(actor, event, 0)
  virtual void SetTime(float time) = 0;                   // 0x28ce660(anim, time, 0)
  virtual int32_t Playing() = 0;                          // Handle_Get 0x28d2480(anim +0x70)
  // The state's vf26 0x32e8b20(state, cls, 1, blend): the instance's handle to state +0x60 and, when it is there, its markers to +0x64 .. +0x70
  // (HitReactRanges). Not ported: the request itself (AnimGraph_Request 0x28c7080) and what it does to the playing instance first.
  virtual void Request(uint8_t* st, uint32_t cls, float blend) = 0;
  virtual uint8_t* Manager() = 0;                         // [cache +0x98] (read unchecked): +0xd98 .. +0xdac
  virtual void RootAll(float translation[3]) = 0;         // 0x28cbf10(anim, out, -1.0): out +0x14, the playing clip's whole root travel
  virtual void LiftFeet(const float v[3]) = 0;            // 0x350d190([cache +0x98], v, 0, 0.25, 1, 0)
  virtual const uint8_t* RootBlock() = 0;                 // anim +0x538: the frame's root delta (+4 the rotation, +0x14 the translation)
  virtual bool ArcStep(float delta[3]) = 0;               // 0x29bd7b0(state +0x7c) and its 0x336d540(it, delta, state +0x60); false without the object
  virtual void FaceTarget(const float facing[3], float out[3]) = 0;  // 0x32d6d60({0, kind 6}, out, actor, facing): the bot's target point
  // 0x28c8f30(anim, facing, {target, +0xc 100000.0, +0x10 on, +0x14 off, +0x18 0, +0x19 0, +0x1a 1}): it may turn the facing.
  virtual void Face(float facing[3], const float target[3], float on, float off) = 0;
  virtual void Move(const float delta[3], const float facing[3], float dt) = 0;  // the state's vf21 0x843ef0: 0x32e85d0(state, delta, facing, dt, 1)
  virtual void SetSpeed(float speed) = 0;                 // 0x3520520(actor, speed)
  virtual double Now() = 0;                               // 0x28a5340(actor)
  virtual bool Breakout() = 0;                            // [cache +0xd8] is there and its +0x48 object's vf0()
  virtual bool ClipOver() = 0;                            // BotStateBase's vf7 0x32e81e0(state)
  virtual double Clock() = 0;                             // the f64 at 0xc10e6e0
};
// 0x32e9220: the instance's four markers to state +0x64 .. +0x70; nothing without the instance.
void HitReactRanges(uint8_t* st, HitReactEnv& env);
// 0x843fe0, vf28, with the base's 0x33003a0: the animation's start. The share of the hit pause of the damager in state +0xd4; the blend: at least
// 0.01 for a parried hit (params +0x84 bit 0), else 0 for a bot that is hit-paused or a hit pause time above 0; with flag bit 14 the playing instance is
// taken, else the custom class (params +0x44), the class (+0x48) and, with flag bit 2, React_Knockback are requested, each while no instance started;
// without flag bit 14 the clip is put at its SyncedAnimImpactEvent (above 0); a play time (params +0x70) below the clip's length sets the rate 1 and
// the state's end (+0xd0); the ReactBreakoutAvailableEvent's time to +0xdc.
void HitReactStart(uint8_t* st, const uint8_t* params, HitReactEnv& env);
// 0x843960, vf31: the mover manager's +0xd98 goes to 1.2 times itself (in 4.0 of its +0xda4) and its feet are lifted (0x350d190) by 0.2 times the
// playing clip's whole root travel, normalized, plus that rise.
void HitReactShove(uint8_t* st, HitReactEnv& env);
// 0x843cf0, OnEnter (vf2), with BotStateHitReact's 0x32ffac0. **The WAMTarget's +0x10c gets bit 6.** The base: the flags' bytes, the blend, the
// direction block's tags, the level, the Distance tag, vf28, the facing's turn, the start time, the rate (the clip in params +0x70; else up to its
// scale window's end in +0x74), the early transition's and the re-react's times, the travel's scale, the mover's flags, vf31, the AnimArcFollower,
// the hit pause (params +0x60, shake 0.05 along the direction), the start event. Then the damager, the abort event, state +0xf0.
void HitReactEnter(uint8_t* st, const uint8_t* params, HitReactEnv& env);
// 0x3300690, Update (vf10). A hit-paused bot: vf21 with no step and the actor's forward. Else the clock; past the scale window's end the rate plays
// the rest in +0xb4; the frame's root travel, scaled by the actor and (inside the scale window) by +0x94 / +0x90, turned by the actor's rows (or
// the AnimArcFollower's step); with +0x9e inside the window its ground length goes along the hit direction; the facing is the actor's forward turned
// by the frame's root rotation (and by 0x28c8f30 with +0x9c); vf21; the speed with +0xa1.
void HitReactUpdate(uint8_t* st, float dt, HitReactEnv& env);
// 0x8441b0, vf12 (each frame after the Update), with the base's 0x3300e00: over (+0xa2) when the abort event's time plus its delay is not before the
// clock, or the clip is at its AllowEarlyTransitionEvent; at its AnimReReactEvent 0x28cba40 and the movable's vf11, once; vf29 for a push count.
void HitReactTick(uint8_t* st, HitReactEnv& env);
// 0x843bb0, the abort event's handler: its time (+0xe8) is the clock's, once.
void HitReactAbort(uint8_t* st, HitReactEnv& env);
// 0x843c20, vf7, with the base's 0x32ff8a0: the state is over. The play time (+0xd0) is out, the breakout object says so, +0xa2 or +0x78 is set, or
// BotStateBase's vf7 (the clip is over).
bool HitReactOver(const uint8_t* st, HitReactEnv& env);

}  // namespace msm2::bot

namespace msm2::bot {

// ---- BotReactMeleeWallFlopNodeDef's executor 0x4b9ab0(behavior, the reaction's slot, hit, node def) ----
// BotStateWallFlop's params (0x90 bytes; constructor 0x891ec0). The executor takes the bot's wall record (behavior +0x388 of 1 or 3, else false):
// the class is the node's +0x8c, else the move's react class; +0x28 = node +0x9c; the wall object's handle (behavior +0x390), +0x34 = behavior +0x3ac,
// +0x38 = behavior +0x38c, the wall point (+0x394) and its normal (+0x3a0); velocity and gravity 0; with node +0xa0 the HitReactGame config's +0x5c
// (not below 0) and +0x60 in params +0x6c and +0x80, and a WallHitReactionTypeHeavy through 0x4aecf0 at the end (behavior +0x3bc = 0).
inline constexpr size_t kWallFlopParamsSize = 0x90;
enum : size_t {
  kWfClass = 0x24,        // u32 the class played
  kWfNode9c = 0x28,       // u32 node +0x9c
  kWfWall = 0x2c,         // u64 the wall object's handle (0x34d2ae0 of behavior +0x390)
  kWfBehavior3ac = 0x34,  // u32
  kWfBehavior38c = 0x38,  // u32
  kWfPoint = 0x3c,        // 3 f32 the wall point (behavior +0x394)
  kWfNormal = 0x48,       // 3 f32 its normal (behavior +0x3a0)
  kWfVelocity = 0x54,     // 4 f32 the velocity and the gravity: 0 here
  kWfConfigA = 0x6c,      // f32 max(0, the config's +0x5c) with node +0xa0, else 0
  kWfConfigB = 0x80,      // f32 the config's +0x60 with node +0xa0
  kWfOne = 0x88,          // u32 1
};
void WallFlopParamsInit(uint8_t* params);  // 0x891ec0
class WallFlopNodeEnv {
 public:
  virtual ~WallFlopNodeEnv() = default;
  virtual void ParamsInit(uint8_t* params) = 0;  // 0x891ec0 (WallFlopParamsInit)
  // The config of the bot's hit react component: [[behavior +8] +0xe8] +0x1c through 0x29bd7b0, its class tested against 0xadf08f0, then 0x69ade0 ([+0x310]).
  // The exe asks 0x69ade0 even without the component (a null this: a fault), and reads the config's +0x5c / +0x60 unchecked.
  virtual const uint8_t* HitReactConfig() = 0;
  virtual uint64_t Handle(uint32_t handle) = 0;      // 0x34d2ae0(behavior +0x390)
  virtual const uint8_t* Move(uint32_t handle) = 0;  // 0xfbe2c0(slot +0x29c): [+0x98] +0x24 its react class
  virtual void SetState(const uint8_t* params) = 0;  // BotStateWallFlop (class 0x3f6500): 0x327c590 at once or the deferred list 0xc1e3d78
  virtual void Phase(uint8_t phase) = 0;             // the behavior's vf31(0, phase), 0x3676910(behavior +0x34, phase)
  virtual void Started(const uint8_t* slot, uint32_t hit) = 0;  // 0x4b1810(behavior, slot, hit)
  virtual void Held(uint8_t held) = 0;               // 0x4b25a0(behavior, held)
  virtual void Settled() = 0;                        // 0x4b1350(behavior, 0)
  // 0x4aecf0(behavior, slot, &WallHitReactionTypeHeavy (+0x40 = 1, the rest zero), 0, 0, 0, 0.0): the object is the third argument and the fourth is 0
  // (the knock up's executor passes the node's +0x148 third and the object fourth).
  virtual void WallReaction(const uint8_t* slot) = 0;
};
// 0x4b9ab0. Returns false, nothing done, without a wall record of 1 or 3; else true.
bool WallFlopNode(uint8_t* behavior, const uint8_t* slot, uint32_t hit, const uint8_t* node, WallFlopNodeEnv& env);

}  // namespace msm2::bot

namespace msm2::bot {
// ---- BotStateWallFlop (0x1f8 bytes): OnEnter (vf2) 0x892850 on the params 0x891ec0 (WallFlopParamsInit) ----
// docs/re/enemy-react.md "Round twenty-eight: BotStateWallFlop's OnEnter". The state's fields the entry reads or writes:
inline constexpr size_t kWallFlopStateSize = 0x1f8;
enum : size_t {
  kWsActor = 0x18,      // ptr the bot's actor ([actor] = its transform, +8 / +0xc its id, +0x88 a count)
  kWsCache = 0x40,      // ptr the bot's component cache (+0x50 the anim, +0x98 the mover manager, +0xe8 the hit react's holder, +0xf8 the mover)
  kWsId = 0x80,         // u32 the actor's id (+8 & 0x7ff << 20 | +0xc & 0xfffff)
  kWsClass = 0x84,      // u32 params +0x24: the class requested
  kWsWallActor = 0x98,  // u32 params +0x38 (behavior +0x38c): a handle of the wall's actor
  kWsMode = 0xc0,       // u32 params +0x88: 1 and 2 set a tag
  kWsDamager = 0xc4,    // u32 the actor's id, or the hit react slot's +0x298
  kWsDamage = 0xc8,     // u32 the slot's +0x1cc, else 0
  kWsMatrix = 0xf8,     // 16 f32 the wall's transform: the identity, or the wall actor's (the default matrix 0xa019980 if it has none)
  kWsFacing = 0x1bc,    // 3 f32 the actor's forward
  kWsFlags = 0x1f0,     // u8 bit 0 the velocity is nearly 0, 2 the forward is against the horizontal normal, 4 and 6 params +0x8c bits 0 and 1
};
// 0x893080(state, all): the velocity (+0x1a4) and, with `all`, the point, normal, velocity, facing and horizontal normal through the inverse of +0xf8.
void WallFlopToLocal(uint8_t* st, bool all);
class WallFlopEnv {
 public:
  virtual ~WallFlopEnv() = default;
  enum What : uint32_t {
    kBaseEnter = 1,  // BotStateBase's OnEnter 0x32e8060(state, params)
  };
  virtual void Note(uint32_t what, uint32_t arg) = 0;
  virtual const uint8_t* Actor(uint32_t handle) = 0;          // 0x28a8970(state +0x98): the wall's actor; null without one
  virtual const uint8_t* DefaultMatrix() = 0;                 // the 64 bytes at 0xa019980
  virtual int32_t Request(uint32_t cls) = 0;                  // 0x28ce180(anim, &handle, cls, 0): the instance's handle
  virtual uint8_t* Instance(int32_t handle) = 0;              // 0x28b6720(0xba9da60, handle): +4, +0x36c, +0x50, +0x58 are read
  virtual void InstanceTag(const uint8_t* object, uint32_t group, uint32_t hash) = 0;  // 0x28f3b50(object, group, hash)
  virtual uint32_t InstanceState(const uint8_t* inst) = 0;    // 0x28d7b40(inst, 0)
  virtual void AnimApply(int32_t handle) = 0;                 // 0x28cc150(anim, handle)
  virtual const uint8_t* HitReact() = 0;                      // [cache +0xe8] +0x1c through 0x29bd7b0, its class tested against 0xadf08f0; null without
  virtual void HitReactSet(const uint8_t* comp, uint32_t value) = 0;                    // 0x69cb80(comp, value, 1)
  virtual void HitReactNormal(const uint8_t* comp, const float normal[3]) = 0;           // 0x69cfd0(comp, &normal, 0)
  virtual const uint8_t* HitReactSlot(const uint8_t* comp) = 0;                          // 0x69ac80(comp): the slot record (+0x298, +0x1cc)
  virtual uint8_t* Target(bool wide) = 0;                     // the actor's WAMTarget (0xb2173d0): 0x29bd860(actor +0x80) when actor +0x88 > 0, else 0x29bea20(actor +0x58)
  virtual void TargetTags(const uint8_t* target) = 0;         // 0xfde140(target, 0)
  virtual void SetTag(uint32_t group, uint32_t value) = 0;    // 0x28ce990(anim, group, value)
  virtual void TargetFlag(uint32_t flag) = 0;                 // 0xfdd360(actor, flag): the WAMTarget's +0x108 |= flag
  // The start 0x893ce0 (WallFlopStart), docs/re/enemy-react.md "Round twenty-nine":
  virtual bool ClassPlaying(uint32_t cls) = 0;                // 0x28cc1a0(anim, cls) != null: the graph has an instance of the class
  virtual bool RequestClass(uint8_t* st, uint32_t cls) = 0;   // the state's vf26 [vtable +0xd0](state, cls, 0, -1.0f): false when it could not; it writes the state's +0x60 (the instance's handle)
  virtual void ConfigBegin(const uint8_t* actor, const uint8_t* inst) = 0;  // 0x3256630(&cfg, actor, inst, 0.0, 1e30): the entity config of the instance
  virtual float ConfigFloat(uint32_t hash) = 0;               // 0x3256e90(&cfg, hash)
  virtual void SetClipTime(float t) = 0;                      // 0x28ce660(anim, t, 0)
  virtual float LayerTime() = 0;                              // 0x28cc750(anim, 0): the instance's time (+0x400 x +0x3f4), 0 without one
  virtual float ActorDt() = 0;                                // 0x28a5370(actor)
  virtual void RootTravel(float from, float to, uint8_t block[0x78]) = 0;  // 0x28cbd60(anim, block, from, to): the clip's root motion between the times (+0x14 translation, +0x24 rotation)
  virtual void SetRate(float rate) = 0;                       // 0x28ce590(anim, rate, 0)
  virtual float Clock(uint8_t flags) = 0;                     // 0x3676910's time by the value's flags: bit 1 0x34588b0(), bit 2 the f64 0xc10e6f8, bit 3 the actor of the state's id (+0x80) 0x28a5340, else the f64 0xc10e6e0
  // The Update 0x894a30 (WallFlopUpdate): the phase functions and the base's callees it calls.
  virtual float InstanceB() = 0;                               // 0x28cc700(anim, 0): the instance's +0x404, 1.0 without one (the phase 0 ignores the answer)
  virtual void RootSolve(const float params[6], uint16_t flags, float out[3]) = 0;  // 0x28c9600(anim, out, 0, params): the clip's root motion to a target point; the params are 3 floats of the point, 12.0f, 0.0f, the time; the flags 0x0100
  virtual void Move(const float step[3], const float facing[3], float dt, bool flag) = 0;  // the state's vf21 [vtable +0xa8](state, step, facing, dt, flag): BotStateBase 0x32e85d0
  virtual void BaseMove(uint8_t* st, float dt) = 0;            // [[state] +0x90](state, dt): BotStateBase's vf18 0x32e8260, the bot moved by the clip's frame root motion
  virtual bool ClipOver(uint8_t* st, bool flag, uint32_t n) = 0;  // 0x32e8dc0(state, flag, n): BotStateBase's "the clip is over"
  // The Settle 0x891f90 (WallFlopSettle), docs/re/enemy-react.md "Round thirty":
  virtual void AnimPose(uint8_t pose[0x40]) = 0;               // 0x28cba80(anim, out): the clip's root pose (quat +4, vec3 +0x14) and its start pose (quat +0x24, vec3 +0x34)
  virtual void FeetBlend(float radius, const float v[3], float rate, float a, float b) = 0;  // 0x3f8060(cache, radius, &v, rate, a, b): the mover manager's radius (+0xd98 ..) and capsule feet
  virtual void ProbeFeet(const float v[3], bool world, float rate, bool b1) = 0;  // 0x350d2f0(manager, &v, world, rate, b1): the mover manager's probe feet (mover_lift.h SetLift)
  // The Hold 0x895380 (WallFlopHold): the wall contact, the actor's components and the mover.
  virtual bool Paused() = 0;                                   // 0x342a180(actor): the actor's HitPause component (0xc219b00) +0x60 > 0
  virtual void MoveDataSet(uint32_t bits) = 0;                 // 0x35206b0(actor, bits): the actor's CVCMoveData component (0xc22b770) +0xa0 |= bits
  virtual void MoveDataClear(uint32_t bits) = 0;               // 0x351fc80(actor, bits): the same component's +0xa0 &= ~bits
  virtual void ContactFree(const uint8_t* contact) = 0;        // 0x2b7f7d0(contact): frees a pooled contact object (null is ignored)
  virtual uint64_t ContactBody(const uint8_t* comp) = 0;       // 0x354cbb0(comp, &out): the physics component [cache +0x108]'s body handle
  virtual uint8_t* ContactCreate(uint32_t owner, uint64_t body, const float pos[3], float radius, uint16_t a, uint16_t b) = 0;  // 0x2b7e610("BotStateWallFlop::UpdateWallContact", id, body, &pos, radius, 1, 0)
  virtual const uint8_t* ContactMatrix(uint64_t handle) = 0;   // 0x2b843d0(handle): the body's world matrix (64 bytes; a default body's when the handle is stale)
  virtual const float* MoverUp(const uint8_t* mover, float buf[3]) = 0;  // the mover's vf17 [vtable +0x88](mover, buf): a direction (3 floats)
  virtual bool ContactTriangle(const uint8_t* record, float v1[3], float v2[3], float v3[3]) = 0;  // 0x2b7ace0(state +0xd8, out1, out2, out3): the contact's triangle; false when none
};
// 0x893ce0(state), called by OnEnter last: see port/bot/wall_flop.cpp.
void WallFlopStart(uint8_t* st, WallFlopEnv& env);
// 0x894d30(state, dt): the Update's phase 0, the bot carried to the wall (the state's step toward the wall, its facing turned toward the wall's normal).
void WallFlopCarry(uint8_t* st, float dt, WallFlopEnv& env);
// 0x895380(state, dt): the Update's phase 1, the bot on the wall (the step blended from the clip's frame root motion and the velocity, the wall contact object kept in +0xd0).
void WallFlopHold(uint8_t* st, float dt, WallFlopEnv& env);
// 0x891f90(state): after every phase, the mover manager's feet from the clip's root pose (no state field is written).
void WallFlopSettle(uint8_t* st, WallFlopEnv& env);
// 0x894a30(state, dt), the Update (vf10): the function of the phase +0x78, then 0x891f90, then the velocity to the wall's local frame (0x893080 without `all`).
void WallFlopUpdate(uint8_t* st, float dt, WallFlopEnv& env);
// 0x892850. The params are the 0x90 bytes of WallFlopParamsInit / WallFlopNode. The pointers in the state (+0x18, +0x40) are followed as the exe does,
// the mover, manager and the hit react component unchecked.
void WallFlopEnter(uint8_t* st, const uint8_t* params, WallFlopEnv& env);
}  // namespace msm2::bot
