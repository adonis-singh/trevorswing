// Checks that a recorded UpdateMotion call is complete: the original HeroStateSwingLocal::UpdateMotion
// 0x133b2b0, run on Linux on the recorded pre state with the recorded results of its stubbed calls and of the
// nested Physics world queries, reproduces the recorded driver, actor transform, processor and message.
#include <cstdio>
#include <cstdlib>

#include "compare.h"
#include "oracle.h"

namespace {

// Driver words the oracle points at its own objects.
bool motion_pointer_word(size_t off) {
  return ts::drv_pointer_word(off) || off == 0xf8 || off == 0xfc || off == 0x110 || off == 0x114;
}

// HeroStateSwingAction fields written by UpdateMotion: hash, size.
constexpr struct {
  uint32_t hash, size;
  const char* name;
} kFields[] = {{0xcb86ef8f, 12, "msg disp"},   {0xb37847ee, 12, "msg facing"}, {0x44d96bd9, 12, "msg vel"},
               {0x25f068d0, 12, "msg dir"},    {0x5becae87, 4, "msg yawrate"}, {0x7a248ff0, 1, "msg flag"}};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"swing_motion_oracle"};
  ts::FieldStats st;
  for (auto& dir : ts::sessions(argc, argv)) {
    auto rec = ts::Recording::load(dir);
    auto cases = ts::motion_cases(rec);
    uint64_t before = chk.failed, n0 = chk.checked;
    for (auto& c : cases) {
      auto r = ts::run_original_motion(c);
      auto& mr = ts::motion_replay();
      chk.eq_u32((uint32_t)r.query_errors, 0, "world query count", c.frame);
      chk.eq_u32((uint32_t)r.call_errors, 0, "stubbed call count", c.frame);
      for (size_t off = 0; off + 4 <= c.drv_post.size(); off += 4) {
        if (motion_pointer_word(off)) continue;
        char label[32];
        std::snprintf(label, sizeof label, "drv+0x%03zx", off);
        if (!chk.eq_u32(ts::at<uint32_t>(r.drv, off), ts::at<uint32_t>(c.drv_post, off), label, c.frame))
          st.bad[off]++;
      }
      for (size_t off = 0; off < 64; off += 4) {
        char label[32];
        std::snprintf(label, sizeof label, "xform+0x%02zx", off);
        chk.eq_u32(ts::at<uint32_t>(r.xform, off), ts::at<uint32_t>(c.phys.actorxf, off), label, c.frame);
      }
      chk.eq_u32(r.f110, c.f110_post, "[drv+0x110]+0xa54", c.frame);
      chk.eq_bytes(r.camhint, c.phys.camhint_post, "camhint", c.frame);
      chk.eq_u32(r.trk76c, c.phys.trk76c_post, "trk+0x76c", c.frame);
      chk.eq_u32((uint32_t)mr.posted, c.has_msg ? 1 : 0, "messages posted", c.frame);
      if (c.has_msg && mr.posted) {
        chk.eq_bytes(r.proc, c.proc_post, "processor", c.frame);
        for (auto& f : kFields) {
          int idx = ts::msg_slot(f.hash);
          if (idx < 0) continue;  // not a field of this message type; the original writes it to slot -1
          if (32 * (size_t)idx + f.size > c.msgf.size()) {
            std::fprintf(stderr, "message field 0x%08x has slot %d\n", f.hash, idx);
            return 1;
          }
          chk.eq_bytes({mr.msg + 0x10 + 32 * idx, f.size}, {c.msgf.data() + 32 * idx, f.size}, f.name, c.frame);
        }
        if (!chk.eq_bytes({mr.msg + 0x410, 0x28}, c.msgm, "msg set/counts", c.frame) && getenv("MOTION_DEBUG")) {
          for (int k = 0; k < 0x28; ++k) std::printf("%02x/%02x ", mr.msg[0x410 + k], c.msgm[k]);
          std::printf("\n");
        }
      }
      uint8_t p0 = c.drv[0x72f], p1 = c.drv_post[0x72f];
      chk.eq_u32((uint32_t)mr.sent.size(), (p0 != 0xff && p0 != p1) ? 1 : 0, "pitch messages", c.frame);
    }
    std::printf("%s: %zu UpdateMotion calls, %llu checks, %llu mismatches\n", dir.c_str(), cases.size(),
                (unsigned long long)(chk.checked - n0), (unsigned long long)(chk.failed - before));
  }
  st.print("swing_motion_oracle");
  return chk.report();
}
