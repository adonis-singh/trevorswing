// HeroStateLedgeCrest (port/zip/ledge_crest.cpp) against the lc_* hooks of zip.spec: processor OnEnter 0x12161a0
// (post-state, ledge reference, clip event reads and the class request anim_request returning to 0x12164be), batch motion 0x12171e0 (displacement and facing passed to
// MoverStandard_Move, post-state), driver OnEnter 0x1217830, CheckTransitions 0x12178f0 (result, Jump request,
// driver state at the next driver call) and the OnExit release blend 0x1217a50.
#include <map>

#include "msm2/zip_ledge_crest.h"
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

namespace {

constexpr size_t kProcLen = sizeof(LedgeCrestProc) - 0x108;
constexpr size_t kDrvLen = sizeof(LedgeCrestDrv) - 0x140;

struct World : LedgeCrestWorld, LedgeCrestCheckWorld {
  const ts::Recording& rec;
  ts::Checker& chk;
  uint64_t frame;
  std::vector<const ts::Call*> ledge, range, request, anim;
  size_t li = 0, ri = 0, qi = 0, ai = 0, rates = 0;
  World(const ts::Recording& r, ts::Checker& c, uint64_t f) : rec(r), chk(c), frame(f) {}

  const ts::Call* next(std::vector<const ts::Call*>& v, size_t& i, const char* what) {
    if (i >= v.size()) {
      std::fprintf(stderr, "frame %llu: port calls %s more often than the game\n", (unsigned long long)frame, what);
      __builtin_trap();
    }
    return v[i++];
  }
  LedgeRef Ledge(const uint32_t h[2], float t, bool flag) override {
    const ts::Call* c = next(ledge, li, "0xfa5300");
    const auto& r = c->pre_regs();
    uint64_t hv;
    std::memcpy(&hv, h, 8);
    chk.eq_u32(1, r.rdx == hv, "ledge handle", frame);
    chk.eq_f32(t, r.xmm_f(2), "ledge t", frame);
    chk.eq_u32(flag, (uint32_t)(r.r9 & 0xff), "ledge flag", frame);
    auto o = c->post_dump("out");
    return {zt::vec(o, 4), zt::vec(o, 0x10)};
  }
  bool Clip(uint32_t) override { return !range.empty(); }
  float ClipRange(uint32_t hash) override {
    const ts::Call* c = next(range, ri, "EntityConfig_Range");
    chk.eq_u32(hash, (uint32_t)c->pre_regs().r8, "clip event hash", frame);
    return c->post_regs().xmm_f(0);
  }
  float ClipDuration() override { return ts::at<float>(range.at(0)->pre_dump("ent"), 0x400); }
  void Request(uint32_t cls) override {
    const ts::Call* c = next(anim, ai, "class request");
    chk.eq_u32(cls, (uint32_t)c->pre_regs().r8, "class", frame);
    chk.eq_u32(0xbf800000, ts::at<uint32_t>(c->pre_dump("stk"), 0), "class blend -1", frame);
  }
  void ClipRate(float) override { rates++; }
  bool RequestJump(const LedgeCrestJump& j) override {
    const ts::Call* c = next(request, qi, "HeroStateJump request");
    chk.eq_u32(1, c->pre_regs().rdx == rec.image_base + 0xb245e90, "jump class", frame);
    auto d = c->pre_dump("data");
    zt::eq_vec(chk, j.dir, zt::vec(d, 0x34), "jump dir", frame);
    chk.eq_f32(j.vy, ts::at<float>(d, 0x58), "jump vy", frame);
    chk.eq_f32(j.hspeed, ts::at<float>(d, 0x5c), "jump hspeed", frame);
    chk.eq_f32(j.gravity, ts::at<float>(d, 0x60), "jump gravity", frame);
    chk.eq_u32(j.anim, ts::at<uint32_t>(d, 0x2c), "jump anim", frame);
    chk.eq_f32(kLedgeCrestJump64, ts::at<float>(d, 0x64), "jump +0x64", frame);
    chk.eq_f32(kLedgeCrestJump74, ts::at<float>(d, 0x74), "jump +0x74", frame);
    chk.eq_f32(kLedgeCrestJump78, ts::at<float>(d, 0x78), "jump +0x78", frame);
    return (c->post_regs().rax & 0xff) != 0;
  }
  void done(const char* what) {
    chk.eq_u32((uint32_t)li, (uint32_t)ledge.size(), what, frame);
    chk.eq_u32((uint32_t)ri, (uint32_t)range.size(), what, frame);
    chk.eq_u32((uint32_t)qi, (uint32_t)request.size(), what, frame);
    chk.eq_u32((uint32_t)ai, (uint32_t)anim.size(), what, frame);
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"zip_lcrest"};
  uint64_t nenter = 0, nclip = 0, nmotion = 0, ndenter = 0, nct = 0, njump = 0, nexit = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, chk);
    auto rec = ts::Recording::load(dir, {"lc_penter", "fn_3257000", "lc_ledge", "lc_motion", "lc_move", "lc_d_enter",
                                         "lc_ct", "lc_d_exit", "hero_request_transition", "zip_airtime", "anim_request"});
    if (!rec.hook_by_name("lc_penter")) continue;
    auto ledges = rec.calls("lc_ledge"), ranges = rec.calls("fn_3257000"), moves = rec.calls("lc_move");
    auto requests = rec.calls("hero_request_transition"), blends = rec.calls("zip_airtime");
    auto penters = rec.calls("lc_penter"), motions = rec.calls("lc_motion");
    auto cts = rec.calls("lc_ct"), dexits = rec.calls("lc_d_exit");
    std::vector<ts::Call> anims;
    for (auto& x : rec.calls("anim_request"))
      if (zt::ret_rva(rec, x) == 0x12164be) anims.push_back(x);

