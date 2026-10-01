// HostCamera (gta/plugin/src/msm2host/camera.cpp) over a recorded CameraWorld, closed loop: the controller,
// mover, camera matrix, lens FOV, collision component and Follower (in the host camera) and the other follow
// modifiers (in the world, by component address) are carried through every fc_update / mover_frame_a /
// mover_frame_b call of the session in recording order, with the recorded HeroCameraManager API calls the host
// implements (swing_camturn 0x1060cd0) applied in between; engine reads are replayed (tests/camera/inputs.h).
// Before each call, words where the carried state differs from the recorded pre-state are counted per field and
// copied in: that list is what the host does not write yet (docs/re/swing-camera.md "Host camera"). After each
// call the state is compared with the recorded post-state. The camera matrix is carried without that copy:
// the camera effects perturb it after each pass, and the passes overwrite it without reading it. A call on an
// unported path restarts the carried state from the recording and counts as a mismatch.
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

// Words of `cur` that differ from the recorded pre-state are counted and taken from it.
void sync(void* cur, const void* rec_pre, size_t n, Where& where) {
  auto* c = static_cast<uint8_t*>(cur);
  auto* p = static_cast<const uint8_t*>(rec_pre);
  for (size_t o = 0; o + 4 <= n; o += 4)
    if (std::memcmp(c + o, p + o, 4)) std::memcpy(c + o, p + o, 4), where[o]++;
}
template <class T>
void sync(T& cur, const T& rec_pre, Where& where) {
  sync(&cur, &rec_pre, sizeof(T), where);
}

FollowController ctrl_of(const ts::Call& c, bool post) {
  auto k = camtest::load<FollowController>(post ? c.post_dump("ctrl") : c.pre_dump("ctrl"));
  uint64_t base = c.pre_regs().rcx;
  if (k.src) k.src -= base;
  if (k.module) k.module -= base;
  return k;
}

float lens_of(std::span<const uint8_t> d) { return ts::at<float>(d, 0x74); }

std::span<uint8_t> mod_bytes(FollowModifier* f) {
  if (auto* p = dynamic_cast<camtest::PortTF*>(f)) return {reinterpret_cast<uint8_t*>(&p->m), sizeof(p->m)};
  auto* s = static_cast<camtest::PortSettle*>(f);
  return {reinterpret_cast<uint8_t*>(&s->m), sizeof(s->m)};
}

struct RecordedWorld final : msm2host::CameraWorld {
  const ts::Recording& rec;
  camtest::CtrlInputs& ci;
  camtest::MoverInputs& in;
  camtest::Hook input{rec, "mover_input"}, pos{rec, "mover_pos"}, step{rec, "mover_step"}, q{rec, "upd_q"},
      gyro_in{rec, "mover_gyro_in"}, outh{rec, "fc_out"}, pm{rec, "fc_pivot_m"}, late{rec, "fc_late"},
      swingcam{rec, "swingcam"};
  HostCamera* host = nullptr;
  const ts::Call* call = nullptr;  // the recorded call being replayed
  bool missing = false;            // its late update inputs are not recorded
  uint64_t follower_key = 0;       // component address of the host's Follower
  uint64_t follower_new = 0;       // Follower components seen (setFollower)
  std::vector<FollowModifier*> list;
  std::map<uint64_t, std::vector<uint8_t>> mods;  // other follow modifiers by component address
  Where w_ctrl, w_coll, w_fol, w_mods;

  RecordedWorld(const ts::Recording& r, camtest::CtrlInputs& c, camtest::MoverInputs& i) : rec(r), ci(c), in(i) {}

