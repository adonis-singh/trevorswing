// HostCamera (gta/plugin/src/msm2host/camera.cpp) over a recorded CameraWorld, closed loop: the controller,
// mover, camera matrix, lens FOV, collision component (in the host camera) and the follow modifiers (in the
// world, by component address) are carried through every fc_update / mover_frame_a / mover_frame_b call of the
// session in recording order; engine reads are replayed (tests/camera/inputs.h). Words that code outside these
// calls changes between them (recorded pre-state != last recorded post-state) are copied into the carried state
// and counted per field: that list is what the host has to write itself (docs/re/swing-camera.md "Host
// camera"). The camera matrix is carried without them: something after each mover pass perturbs it slightly,
// and the passes overwrite it without reading it. A call on an unported path restarts the carried state from
// the recording and counts as a mismatch.
#include <cstdio>
#include <map>
#include <memory>
#include <string>

#include "camera.h"
#include "inputs.h"

using namespace msm2;
using namespace msm2::camera;
using msm2host::HostCamera;

namespace {

struct CamObj {
  Mat4 m;
  uint8_t rest[0x40];
};

using Where = std::map<size_t, uint64_t>;

// Words of `cur` whose recorded value changed outside the camera (rec_pre != rec_last) are taken from rec_pre.
template <class T>
void apply_ext(T& cur, const T& rec_pre, const T& rec_last, Where& where) {
  static_assert(sizeof(T) % 4 == 0);
  uint32_t c[sizeof(T) / 4], p[sizeof(T) / 4], l[sizeof(T) / 4];
  std::memcpy(c, &cur, sizeof(T));
  std::memcpy(p, &rec_pre, sizeof(T));
  std::memcpy(l, &rec_last, sizeof(T));
  for (size_t i = 0; i < sizeof(T) / 4; i++)
    if (p[i] != l[i]) c[i] = p[i], where[i * 4]++;
  std::memcpy(&cur, c, sizeof(T));
}

FollowController ctrl_of(const ts::Call& c, bool post) {
  auto k = camtest::load<FollowController>(post ? c.post_dump("ctrl") : c.pre_dump("ctrl"));
  uint64_t base = c.pre_regs().rcx;
  if (k.src) k.src -= base;
  if (k.module) k.module -= base;
  return k;
}

float lens_of(std::span<const uint8_t> d) { return ts::at<float>(d, 0x74); }

size_t mod_size(FollowModifier* f) {
  if (dynamic_cast<camtest::PortFollower*>(f)) return sizeof(FollowModFollower);
  if (dynamic_cast<camtest::PortTF*>(f)) return sizeof(FollowModTF);
  return sizeof(FollowModSettle);
}

uint8_t* mod_bytes(FollowModifier* f) {
  if (auto* p = dynamic_cast<camtest::PortFollower*>(f)) return reinterpret_cast<uint8_t*>(&p->m);
  if (auto* p = dynamic_cast<camtest::PortTF*>(f)) return reinterpret_cast<uint8_t*>(&p->m);
  return reinterpret_cast<uint8_t*>(&static_cast<camtest::PortSettle*>(f)->m);
}

struct RecordedWorld final : msm2host::CameraWorld {
  const ts::Recording& rec;
  camtest::CtrlInputs& ci;
  camtest::MoverInputs& in;
  camtest::Hook input{rec, "mover_input"}, pos{rec, "mover_pos"}, step{rec, "mover_step"}, q{rec, "upd_q"},
      gyro_in{rec, "mover_gyro_in"}, outh{rec, "fc_out"}, pm{rec, "fc_pivot_m"}, late{rec, "fc_late"};
  HostCamera* host = nullptr;
  const ts::Call* call = nullptr;  // the recorded call being replayed
  bool missing = false;            // its late update inputs are not recorded
  // Last recorded post-states, for the external write census.
  FollowController ctrl_rec{};
  CameraCollision coll_rec{};
  bool have_coll_rec = false;
  std::map<uint64_t, std::vector<uint8_t>> mods, mods_rec;  // follow modifiers by component address
  Where w_ctrl, w_coll, w_mods;

  RecordedWorld(const ts::Recording& r, camtest::CtrlInputs& c, camtest::MoverInputs& i) : rec(r), ci(c), in(i) {}

  void sync_ctrl(const FollowController& pre) { apply_ext(host->controller(), pre, ctrl_rec, w_ctrl); }

  void controller(const FollowController&, bool, FollowControllerGame& g, Mat4& pivotCam) override {
    g = ci.g;
    pivotCam = camtest::load<Mat4>(pm.need(rec, outh.need(rec, *call)).pre_dump("m"));
  }
  void controllerDone(FollowController& c, const FollowControllerOut& out) override {
    if (out.swing.aim.op == SwingCamAimOut::Create) c.swingcam.h_120 = ctrl_of(*call, true).swingcam.h_120;
  }

