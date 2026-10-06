// Oracle test of port/pose (msm2::pose, the lifted pose VM): random command trees over Peter's rig and traversal
// clips, built by the exe's emitters and run by its AnimOps_Run 0x2921c50 (Spider-Man2.exe mapped in-process,
// clips from its init 0x28b6a50, rig from 0x2afef60) against Commands + Run. Looping clips are sampled at t >= 0
// (a negative frame of the modulo reads before the stream). Compares the local pose (joints,
// mask, flags), model matrices and root motion (0x2936380, quaternion + translation) word for word.
// Public joint hashes/queries identify matrices by the original rig table, rather than the raw sample stream.
// Needs the game files.
// Usage: pose_oracle [trees] [peter|miles] [roots|phase|events|queries]
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "msm2/animclip.h"
#include "msm2/animgraph.h"
#include "msm2/assets.h"
#include "msm2/pose.h"
#include "oracle.h"
#include "../math/site.h"

#define MSABI __attribute__((ms_abi))

namespace {

using ClipInit = MSABI uint64_t (*)(void* clip, const void* header, void* dat1, void* bulk);
using RigInit = MSABI uint64_t (*)(void** rig, void* dat1);
using CmdInit = MSABI void* (*)(void* buf, int bytes, uint64_t unused, uint16_t stackDepth);
using CmdClip = MSABI void* (*)(void* buf, void* clip, uint32_t handle, float t, float t1, float t0, uint32_t flags,
                                uint8_t tag);
using CmdBlend = MSABI void* (*)(void* buf, float weight, uint8_t mode, uint8_t tag, uint8_t d, uint8_t e, uint8_t f,
                                 uint8_t bit3);
using CmdMirror = MSABI void* (*)(void* buf, uint8_t axis, uint8_t tag);
using CmdEmpty = MSABI void* (*)(void* buf, uint16_t kind, uint8_t tag);
using CmdFinish = MSABI void (*)(void* buf);
using CmdAdvance = MSABI void* (*)(void* buf, void* record, float delta, uint16_t node);
using OpsRun = MSABI uint8_t (*)(void* model, void* local, void* skin, const void* cmd, const void* rig, void* p6,
                                 void* p7, uint32_t p8, void* entity, void* arena);
using RootRun = MSABI void (*)(void* out, const void* cmd, uint32_t mode);
using FrameRun = MSABI void (*)(void*, void*, void*, void*, void*, void*, void*, void*, void*, void*,
                                const void*, void*, uint32_t, uint32_t, uint32_t, void*, uint8_t);
using Locator = MSABI void* (*)(const void* instance, void* out, uint32_t hash);

// The scratch allocator 0x3132ba0 reads: base, capacity +8, mark +0xc, +0x10, minimum alignment +0x14, flags +0x18.
struct Arena {
  uint8_t* base;
  uint32_t capacity, mark, reserved, align, flags;
};

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  uint32_t below(uint32_t n) { return uint32_t(next() % n); }
  float uni(float a, float b) { return a + (b - a) * float((next() >> 40) * 0x1p-24); }
};

MSABI void* MemSet(void* d, int c, size_t n) { return std::memset(d, c, n); }
MSABI void* MemCpy(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }
const msm2::pose::Commands* oracleCommands = nullptr;
MSABI const void* ModifierLookup(const uint32_t* handle) {
  if (!*handle) return nullptr;
  return oracleCommands->Modifiers()[*handle - 1]->Record();
}

uint8_t* Dat1Start(std::vector<uint8_t>& a) {
  uint32_t m;
  std::memcpy(&m, a.data(), 4);
  if (m == 0x44415431) return a.data();
  uint16_t extra;
  std::memcpy(&extra, a.data() + 6, 2);
  return a.data() + 8 + a[5] * 8 + extra;
}