  double time() override { return ts::at<double>(swingcam.need(rec, *call).pre_dump("time"), 0); }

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
    if (g.hero) sync(host->controller(), ctrl_of(late.need(rec, p), false), w_ctrl);
    if (g.coll) sync(host->collision(), *g.coll, w_coll);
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
    list.assign(g.step.mod_list, g.step.mod_list + g.step.n_mods);
    for (size_t i = 0; i < list.size(); i++) {
      uint64_t key = in.mod_calls[i]->pre_regs().rcx;
      if (auto* f = dynamic_cast<camtest::PortFollower*>(list[i])) {
        if (key != follower_key) host->setFollower(f->m), follower_key = key, follower_new++;
        msm2host::HostFollower& h = *host->follower();
        sync(h.m, f->m, w_fol);
        h.g = f->g;
        h.tg = f->tg;
        list[i] = &h;
        continue;
      }
      auto bytes = mod_bytes(list[i]);
      auto it = mods.find(key);
      if (it != mods.end()) {
        std::vector<uint8_t> pre(bytes.begin(), bytes.end());
        std::memcpy(bytes.data(), it->second.data(), bytes.size());
        sync(bytes.data(), pre.data(), bytes.size(), w_mods);
      }
    }
    g.step.mod_list = list.data();
  }

  void mods_done(ts::Checker& chk, uint64_t frame) {
    for (size_t i = 0; i < list.size(); i++) {
      auto post = in.mod_calls[i]->post_dump("mod");
      if (auto* h = dynamic_cast<msm2host::HostFollower*>(list[i])) {
        camtest::eq_words(chk, h->m, camtest::load<FollowModFollower>(post), "follower", frame);
        continue;
      }
      auto bytes = mod_bytes(list[i]);
      chk.checked++;
      if (std::memcmp(bytes.data(), post.data(), bytes.size())) {
        if (chk.failed < 20) std::printf("  %s frame %llu: modifier %zu differs\n", chk.name.c_str(), (unsigned long long)frame, i);
        chk.failed++;
      }
      mods[in.mod_calls[i]->pre_regs().rcx].assign(bytes.begin(), bytes.end());
    }
  }
};

