// HeroStateWebZip processor OnEnter (0x1390520): the fields that feed the motion, compared with the
// recorded post-state (duration and motion setup, called inside OnEnter, are checked by zip_motion), and its
// hero-graph calls: RequestAnim and AnimRate run on a fresh graph of the session's hero (data/anim/graph) carrying
// the hero graph's tags recorded before the enter (anim_setvari 0x28ce990; the clip groups resolve on them), compared
// with the class request (anim_request returning to 0x139153b on the enter frame) and, where recorded, the
// zip_anim_* calls.
#include <filesystem>
#include <map>

#include "msm2/animgraph.h"
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

namespace {

// The hook's call on frame f (one zip enters per frame at most; seq counts per hook), or null.
const ts::Call* on_frame(const std::vector<ts::Call>& calls, uint64_t f) {
  for (auto& c : calls)
    if (c.frame == f) return &c;
  return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  const std::filesystem::path graphDir = std::filesystem::path(argv[1]) / ".." / "anim" / "graph";
  std::map<std::string, std::shared_ptr<const animgraph::Data>> data;
  for (const char* hero : {"miles", "peter"})
    data[hero] = animgraph::Data::Load((graphDir / (std::string(hero) + ".tsag")).string());
  ts::Checker enter{"zip_p_enter"}, anim{"zip_anim"}, aimChecks{"zip_aim_update"};
  uint64_t n = 0, aligned = 0, rated = 0;
  const char* kAnimHooks[] = {"zip_anim_restart", "zip_anim_rezip", "zip_anim_ldur", "zip_anim_rate", "zip_anim_tag"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, enter, anim, aimChecks);
    auto rec = ts::Recording::load(dir, {"zip_p_enter", "zip_setup", "anim_request", "anim_setvari",
                                         "zip_anim_restart", "zip_anim_rezip", "zip_anim_ldur", "zip_anim_rate",
                                         "zip_anim_tag", "zip_aim_upd"});
    if (!rec.hook_by_name("zip_p_enter")) continue;
    const bool animHooks = rec.hook_by_name("zip_anim_tag") != nullptr;
    std::map<std::string, std::vector<ts::Call>> calls;
    for (const char* h : kAnimHooks)
      if (animHooks) calls[h] = rec.calls(h);
    std::vector<ts::Call> requests;
    for (auto& r : rec.calls("anim_request"))
      if (ts::at<uint64_t>(r.pre_dump("ret"), 0) == rec.image_base + 0x139153b) requests.push_back(r);
    const std::vector<ts::Call> setups = rec.calls("zip_setup");
    const std::vector<ts::Call> tagWrites = rec.calls("anim_setvari");
    const auto& heroData = data.at(ts::session_hero(dir));
    // Original helper calls compare complete caller-owned state at actual dt; no frame-dt substitution.
    const auto aimUpdates = rec.hook_by_name("zip_aim_upd") ? rec.calls("zip_aim_upd") : std::vector<ts::Call>{};
    if (!rec.hook_by_name("zip_aim_upd"))
      std::printf("%s: aim hook absent; per-frame aim state coverage unavailable\n", dir.c_str());
    for (const auto& c : aimUpdates) {
      auto aim = zt::load<webline::AimState>(c.pre_dump("aim"));
      animgraph::Graph graph(heroData, std::make_shared<animgraph::VariantHistory>());
      webline::AimUpdate(aim, zt::load<Mat4>(c.pre_dump("actorxf")), zt::vec(c.pre_dump("target")),
                         c.pre_regs().xmm_f(1), (c.pre_regs().r9 & 0xff) != 0, graph);
      aimChecks.eq_bytes({reinterpret_cast<const uint8_t*>(&aim), sizeof aim}, c.post_dump("aim"),
                        "complete aim output", c.frame);
    }
    for (auto& c : rec.calls("zip_p_enter")) {
      WebZipProc p = zt::load<WebZipProc>(c.pre_dump("proc"));
      auto mv = c.pre_dump("mover");  // MoverStandard +0x2c0
      Vec3 vin = MoverVelocity(zt::mover_kin(mv.subspan(0x10)), true);
      const uint8_t* td = c.pre_dump("td").data();
      ProcEnter(p, td, zt::load<Mat4>(c.pre_dump("xform")), zt::vec(mv, 0x600 - 0x2c0), vin);
      WebZipProc w = zt::load<WebZipProc>(c.post_dump("proc"));
      uint64_t f = c.frame;
      zt::eq_vec(enter, p.target, w.target, "target", f);
      zt::eq_vec(enter, p.dir, w.dir, "dir", f);
      zt::eq_vec(enter, p.up0, w.up0, "up0", f);
      zt::eq_vec(enter, p.vin, w.vin, "vin", f);
      enter.eq_u32(p.has168, w.has168, "has168", f);
      enter.eq_u32(p.has174, w.has174, "has174", f);
      if (w.has168) zt::eq_vec(enter, p.p168, w.p168, "p168", f);
      if (w.has174) zt::eq_vec(enter, p.p174, w.p174, "p174", f);
      enter.eq_u32(p.td_2b, w.td_2b, "td_2b", f);
      enter.eq_u32(p.td_8b, w.td_8b, "td_8b", f);
      enter.eq_u32(p.td_8f, w.td_8f, "td_8f", f);
      enter.eq_u32(p.rezip_count, w.rezip_count, "rezip_count", f);
      enter.eq_u32(p.sling_kind, w.sling_kind, "sling_kind", f);
      auto* g = (const uint8_t*)&p;
      auto* e = (const uint8_t*)&w;
      enter.eq_bytes({g + 0x1b0, 8}, {e + 0x1b0, 8}, "flags 0x1b0..0x1b8", f);
      enter.eq_u32(p.b1ba, w.b1ba, "b1ba", f);
      enter.eq_u32(p.b1bb, w.b1bb, "b1bb", f);
      enter.eq_u32(p.root_motion, w.root_motion, "root_motion", f);

      const ts::Call* req = on_frame(requests, f);
      animgraph::Graph graph(heroData, std::make_shared<animgraph::VariantHistory>());
      if (req)
        for (auto& t : tagWrites)
          if (t.pre < c.pre && t.pre_regs().rcx == req->pre_regs().rcx)
            graph.SetTag(uint32_t(t.pre_regs().rdx), uint32_t(t.pre_regs().r8));
      webline::AimState aim;
      RequestAnim(p, td, zt::load<Mat4>(c.pre_dump("xform")), aim, graph);
      const std::vector<animgraph::Instance*>& layer = graph.Layer(0);
      anim.eq_u32(!layer.empty(), req != nullptr, "requested", f);
      if (req && !layer.empty()) {
        const ts::Regs& r = req->pre_regs();
        anim.eq_u32(layer.back()->cls->hash(), uint32_t(r.r8), "class", f);
        anim.eq_u32(uint32_t(r.r9), 0, "r9", f);
        anim.eq_u32(ts::at<uint32_t>(req->pre_dump("stk"), 0), 0xbf800000, "blend -1", f);
      }
      aligned += w.anim_align;
      n++;
      if (!animHooks) continue;
      const ts::Call* restart = on_frame(calls["zip_anim_restart"], f);
      anim.eq_u32(restart != nullptr, 1, "restart", f);
      if (restart) anim.eq_u32(uint32_t(restart->pre_regs().rdx), 0, "restart layer", f);
      const ts::Call* rezip = on_frame(calls["zip_anim_rezip"], f);
      const uint32_t rezipTag = graph.Tag(0x3b8958d4);
      anim.eq_u32(rezipTag, rezip ? uint32_t(rezip->pre_regs().rdx) : 0, "rezip tag", f);
      const ts::Call* setup = on_frame(setups, f);
      if (!setup) __builtin_trap();
      const HeroSlingData s = zt::load<HeroSlingData>(setup->pre_dump("sling"));
      AnimRate(w, td, s, graph);
      if (const ts::Call* ldur = on_frame(calls["zip_anim_ldur"], f))
        anim.eq_f32(graph.LayerDuration(0), ldur->post_regs().xmm_f(0), "layer duration", f);
      const ts::Call* rate = on_frame(calls["zip_anim_rate"], f);
      anim.eq_u32(s.ScaleAnim, rate != nullptr, "rate set", f);
      if (rate && !layer.empty()) anim.eq_f32(layer.back()->rate, rate->pre_regs().xmm_f(1), "rate", f);
      rated += rate != nullptr;
      const ts::Call* tag = on_frame(calls["zip_anim_tag"], f);
      anim.eq_u32(tag != nullptr, 1, "tag", f);
      if (tag) anim.eq_u32(graph.Tag(0xb7f0930d), uint32_t(tag->pre_regs().r8), "tag 0xb7f0930d", f);
    }
  }
  std::printf("zip processor enters: %llu, anim_align set: %llu, rate set: %llu\n", (unsigned long long)n,
              (unsigned long long)aligned, (unsigned long long)rated);
  return enter.report() | anim.report() | aimChecks.report();
}