    // Processor state after each OnEnter / motion, by record index (the CheckTransitions input).
    std::map<size_t, std::span<const uint8_t>> proc_after;
    // Driver state at entry of each later driver call (CheckTransitions output).
    std::map<size_t, std::span<const uint8_t>> drv_at;

    for (auto& c : penters) {
      LedgeCrestProc p;
      std::memcpy(&p, c.pre_dump("proc").data(), sizeof p);
      uint8_t td[0x54];
      std::memcpy(td, c.pre_dump("td").data(), sizeof td);
      World w(rec, chk, c.frame);
      w.ledge = zt::inner_all(rec, ledges, c);
      w.range = zt::inner_all(rec, ranges, c);
      w.anim = zt::inner_all(rec, anims, c);
      LedgeCrestProcEnter(p, td, zt::load<Mat4>(c.pre_dump("xform")), w);
      w.done("OnEnter world calls");
      chk.eq_u32((uint32_t)w.rates, 1, "OnEnter clip rate sets", c.frame);
      chk.eq_bytes({(const uint8_t*)&p + 0x108, kProcLen}, c.post_dump("proc").subspan(0x108, kProcLen),
                   "OnEnter processor", c.frame);
      proc_after[zt::idx(rec, c.post)] = c.post_dump("proc");
      nenter++;
      if (!w.range.empty()) nclip++;
    }
    for (auto& c : motions) {
      LedgeCrestProc p;
      std::memcpy(&p, c.pre_dump("proc").data(), sizeof p);
      auto mv = c.pre_dump("mover");
      World w(rec, chk, c.frame);
      w.ledge = zt::inner_all(rec, ledges, c);
      Vec3 disp = LedgeCrestMotion(p, c.pre_regs().xmm_f(1), zt::load<Mat4>(c.pre_dump("xform")),
                                   ts::at<float>(mv, 4), ts::at<float>(mv, 8), w);
      w.done("motion world calls");
      const auto ms = zt::inner_all(rec, moves, c);
      if (ms.size() != 1) {
        std::fprintf(stderr, "frame %llu: %zu MoverStandard_Move calls in the motion\n", (unsigned long long)c.frame,
                     ms.size());
        __builtin_trap();
      }
      const ts::Call* m = ms[0];
      zt::eq_vec(chk, disp, zt::vec(m->pre_dump("disp")), "move disp", c.frame);
      zt::eq_vec(chk, p.dir, zt::vec(m->pre_dump("face")), "move facing", c.frame);
      chk.eq_bytes({(const uint8_t*)&p + 0x108, kProcLen}, c.post_dump("proc").subspan(0x108, kProcLen),
                   "motion processor", c.frame);
      proc_after[zt::idx(rec, c.post)] = c.post_dump("proc");
      nmotion++;
    }
    for (auto& c : rec.calls("lc_d_enter")) {
      LedgeCrestDrv d;
      std::memcpy(&d, c.pre_dump("drv").data(), sizeof d);
      uint8_t td[0x54];
      std::memcpy(td, c.pre_dump("td").data(), sizeof td);
      LedgeCrestDrvEnter(d, td);
      chk.eq_bytes({(const uint8_t*)&d + 0x140, kDrvLen}, c.post_dump("drv").subspan(0x140, kDrvLen), "driver OnEnter",
                   c.frame);
      ndenter++;
    }
    for (auto& c : cts) drv_at[zt::idx(rec, c.pre)] = c.pre_dump("drv");
    for (auto& c : dexits) drv_at[zt::idx(rec, c.pre)] = c.pre_dump("drv");

