// Differential test of HeroStateZipToWall (port/launch/wall.cpp) on recordings with launch_wall.spec.
// Processor (0x5f0 bytes, from its pre dump; checked byte for byte after the call): the surface frame 0x13b2630
// (output matrix), vf27 0x13b2360, vf31 0x13b2310 (range from the EntityConfig_Range hook inside it), vf34
// 0x13b2160 in the planted phase (time in phase and layer done from the hooks inside it), vf40 0x13b21f0 (output
// normal; class test from the ClassInfo_IsA hook) and vf32 0x13b20d0 in the planted phase: the warp 0x13a32d0 and
// late root 0x13a3a90 answered from the hooks inside them (layer 0 instance, layer time, whole-clip / remaining /
// graph root deltas, actor position, graph root pose and velocity), with the mover up / set and the wall normal
// 0x10bb390 (hero component +0xea0/+0xeac) checked. Other phases tail-jump to the base vf32/vf34, which
// launch_proc replays. Resets vf10 (processor 0x13b1f70, driver 0x13b2c70): the fields they set after the base
// reset. Driver OnEnter vf11 0x13b2cc0: the td fields it stores. CheckTransitions vf12 0x13b2dc0: Done/Leave from
// the processor read inside it; the layer-done call, the wall run 0x1127070 (flags, direction, return) and the
// wall crawl 0x1123dc0 / 0x1123360 arguments, and the result.
#include "proc_replay.h"

#include <algorithm>

#include "msm2/launch_wall.h"

