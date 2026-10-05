// 0x145a970, the dodges' floor clamp (msm2::mover::FloorClamp), from the exe on random movers, actors and moves.
#include <bit>
#include <cstdio>
#include <cstring>

#include "msm2/mover.h"
#include "oracle.h"

using namespace msm2;
#define MSABI __attribute__((ms_abi))
namespace {
alignas(16) uint8_t mv[0x800];
alignas(16) uint8_t actor[0x90];
alignas(16) uint8_t transform[64];
MSABI void* find(void* table, const void* info) {
  if ((table != actor + 0x58 && table != actor + 0x80) || info != ts::Oracle::get().exe.at(0xc22b320)) std::abort();
  return mv;
}
uint64_t rng = 0x1d0c0ffee5eed123;
uint64_t next() {
  uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
float value() {
  const uint32_t special[] = {0, 0x80000000, 0x7fc01234, 0x7f800000, 0xff800000, 0x3f800000};
  if (!(next() & 7)) return std::bit_cast<float>(special[next() % std::size(special)]);
  return float(int64_t(next() % 4001) - 2000) * 0.01f;
}
template <class T> void put(void* p, const T& v) { std::memcpy(p, &v, sizeof v); }
}  // namespace

int main() {
  ts::set_game_mxcsr();
  auto& oracle = ts::Oracle::get();
  oracle.exe.patch_jump(0x29bd860, reinterpret_cast<const void*>(find));
  oracle.exe.patch_jump(0x29bea20, reinterpret_cast<const void*>(find));
  using Clamp = Vec3* (MSABI *)(Vec3*, void*, const Vec3*, bool);
  uint64_t checks = 0, fails = 0, stops = 0, holds = 0;
  for (uint32_t test = 0; test < 1000000; ++test) {
    for (size_t i = 0; i < sizeof mv; i += 8) put(mv + i, next());
    mv[0x45f] = next() & 1;
    mv[0x460] = next() & 1;
    put(mv + 0x380, value());
    put(mv + 0x398, value());
    put(actor + 0x88, uint16_t(next() & 1));
    const bool hasTransform = next() & 7;
    put(actor, hasTransform ? static_cast<void*>(transform) : nullptr);
    put(transform + 0x34, value());
    const float g81d0 = next() & 1 ? 1.375f : value();
    put(oracle.exe.at(0x99e81d0), g81d0);
    const Vec3 r{value(), value(), value()};
    const bool ceiling = next() & 1;
    float y;
    std::memcpy(&y, hasTransform ? transform + 0x34 : static_cast<const uint8_t*>(oracle.exe.at(0xa019980)) + 0x34, 4);
    alignas(16) uint8_t port[0x800];
    std::memcpy(port, mv, sizeof port);
    const Vec3 pr = mover::FloorClamp(*reinterpret_cast<mover::MoverStandard*>(port), y, r, ceiling, g81d0);
    Vec3 nr;
    if (oracle.fn<Clamp>(0x145a970)(&nr, actor, &r, ceiling) != &nr) std::abort();
    checks += 2;
    if (std::memcmp(&pr, &nr, sizeof nr) != 0 && fails++ < 8) std::printf("FAIL result case%u\n", test);
    if (std::memcmp(port, mv, sizeof port) != 0 && fails++ < 8) {
      uint32_t a, b;
      std::memcpy(&a, port + 0x77c, 4);
      std::memcpy(&b, mv + 0x77c, 4);
      float p380, p398;
      std::memcpy(&p380, mv + 0x380, 4);
      std::memcpy(&p398, mv + 0x398, 4);
      std::printf("FAIL mover case%u port %08x native %08x y %g r.y %g found %d %g validB %d %g ceil %d g %g\n", test, a, b,
                  y, r.y, mv[0x45f], p380, mv[0x460], p398, ceiling, g81d0);
    }
    uint32_t f;
    std::memcpy(&f, mv + 0x77c, 4);
    if (f & 0x10000000) ++stops;
    else if (std::memcmp(&nr.y, &r.y, 4) != 0) ++holds;
  }
  std::printf("dodge_floor_oracle: %llu checks, %llu mismatches; %llu stops on the floor, %llu held at 0\n",
              (unsigned long long)checks, (unsigned long long)fails, (unsigned long long)stops,
              (unsigned long long)holds);
  return fails ? 1 : 0;
}
