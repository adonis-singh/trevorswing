// Current MBR update 0x19087f0 for the player (hook cur_mbr, gta-re/hook/specs/curmbr.spec). Inputs: the state after
// 0x190e470 (cm_190e470 post) and the cur_mbr pre globals; the sub-calls the port makes are answered from the calls
// recorded between cur_mbr pre and post (sm_1b5f3d0 with return 0x19088bb, cm_18623e0, cm_c6b6f0, cm_190f570), in
// order, and
// must match them one to one. Compared bit for bit after the call: ped+0x584/+0x588 (0xd692d0 applied through the
// verified gta::SetMoveBlendRatio), ped+0x5ac, ped+0x5e4 and task+0x2c0.
#include <algorithm>
#include <deque>

#include "gta/cur_mbr.h"
#include "gta/input.h"
#include "gta_common.h"

namespace {

struct Sub {
  size_t index;
  std::string what;
  const ts::Call* call;
};

struct Replay : gta::CurMbrCalls {
  std::deque<Sub> subs;
  std::vector<std::string> made;
  bool mismatch = false;

  const ts::Call* next(const char* what) {
    made.push_back(what);
    if (subs.empty() || subs.front().what != what) {
      mismatch = true;
      return nullptr;
    }
    const ts::Call* c = subs.front().call;
    subs.pop_front();
    return c;
  }
  bool Call1b5f3d0() override {
    auto* c = next("1b5f3d0");
    return c && (c->post_regs().rax & 0xff) != 0;
  }
  void Call190f570(float cur[2], float target[2]) override {
    auto* c = next("190f570");
    if (!c) return;
    std::memcpy(cur, c->post_dump("cur").data(), 8);
    std::memcpy(target, c->post_dump("target").data(), 8);
  }
  bool Callc6b6f0() override {
    auto* c = next("c6b6f0");
    return c && (c->post_regs().rax & 0xff) != 0;
  }
  bool Chain10b8() override {
    auto* c = next("18623e0");
    if (!c) return false;
    auto flag = [&](const char* label) {
      auto* d = gtatest::dump_if_read(*c, 1, label);
      return d && (ts::at<uint8_t>(d->data, 0) & 8) != 0;
    };
    if (c->post_regs().rax) return flag("f40");
    auto obj = c->pre_dump("obj");
    if (ts::at<uint64_t>(obj, 0x68)) return flag("f68");
    if (ts::at<uint64_t>(obj, 0x70)) return flag("f70");
    return false;
  }
};

}  // namespace

