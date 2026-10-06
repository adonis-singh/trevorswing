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
  // 0x3f8a10(special react, attack): the special react matches (0x692b60's records).
  virtual bool SpecialMatches(uint32_t special, const uint8_t* attack) = 0;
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

}  // namespace msm2::bot
