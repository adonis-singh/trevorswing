// HeroWAMTargetPicker vf0 0xfacb00 against the port's PickerActivate on random images (the component base vf0 and
// GetHeroPointerCache stubbed; the bytes from +0x50 on are compared).
#include "msm2/wam_target.h"
#include "oracle.h"
#include <cstring>
#include <memory>

using namespace msm2::wamtarget;
#define MSABI __attribute__((ms_abi))
namespace {
MSABI void s_base(void*) {}
MSABI void* s_cache(void*) { return nullptr; }
}  // namespace

int main() {
  ts::set_game_mxcsr();
  auto& o = ts::Oracle::get();
  o.exe.patch_jump(0x29b9e00, reinterpret_cast<const void*>(&s_base));
  o.exe.patch_jump(0xf230a0, reinterpret_cast<const void*>(&s_cache));
  auto fn = o.fn<MSABI void (*)(void*)>(0xfacb00);
  ts::Checker check{"wamtarget_picker_activate_oracle"};
  auto a = std::make_unique<Picker>(), b = std::make_unique<Picker>();
  uint64_t x = 0x9e3779b97f4a7c15ull;
  for (int i = 0; i < 2000; ++i) {
    auto* p = reinterpret_cast<uint8_t*>(a.get());
    for (size_t k = 0; k < sizeof(Picker); ++k) {
      x ^= x << 13, x ^= x >> 7, x ^= x << 17;
      p[k] = uint8_t(x);
    }
    std::memcpy(b.get(), a.get(), sizeof(Picker));
    fn(a.get());
    PickerActivate(*b);
    check.eq_bytes({reinterpret_cast<const uint8_t*>(b.get()) + 0x50, sizeof(Picker) - 0x50},
                   {reinterpret_cast<const uint8_t*>(a.get()) + 0x50, sizeof(Picker) - 0x50}, "picker", i);
    if (check.failed >= 10) break;
  }
  return check.report();
}
