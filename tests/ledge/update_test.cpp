// Differential test of LedgePathHunter::Update 0xfa24f0: the list 3 range written into the list config, and
// the nine query spheres passed to 0x30f01e0 (centre and radius), from the hunter config and hero matrix at
// entry. List 3's centre is offset along the forward row of the camera matrix (HeroCameraManager vf16
// 0x1059030, lp_cam) when Update asks the camera, else along the hero's forward row.
#include <cstdio>

#include "common.h"

using namespace ledgetest;

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker ck{"ledge_update"};
  uint64_t updates = 0, spheres = 0, camera = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    const auto rec = ts::Recording::load(dir, {"lp_update", "lp_sphere", "lp_cam"});
    const auto upd = rec.calls("lp_update"), sph = rec.calls("lp_sphere"), cam = rec.calls("lp_cam");
    size_t si = 0, ci = 0;
    for (auto& u : upd) {
      ++updates;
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
      const Vec3 P{hero.r[3].x, hero.r[3].y, hero.r[3].z};
      Vec3 dir{hero.r[2].x, hero.r[2].y, hero.r[2].z};
      while (ci < cam.size() && cam[ci].pre < u.pre) ++ci;
      for (; ci < cam.size() && cam[ci].pre < u.post; ++ci) {
        if (cam[ci].pre->tid != u.pre->tid) continue;
        dir = v3(cam[ci].post_dump("m"), 0x20);
        ++camera;
      }
      const uint64_t hunter = u.pre_regs().rcx;
      while (si < sph.size() && sph[si].pre < u.pre) ++si;
      for (; si < sph.size() && sph[si].pre < u.post; ++si) {
        const ts::Call& s = sph[si];
        if (s.pre->tid != u.pre->tid) continue;
        const int i = int((s.pre_regs().rcx - hunter - 0x4c970) / 0x100);
        const Sphere got = ListSphere(cfg, i, P, dir);
        const Vec3 want = v3(s.pre_dump("c"));
        ck.eq_f32(got.center.x, want.x, "center.x", s.frame);
        ck.eq_f32(got.center.y, want.y, "center.y", s.frame);
        ck.eq_f32(got.center.z, want.z, "center.z", s.frame);
        ck.eq_f32(got.radius, s.pre_regs().xmm_f(2), "radius", s.frame);
        ++spheres;
      }
    }
  }
  std::printf("ledge_update: %llu updates (%llu with the camera matrix), %llu spheres\n", (unsigned long long)updates,
              (unsigned long long)camera, (unsigned long long)spheres);
  return ck.report();
}
