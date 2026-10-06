// Replay of MSM2's rumble output stage on recordings with harness/hook/specs/testset/rumble.spec plus the sink's input
// (rumble_consume, data/scratch/claude-polish/bake.spec or rumble_dev.spec): in record order, each Consume 0x4cf47b0
// input goes through msm2::rumble::Consume and each publish 0x2d2b370 is checked against msm2::rumble::FrameEnd's
// (the peaks it publishes, bit-exact); each pad motor set 0x31c12f0 by the sound update against the last published
// peak, and each XInputSetState 0x3222230 against the pad's motors through PadMotor and XInputSpeed. Usage: rumble_sink_replay <session dir>...
#include <cstdio>
#include <cstring>
#include <map>

#include "recording.h"
#include "msm2/rumble_sink.h"

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker sink{"rumble sink"}, pad{"rumble pad"};
  for (int a = 1; a < argc; ++a) {
    ts::Recording rec = ts::Recording::load(argv[a], {"rumble_consume", "rumble_send", "rumble_motor", "rumble_xinput"});
    std::map<uint32_t, std::string> name;
    for (const auto& [id, h] : rec.hooks) name[id] = h.name;
    std::map<uint32_t, std::map<uint16_t, std::string>> label;
    for (const auto& [id, h] : rec.hooks)
      for (const ts::DumpDef& d : h.dumps) label[id][d.id] = d.label;
    auto dump = [&](const ts::CallRecord& r, const char* l) -> std::span<const uint8_t> {
      for (const ts::Dump& d : r.dumps)
        if (label[r.hook][d.id] == l) return d.data;
      std::fprintf(stderr, "%s: no dump %s\n", argv[a], l);
      std::abort();
    };
    msm2::rumble::Sink s;
    bool started = false;  // the port's sink starts at the first Consume seen
    float published[4] = {}, motors[2] = {};
    bool havePublished = false;
    unsigned haveMotors = 0;
    for (const ts::CallRecord& r : rec.records) {
      const std::string& h = name[r.hook];
      if (h == "rumble_consume") {
        const auto snk = dump(r, "sink"), buf = dump(r, "buf"), smp = dump(r, "samples"), args = dump(r, "args");
        if (!started) {
          s.idle = ts::at<uint32_t>(snk, 8), s.channels = ts::at<uint32_t>(snk, 0xc);
          started = true;
        }
        const uint16_t frames = ts::at<uint16_t>(buf, 0x10);
        const uint32_t channels = buf[8];
        if (smp.size() < size_t(channels) * frames * 4) {
          std::fprintf(stderr, "%s: samples dump too short\n", argv[a]);
          std::abort();
        }
        float samples[4 * 512];
        std::memcpy(samples, smp.data(), size_t(channels) * frames * 4);
        msm2::rumble::Consume(s, {samples, channels, frames}, ts::at<float>(args, 0), ts::at<float>(args, 4));
      } else if (h == "rumble_send" && started) {
        // 0x2d2b370 runs inside OnFrameEnd 0x4cf4990 on its publishing frames: the port's FrameEnd up to a publish
        float got[4] = {};
        int ends = 1;
        while (!msm2::rumble::FrameEnd(s, got)) {
          if (++ends > 3) {
            std::fprintf(stderr, "%s frame %llu: a publish the port's sink does not make\n", argv[a],
                         (unsigned long long)r.frame);
            std::abort();
          }
        }
        const auto peaks = dump(r, "peaks");
        for (int c = 0; c < 2; ++c) sink.eq_f32(got[c], ts::at<float>(peaks, 4 * c), "published peak", r.frame);
        std::memcpy(published, peaks.data(), 16);
        havePublished = true;
      } else if (h == "rumble_send") {
        std::memcpy(published, dump(r, "peaks").data(), 16);
        havePublished = true;
      } else if (h == "rumble_motor" && havePublished) {
        const auto args = dump(r, "args");  // rdx pad, r8 motor, xmm3 value
        const uint64_t motor = ts::at<uint64_t>(args, 8);
        const float v = ts::at<float>(args, 16);
        pad.eq_f32(v, published[motor], "sound update's motor value", r.frame);
        motors[motor] = msm2::rumble::PadMotor(v);
        haveMotors |= 1u << motor;
      } else if (h == "rumble_xinput" && haveMotors == 3) {
        const ts::Regs& g = *reinterpret_cast<const ts::Regs*>(dump(r, "regs").data());
        pad.eq_f32(motors[0], g.xmm_f(1), "left motor", r.frame);
        pad.eq_f32(motors[1], g.xmm_f(2), "right motor", r.frame);
        pad.eq_u32(msm2::rumble::XInputSpeed(motors[0]), msm2::rumble::XInputSpeed(g.xmm_f(1)), "left speed", r.frame);
        pad.eq_u32(msm2::rumble::XInputSpeed(motors[1]), msm2::rumble::XInputSpeed(g.xmm_f(2)), "right speed", r.frame);
      }
    }
  }
  const int rs = sink.report(), rp = pad.report();
  return rs | rp;
}
