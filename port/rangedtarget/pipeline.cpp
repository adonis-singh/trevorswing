// The per-frame pipeline 0x10e5a40(processor, dt) (docs/re/ranged-target.md): stage 1 (the hero's frame) decides whether it runs; when it does, stages 1b, 2, 3, 4, 5, 6, 7, 8, 9
// follow in that order and the suggested target (+0x78) is handed to the aim manager's slot; when it does not, the per-frame state is cleared and the previous frame's
// results slide down. The stages are reached through `PipelineStages` so that the driver can be checked against the original with the stages stubbed.
#include "msm2/ranged_target.h"
#include "internal.h"

namespace msm2::rt {
namespace {
uint8_t* ColliderOf(uint8_t* p) { return rd<uint8_t*>(rd<const uint8_t*>(p, 0x48), 0x130); }
}  // namespace

const PipelineStages& DefaultStages() {
  static const PipelineStages stages = {
      [](uint8_t* p, float, Engine& e) { GatherHero(p, e); },
      [](uint8_t* p, float dt, Engine& e) { LimitStage(p, dt, e); },
      [](uint8_t* p, float, Engine& e) { GatherCandidates(p, e); },
      [](uint8_t* p, float, Engine& e) { StickStage(p, e); },
      [](uint8_t* p, float, Engine& e) { ViewStage(p, e); },
      [](uint8_t* p, float, Engine& e) { QueryStage(p, e); },
      [](uint8_t* p, float, Engine& e) { RequestColliderSlots(p, ColliderOf(p), e); },
      [](uint8_t* p, float dt, Engine& e) { ScreenStage(p, dt, e); },
      [](uint8_t* p, float, Engine& e) { BiasStage(p, e); },
      [](uint8_t* p, float, Engine& e) { PickAll(p, e); },
  };
  return stages;
}

void RunPipeline(uint8_t* p, float dt, Engine& e, const PipelineStages& s) {
  s.hero(p, dt, e);
  if (!(p[0x9fda] & 8)) {  // the pipeline is off this frame: clear the per-frame state, slide the results down and let go of the suggested target
    p[off::kQueryCount] = 0;
    wr<uint32_t>(p, 0xfff4, 0);
    for (size_t i = 0; i < 0x80; ++i) wr<uint16_t>(p, off::kCandidates + i * kCandidateStride + 0x2e, rd<uint16_t>(p, off::kCandidates + i * kCandidateStride + 0x2e) & 0xfffe);
    std::memset(p + 0xffc0, 0, 0x30);
    wr<uint32_t>(p, 0xfff0, 0);
    std::memset(p + 0x22b0, 0, 0xd0 * size_t(p[off::kCandidateCount]));
    p[off::kQueryCount] = 0;
    std::memset(p + 0xcbf8, 0, 0xc00);
    std::memmove(p + 0xe494, p + 0xe3f8, 13 * 12);
    std::memset(p + 0xe3f8, 0, 13 * 12);
    std::memset(p + 0xd898, 0, 0xb60);
    if (const uint64_t actor = e.ActorFromHandle(rd<uint32_t>(p, 0x78))) e.ReleaseTarget(actor);
    wr<uint32_t>(p, 0x78, 0);
    return;
  }
  s.limits(p, dt, e);
  s.candidates(p, dt, e);
  s.stick(p, dt, e);
  s.view(p, dt, e);
  s.query(p, dt, e);
  s.requests(p, dt, e);
  s.screen(p, dt, e);
  s.biases(p, dt, e);
  s.picks(p, dt, e);

  // hand the suggested target (+0x78) to the aim manager's slot 9: it stays only while the slot still names it
  const uint64_t aim = rd<uint64_t>(rd<const uint8_t*>(p, 0x48), 0x128);
  if (!aim) return;
  const uint64_t a = e.ActorFromHandle(rd<uint32_t>(p, 0x78)), b = e.ActorFromHandle(rd<uint32_t>(p, 0xe434));
  bool aSlot = false, bSlot = false;
  if (a) aSlot = e.AimSlotHandle(aim, 9) == e.ActorHandle(a);
  if (b) bSlot = e.AimSlotHandle(aim, 9) == e.ActorHandle(b);
  if (a == b && aSlot) {
    if (b && bSlot) wr<uint32_t>(p, 0x78, e.ActorHandle(b));
  } else {
    wr<uint32_t>(p, 0x78, 0);
    if (b) wr<uint32_t>(p, 0x78, e.ActorHandle(b));
  }
}
}  // namespace msm2::rt
