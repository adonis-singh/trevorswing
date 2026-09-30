// Recorded check of the shared math helpers: replays the calls captured by
// harness/hook/specs/testset/math.spec (inputs at entry, outputs at return) through port/math and
// compares bit for bit. Sessions: the test set, or MATH_SESSIONS=a,b (names under data/recordings).
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>

#include "msm2/math.h"
#include "recording.h"

using namespace msm2;

namespace {

std::vector<std::string> sessions(const std::string& rec_dir, const std::string& testset_file) {
  const char* env = std::getenv("MATH_SESSIONS");
  if (!env) return ts::testset(rec_dir, testset_file);
  std::vector<std::string> out;
  std::string s = env;
  for (size_t p = 0; p <= s.size();) {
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

float stk(const ts::Call& c, int slot) { return ts::at<float>(c.pre_dump("stk"), slot * 8); }

void eq(ts::Checker& k, const float* got, const float* want, int n, const char* what, uint64_t frame) {
  for (int i = 0; i < n; ++i) k.eq_f32(got[i], want[i], what, frame);
}
template <class T>
void eq(ts::Checker& k, const T& got, std::span<const uint8_t> want, const char* what, uint64_t frame) {
  float g[sizeof(T) / 4], w[sizeof(T) / 4];
  if (want.size() != sizeof w) std::abort();
  std::memcpy(g, &got, sizeof g);
  std::memcpy(w, want.data(), sizeof w);
  eq(k, g, w, sizeof(T) / 4, what, frame);
}

using Body = std::function<void(const ts::Call&, ts::Checker&)>;

const std::vector<std::pair<const char*, Body>>& bodies() {
  static const std::vector<std::pair<const char*, Body>> b = {
      {"m_spring",
       [](const ts::Call& c, ts::Checker& k) {
         auto& r = c.pre_regs();
         float vel = ts::at<float>(c.pre_dump("vel"), 0);
         float out = SpringStep(r.xmm_f(0), r.xmm_f(1), &vel, r.xmm_f(3), stk(c, 0), stk(c, 1), stk(c, 2));
         k.eq_f32(out, c.post_regs().xmm_f(0), "ret", c.frame);
         k.eq_f32(vel, ts::at<float>(c.post_dump("vel"), 0), "vel", c.frame);
       }},
      {"m_rottoward",
       [](const ts::Call& c, ts::Checker& k) {
         float av = ts::at<float>(c.pre_dump("av"), 0);
         Vec3 out = RotToward(load<Vec3>(c.pre_dump("from")), load<Vec3>(c.pre_dump("to")), &av, stk(c, 0), stk(c, 1),
                              stk(c, 2), stk(c, 3));
         eq(k, out, c.post_dump("out"), "out", c.frame);
         k.eq_f32(av, ts::at<float>(c.post_dump("av"), 0), "av", c.frame);
       }},
      {"m_ease",
       [](const ts::Call& c, ts::Checker& k) {
         auto& r = c.pre_regs();
         k.eq_f32(Ease(r.xmm_f(0), r.xmm_f(1), r.xmm_f(2)), c.post_regs().xmm_f(0), "ret", c.frame);
       }},
      {"m_profile",
       [](const ts::Call& c, ts::Checker& k) {
         auto& r = c.pre_regs();
         float vel = ts::at<float>(c.pre_dump("vel"), 0);
         float out = ProfileStep(r.xmm_f(0), r.xmm_f(1), &vel, r.xmm_f(3), stk(c, 0), stk(c, 1), stk(c, 2), stk(c, 3),
                                 nullptr);
         k.eq_f32(out, c.post_regs().xmm_f(0), "ret", c.frame);
         k.eq_f32(vel, ts::at<float>(c.post_dump("vel"), 0), "vel", c.frame);
       }},
      {"m_movetowards",
       [](const ts::Call& c, ts::Checker& k) {
         auto& r = c.pre_regs();
         k.eq_f32(MoveTowards(r.xmm_f(0), r.xmm_f(1), r.xmm_f(2), r.xmm_f(3)), c.post_regs().xmm_f(0), "ret", c.frame);
       }},
      {"m_expdecay",
       [](const ts::Call& c, ts::Checker& k) {
         auto& r = c.pre_regs();
         k.eq_f32(ExpDecay(r.xmm_f(0), r.xmm_f(1), r.xmm_f(2), r.xmm_f(3)), c.post_regs().xmm_f(0), "ret", c.frame);
       }},
      {"m_atan2",
       [](const ts::Call& c, ts::Checker& k) {
         auto& r = c.pre_regs();
         k.eq_f32(Atan2(r.xmm_f(0), r.xmm_f(1)), c.post_regs().xmm_f(0), "ret", c.frame);
       }},
      {"m_acos",
       [](const ts::Call& c, ts::Checker& k) {
         k.eq_f32(Acos(c.pre_regs().xmm_f(0)), c.post_regs().xmm_f(0), "ret", c.frame);
       }},
      {"m_sincos",
       [](const ts::Call& c, ts::Checker& k) {
         float s, co;
         SinCos(&s, &co, c.pre_regs().xmm_f(2));
         k.eq_f32(s, ts::at<float>(c.post_dump("s"), 0), "s", c.frame);
         k.eq_f32(co, ts::at<float>(c.post_dump("c"), 0), "c", c.frame);
       }},
      {"m_sincosf",
       [](const ts::Call& c, ts::Checker& k) {
         float s, co, want[2];
         SinCosF(&s, &co, c.pre_regs().xmm_f(0));
         std::memcpy(want, c.post_regs().xmm[0], 8);
         k.eq_f32(s, want[0], "sin", c.frame);
         k.eq_f32(co, want[1], "cos", c.frame);
       }},
      {"m_len",
       [](const ts::Call& c, ts::Checker& k) {
         k.eq_f32(Len(load<Vec3>(c.pre_dump("v"))), c.post_regs().xmm_f(0), "ret", c.frame);
       }},
      {"m_norm",
       [](const ts::Call& c, ts::Checker& k) {
         eq(k, Norm(load<Vec3>(c.pre_dump("v"))), c.post_dump("out"), "out", c.frame);
       }},
      {"m_axisangle",
       [](const ts::Call& c, ts::Checker& k) {
         eq(k, AxisAngle(load<Vec3>(c.pre_dump("axis")), c.pre_regs().xmm_f(2)), c.post_dump("out"), "out", c.frame);
       }},
      {"m_rotate",
       [](const ts::Call& c, ts::Checker& k) {
         eq(k, Rotate(load<Vec3>(c.pre_dump("v")), load<Quat>(c.pre_dump("q"))), c.post_dump("out"), "out", c.frame);
       }},
      {"m_slerpdir",
       [](const ts::Call& c, ts::Checker& k) {
         Vec3 out = SlerpDir(load<Vec3>(c.pre_dump("a")), load<Vec3>(c.pre_dump("b")), c.pre_regs().xmm_f(3));
         eq(k, out, c.post_dump("out"), "out", c.frame);
       }},
      {"m_mul4",
       [](const ts::Call& c, ts::Checker& k) {
         eq(k, Mul(load<Mat4>(c.pre_dump("a")), load<Mat4>(c.pre_dump("b"))), c.post_dump("out"), "out", c.frame);
       }},
      {"m_basispos",
       [](const ts::Call& c, ts::Checker& k) {
         Mat4 out = BasisFromDirPos(load<Vec3>(c.pre_dump("pos")), load<Vec3>(c.pre_dump("dir")),
                                    load<Vec3>(c.pre_dump("up")));
         eq(k, out, c.post_dump("out"), "out", c.frame);
       }},
      {"m_quatslerp",
       [](const ts::Call& c, ts::Checker& k) {
         Quat out = QuatSlerp(load<Quat>(c.pre_dump("a")), load<Quat>(c.pre_dump("b")), c.pre_regs().xmm_f(3));
         eq(k, out, c.post_dump("out"), "out", c.frame);
       }},
      {"m_inverse4",
       [](const ts::Call& c, ts::Checker& k) {
         eq(k, Inverse(load<Mat4>(c.pre_dump("m"))), c.post_dump("out"), "out", c.frame);
       }},
  };
  return b;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  // A helper may go uncalled in one session (e.g. Ease only runs in wingsuit camera code); it must be
  // called in at least one session of the set.
  int rc = 0;
  std::map<std::string, size_t> total;
  for (auto& dir : sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    for (auto& [name, body] : bodies()) {
      if (!rec.hook_by_name(name)) {
        std::printf("  %-14s missing from this session (record with testset/math.spec)\n", name);
        rc = 1;
        continue;
      }
      auto calls = rec.calls(name);
      total[name] += calls.size();
      if (calls.empty()) {
        std::printf("  calls       0  %s: not called in this session\n", name);
        continue;
      }
      ts::Checker k{name};
      for (auto& c : calls) body(c, k);
      std::printf("  calls %7zu  ", calls.size());
      if (k.report() != 0) rc = 1;
    }
  }
  for (auto& [name, body] : bodies()) {
    if (total[name] == 0) {
      std::printf("FAIL %s: not called in any session\n", name);
      rc = 1;
    }
  }
  std::printf("%s\n", rc == 0 ? "math_rec: PASS" : "math_rec: FAIL");
  return rc;
}
