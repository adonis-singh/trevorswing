// Native 28dbb30 phase clock, 28d4560 completion masks and 28d7b40 selected-clip readiness.
// Ready receives already resolved node inputs: only 28d9da0's duration/resolution boundary is hosted;
// native 28db610, node dispatch, command emission, identity hashing and save/restore run unchanged.
#include <algorithm>
#include <array>
#include <bit>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "msm2/animgraph.h"
#include "oracle.h"
#include "../math/site.h"

#define MSABI __attribute__((ms_abi))
namespace {
using namespace msm2;
using namespace msm2::animgraph;
template<class T> void put(void* p, size_t off, T v) { std::memcpy(static_cast<uint8_t*>(p) + off, &v, sizeof v); }
template<class T> T get(const void* p, size_t off) { T v; std::memcpy(&v, static_cast<const uint8_t*>(p) + off, sizeof v); return v; }
uint64_t rng = 0x71d360c283;
uint32_t draw() { rng ^= rng >> 12; rng ^= rng << 25; rng ^= rng >> 27; return uint32_t(rng * 2685821657736338717ull >> 32); }
float number() {
  constexpr uint32_t special[] = {0, 0x80000000, 1, 0x007fffff, 0x00800000, 0x3f800000, 0xbf800000,
    0x7f800000, 0xff800000, 0x7fc00123, 0xffc00456, 0x7f800789, 0x3727c5ac};
  const auto n = draw();
  return n % 3 == 0 ? std::bit_cast<float>(special[draw() % std::size(special)]) :
         n % 3 == 1 ? std::bit_cast<float>(draw()) : float(int32_t(draw())) * 0x1p-28f;
}
void packClock(uint8_t* e, const Instance& i) {
  put(e, 4, i.flags); put(e, 0x3ec, i.stepPhase); put(e, 0x3f0, i.prevPhase); put(e, 0x3f4, i.phase);
  put(e, 0x3fc, i.loops); put(e, 0x3fe, i.prevLoops); put(e, 0x400, i.duration); put(e, 0x404, i.rate);
}
void clock(ts::Oracle& o, ts::Checker& k) {
  const auto native = o.fn<MSABI void (*)(void*, float, float)>(0x28dbb30);
  for (uint32_t mode : {0x1f80u, 0x9fc0u}) {
    tse::simd::setcsr(mode);
    for (uint64_t n = 0; n != 300000; ++n) {
      Instance in{};
      in.flags = draw(); in.rate = number(); in.phase = number(); in.prevPhase = number();
      in.stepPhase = number(); in.loops = uint16_t(draw()); in.prevLoops = uint16_t(draw());
      in.duration = number(); const float dt = number();
      alignas(16) std::array<uint8_t, 0x470> e{};
      packClock(e.data(), in);
      native(e.data(), dt, in.duration);
      AdvancePhase(in, dt, in.duration);
      k.eq_u32(in.flags, get<uint32_t>(e.data(), 4), "clock flags", n);
      k.eq_f32(in.phase, get<float>(e.data(), 0x3f4), "clock phase", n);
      k.eq_f32(in.prevPhase, get<float>(e.data(), 0x3f0), "clock prior", n);
      k.eq_f32(in.stepPhase, get<float>(e.data(), 0x3ec), "clock step", n);
      k.eq_u32(uint32_t(in.loops) | uint32_t(in.prevLoops) << 16, get<uint32_t>(e.data(), 0x3fc), "clock loops", n);
    }
  }
}
std::vector<std::array<uint8_t, 0x470>> instances;
MSABI void* lookup(void*, uint32_t handle) {
  return handle && handle <= instances.size() ? instances[handle - 1].data() : nullptr;
}
// Node/command evaluation is fixture input here; original28d4560 bit4, phase clocks and command shifts run
// unchanged. Native and port receive the same independently relocated retained command bytes.
void retained(ts::Oracle& o, ts::Checker& k, const char* dir) {
  o.exe.patch_jump(0x28b6720, reinterpret_cast<const void*>(&lookup));
  const auto native = o.fn<MSABI void* (*)(void*, float, uint16_t)>(0x28d4560);
  const auto finish = o.fn<MSABI void (*)(void*)>(0x2920b00);
  const assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  uint64_t calls = 0, active = 0, held = 0, negative = 0;
  for (const char* hero : {"peter", "miles"}) {
    auto source = Data::Load(std::string(dir) + "/" + hero + ".tsag");
    auto data = std::make_shared<Data>(*source);
    for (uint32_t j = 0; j != 4; ++j) {
      auto c = source->Class(j == 2 ? 0x96d8236fu : 0xecb475a5u);
      c.w[0] = 0xf0000000u + j;
      c.w[12] = j < 2 ? 0 : j == 2 ? 1 : 23;
      if (j == 3) c.w[2] |= kAdditive;
      data->classes[c.hash()] = std::move(c);
    }
    const pose::Rig rig(archives.Extract(HeroModel(hero)));
    const auto sets = Animsets(archives, hero);
    const Clips clips(archives, sets, rig);
    for (uint64_t n = 0; n != 5000; ++n) {
      Graph graph(data, std::make_shared<VariantHistory>());
      graph.SetTag(0x5398d53b, 0xf467ab84);
      graph.SetTag(0x06341694, 0x4796a3f6);
      const uint32_t count = 1 + uint32_t(n % 4);
      for (uint32_t j = 0; j != count; ++j) graph.Request(0xf0000000u + j, .25f);
      pose::Commands commands(0x4000, 0x32, 0);
      const Graph::Emit emit{commands, clips};
      graph.Advance(.001f * float(1 + draw() % 200), &emit);
      commands.Finish();
      const auto nodeCount = commands.Nodes();
      alignas(16) std::array<uint8_t, 0x4000> nativeCommands{};
      std::memcpy(nativeCommands.data(), commands.Data(), nativeCommands.size());
      auto relocate = [](uint8_t* bytes, uint64_t from, uint64_t to) {
        const auto stack = get<uint64_t>(bytes, 8) - from;
        const auto dataOffset = get<uint64_t>(bytes, 0x10) - from;
        for (size_t p = stack; p < dataOffset; p += 8) {
          const auto pointer = get<uint64_t>(bytes, p);
          if (pointer >= from && pointer < from + 0x4000) put(bytes, p, pointer - from + to);
        }
        put(bytes, 8, stack + to); put(bytes, 0x10, dataOffset + to);
      };
      relocate(nativeCommands.data(), uint64_t(commands.Data()), uint64_t(nativeCommands.data()));
      alignas(16) std::array<uint8_t, 0x470> runtime{};
      std::array<std::array<uint8_t, 0x40>, 24> slots{};
      std::vector<Instance*> portInstances;
      std::vector<std::vector<uint8_t>> nodeInputs;
      instances.clear(); instances.reserve(4);
      uint8_t* previous = nullptr;
      for (int layer : {0, 1, 23}) {
        const auto& list = graph.Layer(layer);
        if (list.empty()) continue;
        auto* slot = slots[layer].data();
        if (previous) put(previous, 0x38, slot); else put(runtime.data(), 0x50, slot);
        previous = slot; slot[0] = uint8_t(layer); slot[1] = uint8_t(list.size());
        std::memcpy(slot + 0x1c, &list.back()->window, sizeof(SyncRecord));
        for (size_t j = 0; j != list.size(); ++j) {
          auto* in = list[j];
          // Retained blends, inactive entries, missing subtrees and positive/negative rates.
          in->rate = n % 11 == 0 ? -1.f : n % 13 == 0 ? 0.f : .25f + float(draw() % 200) * .01f;
          if (n % 7 == 0) in->flags &= ~kActive;
          if (n % 17 == 0) in->commandOffset = 0xffff;
          auto& e = instances.emplace_back();
          packClock(e.data(), *in); e[0x1e] = uint8_t(layer);
          put(e.data(), 0x3cc, in->commandOffset);
          std::memcpy(e.data() + 0x3d0, &in->window, sizeof(SyncRecord));
          put(e.data(), 0x3e4, in->updates); put(e.data(), 0x3e8, in->step);
          put(slot, 4 + 4 * j, uint32_t(instances.size()));
          portInstances.push_back(in); nodeInputs.push_back(in->blob);
        }
      }
      put(runtime.data(), 0x408, nativeCommands.data());
      for (uint32_t step = 0; step != 4; ++step) {
        const float dt = step == 0 ? 0.f : step == 1 ? 1.f / 60.f : step == 2 ? -1.f / 30.f : float(int32_t(draw() % 10001) - 5000) * .001f;
        held += dt == 0.f; negative += dt < 0.f;
        native(runtime.data(), dt, 4);
        graph.AdvanceRetained(dt, commands);
        const auto masks = graph.Completion();
        k.eq_bytes({reinterpret_cast<const uint8_t*>(&masks), sizeof masks},
                   {runtime.data() + 0x38, sizeof masks}, "retained masks", calls);
        k.eq_u32(commands.Nodes(), nodeCount, "retained node count", calls);
        for (size_t j = 0; j != portInstances.size(); ++j) {
          const auto* in = portInstances[j]; const auto& e = instances[j];
          alignas(16) std::array<uint8_t, 0x470> state = e;
          packClock(state.data(), *in);
          put(state.data(), 0x3cc, in->commandOffset);
          std::memcpy(state.data() + 0x3d0, &in->window, sizeof(SyncRecord));
          put(state.data(), 0x3e4, in->updates); put(state.data(), 0x3e8, in->step);
          k.eq_bytes(state, e, "retained whole instance clock", calls);
          k.eq_bytes(in->blob, nodeInputs[j], "retained node inputs unchanged", calls);
          active += bool(in->flags & kActive);
        }
        std::array<uint8_t, 0x4000> actual{}, expected = nativeCommands;
        std::memcpy(actual.data(), commands.Data(), actual.size());
        relocate(actual.data(), uint64_t(commands.Data()), 0);
        relocate(expected.data(), uint64_t(nativeCommands.data()), 0);
        k.eq_bytes(actual, expected, "retained whole command buffer", calls);
        commands.Finish(); finish(nativeCommands.data());
        ++calls;
      }
    }
  }
  std::printf("native retained graph %llu updates/%llu active instance clocks, %llu held/%llu negative; node inputs preserved\n",
              (unsigned long long)calls, (unsigned long long)active, (unsigned long long)held, (unsigned long long)negative);
}
MSABI void syncBoundary(void*, void*, float, uint16_t) {}
void masks(ts::Oracle& o, ts::Checker& k) {
  o.exe.patch_jump(0x28b6720, reinterpret_cast<const void*>(&lookup));
  o.exe.patch_jump(0x291f4a0, reinterpret_cast<const void*>(&syncBoundary));
  const auto native = o.fn<MSABI void* (*)(void*, float, uint16_t)>(0x28d4560);
  auto data = std::make_shared<Data>();
  for (uint32_t i = 0; i != 40; ++i) {
    ClassDef c{}; c.w[0] = i + 1; c.w[12] = i;
    data->classes.emplace(c.hash(), c);
  }
  uint64_t fading = 0, settled = 0;
  for (uint64_t n = 0; n != 10000; ++n) {
    Graph graph(data, std::make_shared<VariantHistory>());
    for (uint32_t layer = 0; layer != 40; ++layer)
      if (draw() % 5 == 0) {
        const auto count = 1 + draw() % 6;
        for (uint32_t j = 0; j != count; ++j) graph.Request(layer + 1, 0.f);
        for (Instance* in : graph.Layer(layer)) {
          in->flags = draw() & (kLoop | kEnded | kActive | kBlendIn | kBlendOut | kWrapped);
          in->weight = 1.f;
          in->blendSecs = 1.f;
          in->blendElapsed = .5f;
          in->blendInv = 1.f;
        }
      }
    k.eq_u32(uint32_t(graph.Completion().ended | graph.Completion().settled), 0, "request keeps masks", n);
    graph.Advance(0.f, nullptr);
    alignas(16) std::array<uint8_t, 0x470> runtime{};
    alignas(16) std::array<uint8_t, 0x100> command{};
    std::array<std::array<uint8_t, 0x40>, 40> slots{};
    instances.clear(); instances.reserve(240);
    uint8_t* previous = nullptr;
    for (int layer = 0; layer != 40; ++layer) {
      const auto& list = graph.Layer(layer);
      if (list.empty()) continue;
      auto* slot = slots[layer].data();
      if (previous) put(previous, 0x38, slot); else put(runtime.data(), 0x50, slot);
      previous = slot; slot[1] = uint8_t(list.size());
      for (size_t j = 0; j != list.size(); ++j) {
        auto& e = instances.emplace_back();
        packClock(e.data(), *list[j]); e[0x1e] = uint8_t(layer);
        put(slot, 4 + 4 * j, uint32_t(instances.size()));
      }
    }
    put(runtime.data(), 0x408, command.data());
    native(runtime.data(), 0.f, 4);
    const auto port = graph.Completion();
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&port), sizeof port}, {runtime.data() + 0x38, sizeof port}, "layer masks", n);
    fading += std::popcount(port.ended & ~port.settled);
    settled += std::popcount(port.settled);
  }
  k.eq_u32(fading != 0 && settled != 0, 1, "fading and settled coverage", 0);
  std::printf("native masks %llu fading-only layers, %llu settled layers\n",
              (unsigned long long)fading, (unsigned long long)settled);
}
float preparedDuration;
MSABI float durationBoundary(void*, void*, uint8_t) { return preparedDuration; }
MSABI void recordBoundary(void* record, const void*, float) { put(record, 0, -1.f); }
MSABI void* memsetBoundary(void* p, int value, size_t size) { return std::memset(p, value, size); }

