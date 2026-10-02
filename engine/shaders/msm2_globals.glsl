// MSM2's global shader inputs (Spider-Man2.exe v1.131, from the RDEF of its SM5 programs; msm2_decompile.py prints every
// member). Constant buffers at (set 0, binding = HLSL register), global SRVs at (set 1, binding = register), samplers
// at (set 3, binding = register); a material's textures at set 2 binding 0 and its samplers at set 4 binding 0, indexed
// by the programs' textureUnit / textureSampler number. Only the members the ported programs read are declared.
#extension GL_EXT_spirv_intrinsics : require

// MSM2's DXIL uses the NaN-aware min / max / clamp (GLSL.std.450 NMin 79, NMax 80, NClamp 81).
spirv_instruction(set = "GLSL.std.450", id = 79) float nmin(float, float);
spirv_instruction(set = "GLSL.std.450", id = 80) float nmax(float, float);
spirv_instruction(set = "GLSL.std.450", id = 81) float nclamp(float, float, float);
float saturate(float x) { return nclamp(x, 0.0, 1.0); }

layout(set = 0, binding = 0, std140) uniform GlobalViewportCBuffer {
  layout(offset = 0) vec4 m_ViewToWorldMat[4];         // rows: world = v.x r0 + v.y r1 + v.z r2 + r3
  layout(offset = 64) vec4 m_CamWorldToClipMat[4];     // rows, from world minus the camera position
  layout(offset = 128) vec4 m_PrevCamWorldToClipMat[4];
  layout(offset = 192) vec4 m_PrevViewToWorldMat[4];
  layout(offset = 300) float m_LayerZBias;
  layout(offset = 432) vec4 m_CustomClipPlane;
  layout(offset = 460) uint m_MiscFlags;  // bit 12: depth from SV_Position.z, not w; 13: previous = current transform;
                                          // 20: no z bias
  layout(offset = 496) vec4 m_ScreenToViewA;
  layout(offset = 512) vec2 m_ScreenToViewB;
  layout(offset = 528) vec3 m_Dimensions;
  layout(offset = 544) vec2 m_InvDimensions;
  layout(offset = 560) float m_NearClip;
  layout(offset = 564) float m_FarClip;
  layout(offset = 568) float m_FrameRandom;
} g_VP;

layout(set = 0, binding = 1, std140) uniform MatDrawCB {
  uvec4 g_MaterialDraw_Insts[2];  // {m_RenderFlags, m_SceneObjectGpu, m_SubsetMaterialGpu, m_AlphaOverrides}
};

layout(set = 0, binding = 6, std140) uniform GlobalWorldCBuffer {
  layout(offset = 4) float m_ShaderTimer;
  layout(offset = 28) uint m_RealTimeFrameIndex;
  layout(offset = 32) vec2 m_ScreenToLightLookup;
  layout(offset = 256) float m_ZBiasScale;
  layout(offset = 920) float m_LoDTransitionRate;
  layout(offset = 940) float m_WetCharacterWetness;
  layout(offset = 976) float m_WetSurfaceWetness;
  layout(offset = 1020) float m_WeatherParticleDensity;
  layout(offset = 1028) float m_ToneMapAnchor;
} g_World;

layout(set = 0, binding = 7, std140) uniform GlobalVolumeFlagBuffer {
  vec4 m_WorldToVolume[256];  // 64 volumes, 4 rows each: v = p.x r0 + p.y r1 + p.z r2 + r3, inside where |v| < 1
};

// Vertex streams: the 16 B vertex {i16 x, y, z, w; u32 normal / tangent codes; i16 u, v} (docs/re/webline-render.md,
// vertex decode) in the raw managed buffer, and the skinning output (msm2_skin.comp) seen as RGBA16 int and
// RGB10A2 unorm texels.
layout(set = 1, binding = 78) uniform samplerBuffer g_GlobalSrv_SkinVBNrmTanView;
layout(set = 1, binding = 79) uniform isamplerBuffer g_GlobalSrv_SkinVBPosView;
layout(set = 1, binding = 94) uniform isamplerBuffer g_GlobalSrv_MainVBPosView;
layout(set = 1, binding = 97) uniform usamplerBuffer g_GlobalSrv_GlobalManagedBufferRaw;
layout(set = 1, binding = 81) uniform utexture2DArray g_GlobalSrv_VolumeFlagBitset;  // per light-lookup tile: a bit per volume
// Per-draw records (u32 words): model subset 16 per subset, material 24 per material, scene object 32 and dynamic
// object (previous transform rows) 12 per object.
layout(set = 1, binding = 101) uniform usamplerBuffer g_GlobalSrv_ModelSubsetView;
layout(set = 1, binding = 102) uniform usamplerBuffer g_GlobalSrv_MaterialView;
layout(set = 1, binding = 103) uniform usamplerBuffer g_GlobalSrv_SceneObjectView;
layout(set = 1, binding = 104) uniform usamplerBuffer g_GlobalSrv_DynamicObjectView;
layout(set = 1, binding = 107) uniform texture2DArray g_GlobalSrv_NoiseMap;          // 128 x 128 x 64 dither noise

layout(set = 3, binding = 3) uniform sampler g_LinearWrapSampler;
