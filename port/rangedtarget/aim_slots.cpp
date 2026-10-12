// The processor's result getters (0x10ddba0, 0x10ddbd0, 0x10ddde0, 0x10dd760), the aim manager's target of a pick type (0x10481a0) and its per-frame update (0x1049290,
// the caller of the pipeline): docs/re/ranged-target.md. Comparisons are the original's vcomiss branches (`ja` is an ordered greater-than, `jb` takes a NaN).
#include "msm2/ranged_target.h"
#include "internal.h"

namespace msm2::rt {
namespace {
constexpr uint32_t kEnviroInteract = 0xaeadbc0;
constexpr size_t kSlots = 0xba88, kSlotStride = 0x34, kSlotFlags = 0x30, kSelectedSlot = 0xc9e4, kSelectedTypes = 0xc9e8;
const uint8_t* ProcessorOf(const uint8_t* aim) { return rd<const uint8_t*>(rd<const uint8_t*>(aim, 0x48), 0x138); }
}  // namespace

uint32_t ResultHandle(const uint8_t* p, uint32_t type) { return rd<uint32_t>(p, 0xe3f8 + 12 * size_t(type)); }

void ProcessorRecord(const uint8_t* p, float out[6], uint32_t type) {
  const bool latched = p[0x9fe0] == 0 && ((rd<uint32_t>(p, 0xa064) >> (type & 31)) & 1);
  const sf held = latched ? sf(0.0f) : rdf(p, 0x9fec);
  out[4] = held.v;
  out[5] = latched ? 0.0f : rd<float>(p, 0x9ff0);
  if (held > sf(0.0f)) {
    std::memcpy(out, p + 0xa008, 12);
  } else {
    out[0] = out[1] = out[2] = 0.0f;  // the zero vector at 0x837c640
  }
  out[3] = rd<float>(p, 0x9ff4);
}

uint32_t RatedTypes(const uint8_t* p, uint32_t handle, Engine& e) {
  const uint8_t* index = e.HandleMapFind(p + 0x80, handle);
  return index ? rd<uint16_t>(p, off::kCandidates + kCandidateStride * *index + 0x2c) : 0;
}

float RatedValue(const uint8_t* p, uint32_t handle, Engine& e) {
  const uint8_t* index = e.HandleMapFind(p + 0x80, handle);
  return index ? rd<float>(p, off::kOcclusionAmounts + 8 * size_t(*index)) : 0.0f;
}

uint32_t VisibleCandidates(const uint8_t* p, uint32_t* out, uint32_t max, Engine& e) {
  const uint8_t* collider = rd<const uint8_t*>(rd<const uint8_t*>(p, 0x48), 0x130);
  uint32_t n = 0;
  if (!p[off::kCandidateCount]) return 0;
  for (uint8_t k = 0; n < max && k < p[off::kCandidateCount]; ++k) {
    const uint8_t* cand = p + off::kCandidates + kCandidateStride * size_t(k);
    if (!(rd<uint8_t>(cand, 0x30) & 2) || rd<int16_t>(cand, 0x28) < 0) continue;
    const uint8_t* slot = ColliderSlot(collider, rd<uint32_t>(cand, 0x24), rd<int16_t>(cand, 0x28), e);
    if (slot && slot[0xd5] && slot[0xf5]) out[n++] = rd<uint32_t>(cand, 0x24);
  }
  return n;
}

uint64_t AimTarget(const uint8_t* aim, uint32_t type, bool check, Engine& e) {
  const uint32_t bit = 1u << (type & 31);
  const int32_t selected = rd<int32_t>(aim, kSelectedSlot);
  if (check && selected >= 0 && (bit & 0xe)) {
    if (!(rd<uint32_t>(aim, kSelectedTypes) & bit)) return 0;
    return e.ActorFromHandle(rd<uint32_t>(aim, kSlots + kSlotStride * size_t(selected)));
  }
  uint32_t handle;
  if (rd<uint8_t>(aim, 0xca78) && (bit & 9) && rd<uint32_t>(aim, 0xca74) == 0)
    handle = rd<uint32_t>(aim, 0xb9c4);
  else
    handle = ResultHandle(ProcessorOf(aim), type);
  const uint64_t actor = e.ActorFromHandle(handle);
  if (!(check && actor && rd<uint32_t>(aim, 0x68))) return actor;
  bool flagged = false;
  for (uint32_t i = 0; i < 0x19; ++i) {
    if ((1u << i) & 0x4020) continue;
    if (!(rd<uint8_t>(aim, kSlots + kSlotStride * i + kSlotFlags) & 2)) continue;
    flagged = true;
    if (actor == e.ActorFromHandle(rd<uint32_t>(aim, kSlots + kSlotStride * i))) return actor;
  }
  if (type != 5) return flagged ? 0 : actor;
  const uint64_t enviro = e.FindComponent(actor, kEnviroInteract);
  if (!enviro) return 0;
  if (!flagged) return actor;
  const uint32_t other = (rd<uint8_t>(aim, 0xbbf0) & 2) ? rd<uint32_t>(aim, 0xbbc0) : 0;
  const uint64_t otherActor = e.ActorFromHandle(other);
  return otherActor && e.EnviroListsActor(enviro, otherActor) ? actor : 0;
}

void AimUpdate(uint8_t* aim, float dtArg, Engine& e, PipelineRun run) {
  const sf dt(dtArg), zero(0.0f);
  const uint8_t* cache = rd<const uint8_t*>(aim, 0x48);
  uint8_t* processor = rd<uint8_t*>(cache, 0x138);
  (run ? run : [](uint8_t* p, float dt, Engine& en) { RunPipeline(p, dt, en); })(processor, dtArg, e);
  e.FinisherUpdate(rd<uint64_t>(cache, 0x1a0));
  e.AimSlotsUpdate(aim, dtArg);
  wr<int32_t>(aim, kSelectedSlot, -1);
  wr<uint32_t>(aim, kSelectedTypes, 0);
  if (rd<uint32_t>(aim, 0x68) == 0) {
    static constexpr uint32_t kOrder[3] = {10, 2, 3};
    for (const uint32_t slot : kOrder) {
      if (!(rd<uint8_t>(aim, kSlots + kSlotStride * slot + kSlotFlags) & 2)) continue;
      const uint32_t handle = rd<uint32_t>(aim, kSlots + kSlotStride * slot);
      if (!e.ActorFromHandle(handle)) continue;
      wr<uint32_t>(aim, kSelectedSlot, slot);
      wr<uint32_t>(aim, kSelectedTypes, RatedTypes(processor, handle, e));
      break;
    }
  }
  // the slow motion: the state +0xc9a8 (0 idle with its cooldown, 1 delaying, 2 running)
  if (rd<int32_t>(aim, 0xc9a8) != 0 && !e.AimSlowStartAllowed(aim)) e.AimSlowEnd(aim);
  switch (rd<int32_t>(aim, 0xc9a8)) {
    case 0: {
      const sf cooldown = rdf(aim, 0xc99c);
      if (cooldown > dt || !(dt >= zero))
        wrf(aim, 0xc99c, cooldown - dt);
      else
        wr<uint32_t>(aim, 0xc99c, 0);
      break;
    }
    case 1: {
      const sf delay = rdf(aim, 0xc998);
      if (delay > dt || !(dt >= zero)) {
        const sf left = delay - dt;
        wrf(aim, 0xc998, left);
        if (!(left < zero || left > zero)) e.AimSlowBegin(aim, false);
      } else {
        wrf(aim, 0xc998, zero);
        e.AimSlowBegin(aim, false);
      }
      break;
    }
    case 2: {
      const sf scale(e.AimTimeScale());
      const sf step = scale > zero ? narrow(sd(e.RealFrameDt())) / scale : zero;
      const sf duration = rdf(aim, 0xc9a0);
      if (duration > step || !(step >= zero)) {
        const sf left = duration - step;
        wrf(aim, 0xc9a0, left);
        if (!(left < zero || left > zero)) e.AimSlowEnd(aim);
      } else {
        wrf(aim, 0xc9a0, zero);
        e.AimSlowEnd(aim);
      }
      break;
    }
    default: break;
  }
  e.AimTailA(aim);
  e.AimTailB(aim);
  e.AimTailC(aim, dtArg);
}
}  // namespace msm2::rt