// Original 28d7820/28db610/emission/executor, with the same already-resolved node inputs on both sides.
// Only tag/clip resolution and duration are controlled; they have their separate graph-query oracles.
void instanceEvents(ts::Oracle& o, ts::Checker& k, const char* dir) {
  o.exe.patch_jump(0x28d9da0, reinterpret_cast<const void*>(&durationBoundary));
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<const void*>(&memsetBoundary));
  *o.exe.at(0x50672d0) = 0xc3;
  const auto native = o.fn<MSABI uint32_t (*)(void*, const pose::CommandEvent**, void*, float, float,
                                            uint32_t, void*, void*, uint32_t)>(0x28d7820);
  const assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  constexpr uint32_t sizes[] = {0,104,56,56,0,60,80,56,76,52,44,44,68};
  constexpr uint32_t types[] = {0, 0xffffffffu, 0xc2b52c3b, 0x430d2232, 0x3609711f, 0xf786c9b6};
  constexpr uint32_t limits[] = {0, 1, 2, 8};
  uint64_t cases = 0, recordsOut = 0, nonempty = 0, described = 0, outsideReader = 0;
  uint64_t boundQueries = 0, boundOutputs = 0;
  std::vector<uint8_t> scratch(16 << 20), storage(1 << 20), boundScratch(scratch.size());
  struct Arena { uint64_t base; uint32_t capacity, mark, reserved, alignment, flags; };
  struct Output { uint64_t base; uint32_t capacity, mark, alignment; };
  for (const char* hero : {"peter", "miles"}) {
    const auto data = Data::Load(std::string(dir) + "/" + hero + ".tsag");
    const pose::Rig rig(archives.Extract(HeroModel(hero)));
    const auto sets = Animsets(archives, hero);
    const Clips clips(archives, sets, rig);
    std::set<uint32_t> knownTypes{0x3609711f, 0xf786c9b6, 0xb3badb74};
    for (const auto& [key, clip] : data->clips)
      for (const auto& event : clip.events) knownTypes.insert(event.type);
    const assets::Dat1 model(rig.Asset());
    const auto table = model.Section(0x731cbc2e), records = model.Section(0x9f614fab);
    std::array<uint8_t, 0x150> lookup{};
    put(lookup.data(), 0x50, uint16_t(table.size() / 8)); put(lookup.data(), 0x138, rig.Record());
    put(lookup.data(), 0x140, records.data()); put(lookup.data(), 0x148, table.data());
    std::vector<uint32_t> hashes;
    for (const auto& [hash, cls] : data->classes) {
      bool supported = cls.nodes() != 0 && cls.blob.size() < 0x1000;
      for (uint32_t j = 0, off = 0; j < cls.nodes() && supported; ++j) {
        const auto type = cls.blob.at(off + 4);
        supported = type == 1 || type == 2 || type == 5 || type == 7 || type == 9 || type == 10;
        off += sizes[type];
      }
      if (supported) hashes.push_back(hash);
    }
    std::sort(hashes.begin(), hashes.end());
    for (size_t index = 0; index != std::min<size_t>(128, hashes.size()); ++index) {
      Graph graph(data, std::make_shared<VariantHistory>());
      graph.BindEvents(clips, rig, boundScratch);
      graph.SetTag(0x06341694, 0x4796a3f6); graph.SetTag(0x5398d53b, 0xf467ab84);
      graph.SetTag(0x6db5aa73, 0x0434dc07); graph.SetTag(0xcf48f8a7, 0xc2b934e1);
      graph.SetVar(0xf8d44865, .25f); graph.SetVar(0x14c28d6c, .5f); graph.SetVar(0x9d1aea3d, .961525977f);
      graph.SetVarInt(0xbcb74ebf, 1);
      const auto& in = graph.Probe(hashes[index]);
      const auto saved = in.blob;
      for (uint32_t type : types) for (uint32_t limit : limits) {
        auto blob = in.blob;
        for (uint32_t j = 0, off = 0; j != in.cls->nodes(); ++j) {
          const auto node = blob[off + 4];
          if (node == 1) {
            const auto* clip = graph.NodeClip(in, off);
            put(blob.data(), off + 0x40, clip ? clips.Get(*clip, true).record : nullptr);
            put(blob.data(), off + 0x48, uint32_t(0));
          }
          off += sizes[node];
        }
        alignas(16) std::array<uint8_t, 0x470> state{};
        packClock(state.data(), in); put(state.data(), 0, in.cls->hash());
        put(state.data(), 0xe, uint16_t(blob.size())); put(state.data(), 0x10, uint16_t(in.cls->root()));
        put(state.data(), 0x20, blob.data()); put(state.data(), 0x3c8, uint32_t(0x12345678));
        put(state.data(), 0x42c, in.handle);
        preparedDuration = in.duration;
        Arena arena{uint64_t(scratch.data()), uint32_t(scratch.size()), 0, 0, 16, 0};
        Output output{uint64_t(storage.data()), uint32_t(storage.size()), 0, 16};
        std::memcpy(o.exe.at(0xba9daa0), &output, sizeof output);
        const pose::CommandEvent* events = nullptr;
        std::vector<uint8_t> portScratch = scratch;  // identical actual pre-call recycled workspace
        if (limit <= 1) boundScratch = scratch;
        const auto count = native(state.data(), &events, lookup.data(), 0.f, FLT_MAX, type, nullptr, &arena, limit);
        if (count > storage.size() / sizeof(*events) || (count && !events)) std::abort();
        const auto actual = graph.InstanceEvents(in, type, clips, rig, portScratch, limit);
        k.eq_u32(uint32_t(actual.size()), count, "instance event query count", cases);
        k.eq_bytes({reinterpret_cast<const uint8_t*>(actual.data()), actual.size() * sizeof(actual[0])},
                   {reinterpret_cast<const uint8_t*>(events), count * sizeof(*events)},
                   "instance whole native event query", cases);
        for (uint32_t i = 0; i != count; ++i) {
          const auto& original = events[i];
          const auto payloadType = get<uint32_t>(reinterpret_cast<const void*>(original.payload & ~uint64_t(1)), 4);
          const ClipEvent* descriptor = clips.FindEvent(*data, original);
          k.eq_u32(descriptor != nullptr, knownTypes.contains(payloadType), "original event descriptor scope", cases);
          if (!descriptor) { ++outsideReader; continue; }
          ++described;
          k.eq_u32(descriptor->type, payloadType, "original event descriptor type", cases);
          k.eq_u32(descriptor->group, original.metadata[0], "original event descriptor group", cases);
          k.eq_u32(descriptor->nativeIndex != 0xffffffff, 1, "original event table identity", cases);
          auto wrong = original;
          wrong.metadata[1] ^= 0x80000000u;
          k.eq_u32(clips.FindEvent(*data, wrong) == nullptr, 1, "mismatched event hash not described", cases);
          wrong = original; wrong.metadata[0] ^= 0x80000000u;
          k.eq_u32(clips.FindEvent(*data, wrong) == nullptr, 1, "mismatched event group not described", cases);
        }
        if (limit <= 1) {
          std::vector<Graph::Event> expected;
          for (uint32_t i = 0; i != count; ++i)
            if (const auto* descriptor = clips.FindEvent(*data, events[i]))
              expected.push_back({descriptor, events[i].time, &in});
          std::vector<Graph::Event> bound;
          if (limit == 0) bound = graph.EventsOf(in, type);
          else if (const auto first = graph.FirstEvent(in, type)) bound.push_back(*first);
          k.eq_u32(uint32_t(bound.size()), uint32_t(expected.size()), "bound native query count", cases);
          for (size_t i = 0; i != std::min(bound.size(), expected.size()); ++i) {
            k.eq_u32(bound[i].ev == expected[i].ev, 1, "bound native query owned descriptor", cases);
            k.eq_f32(bound[i].time, expected[i].time, "bound native query time", cases);
            k.eq_u32(bound[i].in == &in, 1, "bound native query probe identity", cases);
          }
          ++boundQueries; boundOutputs += bound.size();
        }
        k.eq_bytes(in.blob, saved, "event query keeps node input", cases);
        k.eq_u32(get<uint32_t>(state.data(), 0x3c8), 0x12345678, "event query restores native identity", cases);
        k.eq_u32(arena.mark, 0, "event query restores native arena", cases);
        ++cases; recordsOut += count; nonempty += count != 0;
      }
    }
  }
  k.eq_u32(recordsOut != 0 && nonempty != 0, 1, "native instance event coverage", cases);
  k.eq_u32(described != 0, 1, "native descriptor coverage", cases);
  k.eq_u32(boundOutputs != 0, 1, "bound native query coverage", cases);
  std::printf("native instance queries %llu, %llu records, %llu nonempty\n",
              (unsigned long long)cases, (unsigned long long)recordsOut, (unsigned long long)nonempty);
  std::printf("native event descriptors %llu, %llu outside traversal/audio reader\n",
              (unsigned long long)described, (unsigned long long)outsideReader);
  std::printf("bound native event queries %llu, %llu described outputs\n",
              (unsigned long long)boundQueries, (unsigned long long)boundOutputs);
}