struct ClipPair {
  std::unique_ptr<msm2::assets::AnimClip> clip;
  std::unique_ptr<msm2::pose::Clip> port;
  std::vector<uint8_t> exeAsset;
  alignas(16) uint8_t header[0x60];
  alignas(16) uint8_t exe[0xe0] = {};
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  // __chkstk 0x50672d0 reads the Windows TEB; Linux already commits the small root-interpreter stack.
  *reinterpret_cast<uint8_t*>(o.exe.base + 0x50672d0) = 0xc3;
  o.exe.set_import("vcruntime140.dll!memset", (const void*)&MemSet);
  o.exe.set_import("vcruntime140.dll!memcpy", (const void*)&MemCpy);
  o.exe.set_import("vcruntime140.dll!memmove", (const void*)&MemCpy);
  o.exe.patch_jump(0x28b6680, (const void*)&ModifierLookup);
  const auto clipInit = o.fn<ClipInit>(0x28b6a50);
  const auto rigInit = o.fn<RigInit>(0x2afef60);
  const auto cmdInit = o.fn<CmdInit>(0x2920c00);
  const auto cmdClip = o.fn<CmdClip>(0x291fea0);
  const auto cmdBlend = o.fn<CmdBlend>(0x291f940);
  const auto cmdMirror = o.fn<CmdMirror>(0x2920140);
  const auto cmdEmpty = o.fn<CmdEmpty>(0x291fac0);
  const auto cmdFinish = o.fn<CmdFinish>(0x2920b00);
  const auto cmdAdvance = o.fn<CmdAdvance>(0x291f4a0);
  const auto opsRun = o.fn<OpsRun>(0x2921c50);
  const auto rootRun = o.fn<RootRun>(0x2936380);
  const auto frameRun = o.fn<FrameRun>(0x2938e10);
  const auto markTop = o.fn<CmdFinish>(0x2920cb0);
  site::Patch frameLocalEnd(o.exe.base + 0x28cb5f5);
  const auto locator = o.fn<Locator>(0x2b15fe0);
  const std::string game = std::string(std::getenv("HOME")) + "/Games/MSM2";
  const msm2::assets::Archives archives(game);
  const msm2::assets::Dag dag(game);
  ts::Checker k{"pose_oracle"};
  const uint64_t trees = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 2000;
  const std::string hero = argc > 2 ? argv[2] : "peter";
  if (hero != "peter" && hero != "miles") return 2;
  const bool queriesOnly = argc > 3 && std::string(argv[3]) == "queries";
  const bool eventsOnly = queriesOnly || (argc > 3 && std::string(argv[3]) == "events");
  const bool rootsOnly = eventsOnly || (argc > 3 && std::string(argv[3]) == "roots");
  const bool phaseOnly = argc > 3 && std::string(argv[3]) == "phase";
  if (argc > 3 && !rootsOnly && !phaseOnly) return 2;

  const std::string body = msm2::animgraph::HeroModel(hero);
  std::vector<uint8_t> rigAsset = archives.Extract(body);
  const msm2::pose::Rig rig(rigAsset);
  void* exeRig = nullptr;
  if ((rigInit(&exeRig, Dat1Start(rigAsset)) & 0xff) == 0 || !exeRig) {
    std::printf("FAIL 0x2afef60 rejected the rig\n");
    return 1;
  }
  const uint16_t n = rig.Joints();
  // 2afcb10 reads model+50 count, +140 records, +148 sorted hash/index table;
  // 2b15fe0 reads instance+80 model and +d8 the current entity matrices.
  const msm2::assets::Dat1 locatorData(rigAsset);
  const auto locatorTable = locatorData.Section(0x731CBC2E);
  const auto locatorRecords = locatorData.Section(0x9F614FAB);
  if (eventsOnly) std::fprintf(stderr, "event model bytes: lookup%zu records%zu\n", locatorTable.size(), locatorRecords.size());
  std::array<uint8_t, 0x150> locatorModel{};
  std::array<uint8_t, 0xe0> locatorInstance{};
  const uint16_t locatorCount = uint16_t(locatorTable.size() / 8);
  const void* recordPtr = locatorRecords.data();
  const void* tablePtr = locatorTable.data();
  const void* modelPtr = locatorModel.data();
  std::memcpy(locatorModel.data()+0x50, &locatorCount, 2);
  std::memcpy(locatorModel.data()+0x138, &exeRig, 8);
  std::memcpy(locatorModel.data()+0x140, &recordPtr, 8);
  std::memcpy(locatorModel.data()+0x148, &tablePtr, 8);
  std::memcpy(locatorInstance.data()+0x80, &modelPtr, 8);
  const char* handNames[] = {"igLoc_LF_webStart", "igLoc_LF_gunAttach", "igLoc_LF_webAttach",
                            "igLoc_RT_webStart", "igLoc_RT_gunAttach", "igLoc_RT_webAttach"};
  for (const auto* name : handNames) rig.FindLocator(msm2::assets::NameHash(name));
  size_t staticLocators = 0;
  for (uint16_t i=0; i<locatorCount; ++i) {
    uint32_t hash;
    std::memcpy(&hash, locatorTable.data()+i*8, 4);
    staticLocators += rig.FindLocator(hash).joint < 0;
  }
  // Use the master animset's real correction against each hero, including Miles' sparse scales.
  const msm2::pose::Modifier modifier(rig, archives.Extract("characters/hero/hma_master/spiderman_traversal.animset"));

