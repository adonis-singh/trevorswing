// msm2::assets against the install in ~/Games/MSM2: extracted bytes equal assets/msm2lib's extraction (FNV-1a 64 of
// its output), and the web line's material and texture parse to the values in docs/re/webline-render.md.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/assets.h"

namespace {

int failures = 0;

void Check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL %s\n", what);
    ++failures;
  }
}

uint64_t Fnv(const std::vector<uint8_t>& b) {
  uint64_t h = 0xcbf29ce484222325ull;
  for (uint8_t x : b) h = (h ^ x) * 0x100000001b3ull;
  return h;
}

}  // namespace

int main() {
  using namespace msm2::assets;
  Archives a(std::string(std::getenv("HOME")) + "/Games/MSM2");

  struct {
    const char* path;
    size_t size;
    uint64_t fnv;
  } assets[] = {
      {"material/visualeffects/global/equipment/gbl_webline_spline_core/gbl_webline_spline_core.material", 752, 0x6097aa55c66f36a5ull},
      {"materialgraph/visualeffects/global/equipment/gbl_webline_spline_core/gbl_webline_spline_core.materialgraph", 996584,
       0xcb7bb7951ffa6aaeull},
      {"textures/visualeffect/webs/weblines/spline_core/webline_spline_core_height.texture", 349608, 0x17eee270d9bf633dull},
      {"characters/prop/prop_web_cone/prop_web_cone_spread_reduced.model", 1750280, 0x38f8abcb5deb3794ull},
  };
  for (const auto& e : assets) {
    std::vector<uint8_t> b = a.Extract(e.path);
    Check(b.size() == e.size && Fnv(b) == e.fnv, e.path);
  }

  Material m = LoadMaterial(a, "material/visualeffects/global/equipment/gbl_webline_spline_core/gbl_webline_spline_core.material");
  Check(m.graph == "materialgraph/visualeffects/global/equipment/gbl_webline_spline_core/gbl_webline_spline_core.materialgraph", "graph path");
  const float want[22] = {0.0684782f, 0.1384f, 0.2832f, 1.0f, 1, 1, 1, -1, 0.03f, 0.1f, 12, 2, 0.2f, 0.95f, 0, 0.01f, 1, 0.6f, 0, 0.66f, 2, 1};
  Check(m.constants.size() == 24, "constant count");
  for (int i = 0; i < 22; ++i) {
    if (std::fabs(m.constants[i] - want[i]) < 1e-4f) continue;
    std::printf("constant %d = %g, want %g\n", i, m.constants[i], want[i]);
    Check(false, "constant value");
  }
  Check(m.slots.size() == 3, "slot count");
  Check(m.slots[0].texture == "textures/visualeffect/webs/weblines/spline_core/webline_smoother_normal/webline_spline_core_normal_scaled_n.texture",
        "slot 0");
  Check(m.slots[1].texture == "textures/visualeffect/webs/weblines/spline_core/webline_spline_core_height.texture", "slot 1");
  Check(m.slots[2].texture ==
            "textures/visualeffect/webs/weblines/spline_core/webline_smoother_normal/webline_spline_core_detail_normal_scaled1_n.texture",
        "slot 2 (material override)");

  Texture t = LoadTexture(a, m.slots[1].texture);
  Check(t.width == 1024 && t.height == 512 && t.mips == 7 && t.dxgiFormat == 80 && t.data.size() == 349504, "height texture");
  Texture n = LoadTexture(a, m.slots[2].texture);
  Check(n.width == 1024 && n.height == 512 && n.mips == 7 && n.dxgiFormat == 83 && n.data.size() == 699008, "detail normal texture");

  std::printf("%s\n", failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
