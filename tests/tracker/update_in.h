// The inputs of a recorded tracker update 0xf2f120 (tracker_update.spec trk_update) as msm2::tracker::UpdateIn:
// HeroSwingConfig and its momentum arrays, the swing setups and their drag items, HeroTraversalConfig, MoverStandard,
// HTM +0x740..+0x807 and +0xae0. The pointers point into the call's dumps.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../zip/zip_common.h"
#include "msm2/state.h"
#include "msm2/tracker_update.h"

namespace tracker_rec {

[[noreturn]] inline void fail(const char* what, uint64_t frame) {
  std::fflush(stdout);
  std::fprintf(stderr, "%s (frame %llu)\n", what, (unsigned long long)frame);
  std::abort();
}

inline const ts::Dump* need(const ts::Recording& rec, const ts::Call& c, const char* label) {
  const ts::Dump* d = zt::raw(rec, c.pre, label);
  if (!d) fail(label, c.frame);
  return d;
}

template <class T>
T rd(const uint8_t* p, uint32_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

// The dumped array an int64 reference in a config points to (absolute address, dumped by the spec).
inline const uint8_t* array(const ts::Recording& rec, const ts::Call& c, const uint8_t* cfg, uint32_t ref,
                            uint32_t count, uint32_t stride, const char* label) {
  const uint32_t n = rd<uint32_t>(cfg, count);
  if (n == 0) return nullptr;
  const ts::Dump* d = need(rec, c, label);
  const int64_t p = rd<int64_t>(cfg, ref);
  if (p < 0 || (uint64_t)p != d->addr || n * stride > d->data.size()) fail(label, c.frame);
  return d->data.data();
}

inline msm2::tracker::UpdateIn updateIn(const ts::Recording& rec, const ts::Call& c) {
  using namespace msm2::tracker;
  const bool alt = c.pre_dump("swflag")[0] != 0;
  const uint8_t* cfg = need(rec, c, alt ? "swcfg1" : "swcfg0")->data.data();
  const char* sfx = alt ? "1" : "0";
  UpdateIn in{};
  in.dt = c.pre_regs().xmm_f(1);
  in.momentum.config = cfg;
  const char* dk[4] = {"dk%sa", "dk%sb", "dk%sc", "dk%sd"};
  for (int i = 0; i < 4; i++) {
    char l[8];
    std::snprintf(l, sizeof l, dk[i], sfx);
    in.momentum.decay[i] = array(rec, c, cfg, 0xc18 + 0x10 * i, 0xc20 + 0x10 * i, 0x18, l);
  }
  in.momentum.stages = array(rec, c, cfg, 0xc58, 0xc60, 0x28, (std::string("ms") + sfx).c_str());

  auto setup = [&](const char* name, const char* drag) {
    const uint8_t* s = need(rec, c, name)->data.data();
    return SwingSetup{s, array(rec, c, s, 0x1c8, 0x1d0, 0x30, drag)};
  };
  auto psp = c.pre_dump("psp");
  const uint64_t f28 = ts::at<uint64_t>(psp, 0x60), f48 = ts::at<uint64_t>(psp, 0x80);
  const bool flag = c.pre_dump("psflag")[0] != 0;
  auto pick = [&](const char* name, const char* drag) {
    if (f48) return setup("psf48", "drf48");
    if (flag && f28) return setup("psf28", "drf28");
    return setup(name, drag);
  };
  in.low = pick("psee8", "dree8");
  in.high = pick("psec8", "drec8");
  in.fixed = pick("psf08", "drf08");
  in.dataOverride = f48 != 0;
  if (ts::at<uint64_t>(c.pre_dump("trk"), 0x190)) in.trackerSetup = setup("ovr", "drovr");

  const bool own = ts::at<uint64_t>(c.pre_dump("htcp"), 0) != 0;
  in.fall = zt::load<FallSpeedConfig>(c.pre_dump(own ? "htc0" : "htc1"));
  msm2::state::MoverStandard mover;
  auto md = c.pre_dump("mover");
  std::memcpy(&mover, md.data(), sizeof mover);
  in.moverVel = msm2::state::MoverVelocity(mover, false);
  in.moverVelNoPlatform = msm2::state::MoverVelocity(mover, true);
  in.mover716 = md[0x716];
  in.moverHeight = ts::at<float>(md, 0x448);
  auto tm = c.pre_dump("tm");  // HTM +0x740
  in.tm740 = zt::vec(tm, 0);
  in.tm760 = zt::vec(tm, 0x20);
  in.tm7a8 = zt::vec(tm, 0x68);
  in.tmNoSpeedMomentum = (ts::at<uint32_t>(tm, 0x90) >> 12) & 1;
  in.tm7d4 = ts::at<float>(tm, 0x94);
  in.tmFixedSetup = (tm[0xbf] >> 2) & 1;
  in.tm802b5 = (tm[0xc2] >> 5) & 1;
  in.tmAe0 = ts::at<uint32_t>(c.pre_dump("tmae0"), 0) != 0;
  return in;
}

}  // namespace tracker_rec
