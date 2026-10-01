// Which world quantities the follow camera's engine reads are, for the host camera: per frame, each recorded
// read next to the hero matrix and velocity SwingCam saw (swingcam post m.actor_mat / m.vel). Prints, per
// read, how often it equals the candidate exactly and the largest difference otherwise.
#include <cmath>
#include <cstdio>
#include <map>
#include <string>

#include "inputs.h"

using namespace msm2;
using namespace msm2::camera;

namespace {
struct Stat {
  uint64_t n = 0, exact = 0;
  double maxd = 0;
  uint32_t worst_frame = 0;
  void add(const float* a, const float* b, int k, uint32_t frame) {
    n++;
    double d = 0;
    for (int i = 0; i < k; i++) d = std::fmax(d, std::fabs((double)a[i] - b[i]));
    if (d == 0) exact++;
    if (d > maxd) {
      maxd = d;
      worst_frame = frame;
    }
  }
};

std::map<uint32_t, const ts::Call*> first_per_frame(const std::vector<ts::Call>& calls) {
  std::map<uint32_t, const ts::Call*> m;
  for (auto& c : calls) m.emplace(c.frame, &c);
  return m;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  std::map<std::string, Stat> all;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    auto sc = rec.calls("swingcam");
    std::map<uint32_t, SwingCam> hero;
    for (auto& c : sc) hero.emplace(c.frame, camtest::load<SwingCam>(c.post_dump("m")));
    std::map<std::string, Stat> st;
    auto each = [&](const char* hook, auto&& fn) {
      if (!rec.hook_by_name(hook)) return;
      auto calls = rec.calls(hook);
      for (auto& [f, c] : first_per_frame(calls)) {
        auto h = hero.find(f);
        if (h != hero.end()) fn(*c, h->second, f);
      }
    };
    const float id_q[4] = {0, 0, 0, 1}, up[3] = {0, 1, 0};
    each("mover_pivot_in", [&](const ts::Call& c, const SwingCam& m, uint32_t f) {
      Vec3 tp = camtest::load<Vec3>(c.pre_dump("tp"));
      Mat4 cm = camtest::load<Mat4>(c.pre_dump("m"));
      st["pivot tp == actor translation"].add(&tp.x, &m.actor_mat.r[3].x, 3, f);
      st["pivot m == actor matrix"].add(&cm.r[0].x, &m.actor_mat.r[0].x, 16, f);
      for (int d : {-1, 1}) {
        auto o = hero.find(f + d);
        if (o == hero.end()) continue;
        std::string sfx = d < 0 ? " (frame-1)" : " (frame+1)";
        st["pivot m == actor matrix" + sfx].add(&cm.r[0].x, &o->second.actor_mat.r[0].x, 16, f);
        st["pivot tp == actor translation" + sfx].add(&tp.x, &o->second.actor_mat.r[3].x, 3, f);
      }
      Vec3 d{tp.x - cm.r[3].x, tp.y - cm.r[3].y, tp.z - cm.r[3].z};
      const float zero[3] = {0, 0, 0};
      st["pivot tp == pivot m translation"].add(&tp.x, &cm.r[3].x, 3, f);
      if (f % 400 == 0) std::printf("  frame %u tp - m.t = (%.9g, %.9g, %.9g)\n", f, d.x, d.y, d.z);
      (void)zero;
    });
    each("upd_q", [&](const ts::Call& c, const SwingCam&, uint32_t f) {
      Quat q = camtest::load<Quat>(c.pre_dump("q"));
      st["upd_q == identity"].add(&q.x, id_q, 4, f);
    });
    each("mover_basis_q", [&](const ts::Call& c, const SwingCam&, uint32_t f) {
      Quat q = camtest::load<Quat>(c.pre_dump("q"));
      st["mover_basis_q == identity"].add(&q.x, id_q, 4, f);
    });
    each("fc_f790_in", [&](const ts::Call& c, const SwingCam&, uint32_t f) {
      Quat q = camtest::load<Quat>(c.pre_dump("q"));
      Vec3 t = camtest::load<Vec3>(c.pre_dump("tgt"));
      st["pivot q == identity"].add(&q.x, id_q, 4, f);
      st["pivot target == up"].add(&t.x, up, 3, f);
    });
    each("fol_vel", [&](const ts::Call& c, const SwingCam& m, uint32_t f) {
      Vec3 v = camtest::load<Vec3>(c.pre_dump("vel"));
      st["follower vel == swingcam vel"].add(&v.x, &m.vel.x, 3, f);
      for (int d : {-1, 1}) {
        auto o = hero.find(f + d);
        if (o != hero.end()) st[std::string("follower vel == swingcam vel") + (d < 0 ? " (frame-1)" : " (frame+1)")].add(&v.x, &o->second.vel.x, 3, f);
      }
    });
    each("set_vel", [&](const ts::Call& c, const SwingCam& m, uint32_t f) {
      Vec3 v = camtest::load<Vec3>(c.pre_dump("vel"));
      st["settle vel == swingcam vel"].add(&v.x, &m.vel.x, 3, f);
    });
    each("fol_up", [&](const ts::Call& c, const SwingCam&, uint32_t f) {
      Vec3 u = camtest::load<Vec3>(c.pre_dump("up"));
      st["follower up == (0,1,0)"].add(&u.x, up, 3, f);
    });
    each("air_velq", [&](const ts::Call& c, const SwingCam&, uint32_t f) {
      Quat q = camtest::load<Quat>(c.pre_dump("q"));
      st["air vel quaternion == identity"].add(&q.x, id_q, 4, f);
    });
    each("air_obj", [&](const ts::Call& c, const SwingCam& m, uint32_t f) {
      auto o = c.pre_dump("o");
      Vec3 a = ts::at<Vec3>(o, 0), b = ts::at<Vec3>(o, 0xc), d = ts::at<Vec3>(o, 0x18);
      st["air +0x104 == actor fwd (row 2)"].add(&a.x, &m.actor_mat.r[2].x, 3, f);
      st["air +0x110 == up"].add(&b.x, up, 3, f);
      st["air +0x11c == actor fwd (row 2)"].add(&d.x, &m.actor_mat.r[2].x, 3, f);
    });
    std::printf("== %s\n", dir.c_str());
    for (auto& [k, s] : st) {
      std::printf("  %-36s %8llu frames, %8llu exact, max diff %.6g (frame %u)\n", k.c_str(),
                  (unsigned long long)s.n, (unsigned long long)s.exact, s.maxd, s.worst_frame);
      auto& a = all[k];
      a.n += s.n;
      a.exact += s.exact;
      if (s.maxd > a.maxd) a.maxd = s.maxd;
    }
  }
  std::printf("== all\n");
  for (auto& [k, s] : all)
    std::printf("  %-36s %8llu frames, %8llu exact, max diff %.6g\n", k.c_str(), (unsigned long long)s.n,
                (unsigned long long)s.exact, s.maxd);
  return 0;
}
