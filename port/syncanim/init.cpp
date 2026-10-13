// The creation of SyncedAnimManagerGame from its SyncedAnimManagerGamePrius (the engine's AddComponent 0x28a42c0 runs the component's
// vf0 = 0x16ec130, which runs the base's 0x369c1d0) and the event handlers the creation registers (round seven, docs/log/claude-syncanim.md).
// Engine calls are SyncedEnv calls in the exe's order; stores are the disassembly's.
#include "msm2/synced_anim.h"

namespace msm2::syncanim {
namespace {

constexpr Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};  // .data 0xa019980 at run time
constexpr uint32_t kPlatformComponent = 0xc22b320, kThirdComponent = 0xc22e2c0;  // the entity components 0x369cfd0 stores the handles of

template <class T> T Load(const uint8_t* p) {
  T v;
  __builtin_memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void Store(uint8_t* p, T v) { __builtin_memcpy(p, &v, sizeof v); }

// The component of a class on an entity: its table when the entity's selector (+0x88) is above 0, else its list.
void* FindComponent(const uint8_t* ent, uint32_t cls, SyncedEnv& env) {
  return Load<uint16_t>(ent + 0x88) > 0 ? env.ComponentFromTable(ent + 0x80, cls) : env.ComponentFromList(ent + 0x58, cls);
}

// A component's handle (its dword +0x1c), 0 without the component.
uint32_t HandleOf(void* comp) { return comp != nullptr ? Load<uint32_t>(static_cast<const uint8_t*>(comp) + 0x1c) : 0u; }

}  // namespace

void PriusDefaults(uint8_t* p) {
  Store<uint32_t>(p + 0x20, 1);
  Store<uint32_t>(p + 0x24, 2);
  Store<uint32_t>(p + 0x28, 1);
  Store<uint32_t>(p + 0x2c, 0);
  Store<uint8_t>(p + 0x30, 1);
  Store<uint32_t>(p + 0x34, 0xbf800000u);
  Store<uint8_t>(p + 0x38, 1);
  Store<uint32_t>(p + 0x48, 3);
}

// 0x369cfd0
void AddParticipant(SyncedAnimManager& m, uint32_t id, uint32_t kind, uint32_t clipClass, uint32_t sub, SyncedEnv& env) {
  if (m.count >= kMaxParticipants) return;  // the exe writes through a null record here
  Participant& r = m.part[m.count++];
  const uint8_t* const ent = env.Entity(&id);
  void* synced = nullptr;
  void* platform = nullptr;
  void* third = nullptr;
  if (ent != nullptr) {
    synced = FindComponent(ent, kSyncedAnimComponent, env);
    platform = FindComponent(ent, kPlatformComponent, env);
    third = FindComponent(ent, kThirdComponent, env);
  }
  r.id = id;
  Store<uint32_t>(r.raw + 0x3c, clipClass);
  r.handle = HandleOf(synced);
  r.handles[0] = HandleOf(platform);
  r.flags2 &= 0xe0;
  r.handles[1] = HandleOf(third);
  r.kind = kind;
  r.startOffset = -1.0f;
  r.rates[0] = r.rates[1] = 0.0f;
  r.flags = 0;
  r.clipTime = 0.0f;
  r.locator2 = ent == nullptr ? kIdentity : env.ActorMatrix(ent);
  r.clipLimit = 0.0f;
  __builtin_memset(r.raw + 0x318, 0, 0x18);  // motion and pushVec
  __builtin_memset(r.raw + 0x190, 0, 0x0c);  // localPoint
  if (sub != 0 && ent != nullptr) env.LocationJoint(r.raw + 0x14, Load<const uint8_t*>(ent), sub);
}

// 0x369c1d0
void InitManager(SyncedAnimManager& m, const PriusView& prius, SyncedEnv& env) {
  uint8_t flags = m.flags & 0xfd;
  m.c4c = 1;
  flags = uint8_t(((flags ^ prius.f30()) & 1) ^ flags);
  m.reqKind = prius.kind();
  m.reqMode = prius.mode();
  m.project = prius.project();
  Store<int32_t>(m.raw + 0xbc0, prius.f2c());
  Store<uint32_t>(m.raw + 0xc50, prius.f34());
  m.kind = m.reqKind;
  m.mode = m.reqMode;
  m.kindOverride = m.modeOverride = -1;
  flags = uint8_t(((uint8_t(prius.f38() << 2) ^ flags) & 4) ^ flags);
  m.hostIndex = 1;
  m.pending = 0;
  m.anchor = env.ActorMatrix(m.owner);
  m.cacheIndex = -1;
  m.c88 = -1.0f;
  flags = uint8_t((flags & 0xf7) | 0x10);
  m.flags = flags;
  m.syncCache = kIdentity;
  AddParticipant(m, EntityView{m.owner}.ParticipantId(), 0, prius.animClass(), 0, env);
  const uint32_t guests = prius.guestCount();
  if (guests == 0) {
    AddParticipant(m, 0, 1, 0, 0, env);
  } else {
    uint32_t i = 0;
    uint32_t n;
    do {
      n = i + 1;
      if (n < 3) {
        const uint8_t* e = env.GuestEntry(prius.p, i);
        AddParticipant(m, Load<uint32_t>(e + 8), n, Load<uint32_t>(e + 0xc), Load<uint32_t>(e + 0x10), env);
      }
      i = n;
    } while (n < guests);
  }
  env.AddHandler(kHandlerAnchor, 0, 0x10101);
}

// 0x16ec130
void GameInit(SyncedAnimManager& m, const PriusView& prius, SyncedEnv& env) {
  const int32_t c94 = prius.f48();
  Store<uint64_t>(m.raw + 0xc98, 0);
  Store<uint64_t>(m.raw + 0xca4, 0);
  Store<uint32_t>(m.raw + 0xcac, 0);
  m.c94 = c94;
  m.ca0 = 1;
  InitManager(m, prius, env);
  for (const Participant* p = m.part; p != m.part + m.count; ++p) env.AddHandler(kHandlerParticipant, p->id, 0x1010000);
  env.AddHandler(kHandlerGroundOn, 0, 0x10101);
  env.AddHandler(kHandlerGroundOff, 0, 0x10101);
}

// 0x16ed1a0
void SetActionF34(SyncedAnimManager& m, uint32_t v) { Store<uint32_t>(m.raw + 0xc98, v); }

// 0x16ed4f0
void GuestFlags(SyncedAnimManager& m, uint8_t b0, uint8_t b1, uint8_t b2, SyncedEnv& env) {
  if (m.c9c == 0) m.ca4 = 0.0f;
  m.c9d = b0;
  m.c9c = 1;
  Store<uint8_t>(m.raw + 0xc9f, b1);
  m.ca0 = b2;
  uint8_t* const comp = static_cast<uint8_t*>(FindComponent(m.owner, kGroundComponent, env));
  if (comp == nullptr) return;
  if (m.c9d != 0) {
    Store<uint32_t>(comp + 0x4c, m.handle);
    comp[0x78] = 1;
    comp[0x79] = b1;
    return;
  }
  Store<uint16_t>(comp + 0x78, 0);  // 0x16ed890
  Store<uint32_t>(comp + 0x4c, 0);
  Store<uint32_t>(comp + 0x6c, 0);
}

// 0x16ed1b0
void Detach(SyncedAnimManager& m, SyncedEnv& env) {
  Store<uint16_t>(m.raw + 0xc9c, 0);
  Store<uint32_t>(m.raw + 0xca8, 0);
  uint8_t* const comp = static_cast<uint8_t*>(FindComponent(m.owner, kGroundComponent, env));
  if (comp == nullptr) return;
  Store<uint16_t>(comp + 0x78, 0);
  Store<uint32_t>(comp + 0x4c, 0);
  Store<uint32_t>(comp + 0x6c, 0);
}

// 0x36a0cf0
void OnAnchorEvent(SyncedAnimManager& m, const uint8_t* event, SyncedEnv& env) {
  if (!env.EventIgnored(event) && (m.part[0].flags & 2) != 0) QueueAnchorEvent(m, event, false, env);
}

// 0x16ed460
void OnGroundOnEvent(SyncedAnimManager& m, const uint8_t* event, SyncedEnv& env) {
  if (!env.EventIgnored(event)) GuestFlags(m, 1, event[0x138], 1, env);
}

// 0x16ed4a0
void OnGroundOffEvent(SyncedAnimManager& m, const uint8_t* event, SyncedEnv& env) {
  if (!env.EventIgnored(event)) GuestFlags(m, 0, 0, 1, env);
}

}  // namespace msm2::syncanim
