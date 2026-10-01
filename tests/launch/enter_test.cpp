// Differential test of HeroStateZipToPointLaunchLocal::OnEnter 0x13a5300. Each recorded call is replayed
// from the driver and transition data at entry and the TM fields; callees come from their hooks inside the
// call (recorded only for calls from OnEnter). The driver is compared word by word before 0x144c390 and at
// return. Every recorded 0x13abe50 call (entity matrices, also called by the driver update) is checked too.
#include <cstdio>
#include <cstring>
#include <deque>

#include "msm2/launch_enter.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::launch;

namespace {

template <class T>
T load(std::span<const uint8_t> d) {
  if (d.size() < sizeof(T)) {
    std::fprintf(stderr, "dump of %zu bytes, need %zu\n", d.size(), sizeof(T));
    std::abort();
  }
  T v;
  std::memcpy(&v, d.data(), sizeof(T));
  return v;
}

[[noreturn]] void fail(uint64_t frame, const char* what) {
  std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
  std::abort();
}

const ts::CallRecord* g_base;
uint64_t g_img;
size_t pre_ix(const ts::Call& c) { return c.pre - g_base; }
size_t post_ix(const ts::Call& c) { return c.post - g_base; }

std::deque<const ts::Call*> inside(const std::vector<ts::Call>& cs, const ts::Call& outer) {
  std::deque<const ts::Call*> r;
  for (auto& c : cs)
    if (pre_ix(c) > pre_ix(outer) && pre_ix(c) < post_ix(outer)) r.push_back(&c);
  return r;
}

const ts::Call* pop(std::deque<const ts::Call*>& q, uint64_t frame, const char* what) {
  if (q.empty()) fail(frame, what);
  const ts::Call* c = q.front();
  q.pop_front();
  return c;
}

void compare(ts::Checker& chk, const ZipToPointLaunchLocal& got, std::span<const uint8_t> want, const char* where,
             uint64_t frame) {
  auto g = (const uint8_t*)&got;
  for (size_t o = 0; o < sizeof(ZipToPointLaunchLocal); o += 4) {
    char what[64];
    std::snprintf(what, sizeof what, "%s driver +0x%zx", where, o);
    uint32_t a, b;
    std::memcpy(&a, g + o, 4);
    std::memcpy(&b, want.data() + o, 4);
    chk.eq_u32(a, b, what, frame);
  }
}

struct Replay final : EnterQueries {
  ts::Checker* chk;
  uint64_t frame;
  const ts::Call* base;
  std::deque<const ts::Call*> handles, worlds, roots, hints;
  int nWorld = 0;
  std::deque<uint64_t> entities;
  const ts::Call *ledge, *cpl, *cpl190, *plcfg, *mover;
  Vec3 hero;
  bool hasMover;
  LedgePathComponent ledgeComp;
  CustomPointLaunchComponent cplComp;
  HeroPointLaunchConfig cfg{};
  int nTracker = 0, nSound = 0, nSignal = 0;

