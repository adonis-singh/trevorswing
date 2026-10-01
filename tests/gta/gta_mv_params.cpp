// Move-network parameters of the player's on-foot motion task (gta-re/hook/specs/mvparams.spec + mvcalc.spec).
// moving: per mv_moving call (0x190afe0), inputs from its pre dumps, mv_heading (0x18f1720 xmm0) and mv_d840 (task
// after 0x190d840) in its bracket; compared bit for bit with the SetFloat calls in the bracket (returns 0x190b1ec,
// 0x190b24a, 0x190b28a, 0x190b2e7, 0x190b30a) and task+0x228 / +0x278 and ped+0x1143 bit 6 after the call.
// rate: per mv_rate_in (state after 0x190d0f0), then on the same thread the optional 0xd7de60 result and the SetFloat
// calls returning to 0x190cfaa / 0x190cfc4.
#include <algorithm>
#include <map>

#include "gta/mv_params.h"
#include "gta_common.h"

namespace {

uint64_t ret_of(const ts::Recording& rec, const ts::Call& c) {
  return ts::at<uint64_t>(c.pre_dump("ret"), 0) - rec.image_base;
}

struct Ev {
  size_t index;
  int kind;  // 0 moving pre, 1 heading post, 2 d840 post, 3 float, 4 moving post, 5 rate_in post, 6 d7de60 post
  const ts::Call* call;
};

}  // namespace

