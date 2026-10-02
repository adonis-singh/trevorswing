#version 460
// MSM2's G-buffer pixel shader for hero_spiderman_suit_aniso.materialgraph (Peter's suit: body, legs, gloves, shoes,
// head webbing), ported from the graph's SM5 program 4 / DXIL program 5 (engine/tools/shaders/msm2_decompile.py).
// Expressions keep MSM2's operand order. Material constants c[n] are the material's MultiCustomMaterialCB
// (msm2::assets::LoadMaterial); textures by graph unit (msm2::assets::Material::Slot::unit), roles from the graph's
// default textures. Targets (docs/re/webline-render.md, G-buffer encoding): 0 view depth, 1 screen velocity in pixels,
// 2 {normal octahedral 12+12, z sign, roughness 7} {specular colour sqrt 7/8/7, flags}, 3 {albedo sqrt 8/8/7, sheen 8,
// no-sheen bit} {subset bits}, 4 {anisotropy direction 9+9, sign, rotation 6, anisotropy 7}.
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_samplerless_texture_functions : require
#include "msm2_globals.glsl"

layout(set = 0, binding = 13, std140) uniform MultiCustomMaterialCB {
  vec4 c[129];
};
layout(set = 2, binding = 0) uniform texture2DArray textureUnit[26];
layout(set = 4, binding = 0) uniform sampler textureSampler[16];

layout(location = 1) in vec4 TEXCOORD;    // uv0, alpha (|z| > 1 discards), fade
layout(location = 2) in vec4 TEXCOORD_1;  // uv1
layout(location = 3) in vec3 TEXCOORD_2;  // world normal
layout(location = 4) in vec4 TEXCOORD_3;  // world tangent, bitangent sign
layout(location = 5) in vec3 TEXCOORD_5;  // previous clip x, y, w
layout(location = 6) flat in vec3 TEXCOORD_7;
layout(location = 7) in vec3 TEXCOORD_9;  // draw entry + 0.125, -, view depth offset

layout(location = 0) out float outDepth;
layout(location = 1) out vec2 outVelocity;
layout(location = 2) out uvec2 outNormalSpecular;
layout(location = 3) out uvec2 outAlbedo;
layout(location = 4) out uint outAnisotropy;

vec4 Sample(uint unit, sampler s, float u, float v, float layer) { return texture(sampler2DArray(textureUnit[unit], s), vec3(u, v, layer)); }

// The graph's soft threshold of x at `level` (1 - level in [0, 1] maps to a ramp), softness in [0, 2].
void Ramp(float softness, float level, out float lo, out float hi) {
  const float s = saturate(softness * 0.5), a = nmin(level * 2.0, 1.0), b = (nmax(level, 0.5) + (-0.5)) * 2.0;
  lo = ((a - b) * s) + b;
  hi = ((b - a) * s) + a;
}

// Tangent-space xy (z = 1 - |xy|^2) to world with tangent t, bitangent b, normal n, normalized.
vec3 TangentToWorld(float x, float y, vec3 t, vec3 b, vec3 n) {
  const float z = 1.0 - dot(vec2(x, y), vec2(x, y));
  const vec3 w = vec3(fma(z, n.x, fma(y, b.x, x * t.x)), fma(z, n.y, fma(y, b.y, x * t.y)), fma(z, n.z, fma(y, b.z, x * t.z)));
  return w * inversesqrt(dot(w, w));
}

// Normal of the surface through p from screen derivatives, or `fallback` where they vanish.
vec3 DerivativeNormal(vec3 p, vec3 fallback) {
  const vec3 dx = vec3(dFdxCoarse(p.x), dFdxCoarse(p.y), dFdxCoarse(p.z)), dy = vec3(dFdyCoarse(p.x), dFdyCoarse(p.y), dFdyCoarse(p.z));
  const vec3 c = vec3((dy.y * dx.z) - (dy.z * dx.y), (dy.z * dx.x) - (dy.x * dx.z), (dy.x * dx.y) - (dy.y * dx.x));
  const float l = dot(c, c);
  return l > 0.0 ? inversesqrt(l) * c : fallback;
}

// 2 * x * y below 0.5, else 1 - 2 (1 - x)(1 - y) (overlay of base x by y).
float Overlay(float y, float x) { return x < 0.5 ? ((y * 2.0) * x) : (1.0 - (((1.0 - y) * 2.0) * (1.0 - x))); }

