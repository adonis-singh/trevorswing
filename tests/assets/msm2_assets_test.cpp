// msm2::assets against the install in ~/Games/MSM2: extracted bytes equal assets/msm2lib's extraction (FNV-1a 64 of
// its output), and the web line's material and texture parse to the values in docs/re/webline-render.md.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <tuple>

#include "msm2/assets.h"
#include "msm2/web_look.h"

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

// Independent Python DAT1 reader fingerprints, native2ae6375..64cd field order (2026-10-04).
uint64_t FurHash(const msm2::assets::Material::Fur& fur) {
  std::vector<uint8_t> bytes;
  for (uint32_t word : fur.words)
    for (int i = 0; i < 4; ++i) bytes.push_back(uint8_t(word >> (8 * i)));
  for (const auto& texture : fur.textures) {
    bytes.push_back(bool(texture));
    if (texture) {
      bytes.insert(bytes.end(), texture->begin(), texture->end());
      bytes.push_back(0);
    }
  }
  return Fnv(bytes);
}

// Canonical skeleton/UV fingerprints from the independent assets/msm2lib/model.py reader, 2026-10-03.
uint64_t SkeletonHash(const msm2::assets::Model& m) {
  std::vector<uint8_t> b;
  auto add = [&b](const void* p, size_t n) {
    const auto* bytes = static_cast<const uint8_t*>(p);
    b.insert(b.end(), bytes, bytes + n);
  };
  for (const auto& j : m.joints) {
    add(&j.parent, 2), add(&j.descendants, 2), add(&j.flags, 2), add(&j.hash, 4);
    add(j.name.c_str(), j.name.size() + 1);
    add(j.local.data(), 12), add(j.local.data() + 4, 16), add(j.local.data() + 8, 12);
    add(j.inverseBind.data(), 64);
  }
  return Fnv(b);
}

uint64_t UvHash(const msm2::assets::Model& m) {
  std::vector<uint8_t> b;
  for (const auto& mesh : m.meshes)
    for (const auto& stream : mesh.uv) {
      const auto* bytes = reinterpret_cast<const uint8_t*>(stream.data());
      if (!stream.empty()) b.insert(b.end(), bytes, bytes + stream.size() * 4);
    }
  return Fnv(b);
}

// Independent config.py typed-reader fingerprint: field order, node kind/type and exact scalar bits.
std::pair<uint64_t, size_t> ConfigHash(const msm2::assets::ConfigNode& root) {
  using Node = msm2::assets::ConfigNode;
  std::vector<uint8_t> bytes;
  size_t nodes = 0;
  auto word = [&bytes](uint64_t x, size_t n) {
    for (size_t i = 0; i < n; ++i) bytes.push_back(uint8_t(x >> (8 * i)));
  };
  auto text = [&bytes](const std::string& s) {
    bytes.insert(bytes.end(), s.c_str(), s.c_str() + s.size() + 1);
  };
  auto visit = [&](auto&& self, const Node& v) -> void {
    ++nodes;
    bytes.push_back(uint8_t(v.kind));
    bytes.push_back(v.type);
    if (v.kind == Node::Kind::Number) word(v.bits, 8);
    else if (v.kind == Node::Kind::String) text(v.text);
    else if (v.kind == Node::Kind::Object || v.kind == Node::Kind::Array) {
      word(v.items.size(), 4);
      for (size_t i = 0; i < v.items.size(); ++i) {
        if (v.kind == Node::Kind::Object) text(v.names.at(i));
        self(self, v.items[i]);
      }
    }
  };
  visit(visit, root);
  return {Fnv(bytes), nodes};
}

}  // namespace