void readiness(ts::Oracle& o, ts::Checker& k, const char* dir) {
  o.exe.patch_jump(0x28d9da0, reinterpret_cast<const void*>(&durationBoundary));
  o.exe.patch_jump(0x28b8830, reinterpret_cast<const void*>(&recordBoundary));
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<const void*>(&memsetBoundary));
  *o.exe.at(0x50672d0) = 0xc3;  // Windows stack probe; Linux stack is already committed
  const auto native = o.fn<MSABI uint32_t (*)(void*, uint8_t)>(0x28d7b40);
  const uint32_t classes[] = {0x76742f5b, 0xdfaef7c8, 0xecb475a5, 0xf28a7c75, 0xafd5ec47};
  uint64_t cases = 0, empty = 0, ready = 0;
  for (const char* hero : {"peter", "miles"}) {
    const auto data = Data::Load(std::string(dir) + "/" + hero + ".tsag");
    for (uint32_t cls : classes) for (uint32_t mode = 0; mode != 64; ++mode) {
      Graph graph(data, std::make_shared<VariantHistory>());
      graph.SetTag(0x06341694, mode & 1 ? 0x4796a3f6 : 0);
      graph.SetTag(0x5398d53b, mode & 2 ? 0xf467ab84 : 0);
      graph.SetTag(0x6db5aa73, 0x0434dc07);
      graph.SetVar(0xf8d44865, float(mode % 5) * .25f);
      graph.SetVarInt(0xbcb74ebf, int32_t(mode >> 2));
      const Instance& in = graph.Probe(cls);
      const auto saved = in.blob;
      std::vector<uint8_t> blob = in.blob;
      std::vector<std::array<uint8_t, 0xe0>> clips(blob.size() / 4);
      constexpr uint32_t sizes[] = {0,104,56,56,0,60,80,56,76,52,44,44,68};
      for (uint32_t j = 0, off = 0; j != in.cls->nodes(); ++j) {
        const auto type = blob[off + 4];
        if (type == 1) {
          const ClipDef* c = graph.NodeClip(in, off);
          auto& clip = clips[off / 4];
          if (c) {
            put(clip.data(), 0x30, uint32_t(1)); put(clip.data(), 0x34, uint16_t(c->frames));
            put(clip.data(), 0x38, c->key); put(clip.data(), 0x40, c->fps); put(clip.data(), 0x44, c->duration);
            clip[0x48] = uint8_t(c->segments);
          }
          put(blob.data(), off + 0x40, c ? clip.data() : nullptr);
          put(blob.data(), off + 0x48, uint32_t(0));
        }
        off += sizes[type];
      }
      alignas(16) std::array<uint8_t, 0x470> e{};
      packClock(e.data(), in); e[0x1e] = uint8_t(in.layer);
      put(e.data(), 0xe, uint16_t(blob.size())); put(e.data(), 0x10, uint16_t(in.cls->root()));
      put(e.data(), 0x20, blob.data()); put(e.data(), 0x3c8, uint32_t(0x12345678));
      preparedDuration = in.duration;
      const uint32_t want = native(e.data(), 0), got = graph.Ready(in);
      k.eq_u32(got, want, "ready identity", cases);
      k.eq_u32(get<uint32_t>(e.data(), 0x3c8), 0x12345678, "native identity restored", cases);
      k.eq_bytes(in.blob, saved, "query keeps input", cases);
      if (cls == 0x76742f5b) k.eq_u32(got != 0, (mode & 3) == 3, "Walk_ToJog tag gate", cases);
      ++cases; empty += want == 0; ready += want != 0;
    }
  }
  std::printf("native ready %llu cases, %llu empty, %llu resolved\n", (unsigned long long)cases,
              (unsigned long long)empty, (unsigned long long)ready);
}