  void position(MoverPosGame& g) {
    const ts::Call& p = *pos.in(rec, *call);
    g = in.pos(p);
    missing = in.late_missing;
    if (g.hero) sync_ctrl(ctrl_of(late.need(rec, p), false));
    if (g.coll) {
      if (have_coll_rec) apply_ext(host->collision(), *g.coll, coll_rec, w_coll);
      else host->collision() = *g.coll;
      coll_rec = camtest::load<CameraCollision>(in.coll.need(rec, p).post_dump("comp"));
      have_coll_rec = true;
    }
  }
  // After the pass: the controller after the late update.
  void position_done() {
    const ts::Call* p = pos.in(rec, *call);
    if (const ts::Call* l = late.in(rec, *p)) ctrl_rec = ctrl_of(*l, true);
    else if (const ts::Call* b = in.blend.in(rec, *p)) ctrl_rec = ctrl_of(*b, true);
  }

  void frameA(const FollowCameraMover&, MoverFrameAGame& g) override {
    const ts::Call& c = *call;
    g.clk = ts::at<uint32_t>(c.pre_dump("clk"), 0);
    g.clkb = ts::at<uint32_t>(c.pre_dump("clkb"), 0);
    if (const ts::Call* k = q.in(rec, c)) g.cam_q = camtest::load<Quat>(k->pre_dump("q"));
    g.input = in.stick(*input.in(rec, c));
    g.gyro_setting = gyro_in.in(rec, c) != nullptr;
    position(g.pos);
  }

  void frameB(const FollowCameraMover& mv, MoverFrameBGame& g) override {
    g.step = in.step(*step.in(rec, *call), mv);
    position(g.pos);
    for (size_t i = 0; i < in.mod_calls.size(); i++) {
      uint64_t key = in.mod_calls[i]->pre_regs().rcx;
      auto it = mods.find(key);
      if (it == mods.end()) continue;
      FollowModifier* f = g.step.mod_list[i];
      size_t n = mod_size(f);
      auto pre = in.mod_calls[i]->pre_dump("mod");
      uint8_t* m = mod_bytes(f);
      std::memcpy(m, it->second.data(), n);
      for (size_t o = 0; o + 4 <= n; o += 4)
        if (std::memcmp(pre.data() + o, mods_rec[key].data() + o, 4)) std::memcpy(m + o, pre.data() + o, 4), w_mods[o]++;
    }
    mod_list = g.step.mod_list;
  }
  FollowModifier* const* mod_list = nullptr;

