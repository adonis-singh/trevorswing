// CameraCollisionLine world query vf 0x58 0x334bcd0 (cq_line): recorded pre line, component fields, from, dir,
// margin and min_dist in; the sphere sweeps it makes (cq_sweep 0x2c00950) replayed with their hits (cq_n count,
// cq_pos positions, cq_flags flags), the port's sweep endpoints and radius compared with the recorded ones in
// order; the line compared bit for bit with the post dump, a and b with the enclosing world query's outputs
// (coll_query d2 / d1, when it made one vf 0x58 call).
#include <cstdio>

#include "camera_common.h"
#include "msm2/camera.h"

using namespace msm2;
using namespace msm2::camera;

namespace {

struct RecordedSweep {
  Vec3 from, to;
  float radius;
  bool result;
  std::vector<CollisionHit> hits;
};

struct Replay final : CollisionSweeps {
  std::vector<RecordedSweep> rec;
  size_t next = 0;
  ts::Checker* chk;
  uint64_t frame;
  bool sweep(const Vec3& from, const Vec3& to, float radius, std::vector<CollisionHit>& hits) override {
    if (next == rec.size()) {
      chk->checked++;
      chk->failed++;
      std::printf("  frame %llu: sweep %zu not made by the game\n", (unsigned long long)frame, next);
      hits.clear();
      return false;
    }
    const RecordedSweep& s = rec[next++];
    camtest::eq_words(*chk, from, s.from, "sweep.from", frame);
    camtest::eq_words(*chk, to, s.to, "sweep.to", frame);
    camtest::eq_words(*chk, radius, s.radius, "sweep.radius", frame);
    hits = s.hits;
    return s.result;
  }
};

}  // namespace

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
    auto outer = rec.calls("coll_query"), lines = rec.calls("cq_line"), sweeps = rec.calls("cq_sweep"), ns = rec.calls("cq_n"),
         pos = rec.calls("cq_pos"), flags = rec.calls("cq_flags");
    auto enc = camtest::enclosing(rec, outer);
    auto n_line = camtest::nested(rec, lines);
    auto n_sweep = camtest::nested(rec, sweeps), n_n = camtest::nested(rec, ns), n_pos = camtest::nested(rec, pos),
         n_flags = camtest::nested(rec, flags);
    ts::Checker chk{"collquery"};
    uint64_t enabled = 0, nsweeps = 0, nhits = 0, soft = 0, second = 0;
    for (auto& c : lines) {
      const ts::Regs& r = c.pre_regs();
      const uint32_t tid = c.pre->tid;
      auto ext = c.pre_dump("ext");
      CollisionLineCfg cfg{ext[0] != 0, ts::at<float>(ext, 0x3c), ts::at<float>(ext, 0x40)};
      auto line = camtest::load<CollisionLine>(c.pre_dump("line"));
      Replay w;
      w.chk = &chk;
      w.frame = c.frame;
      // Sweeps in call order; each count / position / flags call belongs to the latest sweep before it.
      std::vector<size_t> starts;
      for (auto& [i, s] : n_sweep.all_inside(rec, c)) {
        if (s->pre->tid != tid) continue;
        w.rec.push_back({camtest::load<Vec3>(s->pre_dump("a")), camtest::load<Vec3>(s->pre_dump("b")),
                         ts::at<float>(s->pre_dump("r"), 0), s->post_regs().rax != 0, {}});
        starts.push_back(i);
      }
      auto owner = [&](size_t i) {
        size_t k = 0;
        while (k + 1 < starts.size() && starts[k + 1] < i) k++;
        return k;
      };
      for (auto& [i, k] : n_n.all_inside(rec, c))
        if (k->pre->tid == tid) w.rec[owner(i)].hits.resize(int32_t(uint32_t(k->post_regs().rax)));
      for (auto& [i, k] : n_pos.all_inside(rec, c))
        if (k->pre->tid == tid)
          w.rec[owner(i)].hits.at(uint32_t(k->pre_regs().rdx)).pos = camtest::load<Vec3>(k->post_dump("p"));
      for (auto& [i, k] : n_flags.all_inside(rec, c))
        if (k->pre->tid == tid) {
          uint32_t f = uint32_t(k->post_regs().rax);
          w.rec[owner(i)].hits.at(uint32_t(k->pre_regs().rdx)).flags = f;
          soft += (f & 0x40) != 0;
        }
      for (auto& s : w.rec) nhits += s.hits.size();
      nsweeps += w.rec.size();
      enabled += cfg.enabled;
      float a, b;
      CameraCollisionLine_Query(line, cfg, camtest::load<Vec3>(c.pre_dump("from")),
                                camtest::load<Vec3>(c.pre_dump("dir")), r.xmm_f(3),
                                ts::at<float>(c.pre_dump("mind"), 0), a, b, w);
      if (w.next != w.rec.size()) {
        chk.checked++;
        chk.failed++;
        std::printf("  frame %llu: %zu of %zu recorded sweeps made\n", (unsigned long long)c.frame, w.next,
                    w.rec.size());
      }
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
                (unsigned long long)nhits, (unsigned long long)soft);
    chk.report();
    total.checked += chk.checked;
    total.failed += chk.failed;
    if (chk.failed) rc = 1;
  }
  std::printf("== total\n");
  total.report();
  return rc;
}
