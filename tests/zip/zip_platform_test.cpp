// The zip's platform callbacks (zip.spec zip_pbatch / zip_dbatch): every recorded processor batch
// HeroStateWebZip_BatchB 0x1392610 and driver batch HeroStateWebZipLocal_BatchB 0x1395ad0 runs ProcPlatformMoved /
// DriverPlatformMoved on the recorded state before the call, with the platform yaw and transformed points of the
// calls inside it (zip_plat_yaw, zip_plat_pt), and compares the state after. The driver is compared from +0x140:
// the batch's base-state calls 0x29ba030 / 0x119fae0 write the base part.
#include <cstddef>

#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"zip_platform"};
  uint64_t nproc = 0, ndrv = 0, nlive = 0, nmoved = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, chk);
    auto rec = ts::Recording::load(dir, {"zip_pbatch", "zip_dbatch", "zip_plat_yaw", "zip_plat_pt"});
    if (!rec.hook_by_name("zip_pbatch")) continue;
    const auto yaws = rec.calls("zip_plat_yaw"), pts = rec.calls("zip_plat_pt");
    for (const char* name : {"zip_pbatch", "zip_dbatch"}) {
      const bool proc = name[4] == 'p';
      for (const ts::Call& c : rec.calls(name)) {
        const uint64_t f = c.frame;
        if ((uint32_t)c.pre_regs().rdx != 1) {
          std::fprintf(stderr, "frame %llu: batch of more than one state\n", (unsigned long long)f);
          return 1;
        }
        auto pre = c.pre_dump(proc ? "proc" : "drv"), post = c.post_dump(proc ? "proc" : "drv");
        zt::RecPlatform w(chk);
        w.frame = f;
        w.yaws = zt::inner_all(rec, yaws, c);
        w.pts = zt::inner_all(rec, pts, c);
        const bool live = (pre[0x25] & 3) == 1;
        size_t from = 0;
        std::vector<uint8_t> got(pre.begin(), pre.end());
        if (proc) {
          WebZipProc p = zt::load<WebZipProc>(pre);
          if (live) ProcPlatformMoved(p, w);
          std::memcpy(got.data(), &p, sizeof p);
          nmoved += live && std::memcmp(&p.target, pre.data() + offsetof(WebZipProc, target), sizeof p.target);
          nproc++;
        } else {
          WebZipDrv d = zt::load<WebZipDrv>(pre);
          if (live) DriverPlatformMoved(d, w);
          std::memcpy(got.data(), &d, sizeof d);
          from = 0x140;
          ndrv++;
        }
        w.done();
        chk.eq_bytes({got.data() + from, got.size() - from}, post.subspan(from), proc ? "processor" : "driver", f);
        nlive += live;
      }
    }
  }
  std::printf("platform callbacks: %llu processor, %llu driver, %llu live, %llu processor targets moved\n",
              (unsigned long long)nproc, (unsigned long long)ndrv, (unsigned long long)nlive,
              (unsigned long long)nmoved);
  return chk.report();
}
