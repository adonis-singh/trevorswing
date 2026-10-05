// Oracle test of Graph::InstanceParam (port/animgraph/graph.cpp) against the exe's 0x28d8c00 (0x28d8b10 mode 1).
// Every class of each hero's graph data: its node blob with random bits in every bound target slot, presented to
// the exe as an instance (+0x16 binding count, +0x20 blob, +0x28 binding table at the class's varOff); every bound
// hash and as many random unbound ones are looked up by both. Compared: found / not found and the bits (the
// caller's value is kept when not found). Needs the game files and data/anim/graph/<hero>.tsag.
// Usage: instance_param_oracle <graph dir>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>

#include "../math/pe.h"
#include "msm2/animgraph.h"

using namespace msm2::animgraph;

#define MSABI __attribute__((ms_abi))

int main(int argc, char** argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: instance_param_oracle <graph dir>\n");
    return 2;
  }
  const pe::Image exe = pe::map(std::string(getenv("HOME")) + "/Games/MSM2/Spider-Man2.exe");
  auto param = (MSABI bool (*)(const void*, uint32_t*, uint32_t))(exe.base + 0x28d8c00);
  std::mt19937 rng(1);
  uint64_t cases = 0, found = 0, masked = 0, lists = 0, bad = 0;
  for (const char* hero : {"peter", "miles"}) {
    const auto data = Data::Load(std::string(argv[1]) + "/" + hero + ".tsag");
    Graph g(data, std::make_shared<VariantHistory>());
    for (const auto& [hash, c] : data->classes) {
      if (c.vars() == 0) continue;
      Instance in{};
      in.cls = &c;
      in.blob = c.blob;
      auto u16 = [&](uint32_t off) { uint16_t v; std::memcpy(&v, in.blob.data() + off, 2); return v; };
      for (uint32_t i = 0; i < c.vars(); ++i) {
        const uint32_t e = c.varOff() + 12 * i;
        const bool list = in.blob[e + 8] & 1;
        const uint16_t t = u16(list ? u16(e + 6) * 4u : e + 6);
        lists += list, masked += (t & 0x8000) != 0;
        const uint32_t bits = rng();
        std::memcpy(in.blob.data() + (t & 0x7fffu) * 4u, &bits, 4);
      }
      alignas(16) uint8_t fake[0x40] = {};
      const uint16_t n = uint16_t(c.vars());
      const uint8_t* blob = in.blob.data();
      const uint8_t* table = blob + c.varOff();
      std::memcpy(fake + 0x16, &n, 2), std::memcpy(fake + 0x20, &blob, 8), std::memcpy(fake + 0x28, &table, 8);
      for (uint32_t i = 0; i < 2 * c.vars(); ++i) {
        uint32_t key;
        if (i < c.vars()) std::memcpy(&key, in.blob.data() + c.varOff() + 12 * i, 4);
        else key = rng();
        uint32_t want = 0xdeadbeef;
        const bool ok = param(fake, &want, key);
        const std::optional<uint32_t> got = g.InstanceParam(in, key);
        ++cases, found += ok;
        if (ok != got.has_value() || (ok && want != *got) || (!ok && want != 0xdeadbeef)) {
          if (bad++ < 8)
            std::printf("%s class %08x key %08x: exe %d %08x port %d %08x\n", hero, hash, key, ok, want,
                        got.has_value(), got.value_or(0));
        }
      }
    }
  }
  std::printf("instance_param_oracle 0x28d8c00: %llu lookups (%llu bound, %llu list bindings, %llu targets with bit "
              "15), %llu mismatches -> %s\n",
              (unsigned long long)cases, (unsigned long long)found, (unsigned long long)lists,
              (unsigned long long)masked, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  return bad ? 1 : 0;
}
