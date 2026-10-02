# webline-render log

## Handoff

Owns rope points -> pixels: RopeManager render side (tube, knot strip, end cone, materials), MSM2 asset
loading at runtime, engine draw, GTA overlay. RE notes: docs/re/webline-render.md.

Done: spline tube builder ported byte-exact (port/webmesh/spline_tube.cpp, tests/webmesh/spline_tube_oracle);
simd.h fmadd_ps and cvtps_epi32.

Next: knot strip 2ddb1a0/2ddc4a0 port with an oracle; end cone transform ab39a0; aaca50 descriptor;
C++ loader for the materials and textures; engine draw; GTA DRAW_POLY overlay.

## 10-02

- simd.h: fmadd_ps (portable fma32 with daz/ftz and NaN order a, b, c like vfmadd231ps; native inline asm)
  and cvtps_epi32. simd_test 2349 ops, 0 mismatches; native_hashes.txt gained 3 lines.
- spline_tube_oracle: maps the exe, patches the calls in 2b1c760 and 2b17040 to stubs (allocators, GPU
  buffer, queue), runs the builder and the job, compares counts, bounds, vertices, halves, uv1, indices.
  20000 random ropes, 19976 built, 0 mismatches, 7.6 s.
  Fixes found by the oracle: bounds scale uses (k*e)^2; position grouping
  (f*c3*f + f*c2)*f + (f*c1 + p); rec[0] must point at a subset block; 2b15310 is the release path.

## 10-02 20:45 knots, web look, host drawer, Peter map start

- BuildRopeKnots (2b4a4c0) bit-exact: spline_tube_oracle 20000 ropes, 664349 knots (merged 4c3af284).
- msm2::assets LoadModel / LoadConfig, LoadWebLook (merged 1a589723, 2f1c9e83); msm2_assets_test PASS.
- Host drawer (7e7c5422, branch): tube + knots as DRAW_POLY on each WebRopes polyline (webline 823f468d).
  Native count (scratch look/budget.cpp): 5 m rope 22 knots 28k tris, 15 m 67 / 73k, 30 m 108 / 126k (front-
  facing about half); build 0.04-0.3 ms. Knot models 0-2 are 3-4k tris (LOD1 half), 3-6 are 230-340 tris.
  Cap 6000 polys/frame until the GTA probe measures the real budget.
- End cone ab39a0 mapped (docs/re/webline-render.md): sweep + 4 leg rays, jointed cone; not ported.
- Peter: recordings show the red/blue suit (hero_spiderman_body.model, 76 meshes, 8 LODs, LOD0 12 meshes
  ~145k tris, 12 materials). Skinned mesh blob: 16 B vertices, 4 B/vertex stream at entry +0x44, second
  4 B stream at +0x48 when flags (+0x14) bit 4, indices at entry +0xc, skin weights +0x4c, skin batches +0x50:
  one u32 per 32 vertices {u16 offset / 4, u8 bits 5-7 influences - 1, u8 vertex count}, then per vertex
  influences x {u8 bone delta, u8 weight}: joint = running sum of the deltas (skeleton order, 233 joints),
  weights sum to 256. Check: weighted bind joint position vs vertex, median 0.10 m (raw indices: 0.38 m); vertex 0
  (left shoulder) = spine_B_helper2 .05, chest .41, LF_clavicle .27, LF_uparm_bind_1 .10, _2 .18. Suit -> body + mask models come from the suit item configs (Overstrike SuitsMenuInstaller_MSM2).

## 10-02 21:15 HD textures, GDeflate

- Texture HD mips are the asset's entry in the second toc span; their archive blocks are DSAR type 2, GDeflate
  (DirectStorage tile streams, 64 KiB tiles, 32-lane Deflate64). port/assets/gdeflate.cpp decodes them.
  Check (scratch gdeflate/cmp.cpp vs NVIDIA libdeflate gdeflate): tex_char_spid_c 1991 blocks 2.4 GB and
  tex_char_misc 3016 blocks 3.3 GB, 0 bytes differ. msm2_assets_test PASS with Peter's leg albedo (2048^2 BC7,
  9 mips) and body LOD0 + its 12 materials.

## 10-02 21:55 Skinning port, web drawer probe

- engine/shaders/msm2_skin.comp ports Spider-Man2.exe compute #770/#771 (MSM2's skinning). tests/render/
  msm2_skin_test runs MSM2's own program (SM6.6 DXIL found in the exe by its DXBC digest, translated with the
  dxil-spirv C API) and the port on the same buffers, Peter's body LOD0 (30 records, 92450 vertices), random scaled
  rotations: main / in place / positions only, with and without subset offsets and a joint remap table, 0 words
  differ in 6 cases; a CPU blend agrees within 0.5 quantization step. Not ported: 16-bit joint clusters (LoadModel
  fails on them; Peter has none).
