// Oracle test of TransitionWallFlop (port/state/wall_flop.cpp) on random TransitionManager and mover images, handles
// and custom values. From Spider-Man2.exe as it is: TM vf208 0x112cdc0 (0x133f110 real; 0x34d2ae0 and the state
// request [tm+0x50] vf+0x50 logging stubs). Compares the results and the requests.
// Usage: state_wall_flop_oracle <recordings dir> <test set file> [cases]
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_wall_flop.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))

namespace {

uint64_t rng = 0x77aa55cc33ull;
uint64_t next() {
  uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
bool chance(int pct) { return int(next() % 100) < pct; }
float uni(float a, float b) { return a + (b - a) * float((next() >> 40) * 0x1p-24); }
float val(float a, float b) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.3f, -0.5f, 5.0f, 1e30f, INFINITY, NAN};
  return chance(4) ? k[next() % 10] : uni(a, b);
}
template <class T> void put(uint8_t* p, uint32_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

const uint8_t* base;
alignas(16) uint8_t tmb[0xc00], cache[0x200], moverb[0x800], smObj[8];
void* smVt[0x10];
bool accept;
std::vector<uint8_t> logs[2];
int side;
void addBytes(const void* p, size_t n) { const uint8_t* b = static_cast<const uint8_t*>(p); logs[side].insert(logs[side].end(), b, b + n); }
uint64_t handleOf(uint32_t id) { return uint64_t(id) * 0x9e3779b97f4a7c15ull; }

MSABI uint64_t* n_handle(uint64_t* out, const uint32_t* id) { *out = handleOf(*id); return out; }
MSABI bool n_request(void* o, const uint8_t* cls, const uint8_t* data) {
  if (o != smObj || cls != base + 0xb24bc50) std::abort();
  uint8_t b[0x48];
  std::memcpy(b, data, 0x48);
  std::memset(b + 0x1d, 0, 4);  // TransitionData_InitBase leaves +0x1d..+0x20 and +0x23
  b[0x23] = 0;
  addBytes(b, 0x48);
  return accept;
}

struct Env final : WallFlopEnv {
  uint64_t Handle(uint32_t id) override { return handleOf(id); }
  bool Request(const WallFlopRequest& r) override {
    uint8_t b[0x48];
    std::memcpy(b, &r, 0x48);
    std::memset(b + 0x1d, 0, 4);
    b[0x23] = 0;
    addBytes(b, 0x48);
    return accept;
  }
} env;

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  base = &o.exe.ref<uint8_t>(0);
  o.exe.patch_jump(0x34d2ae0, (const void*)n_handle);
  smVt[0x50 / 8] = (void*)n_request;
  put(smObj, 0, (void*)smVt);
  put(tmb, 0x50, (void*)smObj);
  put(tmb, 0x658, (void*)cache);
  put(cache, 0xf8, (void*)moverb);
  auto oFlop = o.fn<MSABI bool (*)(void*, uint32_t, float)>(0x112cdc0);
  const uint32_t typeId = o.exe.ref<uint32_t>(0xb24bccc);
  uint64_t fails = 0, trues = 0;
  for (int i = 0; i < n; ++i) {
    put<uint32_t>(tmb, 0x7d0, chance(10) ? 0x100u : uint32_t(next()) & ~0x100u);
    put(tmb, 0x714, val(-50, 50));
    moverb[0x1a8] = uint8_t(chance(85));
    put(moverb, 0x450, chance(5) ? 0.0f : uni(0, 0.05f));
    put(moverb, 0x2bc, Vec3{val(-1, 1), val(-1, 1), val(-1, 1)});
    put(moverb, 0x160, Vec3{val(-50, 50), val(-50, 50), val(-50, 50)});
    Vec3 nrm{val(-1, 1), chance(70) ? val(-0.4f, 0.4f) : val(-1, 1), val(-1, 1)};
    put(moverb, 0x16c, nrm);
    const uint32_t handle = uint32_t(next());
    const float c6 = val(-5, 5);
    accept = chance(80);
    logs[0].clear(); logs[1].clear();
    side = 1;
    const bool e = oFlop(tmb, handle, c6);
    side = 0;
    const bool p = TransitionWallFlop(*reinterpret_cast<const TransitionManager*>(tmb),
                                      *reinterpret_cast<const mover::MoverStandard*>(moverb), handle, c6, typeId, env);
    if ((e != p || logs[0] != logs[1]) && fails++ < 6) std::printf("FAIL case %d (ret %d/%d)\n", i, p, e);
    trues += e;
  }
  std::printf("wall_flop_oracle: %d cases, %llu mismatches, %llu requests taken\n", n, (unsigned long long)fails,
              (unsigned long long)trues);
  return fails ? 1 : 0;
}
