// Shared helpers for the camera differential tests.
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <map>
#include <string>
#include <vector>

#include "msm2/camera.h"
#include "recording.h"

namespace camtest {

// Sessions: tests/testset.txt, or CAMERA_SESSIONS=a,b,c (directories under the recordings dir) for dev work.
inline std::vector<std::string> sessions(const std::string& rec_dir, const std::string& testset_file) {
  const char* env = std::getenv("CAMERA_SESSIONS");
  if (!env) return ts::testset(rec_dir, testset_file);
  std::vector<std::string> out;
  std::string s = env;
  size_t p = 0;
  while (p <= s.size()) {
    size_t q = s.find(',', p);
    if (q == std::string::npos) q = s.size();
    if (q > p) out.push_back(rec_dir + "/" + s.substr(p, q - p));
    p = q + 1;
  }
  return out;
}

template <class T>
T load(std::span<const uint8_t> d) {
  if (d.size() != sizeof(T)) {
    std::fprintf(stderr, "dump size %zu != %zu\n", d.size(), sizeof(T));
    std::abort();
  }
  T v;
  std::memcpy(&v, d.data(), sizeof(T));
  return v;
}

// String storage pointers of the mover's stick config curve refs (horizontal, vertical, diagonal): the host
// input of FollowCameraMover_RefreshStickConfig, taken from the mover after the refresh.
inline void curve_str(const msm2::camera::FollowCameraMover& mv, uint64_t out[3]) {
  const uint8_t* r[3] = {mv.stick_cfg.HorizontalSpeedCurve, mv.stick_cfg.VerticalSpeedCurve,
                         mv.stick_cfg.DiagonalSpeedCurve};
  for (int i = 0; i < 3; i++) std::memcpy(&out[i], r[i], 8);
}

// Position of a call's pre record in the recording's record list (file order).
inline size_t pre_index(const ts::Recording& rec, const ts::Call& c) { return c.pre - rec.records.data(); }
inline size_t post_index(const ts::Recording& rec, const ts::Call& c) { return c.post - rec.records.data(); }

// Calls of a hook the session may predate (empty then).
inline std::vector<ts::Call> calls_if(const ts::Recording& rec, const char* name) {
  return rec.hook_by_name(name) ? rec.calls(name) : std::vector<ts::Call>{};
}

// Calls of one hook indexed by pre record, to find the call nested inside an outer call (mid hooks).
struct Nested {
  std::vector<std::pair<size_t, const ts::Call*>> calls;
  const ts::Call* inside(const ts::Recording& rec, const ts::Call& outer) const {
    size_t a = pre_index(rec, outer), b = post_index(rec, outer);
    auto it = std::upper_bound(calls.begin(), calls.end(), a, [](size_t v, auto& e) { return v < e.first; });
    return it != calls.end() && it->first < b ? it->second : nullptr;
  }
  std::vector<std::pair<size_t, const ts::Call*>> all_inside(const ts::Recording& rec, const ts::Call& outer) const {
    size_t a = pre_index(rec, outer), b = post_index(rec, outer);
    auto it = std::upper_bound(calls.begin(), calls.end(), a, [](size_t v, auto& e) { return v < e.first; });
    std::vector<std::pair<size_t, const ts::Call*>> r;
    for (; it != calls.end() && it->first < b; ++it) r.push_back(*it);
    return r;
  }
};

inline Nested nested(const ts::Recording& rec, const std::vector<ts::Call>& calls) {
  Nested n;
  for (auto& c : calls) n.calls.push_back({pre_index(rec, c), &c});
  return n;
}

// Calls of a mover hook with the mover as pre dump "mv" (mover_frame_a / _b, mover_mods, mover_step) made on the hero's
// FollowCameraMover (vtable 0x537ff18). The mover functions are shared with Camera2::CombatCameraMover (0x5380020),
// which runs beside it while a combat camera is live (testset air_tricks); those calls are dropped.
inline std::vector<ts::Call> follow_mover_calls(const ts::Recording& rec, const char* name) {
  constexpr uint64_t kVtFollowMover = 0x537ff18;
  std::vector<ts::Call> v;
  for (auto& c : rec.calls(name))
    if (ts::at<uint64_t>(c.pre_dump("mv"), 0) - rec.image_base == kVtFollowMover) v.push_back(c);
  return v;
}

// The call of an outer hook that encloses a given call (for inputs dumped once per outer call).
struct Enclosing {
  std::vector<std::pair<size_t, const ts::Call*>> calls;
  const ts::Call* of(const ts::Recording& rec, const ts::Call& inner) const {
    size_t a = pre_index(rec, inner);
    auto it = std::upper_bound(calls.begin(), calls.end(), a, [](size_t v, auto& e) { return v < e.first; });
    if (it == calls.begin()) return nullptr;
    --it;
    return post_index(rec, *it->second) > post_index(rec, inner) ? it->second : nullptr;
  }
};

inline Enclosing enclosing(const ts::Recording& rec, const std::vector<ts::Call>& calls) {
  Enclosing e;
  for (auto& c : calls) e.calls.push_back({pre_index(rec, c), &c});
  return e;
}

// Compares two structs as 32-bit words; prints the byte offset of the first few mismatches.
template <class T>
bool eq_words(ts::Checker& chk, const T& got, const T& want, const char* what, uint64_t frame) {
  static_assert(sizeof(T) % 4 == 0);
  uint32_t g[sizeof(T) / 4], w[sizeof(T) / 4];
  std::memcpy(g, &got, sizeof(T));
  std::memcpy(w, &want, sizeof(T));
  chk.checked++;
  int bad = 0;
  for (size_t i = 0; i < sizeof(T) / 4; i++) {
    if (g[i] == w[i]) continue;
    if (chk.failed < 20 && bad < 6) {
      float gf, wf;
      std::memcpy(&gf, &g[i], 4);
      std::memcpy(&wf, &w[i], 4);
      std::printf("  %s frame %llu %s+0x%zx: got %08x (%.9g) want %08x (%.9g)\n", chk.name.c_str(),
                  (unsigned long long)frame, what, i * 4, g[i], gf, w[i], wf);
    }
    bad++;
  }
  if (bad) chk.failed++;
  return bad == 0;
}

// Stick speed curves of followcamerastickconfig, keyed by the asset id in a config reference (+0xc).
inline uint64_t crc64_path(const std::string& p) {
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
inline std::vector<msm2::camera::CameraCurvePoint> load_curve(const std::filesystem::path& f) {
  std::ifstream in(f);
  std::stringstream ss;
  ss << in.rdbuf();
  std::string s = ss.str();
  std::vector<msm2::camera::CameraCurvePoint> pts;
  size_t p = 0;
  while ((p = s.find("\"X\":", p)) != std::string::npos) {
    msm2::camera::CameraCurvePoint pt;
    pt.x = std::strtof(s.c_str() + p + 4, nullptr);
    size_t q = s.find("\"Y\":", p);
    pt.y = std::strtof(s.c_str() + q + 4, nullptr);
    pts.push_back(pt);
    p = q;
  }
  return pts;
}

struct CurveDb {
  std::map<uint64_t, std::vector<msm2::camera::CameraCurvePoint>> pts;
  std::map<uint64_t, msm2::camera::CameraCurve> curves;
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
    for (auto& [id, v] : pts) curves[id] = msm2::camera::CameraCurve{v.data(), (uint32_t)v.size()};
  }
  const msm2::camera::CameraCurve* find(const uint8_t* ref) const {
    uint64_t id;
    std::memcpy(&id, ref + 0xc, 8);
    auto it = curves.find(id);
    return it == curves.end() ? nullptr : &it->second;
  }
};


// TargetFacing inputs that depend on the target type of the mod_tfacing call c: the frame time for the
// end-speed types (3-5, 8) and, for type 8, the tf8_pos call inside c (absent when the entity did not resolve).
inline void tf_type_inputs(const ts::Recording& rec, const ts::Call& c, const Nested& t8,
                           msm2::camera::TargetFacingGame& g) {
  int32_t type = ts::at<int32_t>(c.pre_dump("mod"), 0x50);
  if (static_cast<uint32_t>(type - 3) <= 2 || type == 8) g.gdt = ts::at<double>(c.pre_dump("gdt"), 0);
  if (type != 8) return;
  if (const ts::Call* k = t8.inside(rec, c)) {
    g.t8_ent = true;
    g.t8_pos = load<msm2::Vec3>(k->pre_dump("p"));
    g.t8_obj = load<msm2::Mat4>(k->pre_dump("obj"));
  }
}

}  // namespace camtest
