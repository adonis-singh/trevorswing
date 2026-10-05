# Web line render (rope points to pixels)

All addresses are RVAs in Spider-Man2.exe (base 0x140000000). The rope simulation side (points at
rope +0x2c, count +0x83c) is in docs/re/webline.md.

## Per rope handles (rope struct, 0xa18 B)

Created in RopeManager create 0xaabd20:

| field | object | resource (manager field <- RopeManagerData field) |
| --- | --- | --- |
| +0x00 | spline tube instance (2ce63b0, model 0x14bd55d40) | material via 2b12630: +0x4e0 InnerMaterial, or +0x4e8 InnerMaterialBlack when the manager has the 0x504 bit and +0x4ec is valid |
| +0x04 | type-5 knot strip (aabaf0 descriptor, 2ce7ab0, object 0x14c10fdc0); only if +0x4f4 < 0 | +0x4f0 CamFacingMaterial at obj +0x130; obj +0x1e8 = -(rope +0x864) - 0.03 |
| +0x8dc | end cone model instance (2ce6290) | +0x4c8 WebConeEndModel (+0x4d0 black), material override +0x4d8 WebConeMaterialBlack |
| +0x8e0 | impact sound actor (28a7760) | +0x4f8 ImpactSFXActor |

The manager copies these in its init 0xaaa5a0 from the config (asset refs at config field + 0xc).
Hero values (configs/core/swing): InnerMaterial `gbl_webline_spline_core`, CamFacingMaterial empty,
WebConeEndModel `prop_web_cone_spread_reduced.model`. SwingLineMaterialInner (`hero_Web_Traversal_HelixBase`)
and SwingLineMaterialCamFacing (`hero_web_cylinder_knots`) are the hero swing config's materials for the
child ropes.

## Tube descriptor (aaca50 -> 2b1c760)

aaca50 fills a descriptor and calls 2b1c760:

| off | field |
| --- | --- |
| +0x00 | points (vec3 stride 16) |
| +0x08 | count |
| +0x0c | radius |
| +0x10 | four scales (become f16 halves per vertex) |
| +0x20 | tile (u tiling) |
| +0x24 | tile2 (-1 for ropes) |
| +0x28 | sides (6) |
| +0x2c | mode (2 linear, 3 Catmull-Rom) |
| +0x2d | flag |

## Tube builder 2b1c760

1. Bounds 2b1fdd0: pad = max(radius, 0.75); center = ((min-pad)+(max+pad))*0.5; ey = k*e per axis,
   scale = |extent|*3.051851e-05 from ey*ey terms.
2. Spline fit 310be30 -> 31111b0 (16 samples per segment) -> 310bf90; mode 3 is Catmull-Rom 3108f30 with
   spacings 1.
3. Ring count 2b1f340: L = inner len[last] + start; f = clamp((L-10)/6); dens = f*(8-24)+24;
   segs = floor(dens*L); dens *= 0.9 while (sides+1)(segs+1) > 0xffff; built only if segs+1 > 1.
4. GPU buffer (V*14+I)*2 bytes: vertices at 0 (16 B each), halves at V*16 (8 B), uv1 at V*24 (4 B),
   indices at V*28.
5. Job 2b17040 -> 3133b60 (halves fill), 310b590 (8 entries per segment, n=16) -> 2b1f420.

2b1f420 parameter block: +0 previous-position stream, +8 vertex out, +0x10 uv1 out, +0x18 index out,
+0x20 radius, +0x24 tile, +0x28 tile2, +0x2c segs (float), +0x30 scale, +0x34 center, +0x40 rec
(rec +0x88 spline), +0x48 u16 sides. rec: +0x28 center, +0x34 scale, +0xb0 index count, +0xb4 V,
rec[0] subset descriptor.

