// Web-zip animation driver 0x139caf0 and HeroStateAirDive's DivePitch 0x12d2800 (port/anim/zip_anim.cpp)
// against recorded calls (spec: harness/hook/specs/testset/anim.spec). ZipAnimVars must make the recorded
// SetVariable calls (hash and value bits, in order); DivePitch must return the recorded xmm0.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "msm2/anim_zip.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::anim;

namespace {

constexpr uint64_t kZipLo = 0x139caf0, kZipHi = 0x139cf48;
constexpr uint64_t kVtZipToVent = 0x546ae58;  // vf22 0x1408150: target at +0x540
constexpr uint64_t kVtTarget1f4[] = {0x5464540, 0x54646b0, 0x5464f68, 0x5467670};  // vf22 0x1398fd0

struct SetVarCall {
  uint32_t hash, bits;
};

struct Replay final : AnimGraph {
  std::vector<SetVarCall> want;
  size_t i = 0;
  std::string err;

  void fail(const std::string& s) {
    if (err.empty()) err = s + " (call " + std::to_string(i) + ")";
  }
  void SetVar(uint32_t hash, float v) override {
    if (!err.empty()) return;
    if (i >= want.size()) return fail("extra SetVariable");
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    char b[160];
    if (hash != want[i].hash || bits != want[i].bits) {
      std::snprintf(b, sizeof b, "SetVariable 0x%08x %08x, recorded 0x%08x %08x", hash, bits, want[i].hash,
                    want[i].bits);
      return fail(b);
    }
    i++;
  }
  float LayerTime(int) override { __builtin_trap(); }
  float LayerDuration(int) override { __builtin_trap(); }
  float LayerPhase(int) override { __builtin_trap(); }
  bool NearEnd(float, int) override { __builtin_trap(); }
  void Restart(int) override { __builtin_trap(); }
  void SetRate(float, int) override { __builtin_trap(); }
  uint32_t Request(uint32_t, float) override { __builtin_trap(); }
  bool LayerInstance(int) override { __builtin_trap(); }
  bool HandleInstance(uint32_t) override { __builtin_trap(); }
  void SetInstanceFlag(uint32_t) override { __builtin_trap(); }
  void TrackerReset() override { __builtin_trap(); }
};

size_t idx(const ts::Recording& rec, const ts::CallRecord* r) { return (size_t)(r - rec.records.data()); }

// SetVariable calls made by the code of 0x139caf0 between its entry and return.
std::vector<SetVarCall> setvars(const ts::Recording& rec, const ts::Call& c) {
  const ts::HookDef* sv = rec.hook_by_name("anim_setvar");
  std::vector<SetVarCall> out;
  for (size_t i = idx(rec, c.pre) + 1; i < idx(rec, c.post); i++) {
    const ts::CallRecord& r = rec.records[i];
    if (r.tid != c.pre->tid || r.hook != sv->id || r.phase != 0) continue;
    ts::Call sc{sv, r.seq, r.frame, &r, nullptr};
    uint64_t ret = ts::at<uint64_t>(sc.pre_dump("ret"), 0) - rec.image_base;
    if (ret < kZipLo || ret >= kZipHi) continue;
    const ts::Regs& R = sc.pre_regs();
    out.push_back({(uint32_t)R.rdx, R.xmm_u(2)});
  }
  return out;
}

}  // namespace

int main(int, char** argv) {
  ts::set_game_mxcsr();
  std::vector<std::string> dirs = ts::testset(argv[1], argv[2]);
  std::filesystem::path dev = std::filesystem::path(argv[1]) / "dev";
  if (std::filesystem::exists(dev))
    for (auto& e : std::filesystem::directory_iterator(dev))
      if (e.path().filename().string().rfind("anim", 0) == 0) dirs.push_back(e.path().string());

  ts::Checker zip{"anim_zip_vars"}, dive{"anim_dive_pitch"};
  for (auto& dir : dirs) {
    if (!std::filesystem::exists(dir + "/rec.bin")) continue;
    ts::Recording rec = ts::Recording::load(dir);
    bool hasZip = rec.hook_by_name("anim_zip_vars") != nullptr;
    bool hasDive = rec.hook_by_name("anim_dive_pitch") != nullptr;
    if (!hasZip && !hasDive) continue;
    std::printf("%s\n", dir.c_str());

    if (hasZip)
      for (auto& c : rec.calls("anim_zip_vars")) {
        auto proc = c.pre_dump("proc");
        uint64_t vt = ts::at<uint64_t>(proc, 0) - rec.image_base;
        size_t targetOff = 0;
        if (vt == kVtZipToVent) targetOff = 0x540;
        for (uint64_t v : kVtTarget1f4)
          if (vt == v) targetOff = 0x1f4;
        if (!targetOff) {
          std::fprintf(stderr, "frame %llu: unknown zip processor vtable 0x%llx\n", (unsigned long long)c.frame,
                       (unsigned long long)vt);
          __builtin_trap();
        }
        Mat4 target, actor;
        std::memcpy(&target, proc.data() + targetOff, 64);
        std::memcpy(&actor, c.pre_dump("actor").data(), 64);
        Replay g;
        g.want = setvars(rec, c);
        ZipAnimVars(ZipAnimProcAt(proc.data()), target, actor, (uint32_t)c.pre_regs().rdx, g);
        if (g.err.empty() && g.i != g.want.size()) g.fail("missing SetVariable");
        zip.checked++;
        if (!g.err.empty() && zip.failed++ < 8)
          std::fprintf(stderr, "[anim_zip_vars] frame %llu vt 0x%llx: %s\n", (unsigned long long)c.frame,
                       (unsigned long long)vt, g.err.c_str());
      }

    if (hasDive)
      for (auto& c : rec.calls("anim_dive_pitch")) {
        auto v = c.pre_dump("vel");
        Vec3 vel = {ts::at<float>(v, 0), ts::at<float>(v, 4), ts::at<float>(v, 8)};
        dive.eq_f32(DivePitch(vel), c.post_regs().xmm_f(0), "pitch", c.frame);
      }
  }
  return zip.report() | dive.report();
}