// Compare the graph's actual emitted clip commands with the original post-emitter write block. Pose/root
// sampling does not consume these event fields, so its existing command oracle could not cover this write.
void clipMetadata(ts::Oracle& o, ts::Checker& k, const char* dir) {
  site::Patch stop(o.exe.base + 0x28de26a);
  const assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  uint64_t cases = 0, classes = 0;
  for (const char* hero : {"peter", "miles"}) {
    const auto data = Data::Load(std::string(dir) + "/" + hero + ".tsag");
    const pose::Rig rig(archives.Extract(HeroModel(hero)));
    const auto sets = Animsets(archives, hero);
    const Clips clips(archives, sets, rig);
    std::vector<uint32_t> roots;
    for (const auto& [hash, cls] : data->classes)
      if (cls.nodes() == 1 && cls.blob.at(cls.root() + 4) == 1) roots.push_back(hash);
    std::sort(roots.begin(), roots.end());
    uint32_t checkedClasses = 0;
    for (const uint32_t hash : roots) {
      Graph graph(data, std::make_shared<VariantHistory>());
      graph.SetTag(0x06341694, 0x4796a3f6);
      graph.SetTag(0x5398d53b, 0xf467ab84);
      graph.SetTag(0x6db5aa73, 0x0434dc07);
      const auto& probe = graph.Probe(hash);
      if (!graph.NodeClip(probe, probe.cls->root()) || probe.cls->layer() >= 24) continue;
      const auto handle = graph.Request(hash, 0.f);
      auto* in = const_cast<Instance*>(graph.ByHandle(handle));
      const auto off = in->cls->root();
      for (uint32_t j = 0; j != 1000; ++j) {
        // Authored node mapping fields include arbitrary bit patterns; the native write is a copy.
        put(in->blob.data(), off + 0x5c, draw());
        put(in->blob.data(), off + 0x60, draw());
        in->flags &= ~(kAutoOut | kBlendIn | kBlendOut);
        pose::Commands commands(0x4000, 0x32, 0);
        const Graph::Emit emit{commands, clips};
        graph.Advance(0.f, &emit);
        if (commands.Nodes() != 1 || commands.Top() == 0xffff) std::abort();
        const auto* command = reinterpret_cast<const uint8_t*>(get<uint64_t>(commands.Data(), 0x10)) + commands.Top();
        if (command[0] != 1) std::abort();
        std::array<uint8_t, 72> expected;
        std::memcpy(expected.data(), command, expected.size());
        // Restore 291fea0's original defaults before running the original graph's metadata writes.
        put(expected.data(), 0x18, uint64_t(0x3f800000));
        put(expected.data(), 0x20, uint64_t(0));
        put(expected.data(), 0x28, uint64_t(0));
        put(expected.data(), 0x30, uint32_t(0));
        alignas(16) std::array<uint8_t, 0x470> nativeInstance{};
        put(nativeInstance.data(), 0, hash);
        put(nativeInstance.data(), 4, in->flags & ~kPushed);  // Clock sets kPushed only after Evaluate.
        put(nativeInstance.data(), 0x400, in->duration);
        put(nativeInstance.data(), 0x42c, in->handle);
        auto context = site::fresh();
        context.gpr[site::RAX] = uint64_t(expected.data());
        context.gpr[site::RDI] = uint64_t(in->blob.data() + off);
        context.gpr[site::RSI] = uint64_t(nativeInstance.data());
        site::Ctx result;
        site::run(o.exe.base + 0x28de0e4, context, result);
        k.eq_bytes({command, expected.size()}, expected, "native graph clip event metadata", cases++);
      }
      ++classes;
      if (++checkedClasses == 32) break;
    }
    k.eq_u32(checkedClasses != 0, 1, "clip metadata class coverage", cases);
  }
  std::printf("native clip event metadata %llu emitted commands across %llu installed classes\n",
              (unsigned long long)cases, (unsigned long long)classes);
}

