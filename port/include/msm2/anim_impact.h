// The hero's AnimImpactEventManager (ClassInfo 0xae905c0, vtable 0x539b738, 0x1728 bytes; docs/log/claude-wam.md):
// the melee manager's AnimDamageStart 0x10b6d60 builds its init data and adds it (0x28a42c0 -> Init 0xaf44e0), the
// kind 0xaf7d50, and the per-frame fire 0xaf8cb0 / target check 0xaf61f0. The component keeps its byte image; the
// words its readers use (the picker's 0xfc9d90 / 0xfc68a0, the MeleeAir checks 0x1244950 / 0x1249e80) are +0x1078
// times[12], +0x1150 count, +0x1164 the hit result, +0x1178.
//
// Ported: the words. Not ported (Env throws where a recording reaches them): the impact data objects (+0x58 + i *
// 0x158, the clip events' SyncedAnimImpactDataHero payloads), the target hits (0xaf55e0, gate 0xaf9be0), the target
// tracking 0xaf8f30, the pending hit messages 0xaf8640, the trail message 0xaf8430, and the effects of an impact
// without data (hit pause 0x342a450, 0xaf6870 / 0xaf6f70 / 0xaf5510).
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

namespace msm2::animimpact {

constexpr size_t kSize = 0x1728;
constexpr uint32_t kImpactEvent = 0x5c8c0ec0;   // the clip's impact events (EntityConfig_Begin 0x7149f2ca entries)
constexpr uint32_t kNoTargetTime = 0x737a70ab;  // the clip's no-target impact time -> +0x1178
constexpr uint32_t kTrailEvent = 0x949cd751;    // >= 0: +0x1189 bit 1 (the batch's trail messages off)

// 0xaf4fc0 then 0x10b6d60: the init data (0x1c bytes) 0xaf44e0 reads.
struct Init {
  uint32_t clip = 0;          // +0x0 the current anim's asset id
  uint32_t targets[2] = {};   // +0x4 the move's targets (move +0x60, at most 2)
  int32_t targetCount = 0;    // +0xc
  float hitPause = 0;         // +0x10 def +0x2bc (move +0x18c): +0x1174
  uint32_t move = 0;          // +0x14 the melee manager's +0x118
  uint8_t b18 = 1;            // def +0x3c4: +0x1188 bit 4
  uint8_t b19 = 1;            // +0x1188 bit 5
  uint8_t b1a = 0;            // the damage application is not 0x3b3c06d8: +0x1188 bit 3 (the kind runs)
  uint8_t b1b = 1;            // the state type IsA Synced (0x65f62a4b) and not def +0x2c5: +0x1188 bit 1
};
static_assert(sizeof(Init) == 0x1c);

// The move the component reads through 0xfbe2c0 (its state type and def bytes; the move's +0x1b8 bit 2 selects the
// move's own copies).
struct Env {
  virtual ~Env() = default;
  virtual bool HasMove(uint32_t move) = 0;
  virtual bool MoveStateIsA(uint32_t move, uint32_t typeHash) = 0;  // [def +0x268 +0x28] vf+0x40 (0xaf4e20 / ...)
  virtual uint32_t MoveF2a4(uint32_t move) = 0;                       // def +0x2a4 (move +0x174): +0x1180
  virtual uint8_t MoveF2c2(uint32_t move) = 0;                        // def +0x2c2 (move +0x192)
  // The clip (+0x1170) in the hero graph (0x29bd7b0(+0x48) then 0x28cc1a0): false when it is not playing.
  virtual bool ClipPlaying(uint32_t clip) = 0;
  // Its clip time with the frame's step: min(dt * rate * clip +0x404, 0.01) + clip +0x400 * +0x3f4.
  virtual float ClipTime(uint32_t clip, float dt) = 0;
  // EntityConfig_Begin(hero, the clip's asset, 0, 0x7149f2ca): the times of its impact events (in order) and
  // EntityConfig_Float of a hash (-1 without).
  virtual std::vector<float> ImpactTimes(uint32_t clip) = 0;
  virtual float ConfigFloat(uint32_t clip, uint32_t hash) = 0;
  // 0xaf61f0's synced branch for impact i (the state type IsA Synced, +0x1188 bit 2): the hero's SyncedAnimManagerGame
  // (0xc24eb60) target of the impact data's sync index (0x36a0940), its joint, the gate 0xaf9be0 and the hit 0xaf55e0,
  // or the hit message (0x2412170) to the hero and the target. The caller then sets the hit result +0x1164 = 2.
  virtual void SyncedImpact(uint32_t i) = 0;
  // An impact's data object (+0x58 + i * 0x158, record +0x138): not hosted.
  [[noreturn]] virtual void Unhosted(const char* what) = 0;
};

class Component {
public:
  uint8_t* data() { return b_.data(); }
  const uint8_t* data() const { return b_.data(); }
  // 0xaf44e0 (with 0xaf7d50(c, 0) at its end).
  void Init(const Init& in, Env& e);
  // 0xaf7d50(c, synced): the kind (+0x1168) from the move's state type and the targets.
  void Kind(bool skipSynced, Env& e);
  // The batch update 0xaf4b70 for this component: 0xaf8f30, the fire 0xaf8cb0(c, dt * +0x18) and 0xaf8640.
  void Update(float dt, Env& e);
  // 0xaf8cb0(c, dt): the impacts whose time the clip reached fire.
  void Fire(float dt, Env& e);

private:
  template <class T> T get(size_t o) const { T v; std::memcpy(&v, b_.data() + o, sizeof v); return v; }
  template <class T> void put(size_t o, T v) { std::memcpy(b_.data() + o, &v, sizeof v); }
  std::vector<uint8_t> b_ = std::vector<uint8_t>(kSize, 0);
};

// 0x10b6d60's init data: clip, the move's targets (its +0x60 list), def bytes, the damage application's type.
struct MoveFacts {
  bool present = false;        // 0xfbe2c0(mgr +0x118) found the move
  const uint32_t* targets = nullptr;  // move +0x60 (count +0x68)
  int32_t targetCount = 0;
  float hitPause = 0;          // def +0x2bc / move +0x18c
  uint8_t defF3c4 = 0;
  uint32_t applicationType = 0;  // [def +0x290 / move +0x160] vf+0x8
  bool synced = false;         // state type IsA 0x65f62a4b (and the object present)
  uint8_t syncedOff = 0;       // def +0x2c5 / move +0x195
};
Init AnimDamageInit(uint32_t clip, uint32_t move, const MoveFacts& m);

}  // namespace msm2::animimpact