- Web drawer probe gta5b web1-20261002-213411 (sbs_host peter_fall_rt140, main + f1a186bb): tube + knots drawn
  from the hand to the anchor through the swing (web_sheet.png). GTA dt on web frames p50 16.6 / p90 20.2 ms vs
  sbs-20261002-193927 17.0 / 19.0, frames without a web +1 ms as well (load 17-25). Render checks fail only
  swing_body_backward (98 rows; sbs-202927 had 94 before the drawer).
- Forward-lit PS 14 inputs in docs/re/webline-render.md. PS 15 (DXIL) translates to 7017 lines of GLSL; it reads
  world CB vec4 0-27 and 52-73 plus dynamically indexed cascades, viewport CB vec4 0-3, 27-35, and a b15 CB (6
  vec4) absent from the SM5 twin.

## 10-02 22:20 Peter's G-buffer pixel shader

- engine/shaders/msm2_suit_aniso_gbuffer.frag ports the suit_aniso material graph's G-buffer PS (SM5 container
  4, DXIL 5); engine/shaders/msm2_globals.glsl declares MSM2's global cbuffers / SRVs / samplers at (set 0/1/3,
  binding = register), material textures at set 2 and samplers at set 4 by graph unit.
- tests/render/msm2_gbuffer_test (VkOracle draw path, msm2_gbuffer_test.vert feeding PS 04's interface from
  Peter's bind-pose body LOD0): every suit_aniso material (head web, legs, gloves, shoes, body) plus body back,
  rain 1.0 and rain under a blocker volume; MSM2's DXIL (dxil-spirv) and the port, 0 words differ in all 5
  targets. Rain and the blocker change MSM2's targets (hash check). Both programs are decorated NoContraction
  in the test: without it NVIDIA fuses different multiply-adds and velocity differs by up to 18 ulp.
- SM6.6 reads every sampler through the heap at its SM5 register (g_LinearWrapSampler = heap 3), not only the
  material's. G-buffer T2.y is specular colour (F0, 0.04 where torn), T3.x albedo + sheen; the earlier notes had
  them swapped (fixed in docs/re/webline-render.md).

## 10-02 23:05 Peter's G-buffer VS, MSM2's deferred lighting lifted

- engine/shaders/msm2_suit_aniso_gbuffer.vert ports VS 08/09; msm2_gbuffer_test draws MSM2's VS+PS against the
  port on 16 cases (every suit_aniso material, skinned/main streams, uv1/uv2, morph, push, previous positions,
  depth/z-bias flags, rain): 0 words differ in the 5 targets and in every VS output (msm2_gbuffer_test_varyings).
- Spider-Man2.exe names its programs in a .data table (docs/re/webline-render.md); msm2_decompile.py and
  tests/render/msm2_programs find exe programs by name. Deferred lighting is one compute program per lighting
  model (CS_ApplyGBufferLighting_*, tile work queues from CS_GenerateGBufferFlags/WorkQueue); the suit's T4
  layout is the one DualAniso decodes.
- Shaders this size are lifted, as lift.py does CPU code: `msm2_decompile.py lift` writes dxil-spirv's GLSL
  (--force-precise) with RDEF names and the engine layout (CBV set 0, SRV 1, sampler 3, UAV 5), regenerated by
  engine/tools/shaders/lift_msm2.sh (byte-identical on rerun).
- msm2_lighting_test: 14 cases on a random 128x64 G-buffer with every input filled by RDEF name; 0 of 32768
  words differ per case. msm2_coverage.py instruments the lifted file per block: 330/330 reached. Found on the
  way: the shadow reference is light z * LodScale.z + LodBias.z compared >= the texel; LodScale[c].w carries
  the key-light volume first index (floor) and count * 64 (fract); light ShadowMapInfo / ClipVolumeInfo /
  ShadowVolumeInfo are {count << 16 | first volume}; volume rows and (FalloffNeg, ShadowTexelScale) are clip
  planes on (world, 1); KeyLightTapScale / NormalLightTapScale -1, -3, -5, -32 pick fixed tap patterns,
  positive values n * 8 rotated taps. The oracle now enables robust buffer and image access (D3D12's
  out-of-range reads return 0).

## 10-02 23:50 Skin, Hair and Std lighting lifted; MSM2 frame captures

- lift_msm2.sh lifts CS_ApplyGBufferLighting_{DualAniso, Skin, Hair, Std}. Each lights one material kind
  (GBuffer0.y >> 29): Skin 1 (also writes u1-u5, the SSS inputs), Hair 3, DualAniso 4, Std 0. Skin adds
  SkinProfiles (t88, 1D), BrdfLookup (t63) and the half-res SSGI history (t49-51); Hair the SSSO history (t50/51,
  another register space) and the mask (u2); Std ShadowPrepass (t87) and no GBuffer2. msm2_lighting_test binds the
  union and compares all six outputs.
- dxil-spirv --force-precise splits every DXIL mad into a rounded mul and add; the game's translation (vkd3d-proton,
  no force-precise) keeps it one fma. The lift adds --shader-quirk 13 (PreciseFMA) so the GLSL has fma().