  std::vector<std::unique_ptr<ClipPair>> clips;
  size_t eventTracks = 0;
  std::vector<uint32_t> eventTypes;
  const std::string animset = hero == "peter" ? "characters/hero/hma_master/spiderman_traversal.animset"
                                            : "characters/hero/hero_spiderman_milesmorales/miles_spiderman_traversal.animset";
  for (const std::string& path : dag.Dependencies(animset)) {
    if (!path.ends_with(".animclip")) continue;
    auto c = std::make_unique<ClipPair>();
    std::vector<uint8_t> asset = archives.Extract(path);
    c->clip = std::make_unique<msm2::assets::AnimClip>(asset, msm2::assets::AnimClip::Frames::kBulk);
    if (!(c->clip->flags & 1) || c->clip->Header()[0x15] == 2) continue;
    c->port = std::make_unique<msm2::pose::Clip>(*c->clip);
    c->exeAsset = asset;
    uint8_t* dat1 = Dat1Start(c->exeAsset);
    uint32_t dat1Size;
    std::memcpy(&dat1Size, dat1 + 8, 4);
    uint8_t* bulk = dat1 + dat1Size < c->exeAsset.data() + c->exeAsset.size() ? dat1 + dat1Size : nullptr;
    std::memcpy(c->header, msm2::assets::Dat1(c->exeAsset).Section(0x9DF23F77).data(), sizeof c->header);
    if ((clipInit(c->exe, c->header, dat1, bulk) & 0xff) == 0) {
      std::printf("FAIL %s: 0x28b6a50 rejected the clip\n", path.c_str());
      ++k.failed;
      continue;
    }
    uint64_t nativeEvents, portEvents;
    std::memcpy(&nativeEvents, c->exe + 0x78, 8);
    std::memcpy(&portEvents, c->port->record + 0x78, 8);
    k.eq_u32(portEvents != 0, nativeEvents != 0, "native event track presence", clips.size());
    k.eq_u32(c->port->record[0x48], c->exe[0x48], "native clip segments", clips.size());
    k.eq_bytes({c->port->record + 0x30, 4}, {c->exe + 0x30, 4}, "native clip flags", clips.size());
    k.eq_bytes({c->port->record + 0x40, 8}, {c->exe + 0x40, 8}, "native clip rates", clips.size());
    k.eq_bytes({c->port->record + 0xc0, 2}, {c->exe + 0xc0, 2}, "native event hash count", clips.size());
    if (nativeEvents && portEvents) {
      ++eventTracks;
      std::array<uint8_t, 0x20> expected;
      std::memcpy(expected.data(), reinterpret_cast<const void*>(nativeEvents), expected.size());
      for (size_t offset : {8u, 0x18u}) {
        uint64_t p; std::memcpy(&p, expected.data() + offset, 8);
        if (p) {
          if (p < uint64_t(c->exeAsset.data()) || p >= uint64_t(c->exeAsset.data() + c->exeAsset.size()))
            return 1;
          p = uint64_t(c->clip->Asset().data()) + (p - uint64_t(c->exeAsset.data()));
          std::memcpy(expected.data() + offset, &p, 8);
        }
      }
      k.eq_bytes({reinterpret_cast<const uint8_t*>(portEvents), expected.size()}, expected,
                 "whole placed native event track", clips.size());
    }
    if (queriesOnly)
      for (const auto& event : msm2::assets::ClipEvents(msm2::assets::Dat1(c->clip->Asset())))
        eventTypes.push_back(event.type);
    clips.push_back(std::move(c));
  }
  if (queriesOnly) {
    std::sort(eventTypes.begin(), eventTypes.end());
    eventTypes.erase(std::unique(eventTypes.begin(), eventTypes.end()), eventTypes.end());
    if (eventTypes.empty()) { std::fprintf(stderr, "no authored event query types\n"); return 1; }
  }

