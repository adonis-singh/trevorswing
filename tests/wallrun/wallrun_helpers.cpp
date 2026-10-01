// Recorded check of the wall run helpers (harness/hook/specs/testset/wallrun.spec): each recorded call is
// replayed from its entry state and compared with the state at return.
//   local2world 0x1426cc0, world2local 0x1426590   whole driver (0x478 bytes)
//   lerp14 0x14237c0                                the 14 output floats
//   1413b90 TurnAway                                the returned direction
//   1414020 Clearance                               return value, with W from the enclosing Motion entry
//   speed 0x1423940                                 whole driver, configs from the wr_cfg_* calls inside it
// Usage: wallrun_helpers <recordings dir> <test set file> [session dir]
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "msm2/wallrun.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;

namespace {

std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

bool inside(const ts::Call& inner, const ts::Call& outer) {
  return inner.pre > outer.pre && inner.pre < outer.post && inner.pre->tid == outer.pre->tid;
}

// The pre dump `label` of c, or nullptr when the game could not read it (a null pointer in the chain).
const ts::Dump* pre_dump_if_readable(const ts::Call& c, const std::string& label) {
  for (const ts::DumpDef& def : c.hook->dumps)
    if (def.phase == 0 && def.label == label)
      for (const ts::Dump& d : c.pre->dumps)
        if (d.id == def.id) return d.ok ? &d : nullptr;
  __builtin_trap();
}

WallRunMove load(std::span<const uint8_t> d) {
  WallRunMove m;
  if (d.size() != sizeof m) __builtin_trap();
  std::memcpy(&m, d.data(), sizeof m);
  return m;
}

uint64_t session(ts::Checker& k, const std::string& dir) {
  ts::Recording rec = ts::Recording::load(dir);
  if (!rec.hook_by_name("wr_local2world")) {
    std::printf("%s: no wallrun.spec hooks\n", dir.c_str());
    return 0;
  }
  uint64_t before = k.checked;
  for (const char* name : {"wr_local2world", "wr_world2local"}) {
    bool fwd = name[3] == 'l';
    for (const ts::Call& c : rec.calls(name)) {
      WallRunMove m = load(c.pre_dump("this"));
      fwd ? ToWorld(m) : ToLocal(m);
      k.eq_bytes(span_of(&m, sizeof m), c.post_dump("this"), name, c.frame);
    }
  }
  for (const ts::Call& c : rec.calls("wr_lerp14")) {
    float a[16], b[16], out[16] = {};
    std::memcpy(a, c.pre_dump("a").data(), 64);
    std::memcpy(b, c.pre_dump("b").data(), 64);
    Lerp14(out, a, b, c.pre_regs().xmm_f(3));
    k.eq_bytes(span_of(out + 2, 56), c.post_dump("out").subspan(8), "lerp14", c.frame);
  }
  bool turn_dumps = false;
  for (const ts::DumpDef& def : rec.hook_by_name("wr_1413b90")->dumps) turn_dumps |= def.label == "a";
  if (turn_dumps)
  for (const ts::Call& c : rec.calls("wr_1413b90")) {
    Vec3 got = TurnAway(ts::at<Vec3>(c.pre_dump("a"), 0), ts::at<Vec3>(c.pre_dump("b"), 0));
    k.eq_bytes(span_of(&got, 12), c.post_dump("out"), "1413b90", c.frame);
  }
  // 0x1414020 inside Motion: with W present the result is W[+0x1c84] (W read at Motion entry).
  std::vector<ts::Call> motion = rec.calls("wr_motion");
  size_t j = 0;
  for (const ts::Call& c : rec.calls("wr_1414020")) {
    while (j < motion.size() && motion[j].post < c.pre) j++;
    if (j == motion.size() || !(motion[j].pre < c.pre && c.pre < motion[j].post)) continue;
    const ts::Dump* w = pre_dump_if_readable(motion[j], "wprobe");
    if (!w) continue;
    float w1c84;
    std::memcpy(&w1c84, w->data.data() + 0x1c84, 4);
    float got = Clearance(0, 0, 0, &w1c84);
    k.eq_bytes(span_of(&got, 4), span_of(c.post_regs().xmm[0], 4), "1414020", c.frame);
  }
  // 0x1423940 with the config blocks returned to it (first wr_cfg_* call of each kind inside the call).
  std::vector<ts::Call> cfg[4] = {rec.calls("wr_cfg_c6f0"), rec.calls("wr_cfg_ce90"), rec.calls("wr_cfg_dd60"),
                                  rec.calls("wr_cfg_d060")};
  for (const ts::Call& c : rec.calls("wr_speed")) {
    const uint8_t* blk[4];
    for (int i = 0; i < 4; ++i) {
      auto it = std::find_if(cfg[i].begin(), cfg[i].end(), [&](const ts::Call& x) { return inside(x, c); });
      if (it == cfg[i].end()) __builtin_trap();
      blk[i] = it->post_dump("ret").data();
    }
    WallRunSpeedPair a, b;
    WallRunConfig run;
    WallRunAngleConfig ang;
    std::memcpy(&a, blk[0], sizeof a);
    std::memcpy(&b, blk[1], sizeof b);
    std::memcpy(&run, blk[2], sizeof run);
    std::memcpy(&ang, blk[3], sizeof ang);
    WallRunMove m = load(c.pre_dump("this"));
    Speed(m, {&a, &b, &run, &ang}, c.pre_regs().xmm_f(1));
    k.eq_bytes(span_of(&m, sizeof m), c.post_dump("this"), "speed", c.frame);
  }
  std::printf("%s: %llu checks\n", dir.c_str(), (unsigned long long)(k.checked - before));
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallrun_helpers"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0;
  for (const std::string& d : dirs) n += session(k, d);
  if (!n) {
    std::printf("no wall run helper calls in the test set\n");
    return 1;
  }
  return k.report();
}
