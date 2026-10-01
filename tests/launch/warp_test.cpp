// Differential test of the motion warp (port/launch/warp.cpp) in the point launch flight.
// Update 0x32d21a0 from every caller (point launch uses it only with substate 1-2): replayed from the warp
// state, the input position and facing, t and dt. The hero (present when the sample reaches its instance
// lookup 0x28b6720, matrix and scale from that call's r15) and the instance (that lookup's result) come from
// the wp_ent hook; the instance fields, root pose and every RootDelta 0x28cbdd0 from the RootDelta hooks
// inside the call in call order (their t0, t1 are checked). The sample state of 0x32d16f0 and its result are
// compared byte for byte, then the output position and facing.
// Init 0x32d1340 from StartFlying: replayed from the warp state, the hero scale, the instance duration, clip
// id, the four config lookups 0x3256e90 (hashes checked) and RootDelta; the warp state is compared after.
// Inputs taken from the result (not checked): the hero handle and component id of init (W +0, +4).
#include <cstdio>
#include <cstring>
#include <span>
#include <vector>

#include "msm2/launch.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::launch;

namespace {

[[noreturn]] void fail(uint64_t frame, const char* what) {
  std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
  std::abort();
}

const ts::Dump& raw(const ts::Call& c, int phase, const char* label) {
  for (auto& d : c.hook->dumps)
    if (d.phase == phase && d.label == label)
      for (auto& x : (phase ? c.post : c.pre)->dumps)
        if (x.id == d.id) return x;
  fail(c.frame, "dump not in spec");
}

const ts::CallRecord* g_base;
size_t pre_ix(const ts::Call& c) { return c.pre - g_base; }
size_t post_ix(const ts::Call& c) { return c.post - g_base; }

std::vector<const ts::Call*> inside(const std::vector<ts::Call>& v, const ts::Call& outer) {
  std::vector<const ts::Call*> r;
  for (auto& c : v)
    if (c.pre->tid == outer.pre->tid && pre_ix(c) > pre_ix(outer) && pre_ix(c) < post_ix(outer)) r.push_back(&c);
  return r;
}

template <class T>
T at(std::span<const uint8_t> d, size_t off, uint64_t frame) {
  if (off + sizeof(T) > d.size()) fail(frame, "dump too short");
  T v;
  std::memcpy(&v, d.data() + off, sizeof v);
  return v;
}

struct Replay final : WarpEngine {
  uint64_t frame;
  ts::Checker* chk;
  std::vector<const ts::Call*> root;
  size_t n = 0;
  const ts::Dump* hero = nullptr;  // [hero] matrix with scale at +0x70 (update)
  const ts::Dump* scale = nullptr;  // [hero]+0x70 (init)

  bool alive = true, instance = true;

