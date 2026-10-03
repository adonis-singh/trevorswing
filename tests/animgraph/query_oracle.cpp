// Native 28dbb30 phase clock, 28d4560 completion masks and 28d7b40 selected-clip readiness.
// Ready receives already resolved node inputs: only 28d9da0's duration/resolution boundary is hosted;
// native 28db610, node dispatch, command emission, identity hashing and save/restore run unchanged.
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "msm2/animgraph.h"
#include "oracle.h"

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
    Graph graph(data, [](int) { return 0; });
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
      Graph graph(data, [](int) { return 0; });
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
}
int main(int argc, char** argv) {
  if (argc != 2) { std::fprintf(stderr, "usage: graph_query_oracle <graph dir>\n"); return 2; }
  auto& o = ts::Oracle::get();
  ts::Checker k{"graph_query_oracle"};
  clock(o, k);
  ts::set_game_mxcsr();
  masks(o, k);
  readiness(o, k, argv[1]);
  return k.report();
}
