// The host's HeroInputWorldLockToAngle (HostStickLock, gta/plugin/src/msm2host/zip.h) over a session's calls
// (zip.spec stk_*, state.spec state_enter), in record order: every set from its arguments and its StickWorldDirection
// outputs, every batch update from dt, the time scale and its stick read, every hero state entry, every read. The
// component bytes +0x48..+0x5c before and after each update, each update's removal 0x29ba570 and each read's result
// and direction are compared.
#include "zip.h"
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

namespace {

[[noreturn]] void fail(const char* what, uint64_t frame) {
  std::fprintf(stderr, "zip_stick_lock: %s (frame %llu)\n", what, (unsigned long long)frame);
  std::exit(1);
}

// The first call of `calls` on c's thread that starts after c starts (stk_set records no post).
const ts::Call* next_after(const ts::Recording& rec, const std::vector<ts::Call>& calls, const ts::Call& c) {
  for (auto& x : calls)
    if (zt::idx(rec, x.pre) > zt::idx(rec, c.pre) && x.pre->tid == c.pre->tid) return &x;
  return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"zip_stick_lock"};
  uint64_t nset = 0, nrenew = 0, nupdate = 0, nremove = 0, nstate = 0, nread = 0, nlocked = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, chk);
    auto rec = ts::Recording::load(
        dir, {"state_enter", "stk_set", "stk_set_stick", "stk_read", "stk_update", "stk_polar", "stk_remove"});
    if (!rec.hook_by_name("stk_update")) continue;
    const auto sets = rec.calls("stk_set"), sticks = rec.calls("stk_set_stick"), reads = rec.calls("stk_read"),
               updates = rec.calls("stk_update"), polars = rec.calls("stk_polar"), removes = rec.calls("stk_remove"),
               enters = rec.calls("state_enter");
    struct Event {
      size_t at;
      int kind;  // 0 set, 1 update, 2 read, 3 state enter
      const ts::Call* c;
    };
    std::vector<Event> ev;
    for (auto& c : sets) ev.push_back({zt::idx(rec, c.pre), 0, &c});
    for (auto& c : updates) ev.push_back({zt::idx(rec, c.pre), 1, &c});
    for (auto& c : reads) ev.push_back({zt::idx(rec, c.pre), 2, &c});
    for (auto& c : enters) ev.push_back({zt::idx(rec, c.pre), 3, &c});
    std::sort(ev.begin(), ev.end(), [](const Event& a, const Event& b) { return a.at < b.at; });
    msm2host::HostStickLock lock;
    for (const Event& e : ev) {
      const ts::Call& c = *e.c;
      const uint64_t f = c.frame;
      if (e.kind == 0) {
        const ts::Regs& r = c.pre_regs();
        const ts::Call* s = next_after(rec, sticks, c);
        if (!s) fail("set without its StickWorldDirection call", f);
        nrenew += lock.lock() != nullptr;
        lock.set(zt::vec(c.pre_dump("dir")), r.xmm_f(2), ts::at<float>(s->post_dump("mag"), 0),
                 ts::at<float>(s->post_dump("angle"), 0), r.r9 & 0xff);
        nset++;
      } else if (e.kind == 1) {
        const uint32_t n = (uint32_t)c.pre_regs().rdx;
        chk.eq_u32(lock.lock() != nullptr, n, "stick locks in the update", f);
        if (n != 1 || !lock.lock()) continue;
        auto pre = c.pre_dump("c"), post = c.post_dump("c");
        chk.eq_u32(pre[0x25] & 3, 1, "live flags +0x25", f);
        chk.eq_bytes({(const uint8_t*)lock.lock(), sizeof(StickLock)}, pre.subspan(0x48, sizeof(StickLock)),
                     "lock before update", f);
        const ts::Call* p = zt::inner(rec, polars, c);
        if (!p) fail("update without its stick read", f);
        const float dt = float(sf(c.pre_regs().xmm_f(2)) * sf(ts::at<float>(pre, 0x18)));
        lock.update(dt, ts::at<float>(p->post_dump("mag"), 0), ts::at<float>(p->post_dump("angle"), 0));
        const bool removed = !zt::inner_all(rec, removes, c).empty();
        chk.eq_u32(lock.lock() == nullptr, removed, "removed by the update", f);
        if (lock.lock())
          chk.eq_bytes({(const uint8_t*)lock.lock(), sizeof(StickLock)}, post.subspan(0x48, sizeof(StickLock)),
                       "lock after update", f);
        nremove += removed;
        nupdate++;
      } else if (e.kind == 3) {
        const bool held = lock.lock() != nullptr;
        lock.stateChanged();
        nstate += held && !lock.lock();
      } else {
        Vec3 d{};
        const bool got = lock.read(d);
        const bool want = (c.post_regs().rax & 0xff) != 0;
        chk.eq_u32(got, want, "read result", f);
        if (want) zt::eq_vec(chk, d, zt::vec(c.post_dump("dir")), "read dir", f);
        nlocked += want;
        nread++;
      }
    }
  }
  std::printf("stick lock: %llu sets (%llu renewals), %llu updates (%llu removals), %llu removals at a state change, "
              "%llu reads (%llu locked)\n",
              (unsigned long long)nset, (unsigned long long)nrenew, (unsigned long long)nupdate,
              (unsigned long long)nremove, (unsigned long long)nstate, (unsigned long long)nread,
              (unsigned long long)nlocked);
  return chk.report();
}
