// Closed-loop camera replay, the host camera's frame in MSM2's order: FollowController::Update 0xf7ee30 and
// Output 0xf7be60 (fc_update), then the mover passes FrameA 0x9999c0 and FrameB 0x999a50 (with the late update
// inside the position chain). The controller, the mover, the camera matrix, the lens FOV, the follow
// modifiers and the collision component are carried from call to call; engine reads are replayed from the
// recording (inputs.h). Words that code outside these calls changes between them (recorded pre-state !=
// last recorded post-state) are copied into the carried state and counted per field: that list is what the
// host has to write itself. The camera matrix is carried without them: something after FrameB perturbs it
// slightly each frame (shake), and the passes overwrite it without reading it. A pass on an unported path
// restarts the carried state from the recording.
#include <cstdio>
#include <map>
#include <string>

#include "inputs.h"

using namespace msm2;
using namespace msm2::camera;

namespace {

struct CamObj {
  Mat4 m;
  uint8_t rest[0x40];
};

// Words of `cur` whose recorded value changed outside the camera (rec_pre != rec_last) are taken from
// rec_pre. Returns the number of words copied; adds the word offsets to `where`.
template <class T>
size_t apply_ext(T& cur, const T& rec_pre, const T& rec_last, std::map<size_t, uint64_t>& where) {
  static_assert(sizeof(T) % 4 == 0);
  uint32_t c[sizeof(T) / 4], p[sizeof(T) / 4], l[sizeof(T) / 4];
  std::memcpy(c, &cur, sizeof(T));
  std::memcpy(p, &rec_pre, sizeof(T));
  std::memcpy(l, &rec_last, sizeof(T));
  size_t n = 0;
  for (size_t i = 0; i < sizeof(T) / 4; i++)
    if (p[i] != l[i]) c[i] = p[i], n++, where[i * 4]++;
  std::memcpy(&cur, c, sizeof(T));
  return n;
}

FollowController ctrl_of(const ts::Call& c, bool post) {
  auto k = camtest::load<FollowController>(post ? c.post_dump("ctrl") : c.pre_dump("ctrl"));
  uint64_t base = c.pre_regs().rcx;
  if (k.src) k.src -= base;
  if (k.module) k.module -= base;
  return k;
}

struct Carried {
  FollowController ctrl{}, ctrl_rec{};
  FollowCameraMover mv{}, mv_rec{};
  CamObj cam{}, cam_rec{};
  float lens = 0, lens_rec = 0;
  CameraCollision coll{}, coll_rec{};
  bool have_ctrl = false, have_mv = false, have_coll = false;
  std::map<uint64_t, std::vector<uint8_t>> mods, mods_rec;  // by component address
};

void report_where(const char* what, const std::map<size_t, uint64_t>& w) {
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
  const char* names[] = {"loop_ctrl", "loop_out_fov", "loop_a_mv", "loop_a_cam", "loop_a_fov", "loop_b_mv", "loop_b_cam",
                         "loop_b_mods", "loop_b_coll"};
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
    camtest::Hook input{rec, "mover_input"}, pos{rec, "mover_pos"}, step{rec, "mover_step"}, q{rec, "upd_q"},
        gyro_in{rec, "mover_gyro_in"}, fov{rec, "fov_set"}, outh{rec, "fc_out"}, pm{rec, "fc_pivot_m"},
        late{rec, "fc_late"};
    std::vector<ts::Checker> chk;
    for (auto* n : names) chk.push_back(ts::Checker{n});
    std::vector<std::pair<size_t, const ts::Call*>> seq;
    auto upd = camtest::calls_if(rec, "fc_update"), fa = rec.calls("mover_frame_a"), fb = rec.calls("mover_frame_b");
    for (auto* v : {&upd, &fa, &fb})
      for (auto& c : *v) seq.push_back({camtest::pre_index(rec, c), &c});
    std::sort(seq.begin(), seq.end());
    Carried s;
    std::map<size_t, uint64_t> w_ctrl, w_mv, w_coll, w_lens;
    uint64_t cam_moved = 0;
    std::map<std::string, uint64_t> unported;
    uint64_t restarts = 0;

    auto sync_ctrl = [&](const FollowController& pre) {
      if (s.have_ctrl) apply_ext(s.ctrl, pre, s.ctrl_rec, w_ctrl);
      else s.ctrl = pre, s.have_ctrl = true;
    };
    auto sync_lens = [&](float pre) {
      if (std::memcmp(&pre, &s.lens_rec, 4) != 0) s.lens = pre, w_lens[0]++;
    };
    // Mover pass pre-state: mover, camera matrix and lens FOV.
    auto sync_mover = [&](const ts::Call& c, float lens_pre) {
      auto mv = camtest::load<FollowCameraMover>(c.pre_dump("mv"));
      auto cam = camtest::load<CamObj>(c.pre_dump("cam"));
      if (s.have_mv) {
        apply_ext(s.mv, mv, s.mv_rec, w_mv);
        if (std::memcmp(&cam.m, &s.cam_rec.m, sizeof(Mat4))) cam_moved++;
        sync_lens(lens_pre);
      } else {
        s.mv = mv, s.cam = cam, s.lens = lens_pre, s.have_mv = true;
      }
    };
    auto late_ctrl = [&](MoverPosGame& g, const ts::Call& pass) {
      if (!g.hero) return;
      const ts::Call& l = late.need(rec, *pos.in(rec, pass));
      sync_ctrl(ctrl_of(l, false));
      g.hero = &s.ctrl;
    };
    auto late_done = [&](const ts::Call& pass) {
      if (const ts::Call* p = pos.in(rec, pass))
        if (const ts::Call* l = late.in(rec, *p)) s.ctrl_rec = ctrl_of(*l, true);
    };
    auto coll_sync = [&](MoverPosGame& g, const ts::Call& pass) {
      if (!g.coll) return;
      auto pre = *g.coll;
      if (s.have_coll) apply_ext(s.coll, pre, s.coll_rec, w_coll);
      else s.coll = pre, s.have_coll = true;
      g.coll = &s.coll;
      s.coll_rec = camtest::load<CameraCollision>(in.coll.in(rec, *pos.in(rec, pass))->post_dump("comp"));
    };
    auto restart_mover = [&](const ts::Call& c) {
      s.mv = s.mv_rec = camtest::load<FollowCameraMover>(c.post_dump("mv"));
      s.cam = s.cam_rec = camtest::load<CamObj>(c.post_dump("cam"));
      restarts++;
    };

    for (auto& [idx, cp] : seq) {
      const ts::Call& c = *cp;
      const char* hn = c.hook->name.c_str();
      if (!std::strcmp(hn, "fc_update")) {
        sync_ctrl(ctrl_of(c, false));
        FollowController want = ctrl_of(c, true);
        std::string no = ci.build(c, s.ctrl);
        if (!no.empty()) {
          unported["update: " + no]++;
          s.ctrl = s.ctrl_rec = want;
          restarts++;
          continue;
        }
        FollowControllerOut out;
        FollowController_Update(s.ctrl, (c.pre_regs().r8 & 0xff) != 0, ci.g, out);
        if (out.swing.aim.op == SwingCamAimOut::Create) s.ctrl.swingcam.h_120 = want.swingcam.h_120;
        camtest::eq_words(chk[0], s.ctrl, want, "ctrl", c.frame);
        s.ctrl_rec = want;
        const ts::Call* o = outh.in(rec, c);
        const ts::Call* fs = fov.in(rec, *o);
        sync_lens(ts::at<float>(fs->pre_dump("lens"), 0x74));
        Mat4 pivot = camtest::load<Mat4>(pm.in(rec, *o)->pre_dump("m"));
        FollowController_Output(s.ctrl, pivot, s.lens, s.mv);
        s.lens_rec = ts::at<float>(fs->post_dump("lens"), 0x74);
        camtest::eq_words(chk[1], s.lens, s.lens_rec, "fov", c.frame);
        // The recording has no mover dump after Output: replay Output on the recorded state as well.
        float lens_rec = s.lens_rec;
        FollowController_Output(want, pivot, lens_rec, s.mv_rec);
        continue;
      }
      bool a = !std::strcmp(hn, "mover_frame_a");
      auto fs = fov.n.all_inside(rec, c);
      if (a) {
        sync_mover(c, ts::at<float>(fs.front().second->pre_dump("lens"), 0x74));
        MoverFrameAGame g{};
        g.clk = ts::at<uint32_t>(c.pre_dump("clk"), 0);
        g.clkb = ts::at<uint32_t>(c.pre_dump("clkb"), 0);
        if (const ts::Call* k = q.in(rec, c)) g.cam_q = camtest::load<Quat>(k->pre_dump("q"));
        g.input = in.stick(*input.in(rec, c));
        g.gyro_setting = gyro_in.in(rec, c) != nullptr;
        g.pos = in.pos(*pos.in(rec, c));
        if (in.late_missing) {
          unported["late update inputs not recorded"]++;
          restart_mover(c);
          s.lens = s.lens_rec = ts::at<float>(fs.back().second->post_dump("lens"), 0x74);
          if (const ts::Call* b = in.blend.in(rec, *pos.in(rec, c))) s.ctrl_rec = ctrl_of(*b, true), s.ctrl = s.ctrl_rec;
          continue;
        }
        late_ctrl(g.pos, c);
        FollowCameraMover_FrameA(s.mv, s.cam.m, s.lens, g);
        late_done(c);
        s.mv_rec = camtest::load<FollowCameraMover>(c.post_dump("mv"));
        s.cam_rec = camtest::load<CamObj>(c.post_dump("cam"));
        s.lens_rec = ts::at<float>(fs.back().second->post_dump("lens"), 0x74);
        camtest::eq_words(chk[2], s.mv, s.mv_rec, "mv", c.frame);
        camtest::eq_words(chk[3], s.cam.m, s.cam_rec.m, "cam", c.frame);
        camtest::eq_words(chk[4], s.lens, s.lens_rec, "fov", c.frame);
        continue;
      }
      const ts::Call* st = step.in(rec, c);
      sync_mover(c, st->pre_regs().xmm_f(3));
      bool collide = (c.pre_regs().r8 & 0xff) != 0;
      MoverFrameBGame g{};
      g.step = in.step(*st, s.mv);
      g.pos = in.pos(*pos.in(rec, c));
      if (in.late_missing) {
        unported["late update inputs not recorded"]++;
        restart_mover(c);
        if (const ts::Call* b = in.blend.in(rec, *pos.in(rec, c))) s.ctrl_rec = ctrl_of(*b, true), s.ctrl = s.ctrl_rec;
        continue;
      }
      // Follow modifiers: carried by component address.
      for (size_t i = 0; i < in.mod_calls.size(); i++) {
        const ts::Call* mc = in.mod_calls[i];
        uint64_t key = mc->pre_regs().rcx;
        auto pre = mc->pre_dump("mod");
        auto put = [&](auto& m) {
          using M = std::remove_reference_t<decltype(m)>;
          auto it = s.mods.find(key);
          if (it == s.mods.end()) return;
          M cur, rp, rl;
          std::memcpy(&cur, it->second.data(), sizeof(M));
          std::memcpy(&rp, pre.data(), sizeof(M));
          std::memcpy(&rl, s.mods_rec[key].data(), sizeof(M));
          std::map<size_t, uint64_t> wm;
          apply_ext(cur, rp, rl, wm);
          m = cur;
        };
        if (auto* f = dynamic_cast<camtest::PortFollower*>(g.step.mod_list[i])) put(f->m);
        else if (auto* t = dynamic_cast<camtest::PortTF*>(g.step.mod_list[i])) put(t->m);
        else put(static_cast<camtest::PortSettle*>(g.step.mod_list[i])->m);
      }
      late_ctrl(g.pos, c);
      coll_sync(g.pos, c);
      FollowCameraMover_FrameB(s.mv, c.pre_regs().xmm_f(1), collide, s.cam.m, s.lens, g);
      late_done(c);
      s.mv_rec = camtest::load<FollowCameraMover>(c.post_dump("mv"));
      s.cam_rec = camtest::load<CamObj>(c.post_dump("cam"));
      if (!fs.empty()) s.lens_rec = ts::at<float>(fs.back().second->post_dump("lens"), 0x74);
      camtest::eq_words(chk[5], s.mv, s.mv_rec, "mv", c.frame);
      camtest::eq_words(chk[6], s.cam.m, s.cam_rec.m, "cam", c.frame);
      in.check_mods(chk[7], c.frame);
      for (size_t i = 0; i < in.mod_calls.size(); i++) {
        const ts::Call* mc = in.mod_calls[i];
        uint64_t key = mc->pre_regs().rcx;
        auto post = mc->post_dump("mod");
        auto keep = [&](const auto& m) {
          s.mods[key].assign(reinterpret_cast<const uint8_t*>(&m), reinterpret_cast<const uint8_t*>(&m) + sizeof(m));
          s.mods_rec[key].assign(post.begin(), post.begin() + sizeof(m));
        };
        if (auto* f = dynamic_cast<camtest::PortFollower*>(g.step.mod_list[i])) keep(f->m);
        else if (auto* t = dynamic_cast<camtest::PortTF*>(g.step.mod_list[i])) keep(t->m);
        else keep(static_cast<camtest::PortSettle*>(g.step.mod_list[i])->m);
      }
      if (g.pos.coll) camtest::eq_words(chk[8], s.coll, s.coll_rec, "coll", c.frame);
    }
    for (auto& [w, n] : unported) {
      std::printf("  %llu passes not ported (%s), counted as mismatches; state restarted from the recording\n",
                  (unsigned long long)n, w.c_str());
      chk[0].checked += n;
      chk[0].failed += n;
    }
    std::printf("  %zu passes, %llu restarts\n", seq.size(), (unsigned long long)restarts);
    report_where("controller", w_ctrl);
    report_where("mover", w_mv);
    std::printf("  camera matrix changed outside the camera before %llu passes (not read by them)\n",
                (unsigned long long)cam_moved);
    report_where("collision", w_coll);
    report_where("lens FOV", w_lens);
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
