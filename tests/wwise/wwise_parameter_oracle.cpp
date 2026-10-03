// Parameter reader 0x4d77560, native child/parent/default traversal and conversion/cache writes. Only the embedded
// subscriber's property-presence vf3 is hosted. All native curve evaluation and accumulation execute unchanged.
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <random>
#include <vector>

#include "msm2/wwise_parameter.h"
#include "oracle.h"
#include "tse/simd.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2::wwise;

namespace {
template<class T> void Put(void* p, size_t at, T v) { std::memcpy(static_cast<uint8_t*>(p)+at, &v, sizeof v); }
template<class T> T Get(const void* p, size_t at) { T v; std::memcpy(&v, static_cast<const uint8_t*>(p)+at, sizeof v); return v; }
MSABI void* Copy(void* d, const void* s, size_t n) { return std::memcpy(d, s, n); }
constexpr size_t kNodes = 6, kBindings = 12;
struct NativeBinding { alignas(16) std::array<uint8_t, 0x40> bytes{}; std::vector<uint8_t> points; };
struct NativeNode { alignas(16) std::array<uint8_t, 0x88> bytes{}; uint64_t mask; std::vector<void*> bindings; };
struct Query { size_t node; uint32_t property; bool operator==(const Query&) const = default; };
struct Env : ParameterEnv {
  std::array<ParameterNode, kNodes> nodes;
  std::array<bool, kNodes> present;
  std::vector<Query> queries;
  bool Contains(const ParameterNode& node, uint32_t property) override {
    const size_t i = &node - nodes.data();
    queries.push_back({i, property});
    return present.at(i);
  }
} env;
MSABI bool Contains(void* self, uint32_t property) {
  const size_t i = Get<uint32_t>(self, 8);
  return env.Contains(env.nodes.at(i), property);
}
bool Same(float a, float b) { return std::bit_cast<uint32_t>(a) == std::bit_cast<uint32_t>(b); }
}  // namespace

