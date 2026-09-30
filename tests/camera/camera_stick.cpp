// Stick to turn speed 0x3361230 (CameraStick_Speed): the mover's stick config copy (rcx), hold time, stick x/y
// in; the two output speeds compared bit for bit. The three curves named by the config's asset refs are read
// from <recordings>/../msm2/configs/configs/followcamerastickconfig/*.config.values.json (the host's job).
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "camera_common.h"

using namespace msm2::camera;

namespace {

uint64_t crc64_path(const std::string& p) {
  static uint64_t table[256];
  if (!table[1]) {
    for (uint64_t i = 0; i < 256; i++) {
      uint64_t c = i;
      for (int k = 0; k < 8; k++) c = (c & 1) ? (c >> 1) ^ 0xC96C5795D7870F42ull : c >> 1;
      table[i] = c;
    }
  }
  uint64_t v = 0xC96C5795D7870F42ull;
  for (unsigned char ch : p) v = (v >> 8) ^ table[(v ^ (unsigned char)std::tolower(ch)) & 0xff];
  return (v >> 2) | 0x8000000000000000ull;
}

// Points of a CameraCurve values file: the "X" and "Y" numbers in order.
std::vector<CameraCurvePoint> load_curve(const std::filesystem::path& f) {
  std::ifstream in(f);
  std::stringstream ss;
  ss << in.rdbuf();
  std::string s = ss.str();
  std::vector<CameraCurvePoint> pts;
  size_t p = 0;
  while ((p = s.find("\"X\":", p)) != std::string::npos) {
    CameraCurvePoint pt;
    pt.x = std::strtof(s.c_str() + p + 4, nullptr);
    size_t q = s.find("\"Y\":", p);
    pt.y = std::strtof(s.c_str() + q + 4, nullptr);
    pts.push_back(pt);
    p = q;
  }
  return pts;
}

struct CurveDb {
  std::map<uint64_t, std::vector<CameraCurvePoint>> pts;
  std::map<uint64_t, CameraCurve> curves;
  explicit CurveDb(const std::string& dir) {
    for (auto& e : std::filesystem::directory_iterator(dir)) {
      std::string name = e.path().filename().string();
      const std::string suffix = ".config.values.json";
      if (name.size() <= suffix.size() || name.compare(name.size() - suffix.size(), suffix.size(), suffix)) continue;
      std::string stem = name.substr(0, name.size() - suffix.size());
      auto v = load_curve(e.path());
      if (v.empty()) continue;
      uint64_t id = crc64_path("configs/followcamerastickconfig/" + stem + ".config");
      pts[id] = std::move(v);
    }
    for (auto& [id, v] : pts) curves[id] = CameraCurve{v.data(), (uint32_t)v.size()};
  }
  const CameraCurve* find(const uint8_t* ref) const {
    uint64_t id;
    std::memcpy(&id, ref + 0xc, 8);
    auto it = curves.find(id);
    return it == curves.end() ? nullptr : &it->second;
  }
};

uint32_t bits(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return b;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  CurveDb db(std::string(argv[1]) + "/../msm2/configs/configs/followcamerastickconfig");
  ts::Checker total{"mover_stick"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("mover_stick")) {
      std::printf("  no mover_stick hook in this session\n");
      rc = 1;
      continue;
    }
    ts::Checker chk{"mover_stick"};
    for (auto& c : rec.calls("mover_stick")) {
      auto cfg = camtest::load<CameraStickConfig>(c.pre_dump("cfg"));
      CameraStickCurves cv{db.find(cfg.HorizontalSpeedCurve), db.find(cfg.VerticalSpeedCurve),
                           db.find(cfg.DiagonalSpeedCurve)};
      const ts::Regs& r = c.pre_regs();
      float ox, oy;
      CameraStick_Speed(cfg, cv, r.xmm_f(1), r.xmm_f(2), r.xmm_f(3), &ox, &oy);
      uint32_t wx = ts::at<uint32_t>(c.post_dump("ox"), 0), wy = ts::at<uint32_t>(c.post_dump("oy"), 0);
      chk.checked++;
      if (bits(ox) != wx || bits(oy) != wy) {
        if (chk.failed < 20)
          std::printf("  frame %llu stick (%.9g, %.9g) hold %.9g: got %08x %08x want %08x %08x\n",
                      (unsigned long long)c.frame, r.xmm_f(2), r.xmm_f(3), r.xmm_f(1), bits(ox), bits(oy), wx, wy);
        chk.failed++;
      }
    }
    chk.report();
    total.checked += chk.checked;
    total.failed += chk.failed;
    if (chk.failed) rc = 1;
  }
  std::printf("== total\n");
  total.report();
  return rc;
}
