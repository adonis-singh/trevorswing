// Oracle test of the WAM attack picker's words (port/state/wam_picker.cpp): 0xfc9d20, 0xfc8c30 and 0xfcabf0 run from
// Spider-Man2.exe on random picker bytes and windows; compares results and the whole picker.
// Needs the game files. Usage: state_wam_picker_oracle <recordings dir> <test set file> [cases]
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/wam_picker.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;

#define MSABI __attribute__((ms_abi))

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_wam_picker_oracle"};
  uint64_t s = 0x9e3779b97f4a7c15ull;
  auto next = [&] {
    s ^= s << 13, s ^= s >> 7, s ^= s << 17;
    return s;
  };
  auto oActive = o.fn<MSABI bool (*)(const WamPicker*)>(0xfc9d20);
  auto oLock = o.fn<MSABI const uint8_t* (*)(const WamPicker*)>(0xfc8c30);
  auto oWindow = o.fn<MSABI void (*)(WamPicker*, const TransitionWindow*, uint8_t)>(0xfcabf0);
  for (int i = 0; i < n; ++i) {
    WamPicker a;
    auto* b = reinterpret_cast<uint8_t*>(&a);
    for (size_t j = 0; j < sizeof a; ++j) b[j] = uint8_t(next());
    if (next() % 2) a.move = 0;
    if (next() % 2) a.lockTarget = 0;
    if (next() % 2) a.lockFollow = 0;
    WamPicker p = a;
    k.eq_u32(WamPickerActive(p), oActive(&a), "0xfc9d20 result", i);
    const float* l = WamPickerLockOn(p);
    const uint8_t* want = oLock(&a);
    k.eq_u32(l ? uint32_t(reinterpret_cast<const uint8_t*>(l) - reinterpret_cast<const uint8_t*>(&p)) : 0u,
             want ? uint32_t(want - b) + 0xc : 0u, "0xfc8c30 result", i);
    TransitionWindow w;
    auto* wb = reinterpret_cast<uint8_t*>(&w);
    for (size_t j = 0; j < sizeof w; ++j) wb[j] = uint8_t(next());
    const bool follow = next() % 2;
    oWindow(&a, &w, follow);
    WamPickerWindow(p, w, follow);
    k.eq_bytes({reinterpret_cast<uint8_t*>(&p), sizeof p}, {b, sizeof a}, "0xfcabf0 picker", i);
  }
  return k.report();
}