void main() {
  const float u = g_VP.m_InvDimensions.x * gl_FragCoord.x, v = g_VP.m_InvDimensions.y * gl_FragCoord.y;
  const float dither =
      (texelFetch(g_GlobalSrv_NoiseMap, ivec3(uvec3(uint(gl_FragCoord.x) & 127u, uint(gl_FragCoord.y) & 127u, g_World.m_RealTimeFrameIndex & 63u)), 0).x *
       0.99609375) + (g_VP.m_FrameRandom * 0.00390625);
  const vec3 n = inversesqrt(dot(TEXCOORD_2, TEXCOORD_2)) * TEXCOORD_2;
  const float clipW = (g_VP.m_MiscFlags & 4096u) == 0u ? 1.0 / gl_FragCoord.w : ((g_VP.m_NearClip - g_VP.m_FarClip) * gl_FragCoord.z) + g_VP.m_FarClip;
  const float depth = clipW - TEXCOORD_9.z;
  const float rcpPrevW = 1.0 / nmax(TEXCOORD_5.z, g_VP.m_NearClip);
  const uvec4 draw = g_MaterialDraw_Insts[uint(int(TEXCOORD_9.x))];
  const vec3 t = inversesqrt(dot(TEXCOORD_3.xyz, TEXCOORD_3.xyz)) * TEXCOORD_3.xyz;
  const float bsign = TEXCOORD_3.w < 0.0 ? -1.0 : 1.0;
  const vec3 bc = vec3(((t.z * n.y) - (t.y * n.z)) * bsign, ((t.x * n.z) - (t.z * n.x)) * bsign, ((t.y * n.x) - (t.x * n.y)) * bsign);
  const vec3 b = bc * inversesqrt(dot(bc, bc));

  // World position from the screen position and view depth; view vector towards the camera.
  const float ray = (g_VP.m_ScreenToViewB.x * depth) + g_VP.m_ScreenToViewB.y;
  const float vx = ray * ((g_VP.m_ScreenToViewA.x * u) + g_VP.m_ScreenToViewA.z), vy = ray * ((g_VP.m_ScreenToViewA.y * v) + g_VP.m_ScreenToViewA.w);
  const vec3 off = vec3(fma(depth, g_VP.m_ViewToWorldMat[2].x, fma(vy, g_VP.m_ViewToWorldMat[1].x, vx * g_VP.m_ViewToWorldMat[0].x)),
                        fma(depth, g_VP.m_ViewToWorldMat[2].y, fma(vy, g_VP.m_ViewToWorldMat[1].y, vx * g_VP.m_ViewToWorldMat[0].y)),
                        fma(depth, g_VP.m_ViewToWorldMat[2].z, fma(vy, g_VP.m_ViewToWorldMat[1].z, vx * g_VP.m_ViewToWorldMat[0].z)));
  const vec3 world = g_VP.m_ViewToWorldMat[3].xyz + off;
  const float dist = sqrt(((off.y * off.y) + (off.x * off.x)) + (off.z * off.z));
  const vec3 view = vec3(((-0.0) - off.x) / dist, ((-0.0) - off.y) / dist, ((-0.0) - off.z) / dist);
  const uint objectFlags = texelFetch(g_GlobalSrv_SceneObjectView, int((draw.y * 32u) + 27u)).x >> 2u;
  const float facing = gl_FrontFacing ? 1.0 : -1.0;

  // Rain blockers: the strongest volume of this light-lookup tile that contains the point (1 deep inside, fading
  // over the outer 1/16).
  uint volumes = texelFetch(g_GlobalSrv_VolumeFlagBitset, ivec3(uvec3(uint(floor(g_World.m_ScreenToLightLookup.x * u)),
                                                                      uint(floor(g_World.m_ScreenToLightLookup.y * v)), 0u)), 0).x;
  float blocked = 0.0;
  while (volumes != 0u) {
    const uint i = uint(findMSB(volumes)), r = i << 2u;
    volumes &= ~(1u << (i & 31u));
    const float d = nmax(nmax(abs((((m_WorldToVolume[r | 1u].x * world.y) + (m_WorldToVolume[r].x * world.x)) + (m_WorldToVolume[r + 2u].x * world.z)) + m_WorldToVolume[r | 3u].x),
                              abs((((m_WorldToVolume[r | 1u].y * world.y) + (m_WorldToVolume[r].y * world.x)) + (m_WorldToVolume[r + 2u].y * world.z)) + m_WorldToVolume[r | 3u].y)),
                         abs((((m_WorldToVolume[r | 1u].z * world.y) + (m_WorldToVolume[r].z * world.x)) + (m_WorldToVolume[r + 2u].z * world.z)) + m_WorldToVolume[r | 3u].z));
    if (d < 1.0) blocked = nmax(blocked, saturate((1.0 - d) * 16.0));
  }

  // Damage: c[35].z enables it; c[32].y the amount (its integer part selects c[8].w - c[27].z as the level).
  const float dmgAmount = saturate(c[32].y);
  const float damage = ((dmgAmount + (-1.0)) + ((((saturate(floor(c[8].w + 1.0)) * (c[8].w - c[27].z)) + c[27].z) - dmgAmount) * saturate(floor(c[32].y)))) *
                       float(c[35].z != 0.0);
  const float undamaged = (-0.0) - damage;
  const vec4 dmgMask = Sample(15, g_LinearWrapSampler, (c[19].z + TEXCOORD_1.x) * c[17].x, (c[19].w + TEXCOORD_1.y) * c[17].y, 0.0);
  const float dmgSelect = float(c[28].w != 0.0);
  const float dmgValue = ((dmgMask.x - dmgMask.y) * dmgSelect) + dmgMask.y;
  const float dmgInv = 1.0 - dmgValue;

  // Rain wetness (characters use m_WetCharacterWetness), blocked by volumes; c[23].y overrides it.
  const float rain = (ceil(((objectFlags & 6u) == 2u) ? g_World.m_WetCharacterWetness : g_World.m_WetSurfaceWetness) * (1.0 - blocked)) *
                     g_World.m_WeatherParticleDensity;
  float lo0, hi0;
  Ramp(c[23].w, 1.0 - (c[36].x * undamaged), lo0, hi0);
  const float rainUvU = c[34].w * TEXCOORD.x, rainUvV = c[34].w * TEXCOORD.y;
  const float wet = ((c[23].y - rain) * ceil(c[23].y)) + rain;
  const vec4 fiber = Sample(18, g_LinearWrapSampler, c[20].x * TEXCOORD_1.x, c[20].x * TEXCOORD_1.y, 0.0);
  float lo1, hi1;
  Ramp(c[29].w, 1.0 - (c[26].z * undamaged), lo1, hi1);
  const float torn = saturate(((1.0 - (dmgInv * dmgInv)) - lo1) / (hi1 - lo1));
  const float uv1Select = float(c[30].x != 0.0);
  const vec4 raindrops = Sample(24, g_LinearWrapSampler, rainUvU, rainUvV, 0.0);
  const float dropPhase = fract(raindrops.y + (((wet * 1.2999999523162841796875) + 0.20000000298023223876953125) * g_World.m_ShaderTimer));
  const float flowV = (uv1Select * (TEXCOORD.y - TEXCOORD_1.y)) + TEXCOORD_1.y;
  const vec4 baseNormal = Sample(10, textureSampler[15], TEXCOORD.x, TEXCOORD.y, 0.0);
  const float baseNx = (baseNormal.x * 2.0) + (-1.0), baseNy = (baseNormal.y * 2.0) + (-1.0);
  const float fiberLevel = saturate((fiber.x - c[20].y) + ((c[32].x - fiber.x) * c[33].x));
  const vec3 fn = n * facing;
  const float flowAngle = c[31].z * 0.01745329238474369049072265625;
  const float fiberTorn = saturate(((1.0 - (torn * c[13].w)) - fiberLevel) / (fiber.x - fiberLevel));
  const float up = dot(vec4(fn, 0.0), vec4(0.0, 1.0, 0.0, 0.0));
  const float flowU0 = (((uv1Select * (TEXCOORD.x - TEXCOORD_1.x)) + TEXCOORD_1.x) * c[16].z) + (-0.5);
  const float flowV0 = (flowV * c[16].w) + (-0.5);
  const float fc = cos(flowAngle), fs = sin(flowAngle);
  const float flowU = ((fc * flowU0) - (fs * flowV0)) + 0.5;
  const float flowVr = ((fc * flowV0) + 0.5) + (fs * flowU0);
  const float threadU = (c[17].z + TEXCOORD.x) * c[18].x, threadV = (c[17].w + TEXCOORD.y) * c[18].y;
  const float detU4 = c[5].w * TEXCOORD.x, detV4 = (c[5].w * TEXCOORD.y) * c[31].x;
  const float detU3 = c[5].z * TEXCOORD.x, detV3 = (c[5].z * TEXCOORD.y) * c[31].x;
  const float detU1 = c[5].x * TEXCOORD.x, detV1 = (c[5].x * TEXCOORD.y) * c[31].x;
  const vec4 threads = Sample(16, g_LinearWrapSampler, threadU, threadV, 0.0);
  const float detU2 = c[5].y * TEXCOORD.x, detV2 = (c[5].y * TEXCOORD.y) * c[31].x;
  const vec4 flowpath = Sample(23, g_LinearWrapSampler, flowU, flowVr, 0.0);
  const vec4 materialMask = Sample(1, textureSampler[6], TEXCOORD.x, TEXCOORD.y, 0.0);
  const float mask1 = materialMask.x, mask2 = materialMask.y, mask3 = materialMask.z;
  const float drop = saturate(floor(dropPhase + raindrops.x)) * (1.0 - exp2(log2(dropPhase) * c[35].w));
  float lo2, hi2;
  Ramp(c[25].z, 1.0 - ((((1.0 - saturate((((-1.0) - damage) + saturate((dmgValue - lo0) / (hi0 - lo0))) / c[22].w)) * (1.0 - c[26].x)) + c[26].x) * c[21].z), lo2, hi2);
  const float threadsRange = hi2 - lo2;
  const float upFacing = (up + 0.800000011920928955078125) * 0.5555555820465087890625;

  // Detail normals (array unit 7, layers 1-4) blended by the material mask channels.
  const vec4 det1 = Sample(7, textureSampler[12], detU1, detV1, 1.0), det2 = Sample(7, textureSampler[12], detU2, detV2, 2.0);
  const vec4 det3 = Sample(7, textureSampler[12], detU3, detV3, 3.0), det4 = Sample(7, textureSampler[12], detU4, detV4, 4.0);
  const float d4x = ((det4.x * 2.0) + (-1.0)) * c[6].w, d4y = ((det4.y * 2.0) + (-1.0)) * c[6].w;
  const float d1x = (((((det1.x * 2.0) + (-1.0)) * c[6].x) - d4x) * mask1) + d4x, d1y = (((((det1.y * 2.0) + (-1.0)) * c[6].x) - d4y) * mask1) + d4y;
  const float d2x = (((((det2.x * 2.0) + (-1.0)) * c[6].y) - d1x) * mask2) + d1x, d2y = (((((det2.y * 2.0) + (-1.0)) * c[6].y) - d1y) * mask2) + d1y;
  const float baseZ = 1.0 - dot(vec2(baseNx, baseNy), vec2(baseNx, baseNy));
  const float nx = (d2x + baseNx) + (((((det3.x * 2.0) + (-1.0)) * c[6].z) - d2x) * mask3);
  const float ny = (d2y + baseNy) + (((((det3.y * 2.0) + (-1.0)) * c[6].z) - d2y) * mask3);
  const vec3 nwRaw = vec3(fma(baseZ, fn.x, fma(ny, b.x, nx * t.x)), fma(baseZ, fn.y, fma(ny, b.y, nx * t.y)), fma(baseZ, fn.z, fma(ny, b.z, nx * t.z)));
  const vec3 detailN = inversesqrt(dot(nwRaw, nwRaw)) * nwRaw;
  float lo3, hi3;
  Ramp(c[21].x, 1.0 - c[11].w, lo3, hi3);
  const float faceted = saturate((torn - lo3) / (hi3 - lo3));
  const float lvl4 = 1.0 - c[33].y, b4 = (nmax(lvl4, 0.5) + (-0.5)) * 2.0;
  const float tornEdge = saturate((torn - b4) / (nmin(lvl4 * 2.0, 1.0) - b4));
  const float displace = saturate((abs((torn + (-0.5)) + ((((fiberTorn * fiberTorn) * (3.0 - (fiberTorn * 2.0))) - torn) * float(c[24].w != 0.0))) - c[24].y) /
                                  (c[28].y - c[24].y)) * c[29].y;

  // Faceted normal of the displaced surface minus that of the surface itself, added to the vertex normal.
  const vec3 fN = DerivativeNormal(n * displace + world, n), sN = DerivativeNormal(world, n);
  const vec3 dn = (fN - sN) + n;
  const float dl = dot(dn, dn);
  const vec3 tornN = dl > 0.0 ? inversesqrt(dl) * dn : n;
  const float rainUp = saturate(((upFacing - up) * float(c[29].x != 0.0)) + up) * saturate(drop * drop);
  const float wetOn = saturate(ceil(wet));
  const vec3 n1 = ((tornN - detailN) * faceted) + detailN;
  const vec4 threadNormal = Sample(11, g_LinearWrapSampler, threadU, threadV, 0.0);
  const float tnx = threadNormal.x + (-0.5), tny = threadNormal.y + (-0.5);
  const float tnz = 1.0 - dot(vec2(tnx, tny), vec2(tnx, tny));
  const vec3 tnRaw = vec3(fma(tnz, fn.x, fma(tny, b.x, tnx * t.x)), fma(tnz, fn.y, fma(tny, b.y, tnx * t.y)), fma(tnz, fn.z, fma(tny, b.z, tnx * t.z)));
  const float tnScale = inversesqrt(dot(tnRaw, tnRaw));
  const float threadsOn = (nmax(saturate((threads.x - lo2) / threadsRange), saturate((threads.y - lo2) / threadsRange)) * (1.0 - dmgSelect)) * tornEdge;
  const float dripU = (flowU + c[34].y) + ((flowpath.x + (-0.5)) * c[21].y);
  const float dripV = flowVr - (g_World.m_ShaderTimer * c[27].w);

  // Detail colour (array unit 13, layers 1-4) blended like the detail normals.
  const vec4 dc1 = Sample(13, g_LinearWrapSampler, detU1, detV1, 1.0), dc2 = Sample(13, g_LinearWrapSampler, detU2, detV2, 2.0);
  const vec4 dc3 = Sample(13, g_LinearWrapSampler, detU3, detV3, 3.0), dc4 = Sample(13, g_LinearWrapSampler, detU4, detV4, 4.0);
  const vec3 dcA = vec3(((dc1.x - dc4.x) * mask1) + dc4.x, ((dc1.y - dc4.y) * mask1) + dc4.y, ((dc1.z - dc4.z) * mask1) + dc4.z);
  const vec3 dcB = vec3(((dc2.x - dcA.x) * mask2) + dcA.x, ((dc2.y - dcA.y) * mask2) + dcA.y, ((dc2.z - dcA.z) * mask2) + dcA.z);
  const vec3 detailC = vec3(((dc3.x - dcB.x) * mask3) + dcB.x, ((dc3.y - dcB.y) * mask3) + dcB.y, ((dc3.z - dcB.z) * mask3) + dcB.z);
  const vec3 n2 = vec3((((tnScale * tnRaw.x) - n1.x) * threadsOn) + n1.x, (((tnScale * tnRaw.y) - n1.y) * threadsOn) + n1.y,
                       (((tnScale * tnRaw.z) - n1.z) * threadsOn) + n1.z);
  const vec4 albedo = Sample(0, textureSampler[5], TEXCOORD.x, TEXCOORD.y, 0.0);
  const float dropsOn = (rainUp * c[23].x) * wetOn;
  const vec3 base = vec3(Overlay(detailC.z, albedo.x), Overlay(detailC.z, albedo.y), Overlay(detailC.z, albedo.z));
  const vec4 dropNormal = Sample(21, g_LinearWrapSampler, rainUvU, rainUvV, 0.0);
  const float dnx = ((dropNormal.x * 2.0) + (-1.0)) * c[32].z, dny = ((dropNormal.y * 2.0) + (-1.0)) * c[32].z;
  const float dnz = 1.0 - dot(vec2(dnx, dny), vec2(dnx, dny));
  const vec3 dnRaw = vec3(fma(dnz, fn.x, fma(dny, b.x, dnx * t.x)), fma(dnz, fn.y, fma(dny, b.y, dnx * t.y)), fma(dnz, fn.z, fma(dny, b.z, dnx * t.z)));
  const float dnScale = inversesqrt(dot(dnRaw, dnRaw));
  const float drips = ((upFacing * float(c[31].y != 0.0)) * saturate((exp2(log2(flowV) * c[35].y) * c[25].w) + c[20].z)) *
                      Sample(25, g_LinearWrapSampler, dripU, dripV, 0.0).x;
  const float n2y = ((dropsOn * c[12].w) * (1.0 - n2.y)) + n2.y;
  const float flowU1 = (TEXCOORD_1.x + (-0.5)) + c[16].x, flowV1 = (TEXCOORD_1.y + (-0.5)) + c[16].y;
  const float wetDrips = wetOn * c[23].x;
  const float dripsOn = wetDrips * drips;
  const vec3 n3 = vec3((((dnScale * dnRaw.x) - n2.x) * dropsOn) + n2.x, (dropsOn * ((dnScale * dnRaw.y) - n2y)) + n2y,
                       (dropsOn * ((dnScale * dnRaw.z) - n2.z)) + n2.z);
  const vec3 tinted = vec3((((base.x * c[12].x) - base.x) * torn) + base.x, (((base.y * c[12].y) - base.y) * torn) + base.y,
                           (((base.z * c[12].z) - base.z) * torn) + base.z);
  float lo5, hi5;
  Ramp(c[25].x, 1.0 - (c[33].w * undamaged), lo5, hi5);
  const float dmgTint = saturate((dmgValue - lo5) / (hi5 - lo5));
  const vec3 col1 = vec3((dmgTint * (c[14].x - tinted.x)) + tinted.x, (dmgTint * (c[14].y - tinted.y)) + tinted.y, (dmgTint * (c[14].z - tinted.z)) + tinted.z);
  const float n3y = ((dripsOn * c[26].y) * (1.0 - n3.y)) + n3.y;
  const float scorch = saturate(col1.x) * c[29].z;
  const vec4 dmgMask2 = Sample(19, g_LinearWrapSampler, (((flowU1 - flowV1) * 0.707106769084930419921875) + 0.5) * c[19].x,
                               (((flowV1 + flowU1) * 0.707106769084930419921875) + 0.5) * c[19].y, 0.0);
  const float dmg2 = dmgMask2.x;
  float lo6, hi6;
  Ramp(c[14].w, 1.0 - (c[9].w * undamaged), lo6, hi6);
  const float scorchOn = saturate((dmgMask.z - lo6) / (hi6 - lo6));
  const vec3 col2 = vec3((scorchOn * (scorch - col1.x)) + col1.x, (scorchOn * (scorch - col1.y)) + col1.y, (scorchOn * (scorch - col1.z)) + col1.z);
  const vec4 dripNormal = Sample(20, g_LinearWrapSampler, dripU, dripV, 0.0);
  const float rnx = ((dripNormal.x * 2.0) + (-1.0)) * c[22].z, rny = ((dripNormal.y * 2.0) + (-1.0)) * c[22].z;
  const float rnz = 1.0 - dot(vec2(rnx, rny), vec2(rnx, rny));
  const vec3 rnRaw = vec3(fma(rnz, fn.x, fma(rny, b.x, rnx * t.x)), fma(rnz, fn.y, fma(rny, b.y, rnx * t.y)), fma(rnz, fn.z, fma(rny, b.z, rnx * t.z)));
  const float rnScale = inversesqrt(dot(rnRaw, rnRaw));

  // Albedo as HSV for the thread colour (c[9]: hue shift, saturation, value).
  const bool gb = albedo.y < albedo.z;
  const float hiGB = gb ? albedo.z : albedo.y, loGB = gb ? albedo.y : albedo.z;
  const bool rLow = albedo.x < hiGB;
  const float vmax = rLow ? hiGB : albedo.x, vmid = rLow ? albedo.x : hiGB;
  const float chroma = vmax - nmin(vmid, loGB);
  const float sat = (c[9].y * 2.0) * (chroma / (vmax + 1.0000000133514319600180897396058e-10));
  const float val = (c[9].z * 2.0) * vmax;
  const float hue = fract((c[9].x + (-0.5)) + abs(((vmid - loGB) / ((chroma * 6.0) + 1.0000000133514319600180897396058e-10)) +
                                                   (rLow ? (gb ? 0.666666686534881591796875 : (-0.3333333432674407958984375)) : (gb ? (-1.0) : 0.0)))) * 6.0;
  const vec3 col3 = vec3(((((dmg2 * (c[8].x - c[10].x)) + c[10].x) - col2.x) * tornEdge) + col2.x, ((((dmg2 * (c[8].y - c[10].y)) + c[10].y) - col2.y) * tornEdge) + col2.y,
                         ((((dmg2 * (c[8].z - c[10].z)) + c[10].z) - col2.z) * tornEdge) + col2.z);
  const vec4 gloss = Sample(3, textureSampler[8], TEXCOORD.x, TEXCOORD.y, 0.0);
  const vec3 nF = vec3((((rnScale * rnRaw.x) - n3.x) * dripsOn) + n3.x, (dripsOn * ((rnScale * rnRaw.y) - n3y)) + n3y, (dripsOn * ((rnScale * rnRaw.z) - n3.z)) + n3.z);
  const float wetness = nmax(wetDrips * nmax(drips, rainUp), TEXCOORD_7.z);
  const float glossDetail = Overlay(detailC.x, gloss.w);
  const vec3 col4 = vec3(((saturate((((saturate(abs(hue + (-3.0)) + (-1.0)) + (-1.0)) * sat) + 1.0) * val) - col3.x) * threadsOn) + col3.x,
                         ((saturate((((saturate(2.0 - abs(hue + (-2.0))) + (-1.0)) * sat) + 1.0) * val) - col3.y) * threadsOn) + col3.y,
                         ((saturate((((saturate(2.0 - abs(hue + (-4.0))) + (-1.0)) * sat) + 1.0) * val) - col3.z) * threadsOn) + col3.z);
  const float rough2Level = nmin(c[24].z, 0.99989998340606689453125);
  const vec3 spec0 = vec3(((gloss.x - c[11].x) * detailC.y) + c[11].x, ((gloss.y - c[11].y) * detailC.y) + c[11].y, ((gloss.z - c[11].z) * detailC.y) + c[11].z);
  const float spec2Level = nmin(c[30].w, 0.99989998340606689453125);
  const float fresnel = exp2(log2(1.0 - saturate(dot(nF, view))) * 4.0);
  const float sheenOn = float(c[27].y != 0.0);
  const float sheen = fresnel * sheenOn;
  const vec3 col5 = vec3((wetness * ((col4.x * c[28].z) - col4.x)) + col4.x, (wetness * ((col4.y * c[28].z) - col4.y)) + col4.y, (wetness * ((col4.z * c[28].z) - col4.z)) + col4.z);
  const float tornRough = (saturate((dmg2 - (rough2Level * 0.5)) / (1.0 - rough2Level)) * (c[27].x - c[25].y)) + c[25].y;
  const float roughA = glossDetail * c[31].w;
  const vec3 spec1 = vec3(((0.039999999105930328369140625 - spec0.x) * torn) + spec0.x, ((0.039999999105930328369140625 - spec0.y) * torn) + spec0.y,
                          ((0.039999999105930328369140625 - spec0.z) * torn) + spec0.z);
  const float rough1 = ((tornRough - roughA) * tornEdge) + roughA;
  const float anisoA = glossDetail * c[15].w;
  const float specTorn = saturate((dmg2 - (spec2Level * 0.5)) / (1.0 - spec2Level)) * (c[30].z - c[34].x);
  const vec3 spec2 = vec3((((c[34].x - spec1.x) + specTorn) * tornEdge) + spec1.x, (((c[34].x - spec1.y) + specTorn) * tornEdge) + spec1.y,
                          (((c[34].x - spec1.z) + specTorn) * tornEdge) + spec1.z);
  const float anisoTorn = ((c[24].x - rough1) * threadsOn) + rough1;
  const float rough2 = ((tornRough - anisoA) * tornEdge) + anisoA;
  const vec3 spec3 = vec3(((c[30].y - spec2.x) * threadsOn) + spec2.x, ((c[30].y - spec2.y) * threadsOn) + spec2.y, ((c[30].y - spec2.z) * threadsOn) + spec2.z);
  const float roughness = ((c[24].x - rough2) * threadsOn) + rough2;

  // Anisotropy direction: the bitangent projected into the normal's plane, rotated by c[18].z degrees about it.
  const vec3 ac = vec3((nF.z * b.y) - (nF.y * b.z), (nF.x * b.z) - (nF.z * b.x), (nF.y * b.x) - (nF.x * b.y));
  const vec3 a = inversesqrt(dot(ac, ac)) * ac;
  const float rot = c[18].z * 0.01745329238474369049072265625, rs = sin(rot), rc = cos(rot);
  const float along = (1.0 - rc) * dot(nF, a);
  const float az = ((((a.y * nF.x) - (a.x * nF.y)) * rs) + (rc * a.z)) + (along * nF.z);
  const float aScale = inversesqrt((abs(az) * 8.0) + 8.0);
  const float sheenSpec = sheen * 0.100000001490116119384765625;
  const float rim = ((float(c[36].y != 0.0) * c[21].w) * mask1) * exp2(log2(1.0 - saturate(dot(fn, view))) * c[28].x);
  if (nmin(1.0 - abs(TEXCOORD.z), g_VP.m_CustomClipPlane.w + dot(world, g_VP.m_CustomClipPlane.xyz)) < 0.0) discard;
  const float d2 = dither * 0.5, d8 = d2 + 0.25;
  const float nScale = inversesqrt((abs(nF.z) * 8.0) + 8.0);
  const float d12 = d2 + 2047.5;
  const bool noSheen = sheenSpec <= 0.0;
  const float anchor = g_World.m_ToneMapAnchor * 8.0;

  outDepth = depth;
  outVelocity = vec2(((u + (-0.5)) - ((TEXCOORD_5.x * 0.5) * rcpPrevW)) * g_VP.m_Dimensions.x, ((v + (-0.5)) + ((TEXCOORD_5.y * 0.5) * rcpPrevW)) * g_VP.m_Dimensions.y);
  outNormalSpecular.x = ((uint((saturate(((c[34].z - roughness) * wetness) + roughness) * 127.0) + dither) << 25u) | ((nF.z < 0.0) ? 16777216u : 0u)) |
                      (((uint(d12 + ((nF.y * 5791.20458984375) * nScale)) << 12u) | uint(d12 + ((nF.x * 5791.20458984375) * nScale))) & 33554431u);
  outNormalSpecular.y = ((((draw.x << 21u) & 33554432u) | ((objectFlags << 22u) & 29360128u)) |
                       ((((uint((saturate(sqrt(saturate(((c[23].z - spec3.y) * wetness) + spec3.y))) * 255.0) + d8) << 7u) |
                          uint((saturate(sqrt(saturate(((c[23].z - spec3.x) * wetness) + spec3.x))) * 127.0) + d8)) |
                         (uint((saturate(sqrt(saturate(((c[23].z - spec3.z) * wetness) + spec3.z))) * 127.0) + d8) << 15u)) & 4194303u)) ^ 2181038080u;
  outAlbedo.x = (((((uint((saturate(sqrt(saturate(((((0.60000002384185791015625 - col5.y) * sheenOn) * fresnel) + col5.y) + rim))) * 255.0) + dither) << 8u) |
                      uint((saturate(sqrt(saturate(((sheen * (0.60000002384185791015625 - col5.x)) + col5.x) + rim))) * 255.0) + dither)) |
                     (uint((saturate(sqrt(saturate(((((0.60000002384185791015625 - col5.z) * sheenOn) * fresnel) + col5.z) + rim))) * 127.0) + dither) << 16u)) & 8388607u) |
                   (uint(noSheen) << 31u)) | ((uint((saturate(noSheen ? 1.0 : saturate(anchor / (anchor + sheenSpec))) * 255.0) + dither) << 23u) & 2139095040u);
  outAlbedo.y = (draw.z >> 18u) << 16u;
  outAnisotropy = ((((uint(az < 0.0) << 18u) | (uint((fract(((c[18].w - c[18].z) * 0.0055555556900799274444580078125) + 1.0) * 63.0) + 0.5) << 19u)) |
                    (uint((saturate(((c[34].z - anisoTorn) * wetness) + anisoTorn) * 127.0) + 0.5) << 25u)) |
                   uint((((((((a.z * nF.y) - (a.y * nF.z)) * rs) + (rc * a.x)) + (along * nF.x)) * 722.66314697265625) * aScale) + 256.0)) |
                  (uint((((((((a.x * nF.z) - (a.z * nF.x)) * rs) + (rc * a.y)) + (along * nF.y)) * 722.66314697265625) * aScale) + 256.0) << 9u);
}