int main() {
  const ts::Oracle& oracle = ts::Oracle::get();
  oracle.exe.set_import("vcruntime140.dll!memcpy", reinterpret_cast<const void*>(&Copy));
  const auto build = oracle.fn<MSABI void (*)(void*, const GraphPoint*, uint32_t, uint32_t)>(0x4cf39e0);
  const auto read = oracle.fn<MSABI bool (*)(void*, uint32_t, uint32_t, uint32_t, float, float*)>(0x4d77560);
  const std::array<uint64_t,4> slots{0,0,0,uint64_t(&Contains)};
  std::mt19937_64 rng(27);
  const auto real = [&](float a, float b) { return std::uniform_real_distribution<float>(a,b)(rng); };
  size_t checks = 0, bad = 0, matched = 0, gates = 0;
  constexpr float empty = std::numeric_limits<float>::max();
  for (uint32_t mode : {0x1f80u, 0x9fc0u}) {
    simd::setcsr(mode);
    for (unsigned n = 0; n < 100000; ++n) {
      std::array<NativeBinding, kBindings> native;
      std::array<std::unique_ptr<CurveTable>, kBindings> tables;
      std::array<std::unique_ptr<ParameterBinding>, kBindings> bindings;
      std::array<NativeNode, kNodes> nodes;
      std::array<std::vector<ParameterBinding*>, kNodes> ptrs;
      const uint32_t property = uint32_t(rng()%130), control = 100+uint32_t(rng()%4), accumulation = uint32_t(rng()%5);
      const float input = n%7==0 ? 0.0f : n%7==1 ? -0.0f : n%7==2 ? std::bit_cast<float>(1u) : real(-25,75);
      for (size_t i = 0; i < kBindings; ++i) {
        Curve curve;
        curve.scaling = uint8_t(rng()%5);
        float x = -10;
        for (unsigned k=0, count=1+rng()%5; k<count; ++k) {
          const float y = curve.scaling==2 ? real(-1,1) : curve.scaling==3 ? real(-35,5) : real(-80,20);
          curve.points.push_back({x,y,uint32_t(rng()%10)});
          x += real(0.01f,20);
        }
        tables[i] = std::make_unique<CurveTable>(curve);
        ParameterCache cache{uint32_t(rng()%(curve.points.size()+1)),uint8_t(rng()%2),
                             {rng()%3 ? input : real(-30,80),rng()%3 ? input : real(-30,80)},
                             {rng()%2 ? empty : real(-70,10),rng()%2 ? empty : real(-70,10)}};
        if (n%13==0) cache.inputs[0]=std::bit_cast<float>(0x7fc00137u);
        if (n%19==0) cache.values[0]=std::bit_cast<float>(0xffc00317u);
        const uint32_t id = rng()%2 ? control : 100+uint32_t(rng()%4), prop = rng()%2 ? property : uint32_t(rng()%130);
        bindings[i] = std::make_unique<ParameterBinding>(ParameterBinding{id,prop,*tables[i],cache});
        auto& b = native[i];
        b.points.resize((curve.points.size()+2)*20);
        Put(b.bytes.data(),0,id);Put(b.bytes.data(),8,prop);Put(b.bytes.data(),0x14,cache.next);
        Put(b.bytes.data(),0x18,b.points.data());Put(b.bytes.data(),0x20,uint32_t(curve.points.size()+2));
        build(b.bytes.data()+0x18,curve.points.data(),uint32_t(curve.points.size()),curve.scaling);
        Put(b.bytes.data(),0x28,cache.segment);
        std::memcpy(b.bytes.data()+0x30,cache.inputs.data(),8);std::memcpy(b.bytes.data()+0x38,cache.values.data(),8);
      }
      for (size_t i = 0; i < kNodes; ++i) {
        auto& node = env.nodes[i];
        node={};
        env.present[i]=rng()%2;
        if (rng()%3) node.propertyMask = rng()%2 ? uint64_t{1}<<(property&63) : 0;
        nodes[i].mask=node.propertyMask.value_or(0);
        Put(nodes[i].bytes.data(),0x28,slots.data());Put(nodes[i].bytes.data(),0x30,uint32_t(i));
        Put(nodes[i].bytes.data(),0x58,node.propertyMask ? &nodes[i].mask : nullptr);
        for (unsigned j=0, count=rng()%8; j<count; ++j) {
          const size_t k=rng()%kBindings;
          ptrs[i].push_back(bindings[k].get());nodes[i].bindings.push_back(native[k].bytes.data());
        }
        node.bindings=ptrs[i];
        Put(nodes[i].bytes.data(),0x48,nodes[i].bindings.data());Put(nodes[i].bytes.data(),0x50,uint32_t(ptrs[i].size()));
      }
      for (size_t i=0;i<kNodes;++i) {
        auto& node=env.nodes[i];
        if (i<2) node.parent=rng()%3 ? &env.nodes[i+1] : nullptr;
        const size_t d=i<3 ? 3+rng()%3 : i+1;
        if (d<kNodes && rng()%3) node.defaults=&env.nodes[d];
        Put(nodes[i].bytes.data(),0x78,node.parent ? nodes[node.parent-env.nodes.data()].bytes.data() : nullptr);
        Put(nodes[i].bytes.data(),0x80,node.defaults ? nodes[node.defaults-env.nodes.data()].bytes.data() : nullptr);
      }
      for (unsigned step=0;step<8;++step) {
        const float at = step%3==0 ? input : step%3==1 ? input+3 : input-5;
        const auto outputBits = n%11==0 ? (rng()%2 ? 0x7fc00a11u : 0xffc00b27u) : std::bit_cast<uint32_t>(real(-50,10));
        float expected=std::bit_cast<float>(outputBits), got=expected;
        env.queries.clear();
        const bool want=read(nodes[0].bytes.data(),property,control,accumulation,at,&expected);
        const auto wantedQueries=env.queries;
        gates+=wantedQueries.size();
        env.queries.clear();
        const bool found=ReadParameter(env.nodes[0],property,control,accumulation,at,got,env);
        bool same=want==found && Same(expected,got) && wantedQueries==env.queries;
        checks+=3;matched+=want;
        for (size_t i=0;i<kBindings;++i) {
          const auto& b=native[i].bytes;const auto& cache=bindings[i]->cache;
          same &= Get<uint32_t>(b.data(),0x28)==cache.segment && Get<uint8_t>(b.data(),0x14)==cache.next;
          same &= std::memcmp(b.data()+0x30,cache.inputs.data(),8)==0 && std::memcmp(b.data()+0x38,cache.values.data(),8)==0;
          checks+=4;
        }
        if (!same && ++bad<=8)
          std::printf("mode%x case%u step%u property%u id%u accum%u: found%d/%d value%a/%a queries%zu/%zu\n",
                      mode,n,step,property,control,accumulation,found,want,got,expected,env.queries.size(),wantedQueries.size());
      }
    }
  }
  std::printf("wwise_parameter_oracle:200000 cases,%zu checks,%zu matches,%zu presence queries,%zu mismatches -> %s\n",
              checks,matched,gates,bad,bad ? "FAIL":"PASS");
  return bad ? 1:0;
}