  bool HeroAlive() override { return alive; }
  bool HeroMatrix(Mat4* m, Vec3* sc) override {
    *sc = {1.0f, 1.0f, 1.0f};
    if (hero) {
      if (!hero->ok) return false;
      std::memcpy(m, hero->data.data(), sizeof *m);
      std::memcpy(sc, hero->data.data() + 0x70, sizeof *sc);
      return true;
    }
    if (!scale->ok) return false;
    std::memcpy(sc, scale->data.data(), sizeof *sc);
    return true;
  }
  bool Instance(float* phase, float* duration, float* rate) override {
    if (!instance) return false;
    if (root.empty()) fail(frame, "Instance without a RootDelta call");
    auto inst = root[0]->pre_dump("inst");
    *phase = at<float>(inst, 4, frame);
    *duration = at<float>(inst, 0x10, frame);
    *rate = at<float>(inst, 0x14, frame);
    return true;
  }
  const uint8_t* RootPose() override {
    if (root.empty()) fail(frame, "RootPose without a RootDelta call");
    return root[0]->pre_dump("pose").data();
  }
  RootDelta Root(float t0, float t1) override {
    if (n == root.size()) fail(frame, "RootDelta not recorded");
    const ts::Call* c = root[n++];
    chk->eq_f32(t0, c->pre_regs().xmm_f(3), "RootDelta t0", frame);
    chk->eq_f32(t1, at<float>(c->pre_dump("stk"), 0x28, frame), "RootDelta t1", frame);
    auto d = c->post_dump("d");
    return {at<Quat>(d, 4, frame), at<Vec3>(d, 0x14, frame)};
  }
};

MotionWarp loadW(std::span<const uint8_t> d, uint64_t frame) {
  if (d.size() != sizeof(MotionWarp)) fail(frame, "warp dump size");
  MotionWarp w;
  std::memcpy(&w, d.data(), sizeof w);
  return w;
}

void compare(ts::Checker& chk, const void* got, std::span<const uint8_t> want, const char* what, uint64_t frame) {
  const uint8_t* g = static_cast<const uint8_t*>(got);
  for (size_t o = 0; o < want.size(); o++) {
    char s[48];
    std::snprintf(s, sizeof s, "%s +0x%zx", what, o);
    chk.eq_u32(g[o], want[o], s, frame);
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("wp_ent")) {
      std::printf("%s: no motion warp hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_warp " + dir};
    auto root = rec.calls("wp_root"), samp = rec.calls("wp_samp"), cfg = rec.calls("wp_cfg");
    auto ent = rec.calls("wp_ent");
    size_t nUpd = 0, nInit = 0, nFalse = 0;
    for (auto& c : rec.calls("wp_upd")) {
      const MotionWarp w = loadW(c.pre_dump("w"), c.frame);
      auto stk = c.pre_dump("stk");
      Replay q;
      q.frame = c.frame, q.chk = &chk, q.root = inside(root, c);
      auto s = inside(samp, c);
      if (s.size() != 1) fail(c.frame, "update without one sample call");
      auto e = inside(ent, c);
      if (e.size() > 1) fail(c.frame, "more than one instance lookup");
      q.alive = e.size() == 1;
      if (q.alive) q.hero = &raw(*e[0], 0, "hero"), q.instance = e[0]->post_regs().rax != 0;
      Vec3 inPos = at<Vec3>(c.pre_dump("inp"), 0, c.frame), inDir = at<Vec3>(c.pre_dump("indir"), 0, c.frame);
      float t = at<float>(stk, 0x30, c.frame), dt = at<float>(stk, 0x38, c.frame);
      WarpSample got;
      bool ok = WarpSampleState(w, got, t, q);
      chk.eq_u32(ok, uint32_t(s[0]->post_regs().rax & 0xff), "sample result", c.frame);
      Vec3 pos, fwd;
      if (ok) {
        compare(chk, &got, s[0]->post_dump("s"), "sample", c.frame);
        float dtc = got.Rate * dt;
        pos = WarpTranslate(w, got, inPos, dtc);
        fwd = WarpTurn(w, got, inDir, dtc);
      } else {
        pos = inPos, fwd = inDir;
        nFalse++;
      }
      if (q.n != q.root.size()) fail(c.frame, "RootDelta calls left over");
      compare(chk, &pos, c.post_dump("pos"), "position", c.frame);
      compare(chk, &fwd, c.post_dump("dir"), "facing", c.frame);
      nUpd++;
    }
    for (auto& c : rec.calls("pr_warp")) {
      MotionWarp w = loadW(c.pre_dump("w"), c.frame);
      const MotionWarp want = loadW(c.post_dump("w"), c.frame);
      Replay q;
      q.frame = c.frame, q.chk = &chk, q.root = inside(root, c), q.scale = &raw(c, 0, "scale");
      auto lookups = inside(cfg, c);
      if (lookups.size() != 4) fail(c.frame, "init without four config lookups");
      const uint32_t hashes[4] = {0x3425fd39, 0xa2db0e32, 0x7452c742, 0x654cd1bc};
      WarpInitArgs a{};
      a.Hero = want.Hero, a.Comp = want.Comp;
      a.Clip = at<uint32_t>(c.pre_dump("clip"), 0, c.frame);
      for (int i = 0; i < 4; i++) {
        chk.eq_u32(hashes[i], uint32_t(lookups[i]->pre_regs().rdx), "config hash", c.frame);
        a.Config[i] = lookups[i]->post_regs().xmm_f(0);
      }
      a.Duration = at<float>(c.pre_dump("inst"), 0, c.frame);
      a.HasComp = !q.root.empty();
      a.Complete = (c.pre_regs().r9 & 0xff) != 0;
      WarpInit(w, a, q);
      if (q.n != q.root.size()) fail(c.frame, "RootDelta calls left over");
      compare(chk, &w, c.post_dump("w"), "init", c.frame);
      nInit++;
    }
    std::printf("%s: %zu updates (%zu without a sample), %zu inits\n", dir.c_str(), nUpd, nFalse, nInit);
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_warp: no motion warp calls in the test set\n");
    return 1;
  }
  return rc;
}
