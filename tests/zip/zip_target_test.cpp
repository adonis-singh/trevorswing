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
  uint32_t rng[4];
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
  uint32_t SideRandom() override { return Rand(rng); }
  uint32_t PairRandom() override { return Rand(rng); }
};

// Queries issued inside one fan call, in order; each is checked against the port's arguments.
struct FanReplay : FanWorld {
  std::vector<const ts::Call*> issued;  // zip_cq_ray and zip_cq_sweep calls
  size_t qi = 0;
  const ts::Call* cone;
  const ts::Call* zc;
  uint8_t zip_comp_post;
  ts::Checker& chk;
  uint64_t frame;
  FanReplay(ts::Checker& c, uint64_t f) : chk(c), frame(f) {}

  uint32_t issue(const Vec3& from, const Vec3& to, float radius, bool sweep) {
    if (qi >= issued.size()) {
      std::fprintf(stderr, "frame %llu: port issues more queries than the game\n", (unsigned long long)frame);
      __builtin_trap();
    }
    const ts::Call* c = issued[qi++];
    chk.eq_u32(sweep, c->hook->name == "zip_cq_sweep", "query kind", frame);
    zt::eq_vec(chk, from, zt::vec(c->pre_dump("from")), "query from", frame);
    zt::eq_vec(chk, to, zt::vec(c->pre_dump("to")), "query to", frame);
    if (sweep) chk.eq_f32(radius, ts::at<float>(c->pre_dump("rad"), 0), "query radius", frame);
    return ts::at<uint32_t>(c->post_dump("h"), 0);
  }
  uint32_t Ray(const Vec3& from, const Vec3& to) override { return issue(from, to, 0.0f, false); }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float r) override { return issue(from, to, r, true); }
  bool ConeTarget(const Vec3&, const Vec3&, float, float, Vec3& out) override {
    if (!cone) {
      std::fprintf(stderr, "frame %llu: no cone query inside the fan call\n", (unsigned long long)frame);
      __builtin_trap();
    }
    out = zt::vec(cone->post_dump("out"));
    return (cone->post_regs().rax & 0xff) != 0;
  }
  bool HasZipComponent() override { return zc ? (zc->post_regs().rax & 0xff) != 0 : zip_comp_post != 0; }
  bool Perch(PerchTarget&) override { return false; }
};

void check_fan(const ts::Recording& rec, ts::Checker& chk, uint64_t& n, uint64_t& nperch, uint64_t& n246) {
  auto rays = rec.calls("zip_cq_ray");
  auto sweeps = rec.calls("zip_cq_sweep");
  auto cones = rec.calls("zip_cone");
  auto zcs = rec.calls("zip_zc");
  for (auto& c : rec.calls("zip_fan")) {
    zt::eq_vec(chk, FanOrigin(zt::load<TargetingCtx>(c.pre_dump("tgt")), -1.0f), zt::vec(c.pre_dump("origin")),
               "origin 0x1457040", c.frame);
    ZipEntry want_e = zt::load<ZipEntry>(c.post_dump("fb"));
    if (want_e.type == 0x12) {
      nperch++;
      continue;
    }
    TargetingCtx t = zt::load<TargetingCtx>(c.pre_dump("tgt"));
    ZipEntry e = zt::load<ZipEntry>(c.pre_dump("fb"));
    TargetingFlags fl = zt::load<TargetingFlags>(c.pre_dump("flags"));
    FanReplay w(chk, c.frame);
    w.issued = zt::inner_all(rec, rays, c);
    auto s = zt::inner_all(rec, sweeps, c);
    w.issued.insert(w.issued.end(), s.begin(), s.end());
    std::sort(w.issued.begin(), w.issued.end(),
              [&](const ts::Call* x, const ts::Call* y) { return zt::idx(rec, x->pre) < zt::idx(rec, y->pre); });
    w.cone = zt::inner(rec, cones, c);
    w.zc = zt::inner(rec, zcs, c);
    w.zip_comp_post = zt::load<TargetingFlags>(c.post_dump("flags")).zip_comp;
    Fan(t, e, fl, zt::vec(c.pre_dump("origin")), w);
    chk.eq_u32((uint32_t)w.qi, (uint32_t)w.issued.size(), "queries issued", c.frame);
    chk.eq_bytes({(const uint8_t*)&t, sizeof t}, c.post_dump("tgt"), "targeting", c.frame);
    chk.eq_bytes({(const uint8_t*)&e, sizeof e}, c.post_dump("fb"), "fallback entry", c.frame);
    // +0x15038..+0x1503a are not written by the fan; the pointer-called 0x114b750 / 0x114b8f0 and
    // 0x114bd20 (from 0x11520c0) set them while the fan runs.
    std::memcpy((uint8_t*)&fl + 0x18, c.post_dump("flags").data() + 0x18, 3);
    chk.eq_bytes({(const uint8_t*)&fl, sizeof fl}, c.post_dump("flags"), "flags", c.frame);
    n++;
    if (t.f246) n246++;
  }
}