MSABI void missingClass(void*, void** cls, void** set, uint32_t) { *cls = nullptr; *set = nullptr; }
// Retained-only28d4560 needs the actual PRE tree and lookup-return instance, not a fabricated predecessor.
std::map<uint32_t, std::array<uint8_t, 0x470>> capturedInstances;
MSABI void* capturedLookup(void*, uint32_t h) {
  const auto it = capturedInstances.find(h);
  return it == capturedInstances.end() ? nullptr : it->second.data();
}
const ts::Dump* capturedDump(const ts::Recording& rec, const ts::CallRecord& r, const char* label) {
  for (const auto& def : rec.hooks.at(r.hook).dumps)
    if (def.phase == r.phase && def.label == label)
      for (const auto& d : r.dumps) if (d.id == def.id) return d.ok ? &d : nullptr;
  return nullptr;
}
void recordedRetained(ts::Oracle& o, ts::Checker& k, const char* graphDir, const char* session) {
  const auto rec = ts::Recording::load(session, {"anim_retained", "anim_retained_instance"});
  const auto hero = ts::session_hero(session);
  const auto data = Data::Load(std::string(graphDir) + "/" + hero + ".tsag");
  const assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  const pose::Rig rig(archives.Extract(HeroModel(hero)));
  const Clips clips(archives, Animsets(archives, hero), rig);
  o.exe.patch_jump(0x28b6720, reinterpret_cast<const void*>(&capturedLookup));
  const auto advance = o.fn<MSABI void* (*)(void*, float, uint16_t)>(0x28d4560);
  struct Parent { const ts::CallRecord* pre; std::vector<const ts::CallRecord*> children; };
  std::map<uint32_t, std::vector<Parent>> parents;
  uint64_t cases = 0, missing = 0, full = 0, clipLeaves = 0, changedBindings = 0;
  const auto tagHash = o.fn<MSABI void (*)(void*)>(0x28f3a60);
  for (const auto& r : rec.records) {
    const auto& hook = rec.hooks.at(r.hook);
    auto& stack = parents[r.tid];
    if (hook.name == "anim_retained_instance") {
      if (r.phase == 1 && !stack.empty()) stack.back().children.push_back(&r);
      continue;
    }
    if (r.phase == 0) { stack.push_back({&r, {}}); continue; }
    if (stack.empty() || stack.back().pre->seq != r.seq) { ++missing; continue; }
    auto parent = std::move(stack.back()); stack.pop_back();
    const auto& pre = *parent.pre;
    const auto* regs = capturedDump(rec, pre, "regs");
    if (!regs || regs->data.size() != sizeof(ts::Regs)) { ++missing; continue; }
    ts::Regs input; std::memcpy(&input, regs->data.data(), sizeof input);
    if (input.r8 & 3) { ++full; continue; }
    if (!(input.r8 & 4)) { ++missing; continue; }
    const auto* rt = capturedDump(rec, pre, "runtime");
    const auto* header = capturedDump(rec, pre, "commands_header");
    const auto* tree = capturedDump(rec, pre, "commands");
    const auto* slot = capturedDump(rec, pre, "slots");
    auto complete = [&] {
      if (!rt || rt->data.size() != 0x470 || rt->addr != input.rcx || !header || header->data.size() != 0x40 ||
          !tree || !slot || slot->data.size() != 0x40) return false;
      const auto used = get<uint16_t>(header->data.data(), 4), cap = get<uint16_t>(header->data.data(), 6);
      const auto dataPtr = get<uint64_t>(header->data.data(), 0x10);
      const auto stackPtr = get<uint64_t>(header->data.data(), 8);
      return slot->data[1] <= 6 && used == tree->data.size() && used <= cap && get<uint64_t>(rt->data.data(), 0x408) == header->addr &&
             slot->addr == get<uint64_t>(rt->data.data(), 0x50) &&
             dataPtr == tree->addr && dataPtr >= header->addr + 0x40 && dataPtr - header->addr + cap <= 0x4000 &&
             stackPtr >= header->addr + 0x40 && stackPtr < dataPtr &&
             get<uint64_t>(slot->data.data(), 0x38) == 0 && slot->data[1] == parent.children.size();
    };
    if (!complete()) { ++missing; continue; }
    if (get<uint32_t>(rt->data.data(), 4) & 0x200) {
      // 28d2b60 first fingerprints the inline tag set. Its equal-hash/zero-cache branches do not bind instances.
      const auto count = get<uint16_t>(rt->data.data(), 0xea);
      if (0xf4u + 8u * (uint32_t(count) + 1) > 0x3fcu) { ++missing; continue; }
      auto refreshed = std::vector<uint8_t>(rt->data.begin(), rt->data.end());
      auto portFingerprint = refreshed;
      tagHash(refreshed.data() + 0xe8);
      FingerprintTags(portFingerprint.data() + 0xe8);
      k.eq_bytes(portFingerprint, refreshed, "recorded retained tag fingerprint", pre.frame);
      const auto old = get<uint32_t>(refreshed.data(), 0x3fc);
      if (old && old != get<uint32_t>(refreshed.data(), 0xec)) {
        if (changedBindings < 4) std::fprintf(stderr, "retained frame%llu changed tag fingerprint %08x -> %08x; binding-stage input unavailable\n",
            (unsigned long long)pre.frame, old, get<uint32_t>(refreshed.data(), 0xec));
        ++changedBindings; ++missing; continue;
      }
    }
    capturedInstances.clear();
    std::map<uint64_t, const pose::Clip*> referenced;
    bool readable = true;
    constexpr uint8_t sizes[] = {0,104,56,56,0,60,80,56,76,52,44,44,68};
    for (size_t j = 0; j != parent.children.size(); ++j) {
      const auto& child = *parent.children[j];
      const auto* inst = capturedDump(rec, child, "inst");
      const auto* blob = capturedDump(rec, child, "blob");
      const uint32_t handle = get<uint32_t>(slot->data.data(), 4 + 4 * j);
      if (!inst || inst->data.size() != 0x470 || !blob || blob->data.size() != get<uint16_t>(inst->data.data(), 0xe) ||
          blob->addr != get<uint64_t>(inst->data.data(), 0x20) || handle != get<uint32_t>(inst->data.data(), 0x42c)) {
        readable = false; break;
      }
      const auto classIt = data->classes.find(get<uint32_t>(inst->data.data(), 0));
      if (classIt == data->classes.end()) { readable = false; break; }
      auto& entry = capturedInstances[handle]; std::memcpy(entry.data(), inst->data.data(), entry.size());
      for (uint32_t n = 0, off = 0; n != classIt->second.nodes(); ++n) {
        if (off + 5 > blob->data.size()) { readable = false; break; }
        const uint8_t type = blob->data[off + 4];
        if (type >= std::size(sizes) || !sizes[type] || off + sizes[type] > blob->data.size()) { readable = false; break; }
        if (type == 1) {
          const auto ptr = get<uint64_t>(blob->data.data(), off + 0x40);
          if (ptr) {
            // 28dc055..58 caches the actual resolved clip's +38 key at node+34, even for a group.
            const auto key = get<uint32_t>(blob->data.data(), off + 0x34);
            const auto def = data->clips.find(key);
            if (def == data->clips.end() || def->second.kind != ClipDef::Clip) { readable = false; break; }
            const auto* source = &clips.Get(def->second, true);
            auto [it, inserted] = referenced.emplace(ptr, source);
            if (!inserted && it->second != source) { readable = false; break; }
          }
        }
        off += sizes[type];
      }
    }
    if (!readable) { if(missing < 8) std::fprintf(stderr,"retained frame%llu instance/clip lineage gap\n",(unsigned long long)pre.frame); ++missing; continue; }
    pose::Commands commands(0x4000, get<uint16_t>(header->data.data(), 0x2c), 0);
    auto* bytes = const_cast<uint8_t*>(commands.Data());
    std::memcpy(bytes, header->data.data(), 0x40);
    const size_t dataOffset = tree->addr - header->addr, stackOffset = get<uint64_t>(bytes, 8) - header->addr;
    put(bytes, 8, uint64_t(bytes + stackOffset)); put(bytes, 0x10, uint64_t(bytes + dataOffset));
    std::memcpy(bytes + dataOffset, tree->data.data(), tree->data.size());
    uint32_t nodeCount = 0;
    for (size_t off = 0; off < tree->data.size();) {
      auto* node = bytes + dataOffset + off;
      const auto type = node[0]; const size_t size = type == 1 || type == 8 ? 72 : type == 3 ? 24 :
                                                    type == 2 || type == 4 || type == 7 ? 12 : 0;
      if (!size || off + size > tree->data.size()) { readable = false; break; }
      if (type == 1) {
        const auto ptr = get<uint64_t>(node, 0x38); const auto source = referenced.find(ptr);
        if (source == referenced.end()) { readable = false; break; }
        put(node, 0x38, uint64_t(source->second->record)); ++clipLeaves;
      } else if (type == 8) { readable = false; break; } // callback command dependencies are not captured
      off += size; ++nodeCount;
    }
    if (!readable || nodeCount != get<uint16_t>(bytes, 0x18)) { if(missing < 8)std::fprintf(stderr,"retained frame%llu command/clip lineage gap nodes%u/%u\n",(unsigned long long)pre.frame,nodeCount,get<uint16_t>(bytes,0x18));++missing;continue; }
    alignas(16) std::array<uint8_t, 0x4000> nativeCommands;
    std::memcpy(nativeCommands.data(), bytes, nativeCommands.size());
    put(nativeCommands.data(), 8, uint64_t(nativeCommands.data() + stackOffset));
    put(nativeCommands.data(), 0x10, uint64_t(nativeCommands.data() + dataOffset));
    alignas(16) std::array<uint8_t, 0x470> runtime;
    std::memcpy(runtime.data(), rt->data.data(), runtime.size());
    std::array<uint8_t, 0x40> nativeSlot;
    std::memcpy(nativeSlot.data(), slot->data.data(), nativeSlot.size());
    put(runtime.data(), 0x50, uint64_t(nativeSlot.data())); put(runtime.data(), 0x408, uint64_t(nativeCommands.data()));
    const auto initialInstances = capturedInstances;
    const float dt = input.xmm_f(1);
    const auto result = advance(runtime.data(), dt, uint16_t(input.r8));
    k.eq_u32(result == nativeCommands.data(), 1, "recorded retained native return", pre.frame);
    SyncRecord portRecord; std::memcpy(&portRecord, slot->data.data() + 0x1c, sizeof portRecord);
    struct { uint64_t ended = 0, settled = 0; } masks;
    for (uint32_t j = 0; j != slot->data[1]; ++j) {
      const uint32_t handle = get<uint32_t>(slot->data.data(), 4 + 4 * j);
      auto port = initialInstances.at(handle);
      if (get<uint32_t>(port.data(), 4) & kActive) {
        Instance clock{};
        clock.flags = get<uint32_t>(port.data(), 4); clock.stepPhase = get<float>(port.data(), 0x3ec);
        clock.prevPhase = get<float>(port.data(), 0x3f0); clock.phase = get<float>(port.data(), 0x3f4);
        clock.loops = get<uint16_t>(port.data(), 0x3fc); clock.prevLoops = get<uint16_t>(port.data(), 0x3fe);
        clock.duration = get<float>(port.data(), 0x400); clock.rate = get<float>(port.data(), 0x404);
        AdvancePhase(clock, dt, clock.duration); packClock(port.data(), clock);
        commands.Advance(get<uint16_t>(port.data(), 0x3cc), float(sf(dt) * sf(clock.rate)), portRecord);
        std::memcpy(port.data() + 0x3d0, &portRecord, sizeof portRecord);
      }
      const auto flags = get<uint32_t>(port.data(), 4);
      if ((flags & (kActive | kLoop | kEnded)) == (kActive | kEnded)) {
        const uint64_t bit = uint64_t(1) << (port[0x1e] & 63);
        masks.ended |= bit;
        if (!(flags & (kBlendIn | kBlendOut))) masks.settled |= bit;
      }
      k.eq_bytes(port, capturedInstances.at(handle), "recorded retained whole instance", pre.frame);
    }
    commands.ResumeRetained();
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&masks), sizeof masks}, {runtime.data() + 0x38, sizeof masks},
               "recorded retained completion masks", pre.frame);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&portRecord), sizeof portRecord},
               {nativeSlot.data() + 0x1c, sizeof portRecord}, "recorded retained slot phase", pre.frame);
    // The native stack bytes are not captured or read on this path; only the captured header/tree are claimed.
    put(nativeCommands.data(), 8, uint64_t(bytes + stackOffset)); put(nativeCommands.data(), 0x10, uint64_t(bytes + dataOffset));
    k.eq_bytes({bytes, 0x40}, {nativeCommands.data(), 0x40}, "recorded retained header", pre.frame);
    k.eq_bytes({bytes + dataOffset, tree->data.size()}, {nativeCommands.data() + dataOffset, tree->data.size()},
               "recorded retained command bytes", pre.frame);
    ++cases;
  }
  for (const auto& [tid, stack] : parents) missing += stack.size();
  std::printf("recorded retained changed-binding inputs missing %llu\n", (unsigned long long)changedBindings);
  k.eq_u32(cases != 0, 1, "actual retained path coverage", 0);
  k.eq_u32(missing, 0, "actual retained input coverage gaps", 0);
  std::printf("%s: recorded retained %llu calls/%llu referenced clip leaves/%llu full calls outside scope/%llu gaps\n",
              session, (unsigned long long)cases, (unsigned long long)clipLeaves,
              (unsigned long long)full, (unsigned long long)missing);
}

