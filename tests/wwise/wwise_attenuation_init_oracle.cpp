// Bank-to-runtime attenuation against original 0x4e018d0, including cone angles and volume scaling changes.
// Only allocation/free/memcpy are hosted; original table preparation and evaluation execute unchanged.
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "msm2/assets.h"
#include "msm2/wwise_attenuation.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2::wwise;

namespace {
std::vector<void*> allocations;
MSABI void* Alloc(uint32_t, size_t size) {
  void* p = std::calloc(1, size);
  if (!p) std::abort();
  allocations.push_back(p);
  return p;
}
MSABI void Free(uint32_t, void*) { std::abort(); }  // each original object starts empty
MSABI void* Copy(void* dst, const void* src, size_t size) { return std::memcpy(dst, src, size); }
template<class T> T Get(const void* p, size_t at) {
  T value;
  std::memcpy(&value, static_cast<const uint8_t*>(p) + at, sizeof value);
  return value;
}
template<class T> void Append(std::vector<uint8_t>& data, const T& value) {
  const uint8_t* p = reinterpret_cast<const uint8_t*>(&value);
  data.insert(data.end(), p, p + sizeof value);
}
std::vector<uint8_t> Encode(const Attenuation& a) {
  std::vector<uint8_t> data;
  Append(data, a.id);
  Append(data, a.heightSpread);
  Append(data, a.cone);
  if (a.cone) for (float value : a.coneParams) Append(data, value);
  for (int8_t index : a.curveToUse) Append(data, index);
  Append(data, uint8_t(a.curves.size()));
  for (const Curve& c : a.curves) {
    Append(data, c.scaling);
    Append(data, uint16_t(c.points.size()));
    for (const GraphPoint& point : c.points) Append(data, point);
  }
  Append(data, uint16_t(0));  // RTPC registration is external to this table/angle preparation comparison
  return data;
}
}  // namespace

int main(int argc, char** argv) {
  const ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x4cec980, reinterpret_cast<const void*>(&Alloc));
  o.exe.patch_jump(0x4cec920, reinterpret_cast<const void*>(&Free));
  o.exe.patch_jump(0x506fbf9, reinterpret_cast<const void*>(&Copy));
  const auto init = o.fn<MSABI uint32_t (*)(void*, const void*, uint32_t)>(0x4e018d0);
  const auto eval = o.fn<MSABI float (*)(void*, float, uint32_t*)>(0x4cf34f0);
  std::mt19937_64 gen(5);
  const auto real = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(gen); };
  size_t objects = 0, tables = 0, checks = 0, bad = 0, banks = 0, bankObjects = 0;
  const auto check = [&](const Attenuation& a) {
    const auto bytes = Encode(a);
    std::array<uint8_t, 0x220> native{};
    const uint32_t result = init(native.data(), bytes.data(), uint32_t(bytes.size()));
    AttenuationTables ours(a);
    const RayAttenuation bound = ours.Bind();
    bool same = result == (a.curves.empty() ? 2u : 1u);
    const uint8_t flags = uint8_t((a.cone != 0) | ((a.heightSpread != 0) << 1));
    same &= native[0x20b] == flags && ours.HeightSpread() == (a.heightSpread != 0);
    same &= std::memcmp(native.data() + 0x18, ours.Cone().data(), 20) == 0;
    same &= bound.coneEnabled == (a.cone != 0) && bound.coneInside == ours.Cone()[0] &&
            bound.coneOutside == ours.Cone()[1] && bound.coneVolume == ours.Cone()[2];
    constexpr unsigned slots[] = {0, 1, 2, 7, 10, 13, 16};
    for (unsigned role = 0; role < bound.selectors.size(); ++role)
      same &= bound.selectors[role] == a.curveToUse[slots[role]];
    ++checks;
    if (!same && ++bad <= 8) std::printf("attenuation %x: header/result differs (%u)\n", a.id, result);
    ++objects;
    for (size_t index = 0; index < a.curves.size(); ++index) {
      uint8_t* table = native.data() + 0x30 + 24 * index;
      const auto* points = Get<const uint8_t*>(table, 0);
      RayCurve& port = ours.Curves()[index];
      const size_t count = port.table.points.size();
      same = Get<uint32_t>(table, 8) == count && Get<uint32_t>(table, 12) == port.table.scaling &&
             Get<uint32_t>(table, 16) == port.segment &&
             std::memcmp(points, port.table.points.data(), count * 12) == 0 &&
             std::memcmp(points + count * 12, port.table.coefs.data(), (count - 1) * 8) == 0;
      ++checks;
      ++tables;
      if (!same) {
        if (++bad <= 8) std::printf("attenuation %x curve %zu: table differs, scaling %u/%u\n", a.id,
                                  index, Get<uint32_t>(table, 12), port.table.scaling);
        continue;
      }
      for (unsigned n = 0; n < 20; ++n) {
        const auto& src = a.curves[index].points;
        const float at = n % 4 == 0 ? src[gen() % src.size()].from
                                   : real(src.front().from - 10, src.back().from + 10);
        uint32_t segment = Get<uint32_t>(table, 16);
        const float expected = eval(table, at, &segment), actual = port.Eval(at);
        std::memcpy(table + 16, &segment, 4);
        ++checks;
        if (std::bit_cast<uint32_t>(expected) != std::bit_cast<uint32_t>(actual) || segment != port.segment) {
          if (++bad <= 8) std::printf("attenuation %x curve %zu at %a: value %a/%a segment %u/%u\n",
                                    a.id, index, at, expected, actual, segment, port.segment);
          break;
        }
      }
    }
    for (void* p : allocations) std::free(p);
    allocations.clear();
  };
  for (unsigned n = 0; n < 10000; ++n) {
    Attenuation a{};
    a.id = n;
    a.heightSpread = gen() % 3;
    a.cone = gen() % 3;
    a.coneParams = {real(0, 180), real(180, 360), real(-100, 0), real(0, 100), real(0, 100)};
    a.curves.resize(gen() % 20);
    for (int8_t& selector : a.curveToUse)
      selector = int8_t(a.curves.empty() ? -1 : int(gen() % (a.curves.size() + 2)) - 2);
    for (Curve& c : a.curves) {
      c.scaling = uint8_t(gen() % 5);
      float x = real(-1, 1);
      for (unsigned k = 0, count = 1 + gen() % 8; k < count; ++k) {
        const float y = c.scaling == 2 ? real(-1, 1) : c.scaling == 3 ? real(-5, 0) : real(-100, 0);
        c.points.push_back({x, y, uint32_t(gen() % 10)});
        x += real(0.01f, 50);
      }
    }
    check(a);
  }
  if (argc > 1) {
    const msm2::assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
    std::ifstream list(argv[1]);
    if (!list) return 2;
    for (std::string line; std::getline(list, line);) {
      std::istringstream fields(line);
      std::string path, type;
      std::getline(fields, path, '\t');
      std::getline(fields, type, '\t');
      if (type != "soundbank") continue;
      const auto asset = archives.Extract(path);
      const auto* at = static_cast<const uint8_t*>(memmem(asset.data(), asset.size(), "BKHD", 4));
      if (!at) return 2;
      const Bank bank = ReadBank({at, asset.data() + asset.size()});
      for (const auto& [id, attenuation] : bank.attenuations) {
        check(attenuation);
        ++bankObjects;
      }
      ++banks;
    }
  }
  std::printf("wwise_attenuation_init_oracle: %zu objects/%zu curves, %zu banks/%zu bank objects, "
              "%zu checks/%zu mismatches\n", objects, tables, banks, bankObjects, checks, bad);
  return bad ? 1 : 0;
}