int main(int argc, char** argv) {
  gtatest::Coverage cov;
  int rc = gtatest::run("cur_mbr", "cur_mbr", argc, argv, [&](const ts::Recording& rec, ts::Checker& chk) {
    auto index = [&](const ts::Call& c) { return (size_t)(c.pre - rec.records.data()); };
    std::vector<std::pair<std::string, std::vector<ts::Call>>> by_hook;
    for (const char* h : {"sm_1b5f3d0", "cm_c6b6f0", "cm_190f570", "cm_190e470", "cm_18623e0"})
      by_hook.push_back({h, rec.calls(h)});
    std::vector<Sub> subs;
    for (auto& [h, calls] : by_hook)
      for (auto& c : calls) {
        if (h == "sm_1b5f3d0" && ts::at<uint64_t>(c.pre_dump("ret"), 0) - rec.image_base != 0x19088bb) continue;
        subs.push_back({index(c), h == "sm_1b5f3d0" ? "1b5f3d0" : h.substr(3), &c});
      }
    std::sort(subs.begin(), subs.end(), [](const Sub& a, const Sub& b) { return a.index < b.index; });

    for (auto& s : rec.calls("cur_mbr")) {
      size_t lo = index(s), hi = (size_t)(s.post - rec.records.data());
      Replay replay;
      const ts::Call* state = nullptr;
      auto it = std::lower_bound(subs.begin(), subs.end(), lo, [](const Sub& a, size_t i) { return a.index < i; });
      for (; it != subs.end() && it->index < hi; ++it) {
        if (it->call->pre->tid != s.pre->tid) continue;
        if (it->what == "190e470") state = it->call;
        else replay.subs.push_back(*it);
      }

      gta::CurMbrIn in{};
      in.ped_5e0 = ts::at<uint32_t>(s.pre_dump("ped_5e0"), 0);
      in.dt = ts::at<float>(s.pre_dump("g_dt"), 0);
      auto rates = s.pre_dump("g_rates");
      for (int i = 0; i < 4; i++) in.rates[i] = ts::at<float>(rates, 4 * i);
      in.slow_scale = ts::at<float>(rates, 0x10);
      in.g_29cb211 = ts::at<uint8_t>(s.pre_dump("g_29cb211"), 0) != 0;
      in.time_ms = ts::at<uint32_t>(s.pre_dump("g_time"), 0);
      float mbr_before[2] = {0, 0};
      gta::MbrLimits lim{};
      if (state) {
        auto p530 = state->post_dump("ped_530");
        auto at530 = [&](size_t off) { return ts::at<float>(p530, off - 0x530); };
        in.cur[0] = at530(0x584);
        in.cur[1] = at530(0x588);
        in.desired[0] = at530(0x58c);
        in.desired[1] = at530(0x590);
        in.limit = at530(0x5a4);
        in.ped_5e4 = at530(0x5e4);
        in.ped_5e8 = at530(0x5e8);
        in.ped_5e0 = ts::at<uint32_t>(p530, 0x5e0 - 0x530);
        lim = {at530(0x594), at530(0x598), (in.ped_5e0 & 0x40) != 0};
        mbr_before[0] = in.cur[0];
        mbr_before[1] = in.cur[1];
        in.ped_0c0 = ts::at<uint8_t>(state->post_dump("ped_0c0"), 0);
        auto p100 = state->post_dump("ped_100");
        in.ped_100 = ts::at<int32_t>(p100, 0);
        auto* p108 = gtatest::dump_if_read(*state, 1, "p108_30");
        in.has_108_30 = ts::at<uint64_t>(p100, 8) != 0 && p108 && ts::at<uint64_t>(p108->data, 0) != 0;
        in.ped_18a = ts::at<uint8_t>(state->post_dump("ped_18a"), 0);
        auto p230 = state->post_dump("ped_230");
        in.ped_230 = ts::at<uint32_t>(p230, 0);
        in.ped_248 = ts::at<float>(p230, 0x18);
        auto p1090 = state->post_dump("ped_1090");
        in.ped_1090 = ts::at<uint8_t>(p1090, 0);
        auto p1450 = state->post_dump("ped_1450");
        in.ped_1456 = ts::at<uint8_t>(p1450, 6);
        in.ped_1479 = ts::at<uint8_t>(p1450, 0x29);
        in.ped_14aa = ts::at<uint8_t>(p1450, 0x5a);
        auto task = state->post_dump("task");
        in.task_36 = ts::at<uint8_t>(task, 0x36);
        in.task_248 = ts::at<float>(task, 0x248);
        in.task_2c0 = ts::at<uint32_t>(task, 0x2c0);
        in.has_10b8 = ts::at<uint64_t>(p1090, 0x28) != 0;
        auto* keep = gtatest::dump_if_read(*state, 1, "keep_34");
        in.keep = keep && ts::at<uint16_t>(keep->data, 0) == 0x22;
        auto* anim = gtatest::dump_if_read(*state, 1, "anim_60");
        in.has_anim = anim != nullptr;
        in.anim_60 = anim ? ts::at<float>(anim->data, 0) : 0.0f;
      }

      gta::CurMbrOut out{};
      bool ran = gta::UpdateCurrentMbr(in, replay, out);
      bool ok = chk.eq_u32(ran, state != nullptr, "ran past entry", s.frame);
      ok = chk.eq_u32(!replay.mismatch && replay.subs.empty(), 1, "sub-call sequence", s.frame) && ok;
      if (ran && state) {
        float mbr[2] = {mbr_before[0], mbr_before[1]};
        gta::SetMoveBlendRatio(lim, mbr, out.forward, 0.0f, out.keep);
        auto p584 = s.post_dump("ped_584");
        ok = chk.eq_u32(gtatest::bits(mbr[0]), ts::at<uint32_t>(p584, 0), "ped+0x584", s.frame) && ok;
        ok = chk.eq_u32(gtatest::bits(mbr[1]), ts::at<uint32_t>(p584, 4), "ped+0x588", s.frame) && ok;
        ok = chk.eq_u32(gtatest::bits(out.ped_5ac), ts::at<uint32_t>(s.post_dump("ped_5ac"), 0), "ped+0x5ac", s.frame) && ok;
        ok = chk.eq_u32(gtatest::bits(out.ped_5e4), ts::at<uint32_t>(s.post_dump("ped_5e4"), 0), "ped+0x5e4", s.frame) && ok;
        ok = chk.eq_u32(out.task_2c0, ts::at<uint32_t>(s.post_dump("task_2c0"), 0), "task+0x2c0", s.frame) && ok;
        if (!ok && chk.failed <= 20)
          std::printf("    cur %.9g des %.9g lim %.9g 5e0 %x 1090 %x 36 %d dt %.9g t248 %.9g 2c0 %u time %u keep %d -> fwd %.9g"
                      " mbr %.9g want %.9g\n",
                      in.cur[1], in.desired[1], in.limit, in.ped_5e0, in.ped_1090, in.task_36, in.dt, in.task_248,
                      in.task_2c0, in.time_ms, in.keep, out.forward, mbr[1], ts::at<float>(p584, 4));
        cov.add(in.desired[1] > in.cur[1] ? "rise" : in.desired[1] < in.cur[1] ? "fall" : "equal");
        cov.add(out.forward == 0.0f ? "fwd_zero" : out.forward == in.cur[1] ? "fwd_same" : "fwd_moved");
        if (out.keep) cov.add("keep");
        if (in.task_36 == 8) cov.add("slow_scale");
      } else {
        cov.add("early_return");
      }
      for (auto& m : replay.made) cov.add("call_" + m);
    }
  });
  cov.print();
  return rc;
}
