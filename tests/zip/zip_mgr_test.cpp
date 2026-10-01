// HeroWebZipManager: update 0x1161e50, state change 0x1162000 (with its ClassInfo_IsA answers), 0x1162150 and
// 0x1162120, each replayed from the recorded manager bytes before the call against the bytes after it.
#include "msm2/zip_manager.h"
#include "zip_common.h"

using namespace msm2::zip;

namespace {

struct Replay final : StateClass {
  std::vector<const ts::Call*> isa;
  size_t i = 0;
  const ts::Recording* rec = nullptr;
  bool IsA(uint32_t base) override {
    if (i >= isa.size()) __builtin_trap();
    const ts::Call* c = isa[i++];
    if (c->pre_regs().rdx - rec->image_base != base) __builtin_trap();
    return (c->post_regs().rax & 0xff) != 0;
  }
};

WebZipManager mgr(std::span<const uint8_t> d, size_t off) {
  WebZipManager m;
  std::memcpy(&m, d.data() + off, sizeof m);
  return m;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"zip_mgr"};
  uint64_t nupd = 0, nreset = 0, nstate = 0, nisa = 0, nlock = 0, nlock4 = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, chk);
    auto rec = ts::Recording::load(dir, {"zip_lockout", "zip_lockout4", "zip_mgr_isa", "zip_mgr_state",
                                         "zip_mgr_update"});
    if (!rec.hook_by_name("zip_mgr_update")) continue;
    auto bytes = [](const WebZipManager& m) { return std::span<const uint8_t>((const uint8_t*)&m, sizeof m); };
    for (auto& c : rec.calls("zip_mgr_update")) {
      auto pre = c.pre_dump("mgr"), post = c.post_dump("mgr");
      WebZipManager m = mgr(pre, 0x30);
      const bool counting = m.c48 || m.c4c || m.c50;
      ManagerUpdate(m, pre[0x25 - 0x18], ts::at<float>(pre, 0), c.pre_regs().xmm_f(2));
      chk.eq_bytes(bytes(m), post.subspan(0x30, sizeof m), "update", c.frame);
      nupd++;
      nreset += counting && !(m.c48 || m.c4c || m.c50);
    }
    auto isa = rec.calls("zip_mgr_isa");
    for (auto& c : rec.calls("zip_mgr_state")) {
      WebZipManager m = mgr(c.pre_dump("mgr"), 0);
      Replay r;
      r.rec = &rec;
      r.rva = (uint32_t)(c.pre_regs().rdx - rec.image_base);
      r.isa = zt::inner_all(rec, isa, c);
      ManagerStateChange(m, r);
      chk.eq_u32((uint32_t)r.i, (uint32_t)r.isa.size(), "IsA calls", c.frame);
      chk.eq_bytes(bytes(m), c.post_dump("mgr"), "state change", c.frame);
      nstate++;
      nisa += r.i;
    }
    for (auto& c : rec.calls("zip_lockout")) {
      WebZipManager m = mgr(c.pre_dump("mgr"), 0);
      const auto& r = c.pre_regs();
      ManagerSetLockout(m, r.xmm_f(1), (r.r8 & 0xff) != 0);
      chk.eq_bytes(bytes(m), c.post_dump("mgr"), "lockout", c.frame);
      nlock++;
    }
    for (auto& c : rec.calls("zip_lockout4")) {
      WebZipManager m = mgr(c.pre_dump("mgr"), 0);
      ManagerReZip4(m);
      chk.eq_bytes(bytes(m), c.post_dump("mgr"), "rezip4", c.frame);
      nlock4++;
    }
  }
  std::printf("manager: %llu updates (%llu counter resets), %llu state changes (%llu IsA), %llu lockouts, %llu +0x5c\n",
              (unsigned long long)nupd, (unsigned long long)nreset, (unsigned long long)nstate,
              (unsigned long long)nisa, (unsigned long long)nlock, (unsigned long long)nlock4);
  return chk.report();
}
