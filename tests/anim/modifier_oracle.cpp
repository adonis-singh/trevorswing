// Sparse translation modifiers: original 0x293fc90 builder, 0x293fa40
// animset/rig matcher and 0x2940780 apply. Heap/cache/scope/sort services are
// hosted; all numeric functions run unpatched in the mapped executable.
#include "msm2/animgraph.h"
#include "msm2/pose.h"
#include "oracle.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
using M = msm2::pose::Modifier;
using J = msm2::pose::Joint;
std::vector<std::unique_ptr<uint8_t[]>> allocations;
MSABI void *Scope(void *p) { return p; }
MSABI void EndScope(void *) {}
MSABI void *Allocate(uint64_t size, uint32_t, uint32_t) {
  auto p = std::make_unique<uint8_t[]>(size_t(size));
  void *out = p.get();
  allocations.push_back(std::move(p));
  return out;
}
MSABI void *CacheAllocate(void *, uint8_t *out, uint64_t, uint32_t size) {
  void *p = Allocate(size, 0, 0);
  std::memcpy(out, &p, 8);
  out[8] = 1;
  return out;
}
MSABI void *CacheFind(void *, uint64_t) { return nullptr; }
MSABI void *Copy(void *d, const void *s, size_t n) {
  return std::memmove(d, s, n);
}
MSABI void Sort(void *begin, uint32_t count, uint32_t size, void *) {
  if (size != sizeof(M::Match))
    std::abort();
  auto *p = static_cast<M::Match *>(begin);
  std::sort(p, p + count, [](const M::Match &a, const M::Match &b) {
    return a.target < b.target;
  });
}
template <class T> T get(const uint8_t *p) {
  T x;
  std::memcpy(&x, p, sizeof x);
  return x;
}
template <class T> void put(uint8_t *p, T x) { std::memcpy(p, &x, sizeof x); }
struct Rng {
  uint64_t s = 7;
  uint32_t next() {
    s ^= s << 13;
    s ^= s >> 7;
    s ^= s << 17;
    return uint32_t(s >> 16);
  }
  float f() { return float(int32_t(next())) * 0x1p-29f; }
};
std::span<const uint8_t> bytes(const void *p, size_t n) {
  return {static_cast<const uint8_t *>(p), n};
}
void compare(ts::Checker &k, const M &port, const uint8_t *exe, uint64_t frame,
             uint32_t joints, Rng &r) {
  k.eq_u32(uint32_t(port.Empty()), uint32_t(exe == nullptr), "null", frame);
  if (!exe || port.Empty())
    return;
  auto *got = port.Record();
  std::array<uint8_t, 0x70> a, b;
  std::copy_n(got, a.size(), a.data());
  std::copy_n(exe, b.size(), b.data());
  std::fill(a.begin() + 0x30, a.begin() + 0x40, 0);
  std::fill(b.begin() + 0x30, b.begin() + 0x40, 0);
  k.eq_bytes(a, b, "header", frame);
  const auto nr = get<uint16_t>(exe + 0xe), nt = get<uint16_t>(exe + 0x10);
  k.eq_bytes(
      bytes(reinterpret_cast<void *>(get<uint64_t>(got + 0x30)), (nr + nt) * 2),
      bytes(reinterpret_cast<void *>(get<uint64_t>(exe + 0x30)), (nr + nt) * 2),
      "indices", frame);
  k.eq_bytes(bytes(reinterpret_cast<void *>(get<uint64_t>(got + 0x38)),
                   nr * 16 + nt * 4),
             bytes(reinterpret_cast<void *>(get<uint64_t>(exe + 0x38)),
                   nr * 16 + nt * 4),
             "corrections", frame);
  std::vector<J> local(joints);
  for (auto &j : local)
    for (float &f : j.trans)
      f = r.f();
  auto want = local;
  alignas(16) uint8_t pose[0x20] = {};
  put(pose + 8, uint64_t(want.data()));
  ts::Oracle::get().fn<MSABI void (*)(const void *, void *)>(0x2940780)(exe,
                                                                        pose);
  port.Apply(local);
  k.eq_bytes(bytes(local.data(), local.size() * sizeof(J)),
             bytes(want.data(), want.size() * sizeof(J)), "apply", frame);
}
} // namespace
int main(int argc, char **argv) {
  ts::set_game_mxcsr();
  auto &o = ts::Oracle::get();
  o.exe.patch_jump(0x2af35f0, (void *)&Scope);
  o.exe.patch_jump(0x2af3660, (void *)&EndScope);
  o.exe.patch_jump(0x2af4490, (void *)&Allocate);
  o.exe.patch_jump(0x28b5dc0, (void *)&CacheAllocate);
  o.exe.patch_jump(0x28b61b0, (void *)&CacheFind);
  o.exe.patch_jump(0x3080580, (void *)&Sort);
  o.exe.patch_jump(0x3133720, (void *)&Copy);
  o.exe.patch_jump(0x506fbf9, (void *)&Copy);
  auto build =
      o.fn<MSABI uint8_t *(*)(uint64_t, const void *, uint32_t, float, float)>(
          0x293fc90);
  auto match =
      o.fn<MSABI uint8_t *(*)(const void *, const void *, float, float)>(
          0x293fa40);
  ts::Checker k{"modifier_oracle"};
  Rng r;
  const uint32_t cases =
      argc > 1 ? uint32_t(std::strtoul(argv[1], nullptr, 10)) : 100000;
  for (uint32_t c = 0; c < cases; ++c) {
    allocations.clear();
    const uint32_t n = r.next() % 129;
    std::vector<M::Match> matches(n);
    for (uint32_t j = 0; j < n; ++j) {
      auto &m = matches[j];
      m.source = uint16_t(j);
      m.target = uint16_t(j);
      for (int x = 0; x < 3; ++x) {
        m.from[x] = r.f();
        m.to[x] = r.f();
      }
      switch (r.next() % 7) {
      case 0:
        std::copy_n(m.from, 3, m.to);
        break;
      case 1:
        std::fill_n(m.from, 3, 0);
        break;
      case 2:
        std::fill_n(m.to, 3, 0);
        break;
      case 3:
        for (int x = 0; x < 3; ++x)
          m.to[x] = -m.from[x];
        break;
      case 4:
        for (int x = 0; x < 3; ++x)
          m.to[x] = m.from[x] * 0.5f;
        break;
      }
    }
    const float angle = c % 3 ? 0.9999984502792358f : 0.5f,
                translation = c % 5 ? 1.0f : 0.001f;
    const uint64_t key = (uint64_t(r.next()) << 32) | r.next();
    M port(key, matches, angle, translation);
    auto *exe = build(key, matches.data(), n, angle, translation);
    compare(k, port, exe, c, n, r);
  }
  const msm2::assets::Archives archives(std::string(std::getenv("HOME")) +
                                        "/Games/MSM2");
  uint32_t assets = 0;
  for (const char *hero : {"peter", "miles"}) {
    msm2::pose::Rig rig(archives.Extract(msm2::animgraph::HeroModel(hero)));
    alignas(16) uint8_t model[0x140] = {};
    put(model + 0x138, uint64_t(rig.Record()));
    for (const auto &path : msm2::animgraph::Animsets(archives, hero)) {
      allocations.clear();
      const auto asset = archives.Extract(path);
      const msm2::assets::Dat1 d(asset);
      M port(rig, asset);
      const auto h = d.Find(0xD614B18B);
      // Animsets without an authoring skeleton pass a null source;293fa40 returns null before any match.
      if (h.empty()) {
        compare(k, port, match(model, nullptr, 0.9999984502792358f, 1.0f), cases + assets, rig.Joints(), r);
        ++assets;
        std::printf("%s %s: no authoring skeleton\n", hero, path.c_str());
        continue;
      }
      const auto bones = d.Section(0x42F16D0C);
      alignas(16) uint8_t source[0x38] = {};
      put(source, get<uint16_t>(h.data()));
      put(source + 8, get<uint64_t>(h.data() + 0x18));
      put(source + 0x10, get<uint64_t>(h.data() + 8));
      put(source + 0x18,
          uint64_t(bones.data() + get<uint32_t>(h.data() + 0x10)));
      put(source + 0x20,
          uint64_t(bones.data() + get<uint32_t>(h.data() + 0x14)));
      auto *exe = match(model, source, 0.9999984502792358f, 1.0f);
      compare(k, port, exe, cases + assets, rig.Joints(), r);
      ++assets;
      std::printf("%s %s: %u rotations, %u scales\n", hero, path.c_str(),
                  exe ? get<uint16_t>(exe + 0xe) : 0,
                  exe ? get<uint16_t>(exe + 0x10) : 0);
    }
  }
  std::printf("%u random builders/applications, %u asset matches\n", cases,
              assets);
  return k.report();
}