void report_where(const char* what, const Where& w) {
  if (w.empty()) return;
  std::printf("  not written by the host: %s (offset: calls):", what);
  for (auto& [o, n] : w) std::printf(" %zx:%llu", o, (unsigned long long)n);
  std::printf("\n");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  std::string curves = std::string(argv[1]) + "/../msm2/configs/configs/followcamerastickconfig";
  const char* names[] = {"host_ctrl",  "host_out_fov", "host_a_mv",   "host_a_cam",  "host_a_fov", "host_b_mv",
                         "host_b_cam", "host_b_fov",   "host_b_mods", "host_b_coll", "host_camq",  "host_follow_active"};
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
    camtest::Hook fov{rec, "fov_set"}, sc_pitch{rec, "swingcam_pitch"}, follow{rec, "cam_follow_active"},
        camq{rec, "swingcam_camq"};
    std::vector<ts::Checker> chk;
    for (auto* n : names) chk.push_back(ts::Checker{n});

    std::vector<std::pair<size_t, const ts::Call*>> seq;
    auto upd = rec.calls("fc_update"), fa = rec.calls("mover_frame_a"), fb = rec.calls("mover_frame_b"),
         turn = rec.calls("swing_camturn");
    for (auto* v : {&upd, &fa, &fb, &turn})
      for (auto& c : *v) seq.push_back({camtest::pre_index(rec, c), &c});
    std::sort(seq.begin(), seq.end());

    // Starting state: the first recorded pre-states.
    HostCamera host(ctrl_of(upd.front(), false), camtest::load<FollowCameraMover>(fa.front().pre_dump("mv")),
                    camtest::load<CamObj>(fa.front().pre_dump("cam")).m,
                    lens_of(fov.need(rec, w.outh.need(rec, upd.front())).pre_dump("lens")), CameraCollision{});
    w.host = &host;
    Where w_mv, w_lens;
    uint64_t cam_moved = 0, restarts = 0;
    Mat4 cam_rec = host.matrix();
    std::map<std::string, uint64_t> unported;

    auto sync_lens = [&](float pre) {
      if (std::memcmp(&pre, &host.lensState(), 4)) host.lensState() = pre, w_lens[0]++;
    };
    auto sync_mover = [&](const ts::Call& c, float lens_pre) {
      sync(host.mover(), camtest::load<FollowCameraMover>(c.pre_dump("mv")), w_mv);
      CamObj cam = camtest::load<CamObj>(c.pre_dump("cam"));
      if (std::memcmp(&cam.m, &cam_rec, sizeof(Mat4))) cam_moved++;
      sync_lens(lens_pre);
    };
    auto restart = [&](const ts::Call& c, const char* why) {
      unported[why]++;
      restarts++;
      host.mover() = camtest::load<FollowCameraMover>(c.post_dump("mv"));
      host.matrixState() = cam_rec = camtest::load<CamObj>(c.post_dump("cam")).m;
      auto fs = fov.n.all_inside(rec, c);
      if (!fs.empty()) host.lensState() = lens_of(fs.back().second->post_dump("lens"));
      const ts::Call* p = w.pos.in(rec, c);
      if (const ts::Call* b = in.blend.in(rec, *p)) host.controller() = ctrl_of(*b, true);
    };

    for (auto& [idx, cp] : seq) {
      const ts::Call& c = *cp;
      w.call = &c;
      const std::string& hn = c.hook->name;
      if (hn == "swing_camturn") {
        host.followerRoll(c.pre_regs().xmm_f(1), c.pre_regs().xmm_f(2));
        continue;
      }
      if (hn == "fc_update") {
        sync(host.controller(), ctrl_of(c, false), w.w_ctrl);
        FollowController want = ctrl_of(c, true);
        std::string no = ci.build(c, host.controller());
        if (!no.empty()) {
          unported["update: " + no]++;
          restarts++;
          host.controller() = want;
          continue;
        }
        // The Follower reads of SwingCam against the recorded results.
        const ts::Call& sc = w.swingcam.need(rec, c);
        if (msm2host::HostFollower* f = host.follower(); f && (sc.pre_regs().r8 & 0xff)) {
          double t = w.time();
          if (const ts::Call* fa2 = follow.in(rec, sc_pitch.need(rec, sc)))
            camtest::eq_words(chk[11], uint32_t(FollowModifierFollower_Idle(f->m, t)),
                              uint32_t(fa2->post_regs().rax & 0xff), "follow_active", c.frame);
          FollowModFollower d = f->m;
          if (SwingCam p = camtest::load<SwingCam>(sc.post_dump("m")); !p.dive_prev && p.dive)
            FollowModifierFollower_ClearInputTime(d);
          camtest::eq_words(chk[10], FollowModifierFollower_SinceInput(d, t), camq.need(rec, sc).pre_regs().xmm_f(0), "cam_q", c.frame);
        }
        const ts::Call& fs = fov.need(rec, w.outh.need(rec, c));
        sync_lens(lens_of(fs.pre_dump("lens")));
        host.update((c.pre_regs().r8 & 0xff) != 0, w);
        camtest::eq_words(chk[0], host.controller(), want, "ctrl", c.frame);
        camtest::eq_words(chk[1], host.lensFov(), lens_of(fs.post_dump("lens")), "fov", c.frame);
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
      cam_rec = camtest::load<CamObj>(c.post_dump("cam")).m;
      size_t k = a ? 2 : 5;
      camtest::eq_words(chk[k], host.mover(), camtest::load<FollowCameraMover>(c.post_dump("mv")), "mv", c.frame);
      camtest::eq_words(chk[k + 1], host.matrix(), cam_rec, "cam", c.frame);
      if (!fs.empty()) camtest::eq_words(chk[k + 2], host.lensFov(), lens_of(fs.back().second->post_dump("lens")), "fov", c.frame);
      if (!a) {
        w.mods_done(chk[8], c.frame);
        if (const ts::Call* cc = in.coll.in(rec, *w.pos.in(rec, c)))
          camtest::eq_words(chk[9], host.collision(), camtest::load<CameraCollision>(cc->post_dump("comp")), "coll", c.frame);
      }
    }
    for (auto& [why, n] : unported) {
      std::printf("  %llu calls not ported (%s), counted as mismatches; state restarted from the recording\n",
                  (unsigned long long)n, why.c_str());
      chk[0].checked += n;
      chk[0].failed += n;
    }
    std::printf("  %zu calls, %llu restarts, %llu Follower components\n", seq.size(), (unsigned long long)restarts,
                (unsigned long long)w.follower_new);
    report_where("controller", w.w_ctrl);
    report_where("mover", w_mv);
    report_where("collision", w.w_coll);
    report_where("Follower", w.w_fol);
    report_where("other modifiers", w.w_mods);
    report_where("lens FOV", w_lens);
    std::printf("  camera matrix changed outside the camera before %llu passes (not read by them)\n",
                (unsigned long long)cam_moved);
    for (size_t i = 0; i < chk.size(); i++) {
      if (i >= 10 && !chk[i].checked) continue;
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