- Hair: 0.4 % of words differ by up to 1.5e-6 of the pixel. Bisected with per-thread probes (SPIR-V value %N and
  GLSL _N are the same id): the first differing value is _6024 = _6021 * _554 with both inputs equal; probing _554
  (NClamp(abs(dot(v, n)) + 1e-5)) makes the outputs equal, so the driver compiles that dot differently in the two
  modules (the SPIR-V for it is the same). The test allows 2^-18 of the pixel for Hair only.
- Captures: RenderDoc's layer reaches the game with MSM2_ENV='ENABLE_VULKAN_RENDERDOC_CAPTURE=1
  DISABLE_GAMESCOPE_WSI=1'; the Steam runtime container drops LD_PRELOAD, so captures are taken through RenderDoc's
  target control (port 38920+, the Spider-Man2.exe process). Under the layer MSM2 runs at 1-5 fps while loading;
  one loading-screen frame is a 4.1 GB .rdc (copied in 90 s).

## 10-03 00:25 CS_SkinSSSBlur lifted; lighting coverage complete

- CS_SkinSSSBlur (9 taps, full/half/quarter/eighth colour by tap radius 4/16/64) added to lift_msm2.sh and
  msm2_lighting_test. Its first mismatch bisected to bit-field reads from a two-word local array indexed by the
  running sum of the field widths in material words 8/9 (nine widths, bits 0-23 and 28-31 of word 8, 0-9 of word 9).
  Random words put the sum past 64, an out-of-bounds read the driver resolves differently per module. The test now
  draws widths that sum to at most 64, as real materials do; then every word is equal.
- Coverage: kernel scale (b2.zw) 0.04/0.08 reaches the quarter-colour band, 80 % of SssScale above 0.5; misc 32
  with far pixels reaches Std's cascade-blend line. 5 programs x 17 cases, every block reached.
- Frame 14555 replay: Skin's lighting dispatch is eid 9023 (152 tiles), Hair's eid 8847 (120), Jaccard 1.0 of the
  float constants; bindings.py (scratch) names the others and their bindings next.

## 10-03 01:40 Lighting lifts against MSM2 frame 14555

- tests/render/capture/dump_dispatch.py replays the capture (RenderDoc python, via heavy.sh) and dumps each dispatch's
  used descriptors (buffers as bound ranges, textures as the view's subresources, read-write images before and after);
  capture_bindings.py maps vkd3d-proton heap indices onto the lifted program's bindings (global SRVs at 65200 +
  register; per dispatch one base per class: CBVs, UAVs, local SRVs; the work list is the one non-global buffer).
  msm2_lighting_test <dirs> runs MSM2's DXIL and the lifted program on the game's inputs from the game's
  pre-dispatch images and compares with the game's post-dispatch images.
- Frame 14555: Std eid 8810 (57306 half-tiles), Hair 8847, DualAniso 8892, Skin 9023, SSS 9250 (identified by
  float-constant sets).
- Found by the capture: the static samplers (RenderDoc's sampler state) are s0 point clamp, s2 anisotropic with
  maximum 1, s4 comparison LESS with linear min/mag and point mips; the test had reversed Z (GREATER_OR_EQUAL).
- Found by the capture: vkd3d-proton gives the driver the DXIL without NoContraction; the precise lift (and the
  NoContraction test pass) differed from the game in 820 Std words. The lift is now plain dxil-spirv GLSL compiled
  with glslc -O0 (spirv-opt rewrote (x*c)*(x*c) to (c*c)*(x*x)); the synthetic test still applies NoContraction to
  both sides and is exact, Hair included (its old 2^-18 tolerance is gone).
- Result: Skin u0-u5, DualAniso, SSS, Hair u0/u2 every word equal to the game (Skin u5: the two half-tile groups of
  a tile race for the eighth-size texel; the game's value is one of the two halves', checked by running each half of
  the work list). Std: 102 of 1,378,685 written words differ by one step of R11G11B10 (one by two); MSM2's DXIL
  through our dxil-spirv differs from the game in 41. Skin u1: 1 word we write that the game does not. Next:
  vkd3d's SPIR-V from the capture against ours.