Per ring: up = tile2 > 0 ? (0,1,0) : (1,1,1); ring vertex i uses AxisAngleToMat((0,0,1), i*(2pi/W)).r[1];
n = r1*cy + r0*cx + r2*cz; p = n*radius + r3; packed by 2b5b350. uv quantization 2b5af00/2b5aed0,
scale = 2^bits * 6.1035156e-05. Indices per quad: q, q+1, W+1+q, q+1, W+2+q, W+1+q, plus r*(W+1).
The motion-vector stream is only written with a cache slot.

Vertex: i16 x,y,z; word 3 = tangent y (10 bits) | 0x4000; u32 nx | ny<<10 | tx<<20 | signs<<30/31; i16 u, v.

Port: port/webmesh/spline_tube.cpp (`BuildSplineTube`), checked by tests/webmesh/spline_tube_oracle
(byte-exact against the exe).

Ghidra prints products and sums without their real grouping (k*e*k*e is (k*e)*(k*e); the position
evaluation 310f440 is (f*c3*f + f*c2)*f + (f*c1 + p)). Check the disassembly when the oracle disagrees.

## Hero child ropes (10eaf60, vf 0xa0)

Three children per rope in the 0x1228 struct at [hero+0x618] + idx(rope +0x8c8)*0x1228, enabled at
+0x1224. Child k: instance +0xc+k*4, count +0x18+k*4, points +0x24+k*0x600. Alpha byte +0xad =
clamp(param*255). Descriptor: radius = rope +0x864 * [rope+0x18] +0x1b0, scales 1, tile 1.0, tile2 -1,
sides 6, mode 3, flag 1; built only when the first and last points are finite. Same builder as the core.

## Type-5 knot strip (2ddb1a0, job 2ddc4a0)

2ddb1a0(inst, points, count, 0.04, 1.0, 5.0): bounds, crc cache key, spline 310bcf0 (0x20 samples),
n = floor(L*5)+1 samples, n*0x28 bytes. Job 2ddc4a0 writes per sample: position (vec3, 1), direction
from 310f410 (vec3, 1), (arc/width or t, t). The camera-facing material expands it on the GPU.
0.04 and 1.0 match SwingRopeConfig KnotRadius and KnotTiling.

## Knot models (2b4a4c0, GenerateSplineKnots)

The hero's ropes have no type-5 strip; their knots are model instances placed along the tube's spline.
aaca50, after the tube builds, if rope +0x8a0 (knot count) is set and every model of the list
(rope +0x8a8, manager +0x88 white / +0x130 black, loaded by vf 0x68 = aab270 from KnotListConfig) is in
state 4, sets spline mesh +0x98 = rope +0x878. The spline mesh is 2b1c760's object (alloc tag
`ModelInst::SetRenderSplineControlPoints`, reached as pool 0x14c0bd450 + inst +0x94 * 0xc0, record +0x48):
+0x18 control points, +0x88 spline, +0x90 second spline (count 0 for ropes).

Knot block (rope +0x878): +0 flags (bit 1 mirror, bit 2 roll), +4 MinInterval, +8 MaxInterval, +0xc/+0x10
ScaleXY min/max, +0x14/+0x18 ScaleZ min/max, +0x1c FadeDistance, +0x20 StartOffset, +0x24 EndOffset,
+0x28 model count, +0x30 models, +0x38 cumulative weights, +0x40 (ScaleXY, ScaleZ) per model. Hero:
flags 3, [0.1, 0.35, 0.95, 1.2, 1.2, 2.8, 25, 0.5, 0], 7 models (RopeKnotList_Common).