  void BaseEnter(ZipToPointLaunchLocal& d) override {
    if (!base) fail(frame, "no base OnEnter call");
    d = load<ZipToPointLaunchLocal>(base->post_dump("drv"));
  }
  uint32_t HandleId(const EntHandle& h) override {
    auto c = pop(handles, frame, "no handle id call");
    auto in = load<EntHandle>(c->pre_dump("in"));
    chk->eq_bytes({(const uint8_t*)&h, 8}, {(const uint8_t*)&in, 8}, "handle id argument", frame);
    return ts::at<uint32_t>(c->post_dump("h"), 0);
  }
  bool EntityWorld(uint32_t, Mat4* m) override {
    uint64_t ret = g_img + (nWorld++ % 2 == 0 ? 0x13abe7a : 0x13abefd);
    if (worlds.empty() || ts::at<uint64_t>(worlds.front()->pre_dump("ret"), 0) != ret) return false;
    *m = load<Mat4>(pop(worlds, frame, "no world matrix call")->post_dump("m"));
    return true;
  }
  uint64_t Entity(uint32_t) override {
    if (entities.empty()) fail(frame, "no root call for the entity");
    uint64_t e = entities.front();
    entities.pop_front();
    return e;
  }
  uint64_t Root(uint64_t e) override {
    auto c = pop(roots, frame, "no root call");
    if (c->pre_regs().rcx != e) fail(frame, "root argument");
    return c->post_regs().rax;
  }
  const LedgePathComponent* Ledge(uint64_t) override {
    if (!ledge) return nullptr;
    ledgeComp = load<LedgePathComponent>(ledge->pre_dump("comp"));
    return &ledgeComp;
  }
  Vec3 HeroPos() override { return hero; }
  const HeroPointLaunchConfig& Config() override {
    if (!plcfg) fail(frame, "no GetPointLaunchConfig call");
    uint64_t want = plcfg->post_regs().rax + 0xc0;
    for (const auto& d : plcfg->pre->dumps)
      if (d.ok && d.addr == want) {
        std::memcpy(&cfg.MaxExitAngle, d.data.data(), 4);
        return cfg;
      }
    fail(frame, "config address matches none of the dumped candidates");
  }
  const CustomPointLaunchComponent* CustomLaunch(uint64_t) override {
    if (!cpl) return nullptr;
    cplComp = load<CustomPointLaunchComponent>(cpl->pre_dump("comp"));
    return &cplComp;
  }
  bool CustomLaunchSet(const CustomPointLaunchComponent&) override {
    if (!cpl190) fail(frame, "no 0xf98190 call");
    return cpl190->post_regs().rax != 0;
  }
  void TrackerHint() override { nTracker++; }
  void Sound(uint32_t) override { nSound++; }
  void HeroSignal() override { nSignal++; }
  bool MoverSample(float* v) override {
    if (!hasMover) return false;
    if (!mover) fail(frame, "mover present but no vf26 call");
    *v = mover->post_regs().xmm_f(0);
    return true;
  }
  void Hint(ZipToPointLaunchLocal& d) override {
    auto c = pop(hints, frame, "no 0x144c390 call");
    compare(*chk, d, c->pre_dump("drv"), "before 0x144c390", frame);
    d = load<ZipToPointLaunchLocal>(c->post_dump("drv"));
  }
};

const ts::Call* only(std::deque<const ts::Call*> q, uint64_t frame, const char* what) {
  if (q.size() > 1) fail(frame, what);
  return q.empty() ? nullptr : q.front();
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("oe_path")) {
      std::printf("%s: no OnEnter hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    g_img = rec.image_base;
    ts::Checker chk{"launch_enter " + dir};
    auto enters = rec.calls("pl_enter");
    auto bases = rec.calls("oe_base"), handles = rec.calls("oe_handle"), paths = rec.calls("oe_path");
    auto roots = rec.calls("oe_root"), ledges = rec.calls("oe_ledgebit"), cpls = rec.calls("oe_cplang");
    auto cpl190s = rec.calls("oe_cpl190"), plcfgs = rec.calls("oe_plcfg"), movers = rec.calls("oe_mover");
    auto hints = rec.calls("oe_hint"), worlds = rec.calls("oe_world");
    size_t nMissing = 0;
    for (auto& c : paths) {
      Replay q;
      q.chk = &chk, q.frame = c.frame, q.worlds = inside(worlds, c);
      auto d = load<ZipToPointLaunchLocal>(c.pre_dump("drv"));
      UpdateEntityMatrices(d, q);
      if (!q.worlds.empty()) fail(c.frame, "world matrix calls left over");
      nMissing += 2 - (size_t)inside(worlds, c).size();
      compare(chk, d, c.post_dump("drv"), "0x13abe50", c.frame);
    }
    int nLedge = 0, nCpl = 0, nSound = 0, nWall = 0;
    for (auto& c : enters) {
      uint64_t f = c.frame;
      auto d0 = load<ZipToPointLaunchLocal>(c.pre_dump("drv"));
      uint64_t vt;
      std::memcpy(&vt, &d0, 8);
      // HeroStateZipToWallLocal (0x54650f0) OnEnter 0x13b2cc0 runs this OnEnter as its base.
      if (vt == rec.image_base + 0x54650f0)
        nWall++;
      else if (vt != rec.image_base + 0x5464838)
        fail(f, "driver vtable is neither HeroStateZipToPointLaunchLocal nor HeroStateZipToWallLocal");
      auto td = load<PointLaunchTD>(c.pre_dump("td"));
      auto tm = load<TmFields>(c.pre_dump("tm"));
      auto xf = c.pre_dump("xform");
      Replay q;
      q.chk = &chk, q.frame = f;
      q.base = only(inside(bases, c), f, "several base OnEnter calls");
      q.handles = inside(handles, c), q.worlds = inside(worlds, c), q.roots = inside(roots, c), q.hints = inside(hints, c);
      for (auto* r : q.roots) q.entities.push_back(r->pre_regs().rcx);
      q.ledge = only(inside(ledges, c), f, "several ledge bit calls");
      q.cpl = only(inside(cpls, c), f, "several custom launch calls");
      q.cpl190 = only(inside(cpl190s, c), f, "several 0xf98190 calls");
      q.plcfg = only(inside(plcfgs, c), f, "several config calls");
      q.mover = only(inside(movers, c), f, "several mover calls");
      q.hero = {ts::at<float>(xf, 0x30), ts::at<float>(xf, 0x34), ts::at<float>(xf, 0x38)};
      q.hasMover = ts::at<uint64_t>(c.pre_dump("mvobj"), 0) != 0;
      ZipToPointLaunchLocal d = d0;
      OnEnter(d, td, tm, q);
      if (!q.handles.empty() || !q.worlds.empty() || !q.roots.empty() || !q.hints.empty())
        fail(f, "recorded callee calls left over");
      compare(chk, d, c.post_dump("drv"), "return", f);
      nLedge += q.ledge != nullptr, nCpl += q.cpl != nullptr, nSound += q.nSound;
    }
    std::printf("%s: %zu OnEnter calls (%d from HeroStateZipToWallLocal), %d with a LedgePath, %d with a "
                "CustomPointLaunch, %d sounds; %zu 0x13abe50 calls (%zu missing entities)\n",
                dir.c_str(), enters.size(), nWall, nLedge, nCpl, nSound, paths.size(), nMissing);
    if (enters.empty() && paths.empty()) continue;
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_enter: no OnEnter calls in the test set\n");
    return 1;
  }
  return rc;
}
