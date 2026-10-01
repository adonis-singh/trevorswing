// CameraCollisionLine world query vf 0x58 0x334bcd0 (cq_line): recorded pre line, component fields, from, dir,
// margin and min_dist in; the sphere sweeps it makes (cq_sweep 0x2c00950) replayed with their hits (cq_n count,
// cq_pos positions, cq_flags flags), the port's sweep endpoints and radius compared with the recorded ones in
// order; the line compared bit for bit with the post dump, a and b with the enclosing world query's outputs
// (coll_query d2 / d1, when it made one vf 0x58 call).
#include <cstdio>

#include "inputs.h"

using namespace msm2;
using namespace msm2::camera;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker total{"collquery"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("cq_line")) {
      std::printf("  no collision query hooks in this session\n");
      rc = 1;
      continue;
    }
    auto outer = rec.calls("coll_query"), lines = rec.calls("cq_line");
    auto enc = camtest::enclosing(rec, outer);
    auto n_line = camtest::nested(rec, lines);
    camtest::SweepReplay::Hooks hooks(rec);
    ts::Checker chk{"collquery"};
    uint64_t enabled = 0, nsweeps = 0, nhits = 0, second = 0;
    camtest::SweepReplay w;
    w.chk = &chk;
    for (auto& c : lines) {
      const ts::Regs& r = c.pre_regs();
      auto ext = c.pre_dump("ext");
      CollisionLineCfg cfg{ext[0] != 0, ts::at<float>(ext, 0x3c), ts::at<float>(ext, 0x40)};
      auto line = camtest::load<CollisionLine>(c.pre_dump("line"));
      w.load(rec, hooks, c);
      for (auto& s : w.rec) nhits += s.hits.size();
      nsweeps += w.rec.size();
      enabled += cfg.enabled;
      float a, b;
      CameraCollisionLine_Query(line, cfg, camtest::load<Vec3>(c.pre_dump("from")),
                                camtest::load<Vec3>(c.pre_dump("dir")), r.xmm_f(3),
                                ts::at<float>(c.pre_dump("mind"), 0), a, b, w);
      w.done();
      const ts::Call* q = enc.of(rec, c);
      if (n_line.all_inside(rec, *q).size() == 1) {
        camtest::eq_words(chk, a, ts::at<float>(q->post_dump("d2"), 0), "a", c.frame);
        camtest::eq_words(chk, b, ts::at<float>(q->post_dump("d1"), 0), "b", c.frame);
      } else {
        second++;
      }
      camtest::eq_words(chk, line, camtest::load<CollisionLine>(c.post_dump("line")), "line", c.frame);
    }
    std::printf("  %zu queries (%llu enabled, %llu in a two-query call), %llu sweeps, %llu hits, %llu soft\n",
                lines.size(), (unsigned long long)enabled, (unsigned long long)second, (unsigned long long)nsweeps,
                (unsigned long long)nhits, (unsigned long long)w.soft);
    chk.report();
    total.checked += chk.checked;
    total.failed += chk.failed;
    if (chk.failed) rc = 1;
  }
  std::printf("== total\n");
  total.report();
  return rc;
}