2b4a4c0(out, _, inst, view, ...): seed = inst address % 65535; length = spline arc table end (310ec80);
s from StartOffset while s <= length - EndOffset, at most length / max(min(Min, Max), 1e-5) + 1 knots.
Per knot: t = 310edf0(s) (table entry, bisection on 3109890 with 32 samples, then linear); position
310f440, direction 310f410; random 307ec70 = table 0x14a018490[seed & 0xff] with seed incremented per
draw: ScaleXY, mirror (bit 1: r > 0.5 ? 1 : -1), roll (bit 2: r*2pi - pi, else pi), ScaleZ, interval
(seed + 1), seed += 2; model: weights ? xorshift128 seeded with crc32(seed, 0xedb88320) (307eb50) and an
interpolation search (307f200) : seed % count, redrawn once (seed + 1) when equal to the previous; scales
multiply; seed = int(r(seed) * seed + 65535); s += interval. Kept when |p - view +0x30|^2 <= Fade^2 and the
bounding sphere (model +0xe0, radius +0xec * max scale) is in the frustum (2c6e280). Transform 3x3 =
M * BasisFromDirection(dir, (0,1,0)) (8a2460), M rows (sxy c, sxy s, 0), (m sxy -s, m sxy c, 0), (0, 0, m sz)
with (s, c) = SinCos(roll); translation p. Instance 0x140 B set up by 2b19ac0(inst, model, transform),
copying the tube's dissolve +0xad, +0x96, +0xa0, colours +0xf0/+0xf6; +0x9e = max(0, int(Fade - 2.5)).

Port: `BuildRopeKnots` in port/webmesh/spline_tube.cpp (no frustum cull), checked in spline_tube_oracle
against the exe's 2b4a4c0 on the same random ropes (20000 cases, 664349 knots bit-exact).

## Assets read from the MSM2 install (port/assets/assets.cpp)