  static std::vector<uint8_t> scratch(64 << 20);
  Arena arena{scratch.data(), uint32_t(scratch.size()), 0, 0, 16, 0};
  Rng r(7);
  msm2::pose::Matrix parent{};
  for (int i = 0; i < 4; ++i) parent.m[i][i] = 1.0f;
  uint64_t ran = 0, joints = 0, locators = 0, marked = 0;
  uint64_t descending = 0, looping = 0, reverse = 0, held = 0, mirrors = 0, blends = 0;
  uint64_t phaseCalls = 0, phasePositive = 0, phaseNegative = 0, phaseZero = 0;
  uint64_t commandEvents = 0, eventTrees = 0, eventAdvances = 0, limitedQueries = 0, typedQueries = 0;
  for (uint64_t tree = 0; tree < trees; ++tree) {
    for (int row = 0; row < 4; ++row)
      for (int col = 0; col < 3; ++col) parent.m[row][col] = r.uni(-2.0f, 2.0f);
    constexpr uint32_t kBytes = 0x4000;
    constexpr uint16_t kDepth = 16;
    std::vector<uint8_t> exeCmd(kBytes);
    cmdInit(exeCmd.data(), kBytes, 0, kDepth);
    msm2::pose::Commands port(kBytes, kDepth, 0);
    oracleCommands = &port;
    const uint32_t leaves = 1 + r.below(5);
    uint32_t pushed = 0, depth = 0;
    while (pushed < leaves || depth > 1) {
      if (pushed < leaves && (depth < 2 || r.below(2))) {
        const uint8_t tag = uint8_t(r.below(256));
        if (r.below(12) == 0) {
          cmdEmpty(exeCmd.data(), 0, tag);
          port.Empty(0, tag);
        } else {
          ClipPair& c = *clips[r.below(uint32_t(clips.size()))];
          const float d = c.clip->duration;
          const float t = r.below(8) == 0 ? (r.below(2) ? 0.0f : d)
                          : r.uni(c.clip->flags & 0x20 ? 0.0f : -0.1f * d, 1.1f * d);
          const float t1 = r.below(2) ? t : r.uni(0.0f, d), t0 = r.uni(0.0f, d);
          const uint32_t flags = r.below(4) == 0 ? r.below(8) : 0;
          descending += t1 < t0;
          looping += (flags & 2) != 0;
          reverse += (flags & 1) != 0;
          held += (flags & 4) != 0;
          const bool modified = r.below(2) && !modifier.Empty();
          port.ClipModified(*c.port, modified ? &modifier : nullptr, t, t1, t0, flags, tag);
          cmdClip(exeCmd.data(), c.exe, modified ? 1 : 0, t, t1, t0, flags, tag);
        }
        ++pushed;
        ++depth;
        if (r.below(6) == 0) {
          const uint8_t axis = uint8_t(r.below(3)), tag2 = uint8_t(r.below(256));
          cmdMirror(exeCmd.data(), axis, tag2);
          port.Mirror(axis, tag2);
          ++mirrors;
        }
        if (tree % 7 && r.below(3) == 0) {
          markTop(exeCmd.data());
          port.MarkTop();
          ++marked;
        }
      } else {
        const uint32_t pick = r.below(10);
        const float w = pick == 0 ? 0.0f : pick == 1 ? 1.0f : r.uni(0.0f, 1.0f);
        const uint8_t mode = uint8_t(1 + r.below(4)), tag = uint8_t(r.below(256));
        const uint8_t d = uint8_t(r.below(2)), e = uint8_t(r.below(2)), f = uint8_t(r.below(2));
        const bool bit3 = r.below(4) == 0;
        cmdBlend(exeCmd.data(), w, mode, tag, d, e, f, bit3);
        port.Blend(w, mode, tag, d, e, f, bit3);
        ++blends;
        --depth;
      }
    }
    if (phaseOnly) {
      const void* stack; int16_t top;
      std::memcpy(&stack, exeCmd.data()+8,8);std::memcpy(&top, exeCmd.data()+0x1c,2);
      const void* topNode; std::memcpy(&topNode,static_cast<const uint8_t*>(stack)+8*top,8);
      const void* data;std::memcpy(&data,exeCmd.data()+0x10,8);
      k.eq_u32(port.Top(),uint32_t(static_cast<const uint8_t*>(topNode)-static_cast<const uint8_t*>(data)),"retained top",tree);
    }
    cmdFinish(exeCmd.data());
    port.Finish();
    uint32_t err;
    std::memcpy(&err, exeCmd.data(), 4);
    if (err & 0xf0000) {
      std::printf("FAIL tree %llu: exe buffer errors %#x\n", (unsigned long long)tree, err);
      ++k.failed;
      continue;
    }

    if (phaseOnly) {
      const uint8_t* nativeData;
      uint16_t nativeTop;
      std::memcpy(&nativeData, exeCmd.data() + 0x10, 8);
      std::memcpy(&nativeTop, exeCmd.data() + 0x1e, 2);
      const auto portData = reinterpret_cast<const uint8_t*>([&] {
        uint64_t value; std::memcpy(&value, port.Data() + 0x10, 8); return value;
      }());
      uint16_t used; std::memcpy(&used, exeCmd.data() + 4, 2);
      msm2::pose::SyncRecord nativeRecord{}, portRecord{};
      nativeRecord.phase = portRecord.phase = -1.f;
      for (uint32_t step = 0; step != 5; ++step) {
        const float delta = step == 0 ? 0.f : step == 1 ? 1.f / 30.f : step == 2 ? -1.f / 30.f : r.uni(-4.f, 4.f);
        phasePositive += delta > 0.f; phaseNegative += delta < 0.f; phaseZero += delta == 0.f;
        const uint16_t node = step == 4 && tree % 11 == 0 ? 0xffff : nativeTop;
        const void* expected = cmdAdvance(exeCmd.data(), &nativeRecord, delta, node);
        const auto actual = port.Advance(node, delta, portRecord);
        k.eq_u32(actual ? uint32_t(actual - portData) : 0xffff,
                 expected ? uint32_t(static_cast<const uint8_t*>(expected) - nativeData) : 0xffff,
                 "retained return node", phaseCalls);
        k.eq_bytes({reinterpret_cast<const uint8_t*>(&portRecord), sizeof portRecord},
                   {reinterpret_cast<const uint8_t*>(&nativeRecord), sizeof nativeRecord}, "retained phase record", phaseCalls);
        std::vector<uint8_t> normalized(nativeData, nativeData + used);
        for (size_t off = 0; off < used;) {
          const uint8_t op = normalized[off];
          if (op == 1) {
            uint64_t pointer; std::memcpy(&pointer, normalized.data() + off + 0x38, 8);
            auto found = std::find_if(clips.begin(), clips.end(), [&](const auto& c) { return pointer == uint64_t(c->exe); });
            if (found == clips.end()) { std::fprintf(stderr, "unknown native retained clip tree%llu step%u off%zu op%u ptr%llx used%u\n", (unsigned long long)tree,step,off,op,(unsigned long long)pointer,used);
              for(size_t q=0;q<used;++q)std::fprintf(stderr,"%02x",normalized[q]);std::fprintf(stderr,"\n");return 1; }
            const uint64_t relocated = uint64_t((*found)->port.get());
            std::memcpy(normalized.data() + off + 0x38, &relocated, 8);
          }
          // 291fac0 empty8, 291fea0 clip72, 291f940 blend24, 2920140 mirror12.
          if (op != 0 && op != 1 && op != 3 && op != 7) { std::fprintf(stderr,"unknown retained op%u\n",op);return 1; }
          off += op == 0 ? 8 : op == 1 ? 72 : op == 3 ? 24 : 12;
          if (off > used) { std::fprintf(stderr,"retained command extent differs\n");return 1; }
        }
        k.eq_bytes({portData, used}, normalized, "retained whole commands", phaseCalls);
        ++phaseCalls;
      }
      ++ran;
      continue;
    }

    if (!rootsOnly) {
      std::vector<msm2::pose::Joint> local(n);
      std::vector<uint8_t> mask(n);
      std::vector<uint32_t> hashes(n);
      std::vector<msm2::pose::Matrix> model(n + 1u);
      model[0] = parent;
      alignas(16) uint8_t localOut[0x20] = {};
      void* ptrs[3] = {local.data(), mask.data(), hashes.data()};
      std::memcpy(localOut + 8, ptrs, sizeof ptrs);
      opsRun(model.data() + 1, localOut, nullptr, exeCmd.data(), exeRig, nullptr, nullptr, 0, nullptr, &arena);
      if (arena.mark != 0) {
        std::printf("FAIL tree %llu: 0x2921c50 left the arena mark at %u\n", (unsigned long long)tree, arena.mark);
        ++k.failed;
        arena.mark = 0;
      }
      const msm2::pose::Pose got = Run(port, rig, parent);
      const void* modelMatrices = model.data()+1;
      std::memcpy(locatorInstance.data()+0xd8, &modelMatrices, 8);
      for (uint16_t i=0; i<locatorCount; ++i) {
        uint32_t hash;
        std::memcpy(&hash, locatorTable.data()+i*8, 4);
        msm2::Mat4 want;
        locator(locatorInstance.data(), &want, hash);
        const auto actual = got.Locator(rig, hash);
        k.eq_bytes({reinterpret_cast<const uint8_t*>(&actual), sizeof actual},
                   {reinterpret_cast<const uint8_t*>(&want), sizeof want}, "native entity locator", tree);
        ++locators;
      }
      const auto rebuilt = msm2::pose::ModelMatrices(got.local, rig, parent);
      k.eq_bytes({reinterpret_cast<const uint8_t*>(rebuilt.data()), rebuilt.size() * sizeof(rebuilt[0])},
                 {reinterpret_cast<const uint8_t*>(model.data() + 1), n * sizeof(model[0])},
                 "matrices rebuilt from local pose", tree);
      // Native local/model arrays are remapped to rig order; the sample hashes are not. Compare every public
      // hash query against that joint's original executable matrix, including clips, blends and Empty(0).
      const uint8_t* table;
      std::memcpy(&table, static_cast<const uint8_t*>(exeRig) + 8, 8);
      for (uint16_t i = 0; i < n; ++i) {
        std::memcpy(&hashes[i], table + i * 16 + 8, 4);
        const auto joint = got.Joint(hashes[i]);
        k.eq_bytes({reinterpret_cast<const uint8_t*>(&joint), sizeof joint},
                   {reinterpret_cast<const uint8_t*>(&model[i + 1]), sizeof(model[i + 1])},
                   "joint hash lookup", tree);
      }
      auto bytes = [](const auto& v) {
        return std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(v.data()), v.size() * sizeof v[0]);
      };
      const std::vector<msm2::pose::Matrix> wantModel(model.begin() + 1, model.end());
      k.eq_bytes(bytes(got.local), bytes(local), "local joints", tree);
      k.eq_bytes(got.mask, mask, "mask", tree);
      k.eq_bytes(bytes(got.hashes), bytes(hashes), "hashes", tree);
      k.eq_bytes(bytes(got.model), bytes(wantModel), "model matrices", tree);
      uint16_t flags;
      std::memcpy(&flags, localOut, 2);
      k.eq_u32(got.flags, flags, "flags", tree);
    }
    alignas(16) uint8_t root[0x78] = {};
    rootRun(root, exeCmd.data(), 2);
    const msm2::pose::Root gotRoot = msm2::pose::RootMotion(port);
    k.eq_bytes(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(&gotRoot.q), sizeof gotRoot.q),
               std::span<const uint8_t>(root + 4, 16), "root rotation", tree);
    k.eq_bytes(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(&gotRoot.t), sizeof gotRoot.t),
               std::span<const uint8_t>(root + 0x14, 12), "root translation", tree);
    // Run the actual frame executor with only root outputs requested; no entity/event/skin services.
    alignas(16) uint8_t controller[0x628] = {};
    frameRun(nullptr, nullptr, controller + 0x4c0, controller + 0x538, controller + 0x5b0,
             nullptr, nullptr, nullptr, nullptr, nullptr, exeCmd.data(), nullptr, 0, 0, 2, &arena, 0);
    auto context = site::fresh();
    context.gpr[site::RDI] = uint64_t(controller);
    site::Ctx result;
    site::run(o.exe.base + 0x28cb50e, context, result);
    const auto roots = msm2::pose::FrameRoots(port);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&roots.frame.q), sizeof roots.frame.q},
               {controller + 0x53c, sizeof roots.frame.q}, "frame root rotation", tree);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&roots.frame.t), sizeof roots.frame.t},
               {controller + 0x54c, sizeof roots.frame.t}, "frame root translation", tree);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&roots.fromStart.q), sizeof roots.fromStart.q},
               {controller + 0x5b4, sizeof roots.fromStart.q}, "root-from-start rotation", tree);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&roots.fromStart.t), sizeof roots.fromStart.t},
               {controller + 0x5c4, sizeof roots.fromStart.t}, "root-from-start translation", tree);
    k.eq_u32(arena.mark, 0, "frame arena restored", tree);
    if (eventsOnly || !rootsOnly) {
      // Retained event output comes from the same commands after 291f4a0 clocks them, without rebuilding nodes.
      if (eventsOnly && tree % 2) {
        uint16_t nativeTop;
        std::memcpy(&nativeTop, exeCmd.data() + 0x1e, 2);
        msm2::pose::SyncRecord nativeRecord{}, portRecord{};
        nativeRecord.phase = portRecord.phase = -1.f;
        for (uint32_t step = 0; step != 3; ++step) {
          const float delta = step == 0 ? 0.f : step == 1 ? 1.f / 30.f : -1.f / 60.f;
          cmdAdvance(exeCmd.data(), &nativeRecord, delta, nativeTop);
          port.Advance(nativeTop, delta, portRecord);
          k.eq_bytes({reinterpret_cast<const uint8_t*>(&portRecord), sizeof portRecord},
                     {reinterpret_cast<const uint8_t*>(&nativeRecord), sizeof nativeRecord},
                     "event retained phase record", tree);
          ++eventAdvances;
        }
      }
      std::vector<uint8_t> eventStorage((size_t(port.Nodes()) + 1) * 128 * sizeof(msm2::pose::CommandEvent));
      struct EventArena { uint64_t base; uint32_t capacity, mark, alignment; } output{
          uint64_t(eventStorage.data()), uint32_t(eventStorage.size()), 0, 16};
      std::memcpy(reinterpret_cast<void*>(o.exe.base + 0xba9daa0), &output, sizeof output);
      const msm2::pose::CommandEvent* events = nullptr;
      uint32_t count = 0;
      // 293c220 skips event-mask initialization for clips without event flags; later blends can read it.
      // Give both executors the same caller-owned workspace before the original writes its outputs.
      std::vector<uint8_t> eventScratch(arena.base, arena.base + arena.capacity);
      constexpr uint32_t limits[] = {0, 1, 2, 8, 127};
      const uint32_t type = !queriesOnly || tree % 4 == 0 ? 0 : tree % 4 == 1 ? 0xffffffffu
          : eventTypes[tree % eventTypes.size()];
      const uint32_t limit = queriesOnly ? limits[(tree / 4) % std::size(limits)] : 0;
      frameRun(&events, &count, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
               locatorModel.data(), exeCmd.data(), nullptr, limit, type, queriesOnly ? 0 : 2, &arena, 0);
      const auto actual = msm2::pose::Events(port, rig, eventScratch, type, limit);
      k.eq_u32(uint32_t(actual.size()), count, "native command event count", tree);
      if (count > eventStorage.size() / sizeof(*events) || (count && !events)) return 1;
      std::vector<msm2::pose::CommandEvent> expected;
      if (count) expected.assign(events, events + count);
      for (auto& e : expected) {
        const uint64_t payload = e.payload & ~uint64_t(1);
        const auto c = std::find_if(clips.begin(), clips.end(), [&](const auto& c) {
          return payload >= uint64_t(c->exeAsset.data()) && payload < uint64_t(c->exeAsset.data()+c->exeAsset.size());
        });
        if (c == clips.end()) { std::fprintf(stderr, "unknown native event payload tree%llu ptr%llx\n",
            (unsigned long long)tree, (unsigned long long)e.payload); return 1; }
        e.payload = uint64_t((*c)->clip->Asset().data()) + (payload-uint64_t((*c)->exeAsset.data())) + (e.payload & 1);
      }
      k.eq_bytes({reinterpret_cast<const uint8_t*>(actual.data()), actual.size()*sizeof(actual[0])},
                 {reinterpret_cast<const uint8_t*>(expected.data()), expected.size()*sizeof(expected[0])},
                 "whole native command events", tree);
      k.eq_u32(arena.mark, 0, "event arena restored", tree);
      if (queriesOnly) {
        k.eq_u32(!limit || count <= limit, 1, "native event query limit", tree);
        for (const auto& event : actual) {
          uint32_t payloadType;
          std::memcpy(&payloadType, reinterpret_cast<const uint8_t*>(event.payload & ~uint64_t(1)) + 4, 4);
          k.eq_u32(!type || payloadType == type, 1, "native event query type", tree);
        }
        limitedQueries += limit != 0; typedQueries += type != 0;
      }
      commandEvents += count; eventTrees += count != 0;
    }
    ++ran;
    if (!rootsOnly) joints += n;
  }
  std::printf("pose_oracle (%s): %zu clips, %llu trees, %llu joints, %llu native locators (%u per tree, %zu static, six hand hashes present)\n",
              hero.c_str(), clips.size(), (unsigned long long)ran,
              (unsigned long long)joints, (unsigned long long)locators, locatorCount, staticLocators);
  std::printf("native event placement: %zu whole tracks, %zu clip presence checks\n", eventTracks, clips.size());
  if (eventsOnly || !rootsOnly) std::printf("native command events: %llu records, %llu nonempty trees\n",
      (unsigned long long)commandEvents, (unsigned long long)eventTrees);
  if (eventsOnly) std::printf("retained event advances: %llu (zero/positive/negative)\n", (unsigned long long)eventAdvances);
  if (queriesOnly) std::printf("event queries: %zu authored types, %llu typed, %llu limited\n",
      eventTypes.size(), (unsigned long long)typedQueries, (unsigned long long)limitedQueries);
  if (eventsOnly && !commandEvents) { std::fprintf(stderr, "no native event coverage\n"); return 1; }
  if (!phaseOnly) std::printf("native frame root: %llu current-subtree marks, every seventh tree unmarked\n", (unsigned long long)marked);
  std::printf("command windows: %llu descending, %llu loop, %llu reverse, %llu held; %llu mirrors, %llu blends\n",
              (unsigned long long)descending, (unsigned long long)looping, (unsigned long long)reverse,
              (unsigned long long)held, (unsigned long long)mirrors, (unsigned long long)blends);
  if (phaseOnly) std::printf("retained command clocks %llu: positive%llu negative%llu held%llu\n",
      (unsigned long long)phaseCalls, (unsigned long long)phasePositive,
      (unsigned long long)phaseNegative, (unsigned long long)phaseZero);
  return k.report();
}
