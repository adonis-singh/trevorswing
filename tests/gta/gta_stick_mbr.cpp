// Stick -> desired MBR 0x18c1b90 (hook stick_mbr, gta-re/hook/specs/stickmbr.spec). Inputs from the stick_mbr pre
// dumps, the stick from the CControl the recorded control getter call (sm_1b806f0) returned; the sub-calls the port makes are answered from the sm_* calls recorded between stick_mbr pre and post, in
// order, and must match them one to one. Compared bit for bit: task+0x98 and task+0xa0 after the call, and xmm2 of
// the mbr_set call (mbr.spec) with out = ped+0x58c in the same bracket when it was recorded (max_calls_per_frame).
#include <algorithm>
#include <deque>

#include "gta/input.h"
#include "gta/stick_mbr.h"
#include "gta_common.h"

namespace {

struct Sub {
  size_t index;  // position of the pre record in the recording
  const char* what;
  const ts::Call* call;
};

// Answers the port's sub-calls from the recorded ones.
struct Replay : gta::StickMbrCalls {
  std::deque<Sub> subs;
  std::vector<std::string> made;
  bool mismatch = false;

  const ts::Call* next(const char* what) {
    made.push_back(what);
    if (subs.empty() || std::string(subs.front().what) != what) {
      mismatch = true;
      return nullptr;
    }
    const ts::Call* c = subs.front().call;
    subs.pop_front();
    return c;
  }
  bool al(const char* what) {
    auto* c = next(what);
    return c && (c->post_regs().rax & 0xff) != 0;
  }
  bool Call1b5f3d0() override { return al("1b5f3d0"); }
  bool Calld694a0() override { return al("d694a0"); }
  bool Call1b6bff0() override { return al("1b6bff0"); }
  float Calld82b60(int kind) override {
    auto* c = next(kind == 3 ? "d82b60/3" : "d82b60/0");
    return c ? c->post_regs().xmm_f(0) : 0.0f;
  }
  bool Call1b83300() override { return al("1b83300"); }
};

}  // namespace