Model (DAT1): meshes section 0x78D9CBDE, 128 B per mesh: +0 index count, +4 vertex count, +0xc vertex bytes,
+0x18 position scale (1/4096 for the knots), +0x1c u16 material, +0x54 first vertex, +0x58 blob offset, +0x5c
size, +0x66 LOD mask. Section 0xF4EA9E18 holds the vertices (16 B, the tube's format with centre 0) and then the
u16 triangle-list indices. Look section 0x06EB7EFC: u16 {first mesh, count} per LOD; `LoadModel` takes look 0
LOD 0. Materials 0x3250BB80: {u64 path, u64 name} string offsets per material.

Config (DAT1): 0x4A128222 the type name, 0xE501186F the serialized object (msm2lib/config.py): type codes
0x00-0x09 numbers, 0x0f bool, 0x0a string (16 B header, padded), 0x0d object, 0x11 id, 0x13 null. Missing
fields take the class default from the type's vtable vf10 (vtable +0x50). Defaults: RopeKnotData Min 0.1, Max
0.14, Fade 35, ScaleXY 2.25-3.5, ScaleZ 1.25-2.25, Start 0.5, End 0; RopeKnot ScaleXY/ScaleZ/Weight 1 (aab270
skips Weight < 0.0001 and accumulates the rest); HeroRopeConfig InnerRadius 0.008, TileDistance 1.

Hero web look (`LoadWebLook`): configs/hero/hero_swingconfig.config, SwingRopeConfig (InnerRadius 0.0075,
KnotData) and RopeManagerData (KnotListConfig configs/other/RopeKnotList_Common.config, WebConeEndModel
prop_web_cone_spread_reduced.model, InnerMaterial gbl_webline_spline_core.material). Equal to the rope dump of
dev/webline-3 (rope +0x870..+0x8a8).

GTA host (gta/plugin/src/msm2host/webmesh.cpp, webdraw.cpp; logs docs/log/claude-webs.md, claude-slingwebs.md): 0xaaca50
on every live rope of the hosted manager: tube on the rope's radius +0x864 / tile +0x870 / mode +0x840, knots from the
rope's knot block +0x878 (its config's RopeKnotData) when +0x8a0 is set, culled to the view as 2b4a4c0 does with one,
the end cone skinned on its posed joints from state 3 when its posed bounds are in view, the release dissolve as
alpha. Submitted as DRAW_POLY (one-sided, depth tested, unlit), each triangle turned outwards by its vertex normals and
culled against the camera, white at alpha 168 x (1 - dissolve). Knots and cone are LOD0 (MSM2's model LOD choice is not
ported; the cone's LODs are 31251 / 15626 / 7032 / 2038 triangles, knot1-3 3-4k / 1.5-2k); a frame with two ropes
and their cones in view builds 55-105k facing triangles (GTA frame 16.7 -> 21-50 ms). GTA holds ~120k DRAW_POLY
triangles for the frames in flight and drops the rest, so the host submits at most 40k a frame: every tube, then the
cones and knots nearest the camera first (SelectWebTris).

## End cone (ab39a0, per rope with rope +0x931 != 0)

The cone (WebConeEndModel, instance handle rope +0x8dc) is a jointed model placed by a state machine in
rope +0x931: 2: end point P = aad4c0(rope), direction to the first point (rope +0x2c) or the stored normal +0x914;
with +0x8d0 bit 6 the cone is set at BasisFromDirectionPos(P, dir, up = manager +0x498) at once; a sphere
sweep (radius 0.1) toward the end is issued. 3: the sweep result sets the hit point +0x8fc, normal +0x914, entity
+0x8d4 and bone +0x928 (local point +0x8f0 / normal +0x908 in the bone or entity frame); scale +0x920 =
xorshift in [cfg +0x168, cfg +0x16c]; the web impact effect 0xae47a594 spawns there; the cone transform is
BasisFromDirectionPos(P, normal or -entity velocity, up); 4 rays (length 3, or 1 when +0x8c0 == 3) from the
cone's joint 0xb11bab9 along the 4 leg directions (table 0x149939dd0: leg joint hashes) times +0x920. 4: each hit
puts its leg joint (2b1aaa0) at the hit, scaled by cfg +0x170; misses keep the bind pose. 5/6: the cone follows the
end (2cf6a30) and, on an entity, its legs follow the hit bones. Ported in port/webline/cone.cpp; the GTA host runs it
on its World (gta/plugin/src/msm2host/webropes.cpp) and skins the cone in webmesh.cpp.

## Character shaders (Peter's suit, hero_spiderman_suit_aniso.materialgraph)

- The material graph's section 0xbbfc8900 holds its programs: IGSH records, each an SM5 DXBC container (with
  RDEF reflection: cbuffer, member and resource names) followed by the same program as SM6.6 DXIL, plus one DXIL
  library (ray tracing). MSM2's global passes (deferred lighting, post) are not assets: Spider-Man2.exe embeds
  2056 DXBC containers (1004 IGSH records).