void clipSync(ts::Oracle& o, ts::Checker& k, const char* dir) {
  const auto record = o.fn<MSABI void (*)(SyncRecord*, const void*, float)>(0x28b8830);
  const auto search = o.fn<MSABI bool (*)(float*, const void*, const SyncRecord*, bool, float)>(0x28b9c30);
  const assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  uint64_t calls = 0, clipsChecked = 0, endpointReads = 0, hits = 0;
  for (const char* hero : {"peter", "miles"}) {
    const auto data = Data::Load(std::string(dir) + "/" + hero + ".tsag");
    const pose::Rig rig(archives.Extract(HeroModel(hero)));
    const Clips clips(archives, Animsets(archives, hero), rig);
    for (const auto& [key, def] : data->clips) {
      if (def.kind != ClipDef::Clip || def.sync.empty()) continue;
      const auto& actual = clips.Get(def, true);
      const auto motion = actual.clip.Motion(), asset = actual.clip.Asset();
      const size_t start = size_t(motion.data() - asset.data()) + 0x7c + get<int32_t>(motion.data(), 0x3c);
      const size_t stride = motion[0] ? 32 : 16, scalar = motion[0] ? 0x14 : 0xf;
      const size_t required = std::max({size_t(get<uint16_t>(motion.data(), 2)), size_t(def.motionFrames) + 1,
                                     size_t(def.frames) + bool(def.flags & 0x20)});
      k.eq_u32(def.sync.size() == required, 1, "installed scalar read extent", key);
      if (def.sync.size() != required) continue;  // old metadata is a failed prerequisite, not a query pass
      for (size_t j = 0; j != required; ++j) {
        k.eq_u32(start + j * stride + scalar < asset.size(), 1, "installed scalar source bound", key);
        k.eq_u32(uint8_t(def.sync[j]), asset[start + j * stride + scalar], "installed raw scalar byte", key);
      }
      for (uint32_t j = 0; j != 64; ++j) {
        const float t = j % 4 == 0 ? def.duration : float(draw() % 10001) * .0001f * def.duration;
        SyncRecord expected;
        for (auto* p = reinterpret_cast<uint8_t*>(&expected); p != reinterpret_cast<uint8_t*>(&expected) + sizeof expected; ++p)
          *p = uint8_t(draw());
        SyncRecord port = expected;
        record(&expected, actual.record, t);
        ClipPhaseRecord(port, def, t);
        k.eq_bytes({reinterpret_cast<const uint8_t*>(&port), sizeof port},
                   {reinterpret_cast<const uint8_t*>(&expected), sizeof expected}, "native clip sync record", calls);
        if (j % 3 == 0) std::swap(expected.lo, expected.hi);
        if (j % 5 == 0) expected.hi = expected.lo;
        for (bool wrap : {false, true}) {
          const float phase = j % 4 == 0 ? 1.f : float(draw() % 10001) * .0001f;
          float nativeTime = number(), portTime = nativeTime;
          const auto* source = j % 7 == 0 ? nullptr : &expected;
          const bool nativeHit = search(&nativeTime, actual.record, source, wrap, phase);
          const bool portHit = FindSyncTime(portTime, def, source, wrap, phase);
          k.eq_u32(portHit, nativeHit, "native clip sync hit", calls);
          k.eq_f32(portTime, nativeTime, "native clip sync time", calls++);
          endpointReads += phase == 1.f && def.frames == def.motionFrames;
          hits += nativeHit;
        }
      }
      ++clipsChecked;
    }
  }
  std::printf("native installed clip sync %llu clips/%llu searches/%llu hits/%llu phase-one searches\n",
              (unsigned long long)clipsChecked, (unsigned long long)calls,
              (unsigned long long)hits, (unsigned long long)endpointReads);
}
void rejectedRequests(ts::Oracle& o, ts::Checker& k) {
  o.exe.patch_jump(0x28f8cb0, reinterpret_cast<const void*>(&missingClass));
  const auto native = o.fn<MSABI void* (*)(void*, void*, uint32_t, uint32_t, float, uint64_t)>(0x28c7080);
  auto data = std::make_shared<Data>();
  ClassDef cls{}; cls.w[0] = 1;
  data->classes.emplace(1, cls);
  for (uint64_t j = 0; j != 100000; ++j) {
    Graph graph(data, std::make_shared<VariantHistory>());
    const uint32_t handle = graph.Request(1, .25f);
    auto* retained = const_cast<Instance*>(graph.ByHandle(handle));
    retained->flags = kActive | (j % 2 ? kBlendIn : kBlendOut);
    retained->blendElapsed = j % 2 ? .1f : 0.f;
    retained->weight = .875f;  // An unintended UpdateBlends(0) would rewrite/drop these retained entries.
    const Instance saved = *graph.ByHandle(handle);
    alignas(16) std::array<uint8_t, 0xd30> component, before;
    for (auto& byte : component) byte = uint8_t(draw());
    before = component;
    std::array<uint32_t, 3> out{draw(), draw(), draw()}, expected = out;
    uint32_t hash;
    do { hash = draw(); } while (hash == 1);
    const float blend = number();
    const void* result = native(component.data(), out.data() + 1, hash, draw(), blend, draw());
    expected[1] = kMissingClassHandle;
    k.eq_bytes({reinterpret_cast<const uint8_t*>(out.data()), sizeof out},
               {reinterpret_cast<const uint8_t*>(expected.data()), sizeof expected}, "native rejected request output/guards", j);
    k.eq_u32(result == out.data() + 1, 1, "native rejected request return", j);
    k.eq_bytes(component, before, "native rejected request keeps graph", j);
    k.eq_u32(graph.Request(hash, blend), out[1], "missing class handle", j);
    const auto* after = graph.ByHandle(handle);
    k.eq_u32(graph.Layer(0).size(), 1, "rejected request keeps layer", j);
    k.eq_u32(after && after->handle == saved.handle && after->flags == saved.flags &&
             after->updates == saved.updates && after->blob == saved.blob &&
             std::bit_cast<uint32_t>(after->blendElapsed) == std::bit_cast<uint32_t>(saved.blendElapsed) &&
             std::bit_cast<uint32_t>(after->weight) == std::bit_cast<uint32_t>(saved.weight),
             1, "rejected request keeps instance", j);
  }
  std::printf("native public rejected requests 100000, output/guards/return and retained graph unchanged\n");
}
}
int main(int argc, char** argv) {
  if (argc != 2 && (argc < 4 || std::string(argv[2]) != "--retained")) { std::fprintf(stderr, "usage: graph_query_oracle <graph dir> [--retained session...]\n"); return 2; }
  auto& o = ts::Oracle::get();
  ts::Checker k{"graph_query_oracle"};
  if (argc > 2) {
    ts::set_game_mxcsr();
    for (int j = 3; j != argc; ++j) recordedRetained(o, k, argv[1], argv[j]);
    return k.report();
  }
  clock(o, k);
  ts::set_game_mxcsr();
  clipSync(o, k, argv[1]);
  retained(o, k, argv[1]);
  masks(o, k);
  instanceEvents(o, k, argv[1]);
  readiness(o, k, argv[1]);
  clipMetadata(o, k, argv[1]);
  rejectedRequests(o, k);
  return k.report();
}
