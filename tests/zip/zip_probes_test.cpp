// Web-zip driver probes 0x1396a30 (with 0x1397510 and 0x1396d00). The collision queries, the camera matrix and
// the volume height read inside each call are replayed from the recording; issued sweeps are checked against
// the port's arguments.
#include "msm2/state.h"
#include "msm2/zip_probes.h"
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

namespace {

constexpr uint64_t kLo = 0x1396a30, kHi = 0x13977e0;  // return addresses inside the three probe functions

std::vector<const ts::Call*> from_probes(const ts::Recording& rec, const std::vector<const ts::Call*>& v) {
  std::vector<const ts::Call*> out;
  for (auto* c : v) {
    uint64_t r = ts::at<uint64_t>(c->pre_dump("ret"), 0) - rec.image_base;
    if (r >= kLo && r < kHi) out.push_back(c);
  }
  return out;
}

// swing_volume dumps only `post ret rax 1`; its address is the returned volume.
bool returned_nonnull(const ts::Call& c) {
  for (auto& dd : c.hook->dumps)
    if (dd.label == "ret" && dd.phase == 1)
      for (auto& d : c.post->dumps)
        if (d.id == dd.id) return d.addr != 0;
  __builtin_trap();
}

struct Replay : ProbeWorld {
  const ts::Recording& rec;
  std::vector<const ts::Call*> results, sweeps;
  const ts::Call *cam = nullptr, *vol = nullptr, *volh = nullptr;
  size_t ri = 0, si = 0;
  bool cam_read = false, vol_read = false;
  HitRecord hits[64];
  ts::Checker& chk;
  uint64_t frame;
  Replay(const ts::Recording& r, ts::Checker& c, uint64_t f) : rec(r), chk(c), frame(f) {}

  [[noreturn]] void fail(const char* what) {
    std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
    __builtin_trap();
  }
  const HitRecord* Result(uint32_t& h) override {
    if (ri >= results.size()) fail("port reads more query results than the game");
    const ts::Call* c = results[ri];
    chk.eq_u32(h, ts::at<uint32_t>(c->pre_dump("h"), 0), "query handle", frame);
    h = 0xffff;
    const ts::Dump* d = zt::raw(rec, c->post, "hit");
    if (!d) return ri++, nullptr;
    hits[ri] = zt::load<HitRecord>(d->data);
    return &hits[ri++];
  }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
    if (si >= sweeps.size()) fail("port issues more sweeps than the game");
    const ts::Call* c = sweeps[si++];
    zt::eq_vec(chk, from, zt::vec(c->pre_dump("from")), "sweep from", frame);
    zt::eq_vec(chk, to, zt::vec(c->pre_dump("to")), "sweep to", frame);
    chk.eq_f32(radius, ts::at<float>(c->pre_dump("rad"), 0), "sweep radius", frame);
    return ts::at<uint32_t>(c->post_dump("h"), 0);
  }
  Mat4 CameraMatrix() override {
    if (!cam) fail("no camera matrix call inside the probes");
    cam_read = true;
    return zt::load<Mat4>(cam->post_dump("m"));
  }
  bool VolumeHeight(const Vec3&, float& h) override {
    if (!vol) fail("no volume call inside the probes");
    vol_read = true;
    if (!returned_nonnull(*vol)) return false;
    if (!volh) fail("no volume height call inside the probes");
    h = volh->post_regs().xmm_f(0);
    return true;
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"zip_probes"};
  uint64_t n = 0, nfan = 0, nsteer = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, chk);
    auto rec = ts::Recording::load(dir, {"cam_matrix", "swing_volume", "zip_cq_result", "zip_cq_sweep", "zip_probes",
                                         "zip_volh"});
    if (!rec.hook_by_name("swing_volume")) continue;
    auto results = rec.calls("zip_cq_result");
    auto sweeps = rec.calls("zip_cq_sweep");
    auto cams = rec.calls("cam_matrix");
    auto vols = rec.calls("swing_volume");
    auto volhs = rec.calls("zip_volh");
    for (auto& c : rec.calls("zip_probes")) {
      auto pre = c.pre_dump("drv");
      WebZipDrv d = zt::load<WebZipDrv>(pre);
      auto mv = c.pre_dump("mover");
      ProbeInputs in{zt::load<Mat4>(c.pre_dump("xform")),
                     state::TimeInState(zt::load<state::ActorClock>(c.pre_dump("aclock")),
                                        ts::at<double>(c.pre_dump("gtime"), 0), ts::at<double>(pre, 0xe0)),
                     ts::at<uint8_t>(mv, 0x2a8 - 0x288), ts::at<float>(mv, 0)};
      Replay w(rec, chk, c.frame);
      w.results = from_probes(rec, zt::inner_all(rec, results, c));
      w.sweeps = from_probes(rec, zt::inner_all(rec, sweeps, c));
      w.cam = zt::inner(rec, cams, c);
      w.vol = zt::inner(rec, vols, c);
      w.volh = zt::inner(rec, volhs, c);
      UpdateProbes(d, in, w);
      chk.eq_u32((uint32_t)w.ri, (uint32_t)w.results.size(), "query results read", c.frame);
      chk.eq_u32((uint32_t)w.si, (uint32_t)w.sweeps.size(), "sweeps issued", c.frame);
      chk.eq_u32(w.cam_read, w.cam != nullptr, "camera read", c.frame);
      chk.eq_u32(w.vol_read, w.vol != nullptr, "volume read", c.frame);
      chk.eq_bytes({(const uint8_t*)&d + 0x140, 0x318 - 0x140}, c.post_dump("drv").subspan(0x140), "driver", c.frame);
      n++;
      if (d.fan_on) nfan++;
      if (d.fan_on && std::memcmp(&d.dir, &d.dir0, sizeof d.dir)) nsteer++;
    }
  }
  std::printf("probe calls: %llu (%llu with the fan, %llu steered by it)\n", (unsigned long long)n,
              (unsigned long long)nfan, (unsigned long long)nsteer);
  return chk.report();
}