  void mods_done() {
    for (size_t i = 0; i < in.mod_calls.size(); i++) {
      uint64_t key = in.mod_calls[i]->pre_regs().rcx;
      FollowModifier* f = mod_list[i];
      size_t n = mod_size(f);
      auto post = in.mod_calls[i]->post_dump("mod");
      mods[key].assign(mod_bytes(f), mod_bytes(f) + n);
      mods_rec[key].assign(post.begin(), post.begin() + n);
    }
  }
};

void report_where(const char* what, const Where& w) {
  if (w.empty()) return;
  std::printf("  external writes into %s (offset: passes):", what);
  for (auto& [o, n] : w) std::printf(" %zx:%llu", o, (unsigned long long)n);
  std::printf("\n");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  std::string curves = std::string(argv[1]) + "/../msm2/configs/configs/followcamerastickconfig";
  const char* names[] = {"host_ctrl", "host_out_fov", "host_a_mv", "host_a_cam", "host_a_fov",
                         "host_b_mv", "host_b_cam",   "host_b_fov", "host_b_mods", "host_b_coll"};
  std::vector<ts::Checker> total;
  for (auto* n : names) total.push_back(ts::Checker{n});
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    camtest::CtrlInputs ci(rec);
    if (!ci.present || !rec.hook_by_name("mover_frame_a")) {
      std::printf("  no camera update hooks in this session\n");
      rc = 1;
      continue;
    }
    camtest::MoverInputs in(rec, curves);
    RecordedWorld w(rec, ci, in);
    camtest::Hook fov{rec, "fov_set"};
    std::vector<ts::Checker> chk;
    for (auto* n : names) chk.push_back(ts::Checker{n});

    std::vector<std::pair<size_t, const ts::Call*>> seq;
    auto upd = rec.calls("fc_update"), fa = rec.calls("mover_frame_a"), fb = rec.calls("mover_frame_b");
    for (auto* v : {&upd, &fa, &fb})
      for (auto& c : *v) seq.push_back({camtest::pre_index(rec, c), &c});
    std::sort(seq.begin(), seq.end());

    // Starting state: the first recorded pre-states.
    FollowCameraMover mv_rec = camtest::load<FollowCameraMover>(fa.front().pre_dump("mv"));
    CamObj cam_rec = camtest::load<CamObj>(fa.front().pre_dump("cam"));
    float lens_rec = lens_of(fov.need(rec, w.outh.need(rec, upd.front())).pre_dump("lens"));
    w.ctrl_rec = ctrl_of(upd.front(), false);
    HostCamera host(w.ctrl_rec, mv_rec, cam_rec.m, lens_rec, CameraCollision{});
    w.host = &host;
    Where w_mv, w_lens;
    uint64_t cam_moved = 0, restarts = 0;
    std::map<std::string, uint64_t> unported;

    auto sync_lens = [&](float pre) {
      if (std::memcmp(&pre, &lens_rec, 4)) host.lensState() = pre, w_lens[0]++;
    };
    auto sync_mover = [&](const ts::Call& c, float lens_pre) {
      auto mv = camtest::load<FollowCameraMover>(c.pre_dump("mv"));
      auto cam = camtest::load<CamObj>(c.pre_dump("cam"));
      apply_ext(host.mover(), mv, mv_rec, w_mv);
      if (std::memcmp(&cam.m, &cam_rec.m, sizeof(Mat4))) cam_moved++;
      sync_lens(lens_pre);
    };
    auto restart = [&](const ts::Call& c, const char* why) {
      unported[why]++;
      restarts++;
      host.mover() = mv_rec = camtest::load<FollowCameraMover>(c.post_dump("mv"));
      cam_rec = camtest::load<CamObj>(c.post_dump("cam"));
      host.matrixState() = cam_rec.m;
      auto fs = fov.n.all_inside(rec, c);
      if (!fs.empty()) host.lensState() = lens_rec = lens_of(fs.back().second->post_dump("lens"));
      w.position_done();
      host.controller() = w.ctrl_rec;
    };

    for (auto& [idx, cp] : seq) {
      const ts::Call& c = *cp;
      w.call = &c;
      const std::string& hn = c.hook->name;
      if (hn == "fc_update") {
        w.sync_ctrl(ctrl_of(c, false));
        FollowController want = ctrl_of(c, true);
        std::string no = ci.build(c, host.controller());
        if (!no.empty()) {
          unported["update: " + no]++;
          restarts++;
          host.controller() = w.ctrl_rec = want;
          continue;
        }
        const ts::Call& fs = fov.need(rec, w.outh.need(rec, c));
        sync_lens(lens_of(fs.pre_dump("lens")));
        host.update((c.pre_regs().r8 & 0xff) != 0, w);
        camtest::eq_words(chk[0], host.controller(), want, "ctrl", c.frame);
        w.ctrl_rec = want;
        lens_rec = lens_of(fs.post_dump("lens"));
        camtest::eq_words(chk[1], host.lensFov(), lens_rec, "fov", c.frame);
        // The recording has no mover dump after Output: replay Output on the recorded state as well.
        float l = lens_rec;
        FollowController_Output(want, camtest::load<Mat4>(w.pm.need(rec, w.outh.need(rec, c)).pre_dump("m")), l, mv_rec);
        continue;
      }
      bool a = hn == "mover_frame_a";
      auto fs = fov.n.all_inside(rec, c);
      if (a) {
        sync_mover(c, lens_of(fs.front().second->pre_dump("lens")));
        host.frameA(w);
      } else {
        sync_mover(c, w.step.need(rec, c).pre_regs().xmm_f(3));
        host.frameB(c.pre_regs().xmm_f(1), (c.pre_regs().r8 & 0xff) != 0, w);
      }
      if (w.missing) {
        restart(c, "late update inputs not recorded");
        continue;
      }
      w.position_done();
      mv_rec = camtest::load<FollowCameraMover>(c.post_dump("mv"));
      cam_rec = camtest::load<CamObj>(c.post_dump("cam"));
      if (!fs.empty()) lens_rec = lens_of(fs.back().second->post_dump("lens"));
      size_t k = a ? 2 : 5;
      camtest::eq_words(chk[k], host.mover(), mv_rec, "mv", c.frame);
      camtest::eq_words(chk[k + 1], host.matrix(), cam_rec.m, "cam", c.frame);
      camtest::eq_words(chk[k + 2], host.lensFov(), lens_rec, "fov", c.frame);
      if (!a) {
        in.check_mods(chk[8], c.frame);
        w.mods_done();
        if (w.have_coll_rec && in.coll.in(rec, *w.pos.in(rec, c)))
          camtest::eq_words(chk[9], host.collision(), w.coll_rec, "coll", c.frame);
      }
    }
    for (auto& [why, n] : unported) {
      std::printf("  %llu calls not ported (%s), counted as mismatches; state restarted from the recording\n",
                  (unsigned long long)n, why.c_str());
      chk[0].checked += n;
      chk[0].failed += n;
    }
    std::printf("  %zu calls, %llu restarts\n", seq.size(), (unsigned long long)restarts);
    report_where("controller", w.w_ctrl);
    report_where("mover", w_mv);
    report_where("collision", w.w_coll);
    report_where("modifiers", w.w_mods);
    report_where("lens FOV", w_lens);
    std::printf("  camera matrix changed outside the camera before %llu passes (not read by them)\n",
                (unsigned long long)cam_moved);
    for (size_t i = 0; i < chk.size(); i++) {
      chk[i].report();
      total[i].checked += chk[i].checked;
      total[i].failed += chk[i].failed;
      if (chk[i].failed) rc = 1;
    }
  }
  std::printf("== total\n");
  for (auto& t : total) t.report();
  return rc;
}
