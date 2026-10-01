// TransitionWebZip 0x111b670 transition data: every call that reaches the targeting query (0x1148ac0 returning
// to 0x111bb11) is replayed from its inputs, the recorded entry, the attach builders' entity transforms and
// the RNG state; the port's td is compared with the HeroStateWebZip request (0x3676d30 from 0x111bd30).
#include "msm2/state.h"
#include "msm2/zip_td.h"
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

namespace {

struct Side {
  const ts::Call* c;
  size_t off;  // handle offset in the ZipTarget
};

struct Replay : ZipTDWorld {
  const ts::Recording& rec;
  uint64_t frame;
  const ts::Call* query;
  ZipEntry entry;
  uint32_t rng[4];
  int nrand = 0;
  std::vector<Side> sides;
  size_t si = 0;
  const Side* cur = nullptr;
  Replay(const ts::Recording& r, uint64_t f, const ts::Call* q) : rec(r), frame(f), query(q) {}

  [[noreturn]] void fail(const char* what) {
    std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
    __builtin_trap();
  }
  const ZipEntry* Target() override {
    const ts::Dump* d = zt::raw(rec, query->post, "entry");
    if (!d) return nullptr;
    std::memcpy(&entry, d->data.data(), sizeof entry);
    return &entry;
  }
  bool ZipPointEntity(const uint32_t*) override { fail("zip point entry (+0x8c handle) is not recorded"); }
  bool ZipPointFrame(const uint32_t*, float, Mat4&, Vec3&) override { fail("zip point frame is not recorded"); }
  uint64_t AttachHandle(uint32_t) override {
    if (si >= sides.size()) fail("port builds more attach points than the game");
    cur = &sides[si++];
    return ts::at<uint64_t>(cur->c->post_dump("zt"), cur->off);
  }
  abilities::EntityTransform AttachEntity(uint32_t) override {
    abilities::EntityTransform t;
    auto d = cur->c->pre_dump("ent");
    std::memcpy(&t, d.data(), sizeof t);
    return t;
  }
  uint32_t Random() override {
    nrand++;
    return state::Xorshift128(rng);
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"zip_td"};
  uint64_t n = 0, nreq = 0, nattach = 0, nrand = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, chk);
    auto rec = ts::Recording::load(dir, {"SSM_RequestState", "zip_target_query", "zip_td_left", "zip_td_point",
                                         "zip_td_right", "zip_tm_webzip"});
    if (!rec.hook_by_name("zip_td_left")) continue;
    auto queries = rec.calls("zip_target_query"), reqs = rec.calls("SSM_RequestState");
    auto lefts = rec.calls("zip_td_left"), rights = rec.calls("zip_td_right"), points = rec.calls("zip_td_point");
    auto own = [&](const std::vector<ts::Call>& v, const ts::Call& c, uint64_t ret) {
      const ts::Call* found = nullptr;
      for (auto* x : zt::inner_all(rec, v, c)) {
        if (ret && zt::ret_rva(rec, *x) != ret) continue;
        if (found) __builtin_trap();
        found = x;
      }
      return found;
    };
    for (auto& c : rec.calls("zip_tm_webzip")) {
      const ts::Call* q = own(queries, c, 0x111bb11);
      if (!q) continue;
      if (own(points, c, 0)) __builtin_trap();
      const ts::Call* req = own(reqs, c, 0x111bd30);
      const auto& r = c.pre_regs();
      auto tm = c.pre_dump("tm7b0"), tma = c.pre_dump("tma7c");
      ZipTDInputs in{};
      in.flags = (uint32_t)r.rdx;
      in.tm_7d0 = ts::at<uint32_t>(tm, 0x7d0 - 0x7b0);
      in.tm_801 = ts::at<uint8_t>(tm, 0x801 - 0x7b0);
      in.tm_7b4 = ts::at<float>(tm, 0x7b4 - 0x7b0);
      in.tm_7bc = ts::at<float>(tm, 0x7bc - 0x7b0);
      in.tm_a7c = ts::at<uint32_t>(tma, 0);
      in.tm_a8c = ts::at<float>(tma, 0x10);
      in.cache_d24 = zt::vec(c.pre_dump("d24"));
      in.cache_1c0 = ts::at<uint64_t>(c.pre_dump("c1c0"), 0) != 0;
      in.tracker_76f = c.pre_dump("t76f")[0];
      auto rz = c.pre_dump("rezip");
      in.rezip = rz.data();
      uint32_t anim[2];
      if (const ts::Dump* a = zt::raw(rec, c.pre, "anim")) {
        std::memcpy(anim, a->data.data(), 8);
        in.anim = anim;
      }
      in.td_type = ts::at<uint32_t>(c.pre_dump("tdtype"), 0);
      Replay w(rec, c.frame, q);
      std::memcpy(w.rng, q->post_dump("rng").data(), 16);
      if (const ts::Call* l = own(lefts, c, 0)) w.sides.push_back({l, 0x10});
      if (const ts::Call* rt = own(rights, c, 0)) w.sides.push_back({rt, 0x24});
      ZipTD td;
      const bool ok = BuildWebZipTD(in, w, td);
      chk.eq_u32(ok, req != nullptr, "request", c.frame);
      chk.eq_u32((uint32_t)w.si, (uint32_t)w.sides.size(), "attach builders", c.frame);
      n++;
      nattach += w.sides.size();
      nrand += w.nrand;
      if (!ok || !req) continue;
      nreq++;
      chk.eq_u32((uint32_t)(req->pre_regs().rdx - rec.image_base), 0xb2550a0u,
                 "request ClassInfo", c.frame);
      auto want = req->pre_dump("data");
      std::vector<uint8_t> got(td.b, td.b + sizeof td.b), exp(want.begin(), want.begin() + sizeof td.b);
      auto blank = [&](size_t a, size_t b) {
        for (size_t i = a; i < b; i++) got[i] = exp[i] = 0;
      };
      blank(0x1d, 0x21);
      const uint32_t flags = ts::at<uint32_t>(exp, 0x23 + 0x60);
      if (!(flags & 0x1000)) blank(0x3b, 0x47);
      if (!(flags & 0x2000)) blank(0x4f, 0x5b);
      chk.eq_bytes(got, exp, "td", c.frame);
    }
  }
  std::printf("web-zip td builds: %llu (%llu requests, %llu attach points, %llu random draws)\n",
              (unsigned long long)n, (unsigned long long)nreq, (unsigned long long)nattach,
              (unsigned long long)nrand);
  return chk.report();
}
