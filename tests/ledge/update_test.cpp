// Differential test of LedgePathHunter::Update 0xfa24f0: the list 3 range written into the list config, and
// the nine query spheres passed to 0x30f01e0 (centre and radius), from the hunter config and hero matrix at
// entry. List 3's centre is offset along the camera's forward row (HeroCameraManager vf16 0x1059030), which
// dev/ledge-1 does not record, so only its radius is compared here.
#include <algorithm>
#include <cstdio>

#include "common.h"

using namespace ledgetest;

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  ts::set_game_mxcsr();
  const auto rec = ts::Recording::load(std::string(argv[1]) + "/dev/ledge-1s");
  ts::Checker ck{"ledge_update"};
  const auto upd = rec.calls("lp_update"), sph = rec.calls("lp_sphere");
  size_t si = 0;
  uint64_t spheres = 0;
  for (auto& u : upd) {
    auto pre = u.pre_dump("hun");
    ListConfig cfg;
    std::memcpy(&cfg, pre.data() + 8, sizeof(cfg));
    SetList3Range(cfg, ts::at<float>(pre, 0), ts::at<float>(pre, 4));
    cfg.f4c95a = 1;
    auto post = u.post_dump("hun");
    ck.eq_bytes({reinterpret_cast<const uint8_t*>(&cfg), sizeof(cfg)}, post.subspan(8, sizeof(cfg)), "list config",
                u.frame);
    Mat4 hero;
    std::memcpy(&hero, u.pre_dump("mat").data(), sizeof(hero));
    const Vec3 P{hero.r[3].x, hero.r[3].y, hero.r[3].z}, dir{hero.r[2].x, hero.r[2].y, hero.r[2].z};
    const uint64_t hunter = u.pre_regs().rcx;
    while (si < sph.size() && sph[si].pre < u.pre) ++si;
    for (; si < sph.size() && sph[si].pre < u.post; ++si) {
      const ts::Call& s = sph[si];
      if (s.pre->tid != u.pre->tid) continue;
      const int i = int((s.pre_regs().rcx - hunter - 0x4c970) / 0x100);
      const Sphere got = ListSphere(cfg, i, P, dir);
      if (i != 3) {
        const Vec3 want = v3(s.pre_dump("c"));
        ck.eq_f32(got.center.x, want.x, "center.x", s.frame);
        ck.eq_f32(got.center.y, want.y, "center.y", s.frame);
        ck.eq_f32(got.center.z, want.z, "center.z", s.frame);
      }
      ck.eq_f32(got.radius, s.pre_regs().xmm_f(2), "radius", s.frame);
      ++spheres;
    }
  }
  std::printf("ledge_update: %zu updates, %llu spheres\n", upd.size(), (unsigned long long)spheres);
  return ck.report();
}
