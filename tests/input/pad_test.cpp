// Differential test of the pad -> Input_Axis pipeline (harness/hook/specs/testset/input.spec, docs/re/input.md).
//  in_xpad  0x3221970: XInputStick from the raw shorts and the device's dead zone settings, vs the
//           device's stick floats and the returned flag.
//  in_shape 0x2a263f0: the shaper input is (-X, Y) of the last converted stick; ShapeStick for mode bit 2,
//           the camera stick callback (DeadZone 0.24/0.88/0.16) for mode bit 8, the raw pair otherwise;
//           vs the axis table entries x, y and the length entry. MoveStick/CameraStick from the raw shorts too.
//  sw_axis  0x348aad0 (calls made for StickWorldDirection) with window >= 1e-4: SourceValue of every
//           source walked (in_hist) folded with SelectAxis, vs the returned value.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <optional>
#include <vector>

#include "msm2/input.h"
#include "msm2/math.h"
#include "msm2/stick.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::input;

namespace {

[[noreturn]] void die(const char* what, uint64_t frame) {
  std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
  std::abort();
}

const ts::Dump* pre_dump_opt(const ts::Call& c, const char* label) {
  for (auto& def : c.hook->dumps)
    if (def.phase == 0 && def.label == label)
      for (auto& d : c.pre->dumps)
        if (d.id == def.id) return d.ok ? &d : nullptr;
  die("missing dump definition", c.frame);
}

const ts::CallRecord* g_base;
size_t pre_ix(const ts::Call& c) { return c.pre - g_base; }
size_t post_ix(const ts::Call& c) { return c.post - g_base; }

std::vector<const ts::Call*> inside(const std::vector<ts::Call>& cs, const ts::Call& outer) {
  std::vector<const ts::Call*> out;
  auto it = std::lower_bound(cs.begin(), cs.end(), pre_ix(outer),
                             [](const ts::Call& c, size_t ix) { return pre_ix(c) < ix; });
  for (; it != cs.end() && pre_ix(*it) < post_ix(outer); ++it)
    if (it->pre->tid == outer.pre->tid) out.push_back(&*it);
  return out;
}

// Last call of `cs` that returned before record index ix, or nullptr.
const ts::Call* last_before(const std::vector<const ts::Call*>& cs, size_t ix) {
  auto it = std::lower_bound(cs.begin(), cs.end(), ix, [](const ts::Call* c, size_t i) { return post_ix(*c) < i; });
  return it == cs.begin() ? nullptr : *(it - 1);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("in_shape")) {
      std::printf("%s: no input hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"input_pad " + dir};
    auto xpads = rec.calls("in_xpad");
    auto shapes = rec.calls("in_shape");
    auto hists = rec.calls("in_hist");
    auto axes = rec.calls("sw_axis");

    std::vector<const ts::Call*> sticks[2];
    uint64_t nStick = 0, nTrigger = 0;
    for (auto& c : xpads) {
      auto& r = c.pre_regs();
      int idx = int(r.rdx);
      if (idx < 2) {
        auto dz = c.pre_dump("dz");
        float v;
        bool moved = XInputTrigger(int16_t(r.r8), ts::at<uint8_t>(dz, idx) != 0, ts::at<uint8_t>(dz, 4 + idx) != 0,
                                   ts::at<int32_t>(dz, 8), &v);
        chk.eq_f32(v, ts::at<float>(c.post_dump("val"), 4 * idx), "trigger", c.frame);
        chk.eq_u32(moved, uint32_t(c.post_regs().rax & 0xff), "trigger moved", c.frame);
        if (ts::at<uint8_t>(dz, idx) && ts::at<uint8_t>(dz, 4 + idx) && ts::at<int32_t>(dz, 8) == 30 && r.r8 < 256) {
          float hv;
          chk.eq_u32(Trigger(uint8_t(r.r8), &hv), moved, "Trigger pressed", c.frame);
          chk.eq_f32(hv, v, "Trigger value", c.frame);
        }
        nTrigger++;
        continue;
      }
      int side = idx - 2;
      auto dz = c.pre_dump("dz");
      bool deadzone = ts::at<uint8_t>(dz, 2 + side) != 0;
      bool rescale = ts::at<uint8_t>(dz, 6 + side) != 0;
      int32_t radius = ts::at<int32_t>(dz, 0xc + 4 * side);
      float x, y;
      bool moved = XInputStick(side ? Stick::Right : Stick::Left, int16_t(r.r8), int16_t(r.r9), deadzone, rescale,
                               radius, &x, &y);
      auto val = c.post_dump("val");
      chk.eq_f32(x, ts::at<float>(val, 8 + 8 * side), "stick x", c.frame);
      chk.eq_f32(y, ts::at<float>(val, 12 + 8 * side), "stick y", c.frame);
      chk.eq_u32(moved, uint32_t(c.post_regs().rax & 0xff), "stick moved", c.frame);
      sticks[side].push_back(&c);
      nStick++;
    }

    uint64_t nShape = 0, nRaw = 0, nChain = 0, nCallback = 0;
    uint32_t modes[4] = {};
    for (auto& c : shapes) {
      auto& r = c.pre_regs();
      if (uint32_t(r.rcx) != 0) die("shaper call for a player other than 0", c.frame);
      int side = int(r.rdx);
      auto stk = c.pre_dump("stk");
      int ix = int(r.r8), iy = ts::at<int32_t>(stk, 0x28), il = ts::at<int32_t>(stk, 0x38);
      float x = r.xmm_f(3), y = ts::at<float>(stk, 0x30);
      if (const ts::Call* p = last_before(sticks[side & 1], pre_ix(c))) {
        auto val = p->post_dump("val");
        chk.eq_f32(x, -ts::at<float>(val, 8 + 8 * (side & 1)), "shaper input x = -stick x", c.frame);
        chk.eq_f32(y, ts::at<float>(val, 12 + 8 * (side & 1)), "shaper input y = stick y", c.frame);
        nChain++;
      }
      uint32_t mode = ts::at<uint32_t>(c.pre_dump("cfg"), side * 0x28 + 8);
      if (side < 0 || side > 3) die("shaper side out of range", c.frame);
      modes[side] |= 1u << (mode & 0xf);
      if (mode & 2) {
        ShapeStick(&x, &y);
        nShape++;
      } else if (mode & 4) {
        die("stick mode 4 (0x2a25b30) is not ported", c.frame);
      } else if (mode & 8) {
        if (ts::at<uint64_t>(c.pre_dump("cfg"), side * 0x28) != rec.image_base + 0x33611c0)
          die("stick callback other than 0x33611c0", c.frame);
        bool radial = ts::at<uint8_t>(c.pre_dump("radial"), 0) != 0;
        stick::DeadZone(&x, &y, 0.24f, 0.88f, 0.16f, radial);
        if (const ts::Call* p = last_before(sticks[1], pre_ix(c))) {
          float hx, hy;
          CameraStick(int16_t(p->pre_regs().r8), int16_t(p->pre_regs().r9), radial, &hx, &hy);
          chk.eq_f32(hx, ts::at<float>(c.post_dump("out"), 4 * ix), "CameraStick x", c.frame);
          chk.eq_f32(hy, ts::at<float>(c.post_dump("out"), 4 * iy), "CameraStick y", c.frame);
        }
        nCallback++;
      } else {
        nRaw++;
      }
      auto out = c.post_dump("out");
      chk.eq_f32(x, ts::at<float>(out, 4 * ix), "shaped x", c.frame);
      chk.eq_f32(y, ts::at<float>(out, 4 * iy), "shaped y", c.frame);
      chk.eq_f32(std::sqrt(fmax_sse(y * y + x * x, 0.0f)), ts::at<float>(out, 4 * il), "stick length", c.frame);
    }

    uint64_t nAvg = 0, nNow = 0, nSources = 0;
    for (auto& c : axes) {
      float window = c.pre_regs().xmm_f(2);
      if (!(0.0001f <= window)) {
        nNow++;
        continue;
      }
      float acc = 0.0f;
      for (const ts::Call* h : inside(hists, c)) {
        auto& r = h->pre_regs();
        if (r.xmm_u(3) != __builtin_bit_cast(uint32_t, window)) die("history walk window differs", c.frame);
        auto hd = h->pre_dump("hist");
        History hist{ts::at<float>(hd, 8), ts::at<float>(hd, 0xc), nullptr};
        Ring ring{};
        if (ts::at<uint64_t>(hd, 0x10) != 0) {
          const ts::Dump* rd = pre_dump_opt(*h, "ring");
          if (!rd) die("unreadable history ring", c.frame);
          ring = {ts::at<int32_t>(rd->data, 0), ts::at<int32_t>(rd->data, 4), ts::at<int32_t>(rd->data, 8),
                  (const float*)(rd->data.data() + 0xc)};
          if (ring.capacity * 8 + 0xc > int32_t(rd->data.size())) die("history ring larger than its dump", c.frame);
          hist.ring = &ring;
        }
        auto cx = h->pre_dump("ctx");
        DtRing dts{ts::at<int32_t>(cx, 0), ts::at<int32_t>(cx, 8), nullptr};
        auto dd = h->pre_dump("dts");
        if (dts.size * 4 > int32_t(dd.size())) die("frame dt ring larger than its dump", c.frame);
        dts.dts = (const float*)dd.data();
        acc = SelectAxis(acc, SourceValue(hist, dts, window, ts::at<double>(h->pre_dump("fdt"), 0)));
        nSources++;
      }
      chk.eq_f32(acc, c.post_regs().xmm_f(0), "Input_Axis", c.frame);
      nAvg++;
    }

    // Host model: MoveStick from the raw shorts of the last left-stick conversion, Track fed once per
    // frame with the frame dt the history walk saw; checked once the value ring is full.
    std::map<uint64_t, double> frameDt;
    for (auto& h : hists) frameDt.emplace(h.frame, ts::at<double>(h.pre_dump("fdt"), 0));
    struct Tracks {
      Track x, y;
    };
    std::optional<Tracks> tr;
    uint64_t lastFrame = ~0ull, nHost = 0;
    for (auto& c : axes) {
      uint32_t hash = uint32_t(c.pre_regs().rdx);
      if (hash != 0x4453c00 && hash != 0x73420c96) continue;
      if (c.frame != lastFrame) {
        const ts::Call* p = last_before(sticks[0], pre_ix(c));
        auto dt = frameDt.find(c.frame);
        if (!p || dt == frameDt.end()) {
          tr.reset();
          lastFrame = ~0ull;
          continue;
        }
        if (!tr || c.frame != lastFrame + 1) tr.emplace();
        float x, y;
        MoveStick(int16_t(p->pre_regs().r8), int16_t(p->pre_regs().r9), &x, &y);
        tr->x.frame(x, dt->second);
        tr->y.frame(y, dt->second);
        lastFrame = c.frame;
      }
      if (!tr) continue;
      const Track& t = hash == 0x4453c00 ? tr->x : tr->y;
      if (t.frames() < 60) continue;
      chk.eq_f32(t.read(c.pre_regs().xmm_f(2)), c.post_regs().xmm_f(0), "host Track Input_Axis", c.frame);
      nHost++;
    }
    std::printf("%s: %llu stick + %llu trigger conversions, %llu shaper calls (%llu shaped, %llu raw, %llu "
                "chained), %llu Input_Axis averaged over %llu sources (%llu current-value reads not checked)\n",
                dir.c_str(), (unsigned long long)nStick, (unsigned long long)nTrigger,
                (unsigned long long)(nShape + nRaw), (unsigned long long)nShape, (unsigned long long)nRaw,
                (unsigned long long)nChain, (unsigned long long)nAvg, (unsigned long long)nSources,
                (unsigned long long)nNow);
    std::printf("  host model (MoveStick + Track) vs Input_Axis: %llu reads\n", (unsigned long long)nHost);
    std::printf("  shaper modes seen per side (bit n = mode word & 0xf == n): %x %x %x %x, %llu camera stick callback "
                "(mode 8) calls\n",
                modes[0], modes[1], modes[2], modes[3], (unsigned long long)nCallback);
    rc |= chk.report();
  }
  return rc;
}
