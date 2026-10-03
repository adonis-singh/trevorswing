#include "msm2/web_look.h"

namespace msm2 {

namespace {

float Field(const assets::ConfigNode& n, const char* name, float fallback) {
  const assets::ConfigNode* v = n.find(name);
  return v ? v->f32() : fallback;
}

}  // namespace

WebLook LoadWebLook(const assets::Archives& a) {
  const assets::Config swing = assets::LoadConfig(a, "configs/hero/hero_swingconfig.config");
  const assets::ConfigNode& rope = swing.content.at("SwingRopeConfig");
  const assets::ConfigNode& manager = swing.content.at("RopeManagerData");
  WebLook w{};
  // HeroRopeConfig defaults (vf10 0x1f975f0): InnerRadius 0.008, TileDistance 1.
  w.innerRadius = Field(rope, "InnerRadius", 0.008f);
  w.tileDistance = Field(rope, "TileDistance", 1.0f);
  // Rope +0x878 (rope create 0xaabd20): flags 3, then KnotData over RopeKnotData's defaults (vf10 0x1f981a0).
  const assets::ConfigNode& kd = rope.at("KnotData");
  w.knotData = {3,
                Field(kd, "MinInterval", 0.1f),
                Field(kd, "MaxInterval", 0.14f),
                Field(kd, "MinScaleXY", 2.25f),
                Field(kd, "MaxScaleXY", 3.5f),
                Field(kd, "MinScaleZ", 1.25f),
                Field(kd, "MaxScaleZ", 2.25f),
                Field(kd, "FadeDistance", 35.0f),
                Field(kd, "StartOffset", 0.5f),
                Field(kd, "EndOffset", 0.0f),
                0,
                nullptr,
                nullptr};
  // 0xaab270: entries with Weight >= 0.0001, cumulative weights, (ScaleXY, ScaleZ); RopeKnot's defaults (vf10
  // 0x1f98110) are 1 for all three.
  const std::string& listPath=manager.at("KnotListConfig").text;
  w.knotListAssetId=assets::AssetId(listPath);
  const assets::Config list = assets::LoadConfig(a,listPath);
  float total = 0.0f;
  for (const assets::ConfigNode& k : list.content.at("KnotList").items) {
    const float weight = Field(k, "Weight", 1.0f);
    if (!(0.0001f <= weight)) continue;
    w.knotModels.push_back(assets::LoadModel(a, k.at("KnotModel").text));
    w.knotWeights.push_back(total = total + weight);
    w.knotScales.push_back(Field(k, "ScaleXY", 1.0f));
    w.knotScales.push_back(Field(k, "ScaleZ", 1.0f));
  }
  w.innerMaterial = manager.at("InnerMaterial").text;
  const std::string conePath = manager.at("WebConeEndModel").text;
  w.coneAssetId = assets::AssetId(conePath);
  w.cone = assets::LoadModel(a, conePath);
  const pose::Rig rig(a.Extract(conePath));
  pose::Commands commands(0x2000, 0x32, 0);
  commands.Empty(0, 0);
  commands.Finish();
  pose::Matrix identity{};
  for (uint32_t i = 0; i < 4; ++i) identity.m[i][i] = 1;
  w.coneBind = pose::Run(commands, rig, identity);
  // Empty(0) builds matrices in rig order but writes no local-pose hash table (only clip ops write it).
  for (size_t i = 0; i < w.cone.joints.size(); ++i) w.coneBind.hashes[i] = w.cone.joints[i].hash;
  return w;
}

}  // namespace msm2