void check_aim(const ts::Recording& rec, ts::Checker& aim, uint64_t& n, uint64_t& n246, uint64_t& n1503f) {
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
    if (fl.f1503f) n1503f++;
  }
}

void check_fallback(const ts::Recording& rec, ts::Checker& chk, uint64_t& n, uint64_t& nvalid, uint64_t& nrng_other) {
  auto results = rec.calls("zip_cq_result");
  auto ids = rec.calls("zip_cq_id");
  for (auto& c : rec.calls("zip_fallback")) {
    TargetingCtx t = zt::load<TargetingCtx>(c.pre_dump("tgt"));
    ZipEntry e = zt::load<ZipEntry>(c.pre_dump("fb"));
    TargetingFlags fl = zt::load<TargetingFlags>(c.pre_dump("flags"));
    Replay q(rec, t, chk, c.frame);
    std::memcpy(q.rng, c.pre_dump("rng").data(), sizeof q.rng);
    q.results = zt::inner_all(rec, results, c);
    q.ids = zt::inner_all(rec, ids, c);
    q.hits.resize(q.results.size());
    FallbackTarget(t, e, fl, q);
    chk.eq_u32((uint32_t)q.ri, (uint32_t)q.results.size(), "query results read", c.frame);
    chk.eq_u32((uint32_t)q.ii, (uint32_t)q.ids.size(), "hit ids read", c.frame);
    chk.eq_bytes({(const uint8_t*)&e, sizeof e}, c.post_dump("fb"), "fallback entry", c.frame);
    chk.eq_bytes({(const uint8_t*)&fl, sizeof fl}, c.post_dump("flags"), "flags", c.frame);
    // The engine RNG is shared and unlocked: another thread can draw from it during the call. Then the game's
    // post state is the port's advanced by the other thread's draws.
    auto post = c.post_dump("rng");
    int extra = 0;
    for (uint32_t s[4] = {q.rng[0], q.rng[1], q.rng[2], q.rng[3]}; std::memcmp(s, post.data(), sizeof s) && extra < 64;)
      msm2::state::Xorshift128(s), extra++;
    if (extra && extra < 64)
      nrng_other++;
    else
      chk.eq_bytes({(const uint8_t*)q.rng, sizeof q.rng}, post, "rng", c.frame);
    n++;
    if (e.valid) nvalid++;
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker aim{"zip_aim"}, fan{"zip_fan"}, fb{"zip_fallback"};
  uint64_t na = 0, n246 = 0, n1503f = 0, nfan = 0, nfan246 = 0, nperch = 0, nf = 0, nvalid = 0, nrng_other = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, aim, fan, fb);
    auto rec = ts::Recording::load(dir, {"cam_matrix", "stick_world_dir", "zip_aim", "zip_cone", "zip_cq_id",
                                         "zip_cq_ray", "zip_cq_result", "zip_cq_sweep", "zip_fallback", "zip_fan",
                                         "zip_zc"});
    if (rec.hook_by_name("cam_matrix")) check_aim(rec, aim, na, n246, n1503f);
    if (rec.hook_by_name("zip_cq_id")) {
      check_fan(rec, fan, nfan, nperch, nfan246);
      check_fallback(rec, fb, nf, nvalid, nrng_other);
    }
  }
  std::printf("zip aim calls: %llu (%llu with +0x246, %llu with +0x1503f); fan calls: %llu (%llu with +0x246, +%llu perch, not checked); "
              "fallback calls: %llu (%llu with a target, %llu with engine RNG draws by another thread)\n",
              (unsigned long long)na, (unsigned long long)n246, (unsigned long long)n1503f, (unsigned long long)nfan, (unsigned long long)nfan246,
              (unsigned long long)nperch,
              (unsigned long long)nf, (unsigned long long)nvalid, (unsigned long long)nrng_other);
  return aim.report() | fan.report() | fb.report();
}