namespace {

template <class T>
T loadAs(std::span<const uint8_t> d, uint64_t frame, const char* what) {
  if (d.size() != sizeof(T)) fail(frame, what);
  T v;
  std::memcpy(&v, d.data(), sizeof v);
  return v;
}

void checkWall(ts::Checker& chk, const ZipToWall& w, std::span<const uint8_t> want, const char* what, uint64_t f) {
  chk.eq_bytes({reinterpret_cast<const uint8_t*>(&w), sizeof w}, want, what, f);
}

std::vector<const ts::Call*> merged(std::vector<const ts::Call*> a, const std::vector<const ts::Call*>& b) {
  a.insert(a.end(), b.begin(), b.end());
  std::sort(a.begin(), a.end(), [](const ts::Call* x, const ts::Call* y) { return pre_ix(*x) < pre_ix(*y); });
  return a;
}

struct NoCurve final : WallFrameEngine {
  const ledge::CurveXform* SurfaceCurve(uint32_t) override { return nullptr; }
};

struct DriverReplay final : WallDriverEngine {
  uint64_t frame;
  ts::Checker* chk;
  Queue done, wallrun, crawl540, crawl530;
  uint32_t HandleId(const EntHandle&) override { fail(frame, "HandleId"); }
  bool Resolves(uint32_t) override { return !crawl540.v.empty(); }
  void HeroAttach() override { fail(frame, "HeroAttach"); }
  void HeroDetach(bool) override { fail(frame, "HeroDetach"); }
  bool WallRun(const Vec3& dir) override {
    const ts::Call* c = wallrun.pop(frame, "wall run not recorded");
    const auto& r = c->pre_regs();
    chk->eq_u32(uint32_t(r.rdx), 0x200, "wall run flags", frame);
    chk->eq_u32(uint32_t(r.r9), 0, "wall run r9", frame);
    chk->eq_f32(0.0f, ts::at<float>(c->pre_dump("stk"), 0x28), "wall run speed", frame);
    auto d = c->pre_dump("dir");
    chk->eq_f32(dir.x, ts::at<float>(d, 0), "wall run dir x", frame);
    chk->eq_f32(dir.y, ts::at<float>(d, 4), "wall run dir y", frame);
    chk->eq_f32(dir.z, ts::at<float>(d, 8), "wall run dir z", frame);
    return uint8_t(c->post_regs().rax) != 0;
  }
  bool CrawlOnEntity(uint32_t entity, uint32_t anim) override {
    const auto& r = crawl540.pop(frame, "crawl 0x1123dc0 not recorded")->pre_regs();
    chk->eq_u32(entity, uint32_t(r.rdx), "crawl entity", frame);
    chk->eq_u32(anim, uint32_t(r.r8), "crawl anim", frame);
    chk->eq_u32(1, uint8_t(r.r9), "crawl flag", frame);
    return true;
  }
  bool CrawlIdle(uint32_t anim) override {
    const ts::Call* c = crawl530.pop(frame, "crawl 0x1123360 not recorded");
    const auto& r = c->pre_regs();
    auto s = c->pre_dump("stk");
    chk->eq_f32(-1.0f, r.xmm_f(1), "idle crawl a", frame);
    chk->eq_u32(0, uint32_t(r.r8), "idle crawl b", frame);
    chk->eq_u32(0, uint32_t(r.r9), "idle crawl c", frame);
    chk->eq_u32(anim, ts::at<uint32_t>(s, 0x20), "idle crawl anim", frame);
    chk->eq_u32(1, ts::at<uint8_t>(s, 0x28), "idle crawl f6", frame);
    chk->eq_u32(0, ts::at<uint8_t>(s, 0x30), "idle crawl f7", frame);
    return true;
  }
  void LayerDone() override { done.pop(frame, "layer done not recorded"); }
  bool left() const { return !done.done() || !wallrun.done() || !crawl540.done() || !crawl530.done(); }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("pz_motion")) {
      std::printf("%s: no launch_wall hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_wall " + dir};
    size_t n[10] = {};

    for (auto& c : rec.calls("pz_reset")) {
      const auto w = loadAs<ZipToWall>(c.post_dump("proc"), c.frame, "processor dump size");
      chk.eq_f32(w.LeaveT, 1e30f, "reset LeaveT", c.frame);
      chk.eq_u32(w.Done | w.Leave << 8, 0, "reset Done/Leave", c.frame);
      chk.eq_u32(w.Surface, 0, "reset Surface", c.frame);
      n[0]++;
    }
    auto fpath = rec.calls("pz_fpath");
    for (auto& c : rec.calls("pz_frame")) {
      const auto w = loadAs<ZipToWall>(c.pre_dump("proc"), c.frame, "processor dump size");
      NoCurve fe;
      if (!inside(fpath, c).empty()) fail(c.frame, "LedgePath curve arrays not recorded by pz_fpath");
      const Mat4 m = WallFrame(w, fe);
      chk.eq_bytes({reinterpret_cast<const uint8_t*>(&m), sizeof m}, c.post_dump("m"), "surface frame", c.frame);
      n[1]++;
    }
    for (auto& c : rec.calls("pz_vf27")) {
      auto w = loadAs<ZipToWall>(c.pre_dump("proc"), c.frame, "processor dump size");
      WallWorldRefresh(w);
      checkWall(chk, w, c.post_dump("proc"), "vf27 processor", c.frame);
      n[2]++;
    }
    auto erange = rec.calls("pz_erange");
    for (auto& c : rec.calls("pz_event")) {
      auto w = loadAs<ZipToWall>(c.pre_dump("proc"), c.frame, "processor dump size");
      const auto& r = c.pre_regs();
      auto in = inside(erange, c);
      if (r.rdx && uint32_t(r.r8) == w.P.PhasePlanted) {
        if (in.size() != 1) fail(c.frame, "planted clip start without one range call");
        WallClipStarted(w, uint32_t(r.r8), in[0]->post_regs().xmm_f(0));
        n[3]++;
      } else if (!in.empty()) {
        fail(c.frame, "range call for another clip");
      }
      checkWall(chk, w, c.post_dump("proc"), "vf31 processor", c.frame);
    }
    auto ctip = rec.calls("pz_ctip"), cdone = rec.calls("pz_cdone");
    for (auto& c : rec.calls("pz_change")) {
      auto w = loadAs<ZipToWall>(c.pre_dump("proc"), c.frame, "processor dump size");
      if (w.P.Phase != w.P.PhasePlanted) continue;
      auto t = inside(ctip, c), d = inside(cdone, c);
      if (t.size() != 1 || d.size() != 1) fail(c.frame, "planted phase change without its two calls");
      WallPhaseChange(w, t[0]->post_regs().xmm_f(0), uint8_t(d[0]->post_regs().rax) != 0);
      checkWall(chk, w, c.post_dump("proc"), "vf34 processor", c.frame);
      n[4]++;
    }
    auto isa = rec.calls("pz_isa");
    for (auto& c : rec.calls("pz_normal")) {
      const auto w = loadAs<ZipToWall>(c.pre_dump("proc"), c.frame, "processor dump size");
      auto in = inside(isa, c);
      if (in.size() != 1) fail(c.frame, "normal query without one IsA");
      const Vec3 got = WallNormal(w, uint8_t(in[0]->post_regs().rax) != 0);
      chk.eq_bytes({reinterpret_cast<const uint8_t*>(&got), sizeof got}, c.post_dump("n"), "vf40 normal", c.frame);
      n[5]++;
    }
    auto warp = rec.calls("pz_warp"), winst = rec.calls("pz_winst"), wtime = rec.calls("pz_wtime");
    auto wclip = rec.calls("pz_wclip"), wrest = rec.calls("pz_wrest"), ltime = rec.calls("pz_ltime");
    auto lroot = rec.calls("pz_lroot"), lpos = rec.calls("pz_lpos");
    auto up = rec.calls("pz_wup"), mset = rec.calls("pz_wset");
    for (auto& c : rec.calls("pz_motion")) {
      auto w = loadAs<ZipToWall>(c.pre_dump("proc"), c.frame, "processor dump size");
      if (w.P.Phase != w.P.PhasePlanted) continue;
      auto wp = inside(warp, c);
      if (wp.size() != 1) fail(c.frame, "planted motion without one warp");
      Replay q;
      q.frame = c.frame, q.chk = &chk, q.hero = heroAt(c), q.upAll = &up, q.msetAll = &mset;
      q.hold.v = wp, q.align = wp[0], q.froot = wp[0], q.wmotion = &c;
      q.ltime.v = merged(inside(wtime, c), inside(ltime, c));
      q.winst.v = inside(winst, c), q.wclipd.v = inside(wclip, c), q.wrest.v = inside(wrest, c);
      q.groot.v = inside(lroot, c), q.lpos.v = inside(lpos, c);
      WallMotion(w, q.hero, c.pre_regs().xmm_f(1), q, q);
      if (!q.done()) fail(c.frame, (std::string("planted motion calls left over: ") + q.left()).c_str());
      checkWall(chk, w, c.post_dump("proc"), "vf32 processor", c.frame);
      n[6]++;
    }

    for (auto& c : rec.calls("zd_reset")) {
      const auto d = loadAs<ZipToWallLocal>(c.post_dump("drv"), c.frame, "driver dump size");
      chk.eq_u32(d.D.Flags3a8 & 0x70, 0x20, "driver reset +0x3a8", c.frame);
      chk.eq_u32(d.D.Flags3a6 & 8, 0, "driver reset +0x3a6", c.frame);
      chk.eq_u32(uint32_t(d.HandState), uint32_t(-2), "driver reset hand state", c.frame);
      chk.eq_u32(d.WebLine | d.F3e6 << 8 | d.F3e7 << 16, 0x100, "driver reset +0x3e5..+0x3e7", c.frame);
      n[7]++;
    }
    for (auto& c : rec.calls("zd_enter")) {
      const auto td = loadAs<ZipToWallTD>(c.pre_dump("td"), c.frame, "td dump size");
      const auto d = loadAs<ZipToWallLocal>(c.post_dump("drv"), c.frame, "driver dump size");
      chk.eq_bytes({reinterpret_cast<const uint8_t*>(&td.Normal), 12},
                   {reinterpret_cast<const uint8_t*>(&d.Wall), 12}, "enter wall normal", c.frame);
      chk.eq_u32(d.Anim, td.Base.Anim74, "enter anim", c.frame);
      chk.eq_u32(d.Entered, 1, "enter +0x3e4", c.frame);
      chk.eq_u32(d.D.Flags3a5 & 0x20, 0x20, "enter +0x3a5", c.frame);
      n[8]++;
    }
    auto cproc = rec.calls("zd_cproc"), zdone = rec.calls("zd_cdone"), wallrun = rec.calls("zd_wallrun");
    auto c540 = rec.calls("zd_crawl540"), c530 = rec.calls("zd_crawl530");
    for (auto& c : rec.calls("zd_check")) {
      auto d = loadAs<ZipToWallLocal>(c.pre_dump("drv"), c.frame, "driver dump size");
      auto pr = inside(cproc, c);
      if (pr.size() != 1) fail(c.frame, "CheckTransitions without one processor read");
      ZipToWall w{};
      auto f = pr[0]->post_dump("f");
      w.Done = f[0], w.Leave = f[1];
      DriverReplay e;
      e.frame = c.frame, e.chk = &chk;
      e.done.v = inside(zdone, c), e.wallrun.v = inside(wallrun, c);
      e.crawl540.v = inside(c540, c), e.crawl530.v = inside(c530, c);
      const bool got = WallCheckTransitions(d, w, e);
      if (e.left()) fail(c.frame, "CheckTransitions calls left over");
      chk.eq_u32(got, uint8_t(c.post_regs().rax) != 0, "CheckTransitions result", c.frame);
      n[9]++;
    }
    std::printf("%s: processor %zu resets, %zu frames, %zu vf27, %zu planted clip starts, %zu planted phase changes, "
                "%zu normals, %zu planted motions; driver %zu resets, %zu enters, %zu CheckTransitions\n",
                dir.c_str(), n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], n[8], n[9]);
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_wall: no ZipToWall calls in the test set\n");
    return 1;
  }
  return rc;
}
