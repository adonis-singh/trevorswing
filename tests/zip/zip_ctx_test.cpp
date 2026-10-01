// Targeting context snapshot 0x11414b0, flag section: ContextFlagsPreAim / ContextFlagsPostAim from the recorded
// inputs (macro state, mover +0x716, tracker fields, the button, HTM, component and tracker-state queries it makes)
// against the recorded +0x214..+0x249 and +0x1503f, and the component values +0x1dc..+0x1ff (with a component their
// inputs are the recorded values, so only the defaults without one are a check).
#include "msm2/zip_target.h"
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"zip_ctx"};
  uint64_t n = 0, n246 = 0, n243 = 0, n235 = 0, n1503f = 0, nSwing = 0, nJump = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, chk);
    auto rec = ts::Recording::load(dir, {"fn_1138620", "fn_f2fcd0", "zip_ctx", "zip_ctx_387d0", "zip_ctx_389b0",
                                         "zip_ctx_btn", "zip_ctx_comp", "zip_ctx_comp2"});
    if (!rec.hook_by_name("zip_ctx")) continue;
    auto buttons = rec.calls("zip_ctx_btn"), q387 = rec.calls("zip_ctx_387d0"), q389 = rec.calls("zip_ctx_389b0");
    auto q620 = rec.calls("fn_1138620"), comps = rec.calls("zip_ctx_comp"), comps2 = rec.calls("zip_ctx_comp2");
    auto states = rec.calls("fn_f2fcd0");
    auto in_range = [&](const std::vector<ts::Call>& v, const ts::Call& c, uint64_t lo, uint64_t hi) {
      std::vector<const ts::Call*> k;
      for (auto* x : zt::inner_all(rec, v, c)) {
        const uint64_t r = zt::ret_rva(rec, *x);
        if (r >= lo && r < hi) k.push_back(x);
      }
      return k;
    };
    auto al = [](const ts::Call* c) { return (c->post_regs().rax & 0xff) != 0; };
    for (auto& c : rec.calls("zip_ctx")) {
      ContextInputs in{};
      in.macro = ts::at<uint32_t>(c.pre_dump("macro"), 0);
      in.mover_716 = c.pre_dump("m716")[0];
      in.htm = ts::at<uint64_t>(c.pre_dump("htm"), 0) != 0;
      if (in.htm) {
        const ts::Call* a = zt::inner(rec, q387, c);
        const ts::Call* b = zt::inner(rec, q389, c);
        const ts::Call* d = zt::inner(rec, q620, c);
        if (!a || !b || !d) __builtin_trap();
        in.htm_387d0 = al(a), in.htm_389b0 = al(b), in.htm_38620 = al(d);
      }
      for (auto* b : in_range(buttons, c, 0x1141fce, 0x11421f2)) {
        const uint32_t action = (uint32_t)b->pre_regs().rdx;
        if (action == 0xcd07a28) in.rt_down = al(b);
        else if (action == 0x514d1888) in.lt_down = al(b);
        else __builtin_trap();
      }
      in.tracker_76f = c.pre_dump("t76f")[0];
      const float t314 = ts::at<float>(c.pre_dump("t314"), 0);
      in.aim_assist = (c.pre_dump("t770")[0] & 0x18) || !(FloatFromBits(0x38d1b717u) >= t314);
      const ts::Dump* v68 = zt::raw(rec, c.pre, "c128v");
      in.cam_68 = ts::at<uint64_t>(c.pre_dump("c128"), 0) != 0 && v68 && ts::at<uint32_t>(v68->data, 0) != 0;
      std::memcpy(in.tracker_104, c.pre_dump("trk104").data(), sizeof in.tracker_104);
      std::vector<const ts::Call*> found = in_range(comps, c, 0x1142206, 0x1142402);
      for (auto* x : in_range(comps2, c, 0x1142206, 0x1142402)) found.push_back(x);
      if (found.size() != 3) __builtin_trap();
      for (auto* x : found) {
        const uint64_t cls = x->pre_regs().rdx - rec.image_base;
        const bool has = x->post_regs().rax != 0;
        if (cls == 0xb24b850) in.comp_b24b850 = has;
        else if (cls == 0xb247140) in.comp_b247140 = has;
        else if (cls == 0xb242f10) in.comp_b242f10 = has;
        else __builtin_trap();
      }
      if (in.comp_b247140) {
        auto st = in_range(states, c, 0x114234a, 0x11423be);
        if (st.empty()) __builtin_trap();
        in.tracker_state = (uint32_t)st[0]->post_regs().rax;
      }
      auto head = c.post_dump("head");
      if (in.comp_b24b850) {
        in.swing_attach = ts::at<Vec3>(head, 0x1dc - 0x54);
        in.swing_tan = ts::at<Vec3>(head, 0x1e8 - 0x54);
        in.swing_floor = ts::at<float>(head, 0x1f4 - 0x54);
      }
      if (in.comp_b247140) {
        in.jump_gravity = ts::at<float>(head, 0x1f8 - 0x54);
        in.jump_gravity_target = ts::at<float>(head, 0x1fc - 0x54);
      }

      TargetingCtx t{};
      TargetingFlags fl{};
      uint8_t* raw = reinterpret_cast<uint8_t*>(&t);
      std::memcpy(raw + (0x214 - 0x40), c.pre_dump("ctx").data(), 0x38);
      std::memcpy(&t.hero, c.post_dump("hero").data(), sizeof t.hero);
      ContextFlagsPreAim(t, fl, in);
      ContextFlagsPostAim(t, in);

      auto want = c.post_dump("ctx");
      chk.eq_bytes({raw + (0x234 - 0x40), 0x16}, want.subspan(0x234 - 0x214, 0x16), "flags", c.frame);
      if (!t.f237) chk.eq_bytes({raw + (0x214 - 0x40), 0x18}, want.subspan(0, 0x18), "plane", c.frame);
      chk.eq_u32(fl.f1503f, c.post_dump("f3f")[0], "+0x1503f", c.frame);
      chk.eq_bytes({raw + (0x1dc - 0x40), 0x24}, head.subspan(0x1dc - 0x54, 0x24), "+0x1dc component values",
                   c.frame);
      n++;
      nSwing += in.comp_b24b850, nJump += in.comp_b247140;
      n246 += t.f246, n243 += t.f243, n235 += t.f235, n1503f += fl.f1503f;
    }
  }
  std::printf("context snapshots: %llu (%llu with +0x246, %llu +0x243, %llu +0x235, %llu +0x1503f; %llu with the "
              "swing component, %llu the jump component)\n",
              (unsigned long long)n, (unsigned long long)n246, (unsigned long long)n243, (unsigned long long)n235,
              (unsigned long long)n1503f, (unsigned long long)nSwing, (unsigned long long)nJump);
  return chk.report();
}
