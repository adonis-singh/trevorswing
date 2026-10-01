// Differential test of StickWorldDirection 0x144e060 (harness/hook/specs/testset/stick.spec). Each recorded
// call is replayed from its arguments, the two Input_Axis results (sw_axis), the camera rows (sw_cam), the
// up vector (sw_basis pre), the input lock timer and the radial dead zone switch. Compared: the returned
// direction, *mag and *ang (when the caller passes them), and the camera basis 0x144d500 (sw_basis post).
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "msm2/stick.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::stick;

namespace {

[[noreturn]] void die(const char* what, uint64_t frame) {
  std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
  std::abort();
}

template <class T>
T load(std::span<const uint8_t> d) {
  if (d.size() < sizeof(T)) die("short dump", 0);
  T v;
  std::memcpy(&v, d.data(), sizeof(T));
  return v;
}

// Dump of a pre record by label, or nullptr when it was not readable (null pointer in the game).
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

// Calls of `cs` (sorted by pre record) made inside `outer` on its thread.
std::vector<const ts::Call*> inside(const std::vector<ts::Call>& cs, const ts::Call& outer) {
  std::vector<const ts::Call*> out;
  auto it = std::lower_bound(cs.begin(), cs.end(), pre_ix(outer),
                             [](const ts::Call& c, size_t ix) { return pre_ix(c) < ix; });
  for (; it != cs.end() && pre_ix(*it) < post_ix(outer); ++it)
    if (it->pre->tid == outer.pre->tid) out.push_back(&*it);
  return out;
}

struct Replay : Source {
  bool hasTransform = false;
  Vec3 row2{};
  float scaleZ = 0;
  float lock = 0, lockMax = 0;
  bool radial = false;
  float ax[2]{};
  uint32_t hash[2]{};
  float window = 0;
  int nAxis = 0;
  Vec3 upv{};
  Mat3 cam{};
  uint32_t heldHash = 0;
  bool held = false;
  uint64_t frame = 0;