    for (auto& c : cts) {
      const size_t at = zt::idx(rec, c.pre);
      auto pi = proc_after.lower_bound(at);
      if (pi == proc_after.begin()) __builtin_trap();
      LedgeCrestProc p;
      std::memcpy(&p, std::prev(pi)->second.data(), sizeof p);
      LedgeCrestDrv d;
      std::memcpy(&d, c.pre_dump("drv").data(), sizeof d);
      World w(rec, chk, c.frame);
      w.ledge = zt::inner_all(rec, ledges, c);
      for (auto* q : zt::inner_all(rec, requests, c))
        if (zt::ret_rva(rec, *q) >= 0x12178f0 && zt::ret_rva(rec, *q) < 0x1217a44) w.request.push_back(q);
      bool got = LedgeCrestCheck(d, p, zt::vec(c.pre_dump("xform"), 0x30), w, w);
      w.done("CheckTransitions world calls");
      chk.eq_u32(got, (uint32_t)(c.post_regs().rax & 0xff), "CheckTransitions result", c.frame);
      // Between two driver calls +0x144..+0x14f (three handles) and +0x170 (counts the frames) change through code
      // outside the state's vtable; CheckTransitions writes +0x184.
      auto di = drv_at.upper_bound(at);
      if (di != drv_at.end()) {
        chk.eq_bytes({(const uint8_t*)&d + 0x140, 4}, di->second.subspan(0x140, 4), "driver anim after CheckTransitions",
                     c.frame);
        chk.eq_bytes({(const uint8_t*)&d + 0x174, 0x14}, di->second.subspan(0x174, 0x14),
                     "driver after CheckTransitions", c.frame);
      }
      nct++;
      if (w.qi) njump++;
    }
    for (auto& c : dexits) {
      LedgeCrestDrv d;
      std::memcpy(&d, c.pre_dump("drv").data(), sizeof d);
      const ts::Call* b = nullptr;
      for (auto& x : blends)
        if (zt::idx(rec, x.pre) > zt::idx(rec, c.pre) && x.pre->tid == c.pre->tid && zt::ret_rva(rec, x) == 0x1217a86) {
          b = &x;
          break;
        }
      if (!b) __builtin_trap();
      chk.eq_f32(LedgeCrestExitBlend(d), b->pre_regs().xmm_f(1), "release blend a", c.frame);
      chk.eq_f32(d.blend, b->pre_regs().xmm_f(2), "release blend b", c.frame);
      nexit++;
    }
  }
  std::printf("LedgeCrest: %llu processor OnEnter (%llu with the clip), %llu motion steps, %llu driver OnEnter, %llu "
              "CheckTransitions (%llu Jump requests), %llu OnExit\n",
              (unsigned long long)nenter, (unsigned long long)nclip, (unsigned long long)nmotion,
              (unsigned long long)ndenter, (unsigned long long)nct, (unsigned long long)njump, (unsigned long long)nexit);
  return chk.report();
}