int main(int argc, char** argv) {
  gtatest::Coverage cov;
  const gta::ReadOptions stick_opts{0.33f, 0};
  int rc = gtatest::run("stick_mbr", "stick_mbr", argc, argv, [&](const ts::Recording& rec, ts::Checker& chk) {
    auto index = [&](const ts::Call& c) { return (size_t)(c.pre - rec.records.data()); };
    auto sticks = rec.calls("stick_mbr");
    std::vector<Sub> subs;
    std::vector<std::pair<std::string, std::vector<ts::Call>>> by_hook;
    for (const char* h : {"sm_1b5f3d0", "sm_d694a0", "sm_1b6bff0", "sm_d82b60", "sm_1b83300", "mbr_set"})
      by_hook.push_back({h, rec.calls(h)});
    for (auto& [h, calls] : by_hook)
      for (auto& c : calls) {
        const char* what = h == "sm_1b5f3d0" ? "1b5f3d0" : h == "sm_d694a0" ? "d694a0" : h == "sm_1b6bff0" ? "1b6bff0"
                           : h == "mbr_set" ? "mbr_set" : nullptr;
        if (h == "sm_d82b60")
          what = ts::at<uint64_t>(c.pre_dump("ret"), 0) - rec.image_base == 0x18c1d7f ? "d82b60/3" : "d82b60/0";
        if (h == "sm_1b83300") {
          what = "1b83300";
          cov.add(ts::at<uint64_t>(c.pre_dump("ret"), 0) - rec.image_base == 0x18c2617 ? "1b83300_walk_site"
                                                                                       : "1b83300_start_site");
        }
        subs.push_back({index(c), what, &c});
      }
    std::sort(subs.begin(), subs.end(), [](const Sub& a, const Sub& b) { return a.index < b.index; });
    auto controls = rec.calls("sm_1b806f0");

    for (auto& s : sticks) {
      size_t lo = index(s), hi = (size_t)(s.post - rec.records.data());
      auto task = s.pre_dump("task");
      auto p530 = s.pre_dump("ped_530");
      auto p1090 = s.pre_dump("ped_1090");
      auto p1470 = s.pre_dump("ped_1470");
      auto pec0 = s.pre_dump("pi_ec0");
      auto p1050 = s.pre_dump("pi_1050");
      auto g387 = s.pre_dump("g_29387c8");
      uint64_t ped = gtatest::dump_if_read(s, 0, "ped_530")->addr - 0x530;

      auto ctl = std::find_if(controls.begin(), controls.end(), [&](const ts::Call& c) {
        return index(c) > lo && index(c) < hi && c.pre->tid == s.pre->tid;
      });
      if (ctl == controls.end()) {
        std::fprintf(stderr, "frame %llu: no control getter call\n", (unsigned long long)s.frame);
        std::abort();
      }
      uint64_t control = ctl->post_regs().rax - rec.image_base;
      if (control != 0x3d7ec30 && control != 0x3da71f8) {
        std::fprintf(stderr, "frame %llu: control %llx\n", (unsigned long long)s.frame, (unsigned long long)control);
        std::abort();
      }
      std::string c = control == 0x3d7ec30 ? "ctl0" : "ctl1";
      gta::IoValue lr, ud;
      std::memcpy(&lr, s.pre_dump(c + "_lr").data(), sizeof lr);
      std::memcpy(&ud, s.pre_dump(c + "_ud").data(), sizeof ud);
      gta::StickMbrIn in{};
      in.stick_x = gta::IoValue_GetNorm(lr, stick_opts);
      in.stick_y = gta::IoValue_GetNorm(ud, stick_opts);
      in.keyboard = ts::at<int32_t>(s.pre_dump(c + "_mode"), 0) == -4;
      auto* anim = gtatest::dump_if_read(s, 0, "anim_flags");
      in.has_anim_flags = anim != nullptr;
      in.anim_flags = anim ? ts::at<uint32_t>(anim->data, 0) : 0;
      in.cur_mbr_x = ts::at<float>(p530, 0x584 - 0x530);
      in.cur_mbr_y = ts::at<float>(p530, 0x588 - 0x530);
      in.des_mbr_x = ts::at<float>(p530, 0x58c - 0x530);
      in.des_mbr_y = ts::at<float>(p530, 0x590 - 0x530);
      in.ped_5e0 = ts::at<uint32_t>(p530, 0x5e0 - 0x530);
      in.ped_622 = ts::at<uint8_t>(p530, 0x622 - 0x530);
      in.ped_1098 = ts::at<uint32_t>(p1090, 8);
      in.ped_147c = ts::at<uint8_t>(p1470, 0xc);
      in.ped_14cb = ts::at<uint8_t>(p1470, 0x5b);
      in.ped_14d0 = ts::at<uint8_t>(p1470, 0x60);
      in.task_a0 = ts::at<uint8_t>(task, 0xa0);
      in.task_b4 = ts::at<float>(task, 0xb4);
      in.pi_1054 = ts::at<uint8_t>(p1050, 4);
      in.pi_1057 = ts::at<uint8_t>(p1050, 7);
      in.pi_1060 = ts::at<uint8_t>(p1050, 0x10);
      in.pi_ec0 = ts::at<float>(pec0, 0);
      in.pi_ec8 = ts::at<float>(pec0, 8);
      in.pi_ecc = ts::at<float>(pec0, 0xc);
      in.g_47cf780 = ts::at<uint8_t>(s.pre_dump("g_47cf780"), 0) != 0;
      auto* g8eb = gtatest::dump_if_read(s, 0, "g_15f0d0_8eb");
      in.g_15f0d0_8eb = g8eb && ts::at<uint8_t>(g8eb->data, 0) != 0;
      in.g_54eae0 = ts::at<uint32_t>(s.pre_dump("g_3dea828"), 0) != 0 || (ts::at<uint8_t>(s.pre_dump("g_3de4a94"), 0) & 1);
      in.g_d878c0 = ts::at<uint8_t>(s.pre_dump("g_29cb211"), 0) != 0 && ts::at<uint32_t>(s.pre_dump("g_3dfc2a8"), 0) == 1;
      in.walk = ts::at<float>(g387, 0);
      in.run = ts::at<float>(g387, 4);
      in.sprint = ts::at<float>(g387, 8);
      in.start_min = ts::at<float>(g387, 0x10);

      Replay replay;
      const ts::Call* mbr_set = nullptr;
      auto it = std::lower_bound(subs.begin(), subs.end(), lo, [](const Sub& a, size_t i) { return a.index < i; });
      for (; it != subs.end() && it->index < hi; ++it) {
        if (it->call->pre->tid != s.pre->tid) continue;
        if (std::string(it->what) == "mbr_set") {
          if (it->call->pre_regs().rdx == ped + 0x58c) mbr_set = it->call;
        } else {
          replay.subs.push_back(*it);
        }
      }
      size_t recorded_subs = replay.subs.size();

      gta::StickMbrOut out = gta::StickToDesiredMbr(in, replay);

      auto post = s.post_dump("task");
      bool ok = chk.eq_u32(!replay.mismatch && replay.subs.empty(), 1, "sub-call sequence", s.frame);
      ok = chk.eq_u32(gtatest::bits(out.mbr), ts::at<uint32_t>(post, 0x98), "task+0x98", s.frame) && ok;
      ok = chk.eq_u32(out.task_a0, ts::at<uint8_t>(post, 0xa0), "task+0xa0", s.frame) && ok;
      if (mbr_set) ok = chk.eq_u32(gtatest::bits(out.mbr), mbr_set->pre_regs().xmm_u(2), "mbr_set xmm2", s.frame) && ok;
      if (!ok && chk.failed <= 20) {
        std::printf("    stick %.9g %.9g kb %d anim %d:%x pi1060 %x ec0 %g ec8 %g ecc %g 1057 %x b4 %g a0 %d -> mbr %.9g a0 %d"
                    " want %.9g %d; subs recorded %zu:",
                    in.stick_x, in.stick_y, in.keyboard, in.has_anim_flags, in.anim_flags, in.pi_1060, in.pi_ec0,
                    in.pi_ec8, in.pi_ecc, in.pi_1057, in.task_b4, in.task_a0, out.mbr, out.task_a0,
                    ts::at<float>(post, 0x98), ts::at<uint8_t>(post, 0xa0), recorded_subs);
        for (auto& m : replay.made) std::printf(" %s", m.c_str());
        std::printf("\n");
      }

      std::string path;
      for (auto& m : replay.made) path += (path.empty() ? "" : "+") + m;
      cov.add(path);
      cov.add(out.mbr == 0.0f ? "mbr_zero" : out.mbr < 1.0f ? "mbr_walk_partial" : out.mbr == 1.0f ? "mbr_walk" :
              out.mbr < 2.0f ? "mbr_walk_run" : out.mbr == 2.0f ? "mbr_run" : out.mbr < 3.0f ? "mbr_run_sprint" :
              "mbr_sprint");
      if (in.pi_1060 & 1) cov.add("pi1060_hold");
      if (in.has_anim_flags) cov.add("anim_flags");
      if (in.g_d878c0) cov.add("vector");
      if (!mbr_set) cov.add("mbr_set_not_recorded");
    }
  });
  cov.print();
  return rc;
}