  bool override_stick(Vec3*, float*, float*) override { return false; }
  bool transform(Vec3* r, float* s) override {
    *r = row2;
    *s = scaleZ;
    return hasTransform;
  }
  bool has_input() override { return true; }
  bool has_device() override { return true; }
  float lock_time() override { return lock; }
  float lock_limit() override { return lockMax; }
  float axis(uint32_t h, float w) override {
    if (nAxis >= 2 || h != hash[nAxis] || __builtin_bit_cast(uint32_t, w) != __builtin_bit_cast(uint32_t, window))
      die("Input_Axis call does not match the recording", frame);
    return ax[nAxis++];
  }
  bool action_held(uint32_t h) override {
    if (h != heldHash) die("halving action does not match the recording", frame);
    return held;
  }
  bool radial_deadzone() override { return radial; }
  Vec3 up() override { return upv; }
  Mat3 camera() override { return cam; }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("sw_basis")) {
      std::printf("%s: no stick hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"input_stick " + dir};
    auto sticks = rec.calls("stick_world_dir");
    auto axes = rec.calls("sw_axis");
    auto bases = rec.calls("sw_basis");
    auto cams = rec.calls("sw_cam");
    auto helds = rec.calls("sw_held");
    uint64_t nRead = 0, nLocked = 0, nSnap = 0, nRealign = 0, nUpArg = 0, nRadial = 0, nHalve = 0;
    for (auto& c : sticks) {
      auto& r = c.pre_regs();
      auto stk = c.pre_dump("stk");
      auto args = c.pre_dump("args");
      Args a{};
      a.realign = ts::at<uint8_t>(stk, 0x28) != 0;
      a.window = ts::at<float>(stk, 0x30);
      a.deadzone = ts::at<float>(stk, 0x38);
      uint64_t upPtr = ts::at<uint64_t>(args, 0x00);
      a.hashX = ts::at<uint32_t>(args, 0x08);
      a.hashY = ts::at<uint32_t>(args, 0x10);
      a.noOverride = ts::at<uint8_t>(args, 0x18) != 0;
      a.snap = ts::at<uint8_t>(args, 0x20) != 0;
      a.halveAction = ts::at<uint32_t>(args, 0x28);

      Replay src;
      src.frame = c.frame;
      if (auto* xf = pre_dump_opt(c, "xf")) {
        src.hasTransform = true;
        src.row2 = {ts::at<float>(xf->data, 0x20), ts::at<float>(xf->data, 0x24), ts::at<float>(xf->data, 0x28)};
        src.scaleZ = ts::at<float>(xf->data, 0x78);
      }
      src.lock = ts::at<float>(c.pre_dump("lock"), 0);
      src.lockMax = ts::at<float>(c.pre_dump("lockmax"), 0);
      src.radial = ts::at<uint8_t>(c.pre_dump("radial"), 0) != 0;
      bool locked = src.lock >= src.lockMax;

      auto ax = inside(axes, c);
      auto bs = inside(bases, c);
      auto hd = inside(helds, c);
      if (hd.size() > 1 || (!hd.empty() && !a.halveAction)) die("unexpected binding read", c.frame);
      src.heldHash = a.halveAction;
      src.held = !hd.empty() && (hd[0]->post_regs().rax & 0xff) != 0;
      nHalve += src.held;
      if (locked) {
        if (!ax.empty() || !bs.empty()) die("locked stick read made Input_Axis/basis calls", c.frame);
        nLocked++;
      } else {
        if (ax.size() != 2 || bs.size() != 1) die("stick read without 2 Input_Axis calls and 1 basis call", c.frame);
        for (int i = 0; i < 2; i++) {
          src.hash[i] = uint32_t(ax[i]->pre_regs().rdx);
          src.ax[i] = ax[i]->post_regs().xmm_f(0);
        }
        src.window = ax[0]->pre_regs().xmm_f(2);
        const ts::Call& b = *bs[0];
        auto cm = inside(cams, b);
        if (cm.size() != 1) die("basis call without its camera call", c.frame);
        src.cam = load<Mat3>(cm[0]->post_dump("m"));
        src.upv = load<Vec3>(b.pre_dump("up"));
        bool realign = (b.pre_regs().r8 & 0xff) != 0;
        Mat3 basis = CameraBasis(src.cam, src.upv, realign);
        chk.eq_bytes({(const uint8_t*)&basis, sizeof basis}, b.post_dump("basis"), "camera basis", c.frame);
        nRead++;
        nSnap += a.snap;
        nRealign += a.realign;
        nUpArg += upPtr != 0;
        nRadial += src.radial;
      }
      if (upPtr) a.up = &src.upv;

      float mag = 0, ang = 0;
      Vec3 d = StickWorldDirection(src, a, r.r8 ? &mag : nullptr, r.r9 ? &ang : nullptr);
      if (!locked && src.nAxis != 2) die("port did not read both axes", c.frame);
      chk.eq_bytes({(const uint8_t*)&d, sizeof d}, c.post_dump("dir"), "dir", c.frame);
      if (r.r8) chk.eq_f32(mag, ts::at<float>(c.post_dump("mag"), 0), "mag", c.frame);
      if (r.r9) chk.eq_f32(ang, ts::at<float>(c.post_dump("ang"), 0), "ang", c.frame);
    }
    std::printf("%s: %zu calls, %llu stick reads (%llu snap, %llu realign, %llu up argument, %llu radial, "
                "%llu halved), %llu locked\n",
                dir.c_str(), sticks.size(), (unsigned long long)nRead, (unsigned long long)nSnap,
                (unsigned long long)nRealign, (unsigned long long)nUpArg, (unsigned long long)nRadial,
                (unsigned long long)nHalve, (unsigned long long)nLocked);
    rc |= chk.report();
  }
  return rc;
}