int main(int argc, char** argv) {
  gtatest::Coverage cov;
  int rc = gtatest::run("mv_params", "mv_moving", argc, argv, [&](const ts::Recording& rec, ts::Checker& chk) {
    auto pre_i = [&](const ts::Call& c) { return (size_t)(c.pre - rec.records.data()); };
    auto post_i = [&](const ts::Call& c) { return (size_t)(c.post - rec.records.data()); };
    auto moving = rec.calls("mv_moving"), heading = rec.calls("mv_heading"), d840 = rec.calls("mv_d840"),
         floats = rec.calls("mv_float"), rate_in = rec.calls("mv_rate_in"), d7de60 = rec.calls("mv_d7de60");
    std::vector<Ev> ev;
    for (auto& c : moving) {
      ev.push_back({pre_i(c), 0, &c});
      ev.push_back({post_i(c), 4, &c});
    }
    for (auto& c : heading) ev.push_back({post_i(c), 1, &c});
    for (auto& c : d840) ev.push_back({post_i(c), 2, &c});
    for (auto& c : floats) ev.push_back({pre_i(c), 3, &c});
    for (auto& c : rate_in) ev.push_back({post_i(c), 5, &c});
    for (auto& c : d7de60) ev.push_back({post_i(c), 6, &c});
    std::sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.index < b.index; });

    struct Moving {
      const ts::Call* call = nullptr;
      const ts::Call* heading = nullptr;
      const ts::Call* d840 = nullptr;
      std::map<uint64_t, float> sent;
    };
    struct Rate {
      const ts::Call* in = nullptr;
      const ts::Call* d7de60 = nullptr;
      std::map<uint64_t, float> sent;
    };
    std::map<uint32_t, Moving> mv;  // by thread
    std::map<uint32_t, Rate> rt;

    auto check_moving = [&](Moving& m) {
      const ts::Call& s = *m.call;
      bool ok = chk.eq_u32(m.heading && m.d840, 1, "heading and 0x190d840 recorded", s.frame);
      if (!ok) return;
      auto task = m.d840->post_dump("task");
      auto p580 = s.pre_dump("ped_580");
      auto p1128 = s.pre_dump("ped_1128");
      gta::MovingParamsIn in{};
      in.heading = m.heading->post_regs().xmm_f(0);
      in.dt = ts::at<float>(s.pre_dump("g_dt"), 0);
      in.dt2 = ts::at<float>(s.pre_dump("g_dt2"), 0);
      in.ped_1128 = ts::at<uint8_t>(p1128, 0);
      in.ped_588 = ts::at<float>(p580, 0x8);
      in.ped_590 = ts::at<float>(p580, 0x10);
      in.ped_5a4 = ts::at<float>(p580, 0x24);
      in.task_220 = ts::at<float>(task, 0x220);
      in.task_228 = ts::at<float>(task, 0x228);
      in.task_278 = ts::at<float>(task, 0x278);
      in.task_2b2 = ts::at<uint8_t>(task, 0x2b2);
      auto out = gta::MovingParams(in);
      auto sent = [&](uint64_t ret, float want, const char* what) {
        auto it = m.sent.find(ret);
        bool o = chk.eq_u32(it != m.sent.end(), 1, what, s.frame);
        return (it != m.sent.end() && chk.eq_u32(gtatest::bits(want), gtatest::bits(it->second), what, s.frame)) && o;
      };
      ok = sent(0x190b1ec, out.straight, "id 0x47d4f60 (task+0x278)");
      ok = sent(0x190b24a, out.desired_direction, "DesiredDirection") && ok;
      ok = sent(0x190b28a, out.direction, "Direction") && ok;
      ok = sent(0x190b2e7, out.desired_speed, "desiredspeed") && ok;
      ok = chk.eq_u32(out.has_speed, m.sent.count(0x190b30a), "Speed sent", s.frame) && ok;
      if (out.has_speed) ok = sent(0x190b30a, out.speed, "Speed") && ok;
      auto post_task = s.post_dump("task");
      ok = chk.eq_u32(gtatest::bits(out.task_228), ts::at<uint32_t>(post_task, 0x228), "task+0x228", s.frame) && ok;
      ok = chk.eq_u32(gtatest::bits(out.straight), ts::at<uint32_t>(post_task, 0x278), "task+0x278", s.frame) && ok;
      bool bit_before = ts::at<uint8_t>(p1128, 0x1b) & 0x40, bit_after = ts::at<uint8_t>(s.post_dump("ped_1128"), 0x1b) & 0x40;
      ok = chk.eq_u32(bit_before || out.ped_1143_bit6, bit_after, "ped+0x1143 bit 6", s.frame) && ok;
      if (!ok && chk.failed <= 20)
        std::printf("    heading %.9g dt %.9g 220 %.9g 228 %.9g 278 %.9g 2b2 %x 588 %.9g 590 %.9g 5a4 %.9g\n", in.heading,
                    in.dt, in.task_220, in.task_228, in.task_278, in.task_2b2, in.ped_588, in.ped_590, in.ped_5a4);
      cov.add(in.task_2b2 & 0x40 ? "straight_held" : out.straight > in.task_278 ? "straight_rise"
              : out.straight < in.task_278 ? "straight_fall" : "straight_same");
      cov.add(out.desired_direction == 0.5f ? "heading_zero" : "heading_turn");
      cov.add(in.ped_590 == 0.0f ? "dspeed_zero" : in.ped_590 > in.ped_5a4 ? "dspeed_capped" : "dspeed_free");
      if (!out.has_speed) cov.add("speed_not_sent");
      if (out.ped_1143_bit6) cov.add("dt2");
    };

    auto check_rate = [&](Rate& r, float rate250) {
      const ts::Call& s = *r.in;
      auto task = s.post_dump("task");
      gta::ClipRateIn in{};
      in.ped_5e4 = ts::at<float>(s.post_dump("ped_5e0"), 4);
      in.has_10a8 = ts::at<uint64_t>(s.post_dump("ped_10a8"), 0) != 0;
      bool ok = chk.eq_u32(!in.has_10a8 || r.d7de60, 1, "0xd7de60 recorded", s.frame);
      if (in.has_10a8 && r.d7de60) in.d7de60 = r.d7de60->post_regs().xmm_f(0);
      in.task_24c = ts::at<float>(task, 0x24c);
      in.task_250 = ts::at<float>(task, 0x250);
      in.task_254 = ts::at<float>(task, 0x254);
      in.task_258 = ts::at<float>(task, 0x258);
      in.has_298 = ts::at<uint64_t>(task, 0x298) != 0;
      if (in.has_298) in.at_298 = ts::at<float>(s.post_dump("p298"), 0);
      auto out = gta::ClipRate(in);
      auto it = r.sent.find(0x190cfaa);
      ok = chk.eq_u32(it != r.sent.end(), 1, "rate sent", s.frame) && ok;
      if (it != r.sent.end()) ok = chk.eq_u32(gtatest::bits(out.rate), gtatest::bits(it->second), "rate 0x47d4ef0", s.frame) && ok;
      ok = chk.eq_u32(gtatest::bits(out.rate250), gtatest::bits(rate250), "rate 0x47d4ef4", s.frame) && ok;
      if (!ok && chk.failed <= 20)
        std::printf("    5e4 %.9g 10a8 %d d %.9g 24c %.9g 254 %.9g 258 %.9g 298 %d %.9g -> %.9g want %.9g\n", in.ped_5e4,
                    in.has_10a8, in.d7de60, in.task_24c, in.task_254, in.task_258, in.has_298, in.at_298, out.rate,
                    it != r.sent.end() ? it->second : 0.0f);
      uint32_t t2b0 = ts::at<uint32_t>(task, 0x2b0);
      if ((t2b0 & 0x40000000) || (t2b0 & 0x80000040) == 0x40) cov.add("lean_flags_gated_off");
      if (in.has_10a8) cov.add("d7de60");
      if (in.has_298) cov.add("p298");
      cov.add(in.ped_5e4 == 1.0f ? "5e4_one" : "5e4_other");
    };

    for (auto& e : ev) {
      uint32_t tid = (e.kind == 0 || e.kind == 3 || e.kind == 4) ? e.call->pre->tid : e.call->post->tid;
      switch (e.kind) {
        case 0: mv[tid] = Moving{}; mv[tid].call = e.call; break;
        case 1: if (mv.count(tid) && mv[tid].call) mv[tid].heading = e.call; break;
        case 2: if (mv.count(tid) && mv[tid].call) mv[tid].d840 = e.call; break;
        case 3: {
          uint64_t ret = ret_of(rec, *e.call);
          float v = e.call->pre_regs().xmm_f(2);
          if (mv.count(tid) && mv[tid].call) mv[tid].sent[ret] = v;
          if (rt.count(tid) && rt[tid].in) {
            rt[tid].sent[ret] = v;
            if (ret == 0x190cfc4) {
              check_rate(rt[tid], v);
              rt.erase(tid);
            }
          }
          break;
        }
        case 4:
          if (mv.count(tid) && mv[tid].call == e.call) check_moving(mv[tid]);
          mv.erase(tid);
          break;
        case 5: rt[tid] = Rate{}; rt[tid].in = e.call; break;
        case 6: if (rt.count(tid) && rt[tid].in && !rt[tid].d7de60) rt[tid].d7de60 = e.call; break;
      }
    }
  });
  cov.print();
  return rc;
}
