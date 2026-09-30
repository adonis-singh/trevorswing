// Web-zip targeting: aim direction 0x1148b20 and the fallback target 0x114e8b0. World queries made inside
// each call (StickWorldDirection, the camera matrix, collision results and hit ids) are replayed from the
// recording.
#include "msm2/zip_target.h"
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

namespace {

// Collision results and hit ids read inside one fallback call, in the order the original read them. Each
// read is checked against the handle the port asks for; a read consumes the handle as in the game.
struct Replay : FanQueries {
  const ts::Recording& rec;
  std::vector<const ts::Call*> results, ids;
  size_t ri = 0, ii = 0;
  uint32_t handles[38];
  std::vector<HitRecord> hits;
  ts::Checker& chk;
  uint64_t frame;

  Replay(const ts::Recording& r, const TargetingCtx& t, ts::Checker& c, uint64_t f) : rec(r), chk(c), frame(f) {
    std::memcpy(handles, &t.fan[0][0], sizeof handles);
  }
  const HitRecord* Result(int h) override {
    if (ri >= results.size()) {
      std::fprintf(stderr, "frame %llu: port reads more query results than the game\n", (unsigned long long)frame);
      __builtin_trap();
    }
    const ts::Call* c = results[ri];
    chk.eq_u32(handles[h], ts::at<uint32_t>(c->pre_dump("h"), 0), "query handle", frame);
    handles[h] = 0xffff;
    const ts::Dump* d = zt::raw(rec, c->post, "hit");
    if (!d) return ri++, nullptr;
    hits[ri] = zt::load<HitRecord>(d->data);
    return &hits[ri++];
  }
  uint32_t HitId(const HitRecord&) override {
    if (ii >= ids.size()) {
      std::fprintf(stderr, "frame %llu: port reads more hit ids than the game\n", (unsigned long long)frame);
      __builtin_trap();
    }
    return ts::at<uint32_t>(ids[ii++]->post_dump("id"), 0);
  }
};

void check_aim(const ts::Recording& rec, ts::Checker& aim, uint64_t& n, uint64_t& n246) {
  auto sticks = rec.calls("stick_world_dir");
  auto cams = rec.calls("cam_matrix");
  for (auto& c : rec.calls("zip_aim")) {
    TargetingCtx t = zt::load<TargetingCtx>(c.pre_dump("tgt"));
    TargetingFlags fl = zt::load<TargetingFlags>(c.pre_dump("flags"));
    StickQuery sq{};
    if (const ts::Call* s = zt::inner(rec, sticks, c))
      sq = {zt::vec(s->post_dump("dir")), ts::at<float>(s->post_dump("mag"), 0), ts::at<float>(s->post_dump("ang"), 0)};
    const ts::Call* cm = zt::inner(rec, cams, c);
    if (!cm) {
      std::fprintf(stderr, "frame %llu: no camera matrix call inside the aim call\n", (unsigned long long)c.frame);
      __builtin_trap();
    }
    Vec3 got = Aim(t, zt::load<Mat4>(cm->post_dump("m")), zt::load<Mat4>(c.pre_dump("hero")), sq, fl.f1503f != 0);
    zt::eq_vec(aim, got, zt::vec(c.post_dump("aim")), "aim", c.frame);
    n++;
    if (t.f246) n246++;
  }
}

void check_fallback(const ts::Recording& rec, ts::Checker& chk, uint64_t& n, uint64_t& nvalid) {
  auto results = rec.calls("zip_cq_result");
  auto ids = rec.calls("zip_cq_id");
  for (auto& c : rec.calls("zip_fallback")) {
    TargetingCtx t = zt::load<TargetingCtx>(c.pre_dump("tgt"));
    ZipEntry e = zt::load<ZipEntry>(c.pre_dump("fb"));
    TargetingFlags fl = zt::load<TargetingFlags>(c.pre_dump("flags"));
    uint32_t rng[4];
    std::memcpy(rng, c.pre_dump("rng").data(), sizeof rng);
    Replay q(rec, t, chk, c.frame);
    q.results = zt::inner_all(rec, results, c);
    q.ids = zt::inner_all(rec, ids, c);
    q.hits.resize(q.results.size());
    FallbackTarget(t, e, fl, q, rng);
    chk.eq_u32((uint32_t)q.ri, (uint32_t)q.results.size(), "query results read", c.frame);
    chk.eq_u32((uint32_t)q.ii, (uint32_t)q.ids.size(), "hit ids read", c.frame);
    chk.eq_bytes({(const uint8_t*)&e, sizeof e}, c.post_dump("fb"), "fallback entry", c.frame);
    chk.eq_bytes({(const uint8_t*)&fl, sizeof fl}, c.post_dump("flags"), "flags", c.frame);
    chk.eq_bytes({(const uint8_t*)rng, sizeof rng}, c.post_dump("rng"), "rng", c.frame);
    n++;
    if (e.valid) nvalid++;
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker aim{"zip_aim"}, fb{"zip_fallback"};
  uint64_t na = 0, n246 = 0, nf = 0, nvalid = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (rec.hook_by_name("cam_matrix")) check_aim(rec, aim, na, n246);
    if (rec.hook_by_name("zip_cq_id")) check_fallback(rec, fb, nf, nvalid);
  }
  std::printf("zip aim calls: %llu (%llu with +0x246); fallback calls: %llu (%llu with a target)\n",
              (unsigned long long)na, (unsigned long long)n246, (unsigned long long)nf, (unsigned long long)nvalid);
  return aim.report() | fb.report();
}
