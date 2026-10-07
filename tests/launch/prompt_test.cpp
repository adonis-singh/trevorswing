// Differential test of the point-launch part of the button prompt manager 0x104eaa0 (port/launch/prompt.cpp): the
// slots the first tm_pointlaunch call of each frame records (input +0xba80) against PromptUpdate run on the frame
// before's gather target (gt_gather post tgt) and the TM fields that call records (+0xa28 and +0x7c4 still hold the
// frame before's values when the frame's first call starts). Not recorded, so answered from the result: the wall
// probe's top crest (TM +0xa44 and 0xf508b0, true exactly when +0xba86 was set) and the LedgePath component (the
// record's +0xb0 copy of its +0x78 / +0x7c). Compared: +0xba86 and slot 0xe except the camera score +0x18.
#include <cstdio>
#include <cstring>
#include <map>

#include "msm2/launch_prompt.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::launch;

namespace {

template <class T>
void load(T* out, std::span<const uint8_t> d, uint64_t frame, const char* what) {
  if (d.size() < sizeof(T)) {
    std::fprintf(stderr, "frame %llu: %s dump of %zu bytes, need %zu\n", (unsigned long long)frame, what, d.size(), sizeof(T));
    std::abort();
  }
  std::memcpy(out, d.data(), sizeof(T));
}

struct Replay : PromptQueries {
  const PerchRecord* rec = nullptr;
  bool top = false;
  LedgePathComponent comp{};
  const PerchRecord* PerchTarget() override { return rec; }
  const LedgePathComponent* Component(uint32_t) override {
    comp.Flags = rec->PathFlags[0];
    comp.Flags2 = rec->PathFlags[1];
    return &comp;
  }
  bool TopCrest(Vec3* pos) override {
    *pos = {1.0f, 1.0f, 1.0f};
    return top;
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("tm_pointlaunch") || !rec.hook_by_name("gt_gather")) {
      std::printf("%s: no tm_pointlaunch / gt_gather hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    ts::Checker chk{"launch_prompt " + dir};
    std::map<uint64_t, PerchRecord> gather;
    for (auto& c : rec.calls("gt_gather")) {
      PerchRecord r;
      load(&r, c.post_dump("tgt"), c.frame, "gt_gather post tgt");
      gather[c.frame] = r;
    }
    std::map<uint64_t, const ts::Call*> first;
    const auto launches = rec.calls("tm_pointlaunch");
    for (auto& c : launches) first.emplace(c.frame, &c);
    int shown = 0, n = 0;
    for (auto& [f, c] : first) {
      auto g = gather.find(f - 1);
      if (g == gather.end()) continue;
      TmFields tm;
      load(&tm, c->pre_dump("tm"), f, "tm_pointlaunch tm");
      PromptInput want;
      load(&want, c->pre_dump("inp"), f, "tm_pointlaunch inp");
      const uint32_t frame = ts::at<uint32_t>(c->pre_dump("frame"), 0) - 1;
      Replay q;
      q.rec = g->second.Selected ? &g->second : nullptr;
      q.top = want.TopCrest != 0;
      PromptFrame pf{frame, tm.LastFrame, frame, tm.F7c4, {}};
      PromptInput got;
      PromptUpdate(got, pf, q);
      const PromptSlot &a = got.Slots[0xe], &b = want.Slots[0xe];
      chk.eq_u32(got.TopCrest, want.TopCrest, "+0xba86", f);
      chk.eq_u32(a.Flags, b.Flags, "slot 0xe flags", f);
      chk.eq_u32(a.Id, b.Id, "slot 0xe id", f);
      chk.eq_u32(a.F04, b.F04, "slot 0xe +0x04", f);
      chk.eq_f32(a.Pos.x, b.Pos.x, "slot 0xe position x", f);
      chk.eq_f32(a.Pos.y, b.Pos.y, "slot 0xe position y", f);
      chk.eq_f32(a.Pos.z, b.Pos.z, "slot 0xe position z", f);
      chk.eq_u32(a.Priority, b.Priority, "slot 0xe priority", f);
      chk.eq_u32(a.Code, b.Code, "slot 0xe code", f);
      chk.eq_u32(a.Icon, b.Icon, "slot 0xe icon", f);
      chk.eq_u32(a.F24, b.F24, "slot 0xe +0x24", f);
      chk.eq_u32(a.F28, b.F28, "slot 0xe +0x28", f);
      shown += (b.Flags >> 1) & 1;
      n++;
    }
    std::printf("%s: %d frames, slot 0xe shown on %d\n", dir.c_str(), n, shown);
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_prompt: no tm_pointlaunch frames in the test set\n");
    return 1;
  }
  return rc;
}