- Pass slots (section 0x8c049cca, 24 bytes each: {u32 mask, u32, u64 program hash, u32 pass flags, u32 offset of the
  program's IGSH record in 0xbbfc8900}; msm2/programs.h). The slot numbers are the same in every graph: 1/3 forward-lit
  PS/VS, 4/5/6 voxelization PS/GS/VS, 7 a second G-buffer PS (some graphs), 8/10 G-buffer PS/VS, 14/16 fog PS/VS; 18
  slots per graph (36 in the eye lens). Pass flags: 0x2af G-buffer and 0x28f forward on the suit graphs, 0x22d/0x20d on
  the required/ graphs, 0x221 fog, 0xffffffff voxelization.
- A variation material (e.g. a suit's var1 colours) carries its own baked graph: programs 0xbbfc8900, pass slots,
  defaults, keys and texture slots in the .material itself, named in 0x3e45aa13 as
  "<material>_Variation_<graph>.materialgraph". Eight suit materials have no graph (no 0xf5260180, no programs: the
  hood fur of Miles' streetwear and The End, Fly Fresh's fabric gloves and headset); not drawn yet.
- Suits (msm2_programs_test): 264 looks use 2287 materials over 501 graphs (variations counted as their own); all 501
  fill the G-buffer slots and all 2004 G-buffer and forward programs translate.
- Passes of suit_aniso (index = container order; engine/tools/shaders/msm2_decompile.py writes the named GLSL): VS 08 + PS 04/05 G-buffer (5 targets); VS 00 + PS 06/07
  voxelization (UAV writes, GlobalVoxelizationState); VS 10 + PS 14/15 forward lit (env probes, clustered
  lights, shadow atlas, AO/SSR; render target array index); VS 02 + PS 16/17 fog/volumetric (2 targets); GS 12/13.
  Vertex data come from bindless views (SkinVBPosView, SkinVBNrmTanView, MainVBPosView, ModelSubsetView,
  MaterialView), per-draw g_MaterialDraw_Insts; material constants in MultiCustomMaterialCB.
- G-buffer encoding (PS 05 via dxil-spirv): T0 float, T1 vec2 (screen-space velocity), T2 uvec2 {normal
  octahedral 12+12 bits (scale 5791.2), sign bit 24, roughness 7 bits << 25; specular colour (F0, 0.04 where
  torn) sqrt 7/8/7 bits, flags}, T3 uvec2 {albedo sqrt 8/8/7 bits (+ fresnel sheen and rim), 8-bit
  anchor / (anchor + sheen) term, bit 31 no sheen; subset bits}, T4 uint {anisotropy tangent 9+9
  bits, 6-bit rotation angle, 7-bit anisotropy}. Only MSM2's deferred lighting decodes it, so the suit's look is
  PS 05 + MSM2's deferred BRDF; PS 15 is the same material lit forward and holds that BRDF and light loop.
- Vertex decode (VS 09): the 16 B vertex is {i16 x, y; i16 z, w; u32 n; i16 u, v}: position i16 * the mesh's
  position scale; normal = equal-area decode of n bits 0-9 / 10-19 (f = 2.828 c / 1023 - 1.414, xy = f sqrt(1 -
  |f|^2 / 4), z = |1 - |f|^2 / 2| with the sign from n bits 30-31), tangent = the same from n bits 20-29 and w
  bits 0-9, w bits 10-14 a per-vertex displacement, sign of w the bitangent sign. uv = i16 * 2^k / 16384, k = model
  subset word 12 bits 0-3 (second uv: bits 8-11). Skinned meshes read positions/normals that a compute pass wrote
  (SkinVBPosView / SkinVBNrmTanView, same quantization).
- Forward-lit PS 14 inputs (RDEF; t/s/b = HLSL register, space 0). Constant buffers: b0 GlobalViewportCBuffer
  (608 B: ViewToWorld 0, CamWorldToClip 64, ViewToScreen 464, ScreenToViewA/B 496/512, LinearDepthConsts 520,
  Dimensions 528), b1 MatDrawCB (32 B: RenderFlags, SceneObjectGpu = index into t103, SubsetMaterialGpu,
  AlphaOverrides), b6 GlobalWorldCBuffer (1184 B: ScreenToLightLookup 32, LightLookupZBinScale 40, WordCount 44,
  fog 48-239, Ssao factors 240-255, AdaptedLuminance 268, KeyLightColorLinear 272, PenumbraRadius 284, KeyLightVec
  288, LodConsts 304, FarLodConsts 320, LodPlanesX-W 336-399, WorldToLight0-2 400-447, LodScale/Bias/Clamp float4[8]
  448/576/704, CloudShadowConsts 848, LightGrid center/occl bias/colour mod/bleed 864-895, EnvProbeColorModulation
  944, EnvProbeZBinScale 968, EnvProbeLookupWordCount 972, ToneMapHdrScale 1068, KeyLightDiscTan 1148, TapScale
  1152), b7 GlobalVolumeFlagBuffer, b13 MultiCustomMaterialCB (2064 B, the material's constants).
  Local lights are clustered: t71 LightLookupView (per screen tile, a bit per light) and t72 LightZBinView (per
  depth bin, first/last light) select from t73 Lights (128 B: WorldAxisX/Y/Z 0/16/32 with BulbRadius 12,
  BulbLength 28, BulbPushForward 44; WorldPos 48, InvAttenRadius 60, LinearColor 64, SpecIntensity 76, ConeParams
  80, CutOn/OffDepth 88/92, ZBinMinMax 96, BitFlagsVFog 100, ModIdAndGoboId 104, ClipVolumeInfo 108,
  ShadowMapInfo 112, ShadowVolumeInfo 116, RcpConeSinAngle 120) and t74 LightVolumes (128 B: TransformMat 0,
  AtlasCoords 64, Extents 80, Fade 92, FalloffNeg 96, ShadowTexelScale 108, FilterRadiusOrFalloffPos 112, RampIn
  124). Env probes the same way: t59 EnvProbeLookupView, t62 EnvProbeZBinView, t61 EnvProbeEnvs (128 B: WorldToObj
  rows 0/16 + ZFlip 28, Trans 32, FadeAtten 12, Flags 44, RcpExtents 48, CubeArrayIndex 60, RcpFalloffPos/Neg
  64/80, ProxyDist 76/92/96/108, Offset 112, ZBinMinMax 124), cubes in t60 EnvProbeArray, t58 EnvProbeDefault.
  Shadows: t64 ShadowAtlas (key-light cascades and local lights) with s4 g_ShadowCompSampler, t65 CloudShadowMap,
  t99 RayTracedShadows. Indirect: t75/t76 LightGridLookup/LightGridData (16 B: Radiance, OcclAndScale), t80/t105
  proxy lights, t86 Ssgi, t66 AoSsrBuffer, t115 SSRFinalTex. Also t69 GoboAtlas, t70 FogColorCubeMap, t81
  VolumeFlagBitset, t102 MaterialView, t103 SceneObjectView, t107 NoiseMap, t121/122 volumetric
  scattering/absorption; material textures t0-t25 with samplers s0-s15.
- Global programs in Spider-Man2.exe (index = DXBC container order, the SM5 half; its DXIL is index + 1):
  #770 CS skinning (g_SkinMatsView, g_MainVBSkinClusterView, g_ModelSkinning -> g_ModelStdVertexOutput, 185 KB);
  #54/58/60/66 vertex morph / deform / smooth, #92-96 vertex tension (drives the wrinkle masks), #106 Ziva
  deformer apply (zrtInputBuffer); #68 CS_SkinSSSBlur, #70-74 skin fuzz.
- Program names: .data holds 32-byte entries {u64 hash, IGSH record pointer, u32 size, u32 hash, name pointer}
  (CS_ApplyGBufferLighting_Skin at file 0x9f60020); an IGSH record is {"IGSH", u32 SM5 size, u32 DXIL size, SM5
  container}. msm2_decompile.py exe names its output files from it.
- Deferred lighting is one compute program per lighting model: CS_ApplyGBufferLighting_ Cloth #796, DualAniso
  #798, Foliage #800, Hair #802, Skin #804, Std #806, Subsurface #808, Uber #810; the _Rect twins #829-843 (same
  order). CS_GenerateGBufferFlags #618 ORs a per-pixel u32 flag texture over 4x4 pixels (plus bit 128 of the
  ring around it) into a tile texture; CS_GenerateGBufferWorkQueue #620 appends each 8x8 tile whose flags AND
  MiscIntCBuffer.m_C is non-zero as two entries {x 11 bits | y << 12 | tile flags << 22}, the second | 2048 (lower
  half). Each lighting program runs 32 threads per entry. All but Std read T4 (t120), each with its own layout;
  DualAniso decodes exactly the suit_aniso T4 (9+9 octahedral, sign bit 18, 6-bit angle * pi/63 at 19, 7 bits at
  25), so Peter's suit pixels are lit by #798. The flag texture is not a G-buffer PS output.