int main() {
  using namespace msm2::assets;
  using msm2::LoadWebLook, msm2::RopeKnots, msm2::WebLook;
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

  // Exact installed bytes through the same decoder with bounded, evicted and
  // zero-retention ownership; independent extraction fingerprints stay above.
  const int cacheFailuresBefore=failures;const auto initial=a.stats();
  Check(initial.largestBlockBytes>1,"actual DSAR decoded block capacity");
  Archives limited(std::string(std::getenv("HOME"))+"/Games/MSM2",initial.largestBlockBytes);
  Archives fresh(std::string(std::getenv("HOME"))+"/Games/MSM2",0);
  Archives bypass(std::string(std::getenv("HOME"))+"/Games/MSM2",1);
  uint64_t compared=0;
  for(unsigned i:{0u,0u,1u,2u,3u,0u,2u,1u,0u,0u,3u}) {
    const auto expected=a.Extract(assets[i].path);
    for(const Archives* reader:{&limited,&fresh,&bypass}) {
      const auto bytes=reader->Extract(assets[i].path);
      Check(bytes==expected,"whole DSAR extraction across cache ownership/eviction");compared+=bytes.size();
      const auto state=reader->stats();
      Check(state.retainedBytes<=state.budgetBytes&&state.peakRetainedBytes<=state.budgetBytes,"actual retained block capacity bound");
    }
  }
  const auto cached=limited.stats(),uncached=fresh.stats(),oversize=bypass.stats();
  Check(cached.cacheHits>0&&cached.evictedBlocks>0,"actual DSAR hit and LRU eviction");
  Check(!uncached.cacheHits&&!uncached.retainedBytes&&!uncached.peakRetainedBytes&&uncached.blocksDecoded>0,
        "zero-retention decode owns no cached block");
  Check(!oversize.cacheHits&&!oversize.retainedBytes&&!oversize.peakRetainedBytes&&oversize.blocksDecoded>0,
        "oversize decoded blocks bypass retention");
  std::printf("archive cache: %llu whole extracted bytes/%d failed assertions; budget%llu/peak%llu, hits%llu/evictions%llu; zero-retention/oversize paths decode%llu/%llu blocks\n",
      (unsigned long long)compared,failures-cacheFailuresBefore,(unsigned long long)cached.budgetBytes,(unsigned long long)cached.peakRetainedBytes,
      (unsigned long long)cached.cacheHits,(unsigned long long)cached.evictedBlocks,
      (unsigned long long)uncached.blocksDecoded,(unsigned long long)oversize.blocksDecoded);

  // Four installed Conduit roots, parsed independently by config.py on 2026-10-04.
  for (const auto& expected : {
           std::tuple{"conduit/characters/hero/hero_aud_vanity_spim_default/hero_aud_vanity_spip_default.conduit",
                      uint64_t(0xba65d5468bb11efe), size_t(1744)},
           std::tuple{"conduit/characters/hero/hero_aud_vanity_spim_default/hero_aud_vanity_spim_default.conduit",
                      uint64_t(0x096e7ad143719f81), size_t(1986)},
           std::tuple{"conduit/characters/hero/hero_aud_spider_pete/hero_aud_spiderpete.conduit",
                      uint64_t(0xfb623ac97c3ec2b5), size_t(5580)},
           std::tuple{"conduit/characters/hero/hero_aud_spider_miles/hero_aud_spidermiles.conduit",
                      uint64_t(0xae8ba33a5d02ccfb), size_t(3654)}}) {
    const auto& [path, fingerprint, nodes] = expected;
    Check(ConfigHash(LoadConduit(a, path)) == std::pair{fingerprint, nodes}, path);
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
  Check(!m.fur, "ordinary material has no fur parameters");
  const std::pair<const char*, uint64_t> furMaterials[] = {
    {"characters/hero/hero_spiderman_miles_theend/materials/hero_spiderman_miles_theend_hood_fur_var1.material", 0x3885145f5994188eull},
    {"characters/hero/hero_spiderman_miles_theend/materials/hero_spiderman_miles_theend_hood_fur_var2.material", 0xcfe827d976659191ull},
    {"characters/hero/hero_spiderman_miles_theend/materials/hero_spiderman_miles_theend_hood_fur_var3.material", 0x0facd3cc58adc0ccull},
    {"characters/hero/hero_spiderman_flyfresh/materials/hero_spiderman_flyfresh_gloves_fabric.material", 0x91c89c8bc294b5e2ull},
    {"characters/hero/hero_spiderman_flyfresh/materials/hero_spiderman_flyfresh_headset_fabric.material", 0xb00f63be222d58ceull},
    {"characters/hero/hero_spiderman_miles_flyfresh/materials/hero_spiderman_miles_flyfresh_gloves_fabric.material", 0x1ab17006dba8f511ull},
    {"characters/hero/hero_spiderman_miles_theend/materials/hero_spiderman_miles_theend_hood_fur.material", 0xad6f79240b16aeefull},
    {"material/characters/hero/hero_spiderman_miles_streetwear/hero_spiderman_miles_streetwear_hood_fur.material", 0xc4ec382738d8f4ebull},
  };
  std::vector<uint8_t> textureHeaders;
  for (const auto& [path, fingerprint] : furMaterials) {
    const auto material = LoadMaterial(a, path);
    Check(bool(material.fur), "installed fur parameters");
    Check(material.graph.empty() && material.constants.empty() && material.slots.empty(), "fur has no authored graph");
    if (material.fur) {
      Check(FurHash(*material.fur) == fingerprint, path);
      for (const auto& path : material.fur->textures) {
        Check(bool(path), "installed fur texture path");
        if (!path) continue;
        const auto texture = LoadTexture(a, *path);
        Check(bool(texture.header), "authored texture header");
        if (texture.header) textureHeaders.insert(textureHeaders.end(), texture.header->begin(), texture.header->end());
      }
    }
  }
  std::printf("fur: 8 installed materials/72 raw words/32 authored textures match independent DAT1 fingerprints\n");
  // Independent Python DAT1 sections in the eight material/texture orders above (2026-10-04).
  Check(textureHeaders.size() == 1024 && Fnv(textureHeaders) == 0x11c9af25c7acc2ecull, "32 authored texture headers");
  Check(!Texture{1, 1, 1, 1, 61, {255}}.header, "generated texture has no authored header");

  Texture t = LoadTexture(a, m.slots[1].texture);
  Check(t.width == 1024 && t.height == 512 && t.mips == 7 && t.dxgiFormat == 80 && t.data.size() == 349504, "height texture");
  Texture n = LoadTexture(a, m.slots[2].texture);
  Check(n.width == 1024 && n.height == 512 && n.mips == 7 && n.dxgiFormat == 83 && n.data.size() == 699008, "detail normal texture");
  Texture leg = LoadTexture(a, "characters/hero/hero_spiderman/textures/hero_spiderman_i20r_leg_c.texture");
  Check(leg.width == 2048 && leg.height == 2048 && leg.mips == 9 && leg.dxgiFormat == 99 && leg.data.size() == 5505024 + 87360,
        "Peter leg albedo (HD + SD mips)");

  Model body = LoadModel(a, "characters/hero/hero_spiderman/hero_spiderman_body.model");
  size_t bodyTris = 0;
  for (const auto& me : body.meshes) bodyTris += me.idx.size() / 3;
  Check(body.meshes.size() == 12 && bodyTris == 135759 && body.materials.size() == 12, "Peter body LOD0");
  Check(body.joints.size() == 233 && SkeletonHash(body) == 0xa7474880f19fdd3aull, "Peter skeleton vs Python reader");
  Check(UvHash(body) == 0xf392515a728001f4ull, "Peter extra UV streams vs Python reader");
  Check(body.materialNames[0] == "hero_spiderman_head_newweb", "Peter material mapping name");
  for (const std::string& mp : body.materials) LoadMaterial(a, mp);

  Check(ActorModel(a, "actors/HRM_BDY_firstHero/Hero_SpiderMan.actor") ==
            "characters/hero/hero_spiderman_base/hero_spiderman_base.model", "Peter actor primary model");
  // Independent serialized-object reader: all ordered paths from each body actor (2026-10-03).
  for (const auto& expected : {std::tuple{"Hero_SpiderMan", size_t(11), uint64_t(0xd2caf38bea1a029e)},
                               std::tuple{"Hero_MilesMorales", size_t(13), uint64_t(0x680fabf315e5c0c5)}}) {
    const auto& [actor, count, fingerprint] = expected;
    const auto sets = ActorAnimsets(a, std::string("actors/HRM_BDY_firstHero/") + actor + ".actor");
    std::vector<uint8_t> paths;
    for (const auto& set : sets) paths.insert(paths.end(), set.c_str(), set.c_str() + set.size() + 1);
    Check(sets.size() == count && Fnv(paths) == fingerprint, actor);
  }
  Model knot = LoadModel(a, "visualeffects/hero/web_line/web_line_rings/web_line_components/web_line_rings_01/"
                            "webline_knots_ring/webline_knot1_ring/webline_knot1_ring.model");
  Check(knot.materials.size() == 1 &&
            knot.materials[0] == "material/visualeffects/global/equipment/gbl_webline_spline_core/webline_knot_rings.material",
        "knot material");
  Check(knot.meshes.size() == 1 && knot.meshes[0].verts.size() == 2140 * 16 && knot.meshes[0].idx.size() == 9126 &&
            knot.meshes[0].positionScale == 1.0f / 4096.0f &&
            *std::max_element(knot.meshes[0].idx.begin(), knot.meshes[0].idx.end()) == 2139,
        "knot LOD 0 mesh");
  Model cone = LoadModel(a, "characters/prop/prop_web_cone/prop_web_cone_spread_reduced.model");
  Check(cone.materials.size() == 3 && cone.meshes.size() == 3, "cone LOD 0 meshes");
  Check(cone.joints.size() == 9 && SkeletonHash(cone) == 0x334df9b3c2c5f786ull, "cone skeleton vs Python reader");
  Check(UvHash(cone) == 0xcbf29ce484222325ull, "cone extra UV streams vs Python reader");
  const uint32_t coneVerts[3] = {12937, 2390, 11675}, coneIdx[3] = {38988, 12306, 42459}, coneMat[3] = {2, 1, 0};
  for (int i = 0; i < 3 && cone.meshes.size() == 3; ++i)
    Check(cone.meshes[i].verts.size() == 16 * coneVerts[i] && cone.meshes[i].idx.size() == coneIdx[i] &&
              cone.meshes[i].material == coneMat[i] &&
              *std::max_element(cone.meshes[i].idx.begin(), cone.meshes[i].idx.end()) == coneVerts[i] - 1,
          "cone mesh");

  // The rope dump of recording dev/webline-3 (rope +0x864 radius, +0x870 tile, +0x878 knot block).
  const WebLook look = LoadWebLook(a);
  Check(look.innerRadius == 0.0075f && look.tileDistance == 1.0f, "web look radius, tile");
  const RopeKnots k = look.knots();
  const float wantKnot[9] = {0.1f, 0.35f, 0.95f, 1.2f, 1.2f, 2.8f, 25.0f, 0.5f, 0.0f};
  const float gotKnot[9] = {k.minInterval, k.maxInterval, k.minScaleXY, k.maxScaleXY, k.minScaleZ,
                            k.maxScaleZ,   k.fadeDistance, k.startOffset, k.endOffset};
  Check(k.flags == 3 && std::memcmp(wantKnot, gotKnot, sizeof wantKnot) == 0 && k.models == 7, "web look knot block");
  const float wantWeights[7] = {1, 2, 3, 6, 9, 12, 15};
  const float wantScales[14] = {0.9f, 1.7f, 0.9f, 1.7f, 0.9f, 1.7f, 1, 1, 1, 1, 1, 1, 1, 1};
  Check(k.models == 7 && std::memcmp(k.weights, wantWeights, sizeof wantWeights) == 0 &&
            std::memcmp(k.scales, wantScales, sizeof wantScales) == 0,
        "web look knot list");
  Check(look.innerMaterial == "material/visualeffects/global/equipment/gbl_webline_spline_core/gbl_webline_spline_core.material" &&
            look.cone.meshes.size() == 3,
        "web look material, cone");
  Check(look.coneBind.hashes.size() == 9 && look.coneBind.model.size() == 9, "cone native bind joint count");
  for (size_t i = 0; i < look.cone.joints.size(); ++i)
    Check(look.coneBind.hashes[i] == look.cone.joints[i].hash, "cone native bind joint order");

  std::printf("%s\n", failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
