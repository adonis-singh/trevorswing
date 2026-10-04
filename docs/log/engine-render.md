# engine-render log

## Handoff

Claim: PENDING Phase 2 row 2, the renderer: per-pixel closeness to the GTA oracle within a documented tolerance, and
a documented list of what is not reproduced (docs/engine/RENDER_VERIFICATION.md).

Done (latest first):
- 1cd49db6 (swept into the AGENTS commit) trees_lod2 billboards. Importer: trees_lod2 vertices hold uv0 =
  (uv0 - 0.5) x uv2, col1 = float uv2.x, tan = float uv3.x (cache_format.h); drawables.tsc re-imported 21:20, the
  only changed bytes are the 1,592,952 trees_lod2 vertices (every other section and cache file identical). Renderer:
  billboard.vert (VS 01275), billboard_shadow.vert (VS 01281), gbuffer.frag DF_BILLBOARD (PS 06221/06222), pBillboard /
  pBillboardShadow with col1/tan as R32_SFLOAT. Tree effects no longer get the cutout bucket's gAlphaRefVec0 test
  (no tree program reads it); shadow.frag clips trees as PS_CascadeShadows_texture (gAlphaTestRef placeholder 0).
  Oracle on the stale 04:41 capture (data/scratch/engine-render/oracle_lod2 against oracle_occ + oracle_cut):
  132 shots ssim 0.7258 -> 0.7277, mae 0.0802 -> 0.0801, 46 better / 44 worse; gta_raycast_overview better in all
  12 conditions (ssim +0.008..+0.018).
- 015773e9 fn_3f4600's 50 m cutoff for owned lights without a fade distance (mazebank 2300 MAE 0.081 -> 0.054).
- bd5f888b occlusion (box occluders, occlude models, entity / light tests); visscan 379 / 383 entities agree.

Waiting:
- GTA peek (engine/tools/gta_lights_peek.py, 4 shots) and the oracle recapture (.agent/engine-render/recapture.sh),
  queued on the gta5 lock by a detached waiter (log data/scratch/engine-render/occl/peek.log). The peek gives the
  occlusion buffer's depth units and the SSAO technique; the recapture replaces the stale-sun 04:41 capture.

Open: water, SSAO (ssdo programs), corona flares, sky plane, LOD fade dither, tree wind.

## 10-01 23:0x SSDO port (e191f5ed)
- Chain for the dump state: 12271 DownscaleInputRandom (pass 25) -> 12251 6samples_dualRadii_2SSRO (DO pass 3, quarter res) -> 12254 UnpackUpscale (pass 9). Shaders engine/shaders/ssdo*.{comp,glsl}; constants renderer.cpp ssdoConstants.
- blue_noise_64 is update.rpf graphics.ytd, a 64x64x32 R16_UNORM array, 1 mip; layer 0 imported (fxtextures index 9). Layer 0 is a permutation of 4096 values, neighbour correlation -0.20.
- Oracle 2 cameras x 12 conditions vs oracle_lod2: ssim 0.7224 -> 0.7283, mae 0.0826 -> 0.0825; ssim better in 18/24, all 0800-1930 better, all 2300 worse (-0.003..-0.011). Ratio image (data/scratch/engine-render/ssdo/ratio_street1300.png): darkening at window recesses and edges, p1 0.70, p10 0.93.
- Not reproduced: temporal pass 10/11 (history 0.8) and the frame noise phase; AO.y specular occlusion; sampler modes inferred.
- Full oracle running: data/scratch/engine-render/oracle_ssdo_full.
- 23:3x temporal SSDO: ssdo_upscale.comp is now CS_UnpackUpscaleTemporal (12257, pass 10); 32 frames of downscale + DO + upscale per render, frame phase f & 15, two alternating histories. 24 shots: ssim 0.7283 (first frame only) -> 0.7322, better in 24/24; vs oracle_lod2 (no SSAO) 0.7224, better in 20 (the 2300 mazebank shots still -0.003..-0.010). Run data/scratch/engine-render/oracle_ssdo_t.
- Image scale GTA vs engine (data/scratch/engine-render/zoom_fit.py, SIFT + RANSAC on the oracle_lod2 renders): GTA's shots are larger by a uniform 1.0025-1.005 (persp_from_south 0800 1.0032 on 250 inliers, radial term k 0; gta_raycast_car 1.0046-1.0058), no rotation, shift < 1 px. GTA's live viewport (peek.json block 0x142e97800) has the reported eye exactly (view matrix -> -300,-1050,260) and the exact projection (0x2e97874 1.920982 = 1/tan 27.5, 0x2e97860 1.080552, jitter [2].xy -0.00026, 0.000309); the engine matches the ideal projection (corona centroids, ratio 0.999-1.000). So the scale is added after GTA's projection: the post chain (composite QuadTexCoords, TAA) or the capture (gamescope -W 1920 -H 1080, settings.xml 1920x1080 Windowed 3). Scaling the engine render by 1.003: ssim +0.036 (from_south 0800), +0.031 (raycast_car), +0.029 (street_level). The game window on the gamescope X display is 1920x1080+0+0 (xwininfo), so the capture does not scale; the TAA or composite pass is left. Not resolved.

## 10-02 01:xx GTA image scale, continued
- The window fn_2dd0b0 builds for QuadTexCoords (0.5 -+ 0.5 s, s at 0x142e98100 + 0xe0 x viewport, constructed 1.0 by
  fn_274830) is 0.666666 live in both viewports, but fn_2dd0b0 is "Depth reduction 1/2", not the composite.
- Every full-screen quad of GTA's frame goes through fn_304240 (QuadTexCoords = (uv1 - uv0, uv0)); quad.spec
  (all calls, persp_street_level 1300) records 25 (technique, pass) pairs, all from fn_2c5360 (ret 0x2c5536) and all
  uv (0,0)..(1,1). The post chain does not crop.
- GTA renders at 1920x1080 (SSDO full-resolution targets 1920x1080, quarter 480x270 in the peek), the X window and its
  client child are 1920x1080+0+0, gamescope -W 1920 -H 1080: no resolution scaling.
- Projection against the ideal camera from GTA's visible LOD lights (data/scratch/engine-render/scale/lod_fit.py,
  cam_fit.py; peek 4 shots at 2300): engine x/y scale 1.00003/1.00006 (persp_from_south, 1667 markers), 1.0001/0.9995
  (mazebank, 383); GTA 1.0018/1.0039 (from_south, 1517), 1.0010/1.0012 (mazebank, 362), 1.0005/1.0021 (street, 91),
  identical in the oracle3 session's shots (deterministic). A forward eye offset fits GTA's markers better than a
  scale (from_south rms 1.72 px with t = 2.07 m along the view, 1.76 px with k = 1.0021); per camera 0.19-2.07 m.
- Engine renders with the eye moved forward (scale/dz.py, 4 cameras x 12 conditions): d 0 / 0.15 / 0.3 / 0.5 m ssim
  0.7559 / 0.7709 / 0.7661 / 0.7567, grad 0.5245 / 0.5501 / 0.5417 / 0.5232; the best d differs per camera
  (raycast_overview 0.15, street 0.3, mazebank 0.3-0.5, from_south > 0.5). SIFT GTA vs engine is anisotropic
  (sx 1.003-1.005, sy 1.006-1.017). GTA's rendered camera coordinate (GET_FINAL_RENDERED_CAM_COORD), the occlusion
  viewports and the game viewport all have the eye exactly at the requested coordinate. Cause not found.

## 10-02 02:xx TAA
- gta_taa_peek.py: hooks the cbuffer upload of the TAA paths (callers in fn_2ff4e0..fn_302e5c; the live one is
  fn_300010, upload returns to 0x3007d4) and fn_350630; persp_from_south 1300, 40 frames (data/scratch/engine-render/taa).
  The draw is TemporalAA technique 0 pass 0 (PS_Temporal 09643).
- Jitter: 8-frame cycle, pixel offset (H2(i) - 0.5, 0.5 - H3(i)), i = 1..8, exactly. UnjitterSampleWeights =
  normalised exp(-3.571441 |t + jitter|^2) over 3x3, max error 6e-8 (fn_308db0 @0x30924f: exp(-2.29 |d s|^2),
  s = 1 + 0.5 [r13+0x250], so [r13+0x250] ~ 0.4977). History weights Params0.zw follow frame time (ln w = 1.5 ln z).
- SharpenParams (TAA object 0x142ed2460 word +0x32) is read by nothing; an LDR sharpen of the engine renders lowered
  ssim and a slight blur raised it (scale/sharpen_test.py), consistent with no sharpen.
- Engine: 8 jittered frames per render at 1x (kSupersample and the linear-light box filter removed), viewProj and
  projParams.zw updated per frame by vkCmdUpdateBuffer; taa.comp accumulates the tonemapped-space reconstruction,
  taa_resolve.frag writes the mean back to HDR before bloom. SSDO's 32 frames spread 25 + 7.
- Oracle data/scratch/engine-render/oracle_taa vs oracle_cut3 (same renderer otherwise): ssim 0.7692 -> 0.7888, better
  in 132/132; grad_corr 0.5132 -> 0.5278 (130 better); psnr 24.14 -> 24.22; mae 0.0420 -> 0.0421; tier 1 28 -> 31,
  tier 2 72 -> 73. Largest gains gta_raycast_traffic +0.054, raycast_overview +0.030, raycast_car +0.026. Per-shot
  time 0.25-1.3 s as before. Contact sheet taa/contact.jpg (GTA / supersampled / TAA, 4 shots) and 1:1 crops
  taa/crop.png: TAA edges are softer than the supersampled ones, as GTA's are.

## 10-02 03:xx-04:xx terrain layer blending (uncommitted, in the worktree)
- TAA merged to main as 2aac05fc.
- terrain_cb_w_4lyr*: 16 effects, 12 pass-0 pixel programs (06456 06461 06466 06471 06475 06485 06503 06511 06529
  06533 06546 06554). Textures in declaration order diffuseTexture_layer0-3, lookupTexture (fxdb variable list);
  HD programs interleave diffuse/bump(/height) per layer. Weights from colour 1 (VS COLOR_2), _2tex_blend lerps the
  lookup map to colour 1 by colour 0 alpha, _cm uses the lookup map only, _2tex samples layers 1-3 at uv1; _spm spec
  from the height maps' green ((s^2-1) adj + 1) x mult; GB2.a = sat(selfShadow - 0.5 + albedo . (1.275, 4.2924,
  0.4326)), selfShadow = (sat(n . -L) - bumpSelfShadowAmount) x 9 in the VS; _pxm: 1 within 16 m of the point 8 m
  ahead of the eye (TEXCOORD_8), as with POM off. Parallax not ported (POM runs within 20 m, ShaderQuality 2).
- Engine: TerrainData per material (frame set binding 12, resolved slots per frame), trilinear clamp sampler (13),
  gbuffer.frag terrain(), vTerrainUv / vTerrain outputs in gbuffer.vert and billboard.vert. 10 materials with
  unresolved textures stay untextured.
- 4 street cameras (data/scratch/engine-render/oracle_terrain4): ssim 0.7083 -> 0.7087, unchanged; their lawns are
  GTA's grass batches over another material (terrain/sheet1.jpg). Full oracle data/scratch/engine-render/oracle_terrain
  queued behind the heavy slots (04:00).
- Next: grass batches (claimed 03:5x). fxdb names: grassbatchlocals (vecBatchAabbMin, vecBatchAabbDelta, vecPlayerPos,
  _vecCollParams, _vecVehColl0-3 B/M/R, fadeAlphaDistUmTimer, uMovementParams, _fakedGrassNormal, gScaleRange,
  gWindBendingGlobals, gWindBendScaleVar, gAlphaTest, gAlphaToCoverageScale, gLodFadeInstRange,
  gUseComputeShaderOutputBuffer, ...), grassbatch_instmtx gInstanceVars; VS 01106 reads m0[0..22] of the locals and
  an 8-entry rotation table. Import: CodeWalker YmapFile.GrassInstanceBatches; a full reimport rewrites the shared
  drawables/textures caches (coordinate on the board).

## 10-02 04:30-05:50 fur grass (grass_fur, grass_fur_mask)

- Programs: VS_FurTransformD_Zero..Seven 01118-01125 (_mask 01126-01133), PS_FurDeferredTextured 06079-06086 (_mask
  06087-06094). Layer k: position + k furLayerParams.x NORMAL (as stored), furShadow[k] and furAlphaClip[k] passed
  as TEXCOORD_1_1.xy, fade sat((far^2 - d^2) / (far^2 - near^2)) from furAlphaDistance, d from the unoffset position.
  Masks: layers 0-1 fur_grass_rgba4_0 (binding 15), 2-3 _1, 4-5 _2, 6-7 _3; even layers clip on green, odd on alpha.
  _mask: binding 19 furMaskSampler at uv1 (.x times vertex alpha = strength), 20 diffuseHfSampler at uv2 x
  furUvScales.w (times albedo), stipple moves to 21. No shadow technique in the effect.
- Dither: gTemporalDitherEnableFlags = misc_globals +360 (register of gUmGlobalPrevTimer +352, gTemporalFrameNumber
  +356), uploaded by fn_c07680 from fn_309700 (0x142ed26a4 when TAA 0x142ed24e8 is on). fn_4b0d90 initialises it to
  0xbeef9; live (gta_lights_peek, gta_raycast_car 1300): TAA 1, flags 0xbeefb. Bit 19 set -> temporal path, bit 9
  set -> interleaved gradient noise offset by (frame & 63) x 5.588; the offset applies when gStippleAlpha (+392,
  fn_c020c0 / fn_c02e70, 0 unless a stipple fade) is 0.
- uv2 of grass_fur_mask is float2 in the game (1.42392, up to 321.5): a half in col1 would be off by 0.25 there, so
  drawables.tsc has sections uv2 (79,524 float2) and uv2geoms (334), uploaded once, fetched by gl_VertexIndex +
  DrawData.uv2. Re-import in data/scratch/engine-render/cache_fur: textures, world, peds, collision, vehmodels
  byte-equal to data/engine/cache; drawables.tsc vertices byte-equal (the earlier col1 try changed only bytes 40-43
  of exactly the 79,524 fur_mask vertices).
- Oracle (oracle_fur4, 48 shots, against oracle_terrain): gta_raycast_car psnr 21.63 -> 21.86, overview 20.51 ->
  20.62, traffic 21.47 -> 21.49, swing_roof unchanged. Sheet data/scratch/engine-render/fur/sheet.jpg, crop
  lawn_crop.jpg: the Legion Square lawn goes from the pale flat shell texture to GTA's green (the shells are past
  25 m, so only the base mesh shows, as in GTA).
- Terrain (oracle_terrain, 132 shots against oracle_taa): unchanged except gta_raycast_overview psnr 20.46 -> 20.51.

## 10-02 composite 09492

- GTA draws postfx technique 1 pass 49 = PS_CompositeMBHighDOFExtraFX (09492), not PS_Composite (09453). The image
  scale mismatch against the oracle (SIFT: GTA content 2.6-3.1 px off, radial) is its lens distortion.
- engine/tools/gta_postfx_peek.py (pfx_set 0x2479f10 copies replayed into the 1520-byte cbuffer, printed at the
  pass-49 quad; tc frame 0x14481bce0 dumped per shot). Live, persp_street_level 1300/0800/2300 EXTRASUNNY:
  DistortionParams (-0.04, -0.02, 0.01, -0.005) = frame vars 197..200 = tc_constants.py's frame (table defaults;
  DefaultColorCode is not applied, the 0.2 x DefaultColorCode fit was a coincidence); Gamma 0.42373 =
  1 / [.data 0x2884d84] = 1 / 2.36 (fn_2e06b0 @0x2e2616; 1 / 2.2 only on the fn_d10a40 branch); VignettingParams
  (1, 10, 1, 2) = (1 - var112, var113, (var113 - 1) var114 + 1, unused) (fn_2ebd10 @0x2f4956); currentDOFTechnique
  1 (high DOF skipped); NoiseParams.z 0; sslrParams.z 0; ScanlineFilterParams.x 0; DitheringParams_Enabled 1;
  LensArtefactsParams0 (-3.5, 0.1176, 2.25, 0.2), P2.w 0.125 (ghost target binding 29, not ported). Tonemap and
  bloom cbuffer values equal tc_constants.py's.
- Experiment with fitted k (-0.034, -0.029) on 3 cameras x 12 (oracle_dist vs oracle_fur): every shot better,
  mean psnr +2.22, ssim +0.100, grad_corr +0.277.
- Full oracle (oracle_gamma, 132 shots, against oracle_fur): ssim 0.790 -> 0.910, psnr 24.26 -> 27.36, grad_corr
  0.529 -> 0.796; every camera better, 0/132 lower ssim. Sheet data/scratch/engine-render/composite/sheet.jpg.

## 10-02 wetness

- gDynamicBakesAndWetness: handle .data 0x42e265c (registered in fn_bff6d0 @0xc001f3), set by fn_c06330. fn_3fc2c0
  @0x3fc3e5: z = clamp([0x1447125d8], 0, 1) = CWeather (0x4710ad8) +0x1b00 wetness, 0 when the phase flag
  0x2fa8b78[i] is set; x = 0.7 - 0.4 t, y = 1, t = clamp((2 - [[0x481c8c0] + 0xdc]) / 4) (only ped programs read x, y).
- G-buffer programs (03727, 03969, 04580, 05315, 06580, 05766, 06456, 06079): w = (1 - globalScalars2.z) *
  natural * clamp((n.z - 0.35) * 1.538) * wetness; albedo *= 1 - (0.5 - spec / 4) w; with spec params spec +=
  w M max(0, clamp(spec + 0.4) / 2 - spec) (falloff the same with 0.48828125), fresnel += max(0, 0.97 - F) w M;
  without: spec = w M / 2. Terrain: M = dot(materialWetnessMultiplier, unsaturated layer weights), albedo factor
  (1 - M). Fur: M = 0.6 + 1e-6 wetnessMultiplier, albedo factor 0.4 - 1e-6 wetnessMultiplier. Trees write none.
  wetnessMultiplier is on all or none of an effect's materials (98,423 of 218,796).
- Oracle shots: wetness = min(1, 1.5 rain, 0.075 rain soak) from GET_RAIN_LEVEL (0.745-0.752) and the 30 s soak = 1.
  oracle_wet (4 cameras, 48 shots, against oracle_gamma): RAIN psnr +3.90, ssim +0.049, grad_corr +0.060, 16/16
  better; dry shots identical. Sheet data/scratch/engine-render/wet/sheet.jpg. GTA's wet ground also mirrors the sky
  (reflections), and has puddles; neither is ported.

## 10-02 reflection map (RE in progress)

- PS_directional_standard (09872) non-RT branch: reflection = textureLod(_8 = gReflectionTex, paraboloid uv, mip)
  with r = reflect(view, N): u = r.z > 0 ? 0.75 + 0.25 r.x / (|r.z| + 1) : 0.25 - 0.25 r.x / (|r.z| + 1),
  v = 0.5 - 0.5 r.y / (|r.z| + 1); mip m = (1 - clamp(e / 1500)) * gReflectionMipCount, = m - 5 when below
  count - 5, else (1 - clamp(e / 1500))^2 * 5 + count - 5; weight fresV * reflFlag^2 * max(nat, art) *
  (clamp(e * 0.001776) * 0.6817 + 0.3183) (the engine's reflWeight, times black today).
- Targets: REFLECTION_MAP_COLOUR (fn_2760c0 @0x2763ec), size = pow2 floor of sqrt(W / 2^(3-q) * H / 2^(3-q)),
  q = settings ReflectionQuality (2 in our prefix -> 512 at 1920x1080); REFLECTION_MAP_COLOUR_CUBE (+_NEAR, fn_44a0d0,
  format 0x60005), ReflectionGBuffer0..2_Array + ReflectionDepth/Stencil_Array: the cube is rendered deferred
  (VS/PS_ReflectionGBuffer per material, ps_sky_plane_cubemap) and lit by deferred_cube:cs_directional_cube (12224;
  pixel version 09854 with named cbuffers). Settings: Reflection_MipBlur true, DeferredCubeReflectionsComputeEnabled.
  Timecycle reflection_lod_range_start/end, reflection_slod_range_start/end (vars 384..387) pick its LOD levels.
- fn_2760c0 @0x2763c8: REFLECTION_MAP_COLOUR is (2 S) x S (r9 = 2 << log2 S, height ebp = S), both paraboloids
  side by side; mip count byte [rsp+0xa9] = 6 for S < 1024 (+1 per halving above 1024). _NEAR is S/2 x S/4.
- Not found yet: the cube -> paraboloid conversion and the mip blur (not quad draws through fn_304240; no program
  in the dump samples a cube or a 2D array into a 2D target; cs_directional_cube writes slice 0 per dispatch, one
  facet at a time, and reads a textureCube only for sky texels).
- Priority check (4 cameras, 48 shots): the reflection term filled with the natural ambient by reflection height moved
  ssim 0.905 -> 0.906 and made mae worse on 27 of 48 (real reflections also hold the dark buildings). Parked; the fog
  rays below were the larger error.

## 10-02 fog rays (PS_FogRays 09516)

- Worst shots were all positive-bias haze (persp_street_level 0800 +0.076). Fog off: bias -0.047 there, so the fog
  was about 1.6x too bright; rain shots (fogray_intensity 0) matched. 09504's colour is scaled by
  clamp(globalFogRayParam.x * (rays - 1) + 1), which the engine took as 0.
- globalFogRayParam: handle .data 0x2ed2cbc (fn_2cbec0), set by fn_2e7100 from fn_2e7320 with the postfx block
  (0x2eced10 + i*0x550) +8, the same value fn_c06e50 uploads as gGlobalFogIntensity (fn_1c29910 reads frame +0x5f0 =
  var 380 fogray_intensity). Live (fn_2479f10 copies, ret 0x2e7232 / 0x2e7307): (0.91423, 0, 1, 0) at 0800,
  (0.94775, 0, 1, 0) at 1300; fade (1988.5255, 2.7340709e-05, 1/300, -8/3) in all three peeked shots.
- Pass 73 + (settings +0xb8 >= 3) (0x2e8006); +0xb8 is read by fn_2e06b0's postfx gates (PostFX quality, 2 here);
  the recorded quads of from_south 0800 draw (1, 73) once per frame -> 09516, not 09517 High.
- Port: fograys.frag (half res RG32F: nearest depth of the 2x2 block, 8 single-tap cascade compares at
  (t0 + k)/9 of the ray, 3x3 dither + hash noise beyond 800 m, fade) and the 09504 depth-aware 2x2 upsample in fog.frag.
- 48 shots (persp_street_level, gta_raycast_overview, persp_from_south, gta_raycast_car) vs oracle_wetall: ssim
  0.9047 -> 0.9086, psnr 27.17 -> 27.96, mae 0.0338 -> 0.0286, bias 0.0138 -> 0.0069; 17 better, 5 worse (<= 0.0006
  mae). street_level 0800 EXTRASUNNY mae 0.0869 -> 0.0296 (bias +0.076 -> -0.005), overview 1930 OVERCAST 0.0705 ->
  0.0407, car 1930 OVERCAST 0.0591 -> 0.0290. Sheet data/scratch/engine-render/fograys_sheet.jpg.
- Full 132 shots after merge: ssim 0.9202 -> 0.9214, psnr 28.52 -> 28.81, mae 0.0278 -> 0.0257 (27 better, 25
  worse). Aerial 0800 shots got darker than GTA: the engine's inferred cascades (bounding spheres to 800 m) shadowed
  the fog rays over the distant city where GTA's do not.

## 10-02 GTA cascade splits and world box modifiers

- fn_426db0 (CSM init) sets the split table +0xe20..+0xe60 to 0.5, 8.578, 23.007, 67.648, 256 and the multiplier
  +0xee8 = 1; live (gta_postfx_peek peeks CSM 0x3aa70b0 +0xe20) the table is 0.5, 6.7182, 19.4994, 63.4994, 256.002 at
  all 4 cameras = 0.93 log + 0.07 uniform splits from 0.5 to 256 (0.93 = Shadow_SplitZStart); writer not located (only
  copy constructors store +0xe20). +0xee8 is dir_shadow_distance_multiplier: 2.5 at persp_mazebank_close, 1 elsewhere.
- fn_42a270: splits = table * mult, view depth = split * rsqrt(1 + tanH^2 + tanV^2) (viewport +0x408 / +0x40c);
  mode +0xef4 (only fn_426db0 writes it, 0) picks a 7000 m last split for modes 1-2. Uploaded rows 0.w / 1.w
  (0x42c137): 1 / (0.5 F - F), 2 with F the last split -> fade clamp(2 z / F - 1). Live shared block: cascade 0 is a
  fixed 4.98 m box with its own offset (placed elsewhere), cascades 1-3 3-6 % smaller than slice bounding spheres.
- The 2.5 comes from world box modifier buildingTOP. Box weights: fn_cf5ba0 -> fn_cf5db0 (camera position, clock),
  box setup fn_cf72c0 from fn_c59ab0 (spec in LIGHTING_CONSTANTS.md section 4). Ported in Timecycle::boxWeights; the
  renderer fills Conditions::boxWeights from world.tsc tcmods. Active at the 4 cameras: buildingTOP (mazebank),
  ReduceDrawDistanceMAP (fog_haze_density 7), reducewaterREF, reflection_correct_ambient, NoAmbientmult, lightpolution
  (22-03 h, orange ambient and fog over downtown).
- 48 shots (milehigh_close, mazebank_close, street_level, overview) vs oracle_fograys_all: ssim 0.9035 -> 0.9083,
  psnr 27.47 -> 28.92, mae 0.0291 -> 0.0256; 40 better, 7 worse. milehigh 0800 EXTRASUNNY 0.0310 -> 0.0106, mazebank
  0800 EXTRASUNNY 0.0253 -> 0.0119, mazebank 1300 RAIN 0.0225 -> 0.0089. Worst: overview 0800 EXTRASUNNY 0.0366 ->
  0.0408 (uniform +0.01 brighter; 0.0371 with the splits alone). Sheet data/scratch/engine-render/csm_boxmods_sheet.jpg.
- Full 132 shots after merge: ssim 0.9202 -> 0.9214, psnr 28.52 -> 28.81, mae 0.0278 -> 0.0257 (27 better, 25
  worse). Aerial 0800 shots got darker than GTA: the engine's inferred cascades (bounding spheres to 800 m) shadowed
  the fog rays over the distant city where GTA's do not.

## 10-02 GTA cascade splits and world box modifiers

- fn_426db0 (CSM init) sets the split table +0xe20..+0xe60 to 0.5, 8.578, 23.007, 67.648, 256 and the multiplier
  +0xee8 = 1; live (gta_postfx_peek peeks CSM 0x3aa70b0 +0xe20) the table is 0.5, 6.7182, 19.4994, 63.4994, 256.002 at
  all 4 cameras = 0.93 log + 0.07 uniform splits from 0.5 to 256 (0.93 = Shadow_SplitZStart); writer not located (only
  copy constructors store +0xe20). +0xee8 is dir_shadow_distance_multiplier: 2.5 at persp_mazebank_close, 1 elsewhere.
- fn_42a270: splits = table * mult, view depth = split * rsqrt(1 + tanH^2 + tanV^2) (viewport +0x408 / +0x40c);
  mode +0xef4 (only fn_426db0 writes it, 0) picks a 7000 m last split for modes 1-2. Uploaded rows 0.w / 1.w
  (0x42c137): 1 / (0.5 F - F), 2 with F the last split -> fade clamp(2 z / F - 1). Live shared block: cascade 0 is a
  fixed 4.98 m box with its own offset (placed elsewhere), cascades 1-3 3-6 % smaller than slice bounding spheres.
- The 2.5 comes from world box modifier buildingTOP. Box weights: fn_cf5ba0 -> fn_cf5db0 (camera position, clock),
  box setup fn_cf72c0 from fn_c59ab0 (spec in LIGHTING_CONSTANTS.md section 4). Ported in Timecycle::boxWeights; the
  renderer fills Conditions::boxWeights from world.tsc tcmods. Active at the 4 cameras: buildingTOP (mazebank),
  ReduceDrawDistanceMAP (fog_haze_density 7), reducewaterREF, reflection_correct_ambient, NoAmbientmult, lightpolution
  (22-03 h, orange ambient and fog over downtown).
- 48 shots (milehigh_close, mazebank_close, street_level, overview) vs oracle_fograys_all: ssim 0.9035 -> 0.9083,
  psnr 27.47 -> 28.92, mae 0.0291 -> 0.0256; 40 better, 7 worse. milehigh 0800 EXTRASUNNY 0.0310 -> 0.0106, mazebank
  0800 EXTRASUNNY 0.0253 -> 0.0119, mazebank 1300 RAIN 0.0225 -> 0.0089. Worst: overview 0800 EXTRASUNNY 0.0366 ->
  0.0408 (uniform +0.01 brighter; 0.0371 with the splits alone). Sheet data/scratch/engine-render/csm_boxmods_sheet.jpg.

## 10-02 live timecycle check
- Night peek (street 2300 OVERCAST, mazebank 2300 EXTRASUNNY) -> data/gta/tc_live/night.json; csm peek -> day.json.
- tse_tc_dump input takes cam_x cam_y and region `auto`; world boxes always apply. tc_check part 2 diffs the live
  frames: 6 shots x 406 vars, 0 differences > 1e-4. Skipped: filmic set (GTA overwrites it, e.g. b/f 0.3 vs 0.29956,
  exposure_dark 3) and lod_mult_* (fn_1c26750 overrides). The older postfx peek (street 1300/2300, from_south 0800)
  had light_artificial_int_* = 0.918/0.792/0.416 x1.0, 0.961/0.875/0.769 x0.3 that the csm peek at the same camera
  does not have: session state, so it is not in tc_live.
- So the night street lift (GTA top of frame 0.147 grey vs engine 0.106 blue) is not the timecycle frame.
- Live EV (ExposureParams2.y = CPU readback; Filmic1 blend agrees): street 1300 -2.24 (engine -2.26), mazebank 0800
  -2.53 (-2.37), street 0800 -1.27 (-1.22), overview 1300 -2.50 (-2.48), mazebank 2300 0.96 (1.00), street 2300
  EXTRASUNNY 1.55 (1.99), OVERCAST 1.53 (2.01). Only night street-level is off: GTA's scene luminance 0.0159 vs 0.008.
- Night street sky: same dome cloud shapes, GTA warm olive-grey (0.17 at 20 deg elevation) vs engine blue (0.05-0.09).
  Mazebank/milehigh (250 m, same heading, same elevations) match; 1930 street matches. Night fog colours are ~0.001 HDR
  (fog_hdr 0.055, haze_hdr 0), so not the timecycle fog. Candidates: bloom from street lights (BloomParams 0.075 / 0.75
  / 6.68 live), something unported. Needs a GTA render-target capture to split.
- Towers lit in GTA but dark in the engine (crop night/street_top_crop.jpg): recheck on the story-mode cache.

## 10-02 emissive-only decals
- Dark towers at night: the window overlays are their own LOD tree of time archetypes (dt1_xx_dt1_emissive_* ->
  *_emissive_lod -> *_emissive_slod -> dt1_lod_emissive_5_20 -> proxy, hours 20-05). The engine's LOD walk had the
  right levels (tse_occlusion_dump --ipl), but decal_emissive_only / decal_emissivenight_only were in the skip set.
- 06836 / 06872 (effects.py): gb0 = (1 - wet/2) diffuse, a = diffuse.a COLOR.a gs.x (x gs2.y night); gb3.b = clamp(COLOR.b/16
  diffuse.a emissiveMultiplier gs.w (x gs2.y) lum(diffuse)). Blend state 0 of the effect record (fxrec.py: 3 states,
  8 RTs of enable/src/dst/op/srcA/dstA/opA/mask): RT0 mask 7 and RT3 mask 4 by SRC_ALPHA/INV_SRC_ALPHA, RT1/RT2 0.
  decal_amb_only writes RT3 mask 3, which agrees with GB3 = (nat amb, art amb, emissive, a).
- 132 shots (story-mode cache, after 11:30): oracle_fograys_all (old map) -> oracle_sp_all: mae .0257 -> .0231, ssim
  .9214 -> .9283, psnr 28.81 -> 30.12 (104 better, 17 worse). oracle_sp_all -> oracle_emdecal_all: mae .0231 -> .0216,
  ssim .9283 -> .9369, psnr 30.12 -> 30.79, 27 better / 0 worse (all night; street 2300 OVERCAST .0548 -> .0388).
  EV street 2300 OVERCAST 2.01 -> 1.76 (GTA 1.53), mazebank 2300 1.00 -> 0.95 (GTA 0.957).
  Sheet data/scratch/engine-render/emdecal_sheet.jpg.

## 10-02 detail maps and the Legion Square bias

- The Legion Square cameras (gta_raycast_traffic/car/overview) are brighter than GTA by +0.01 to +0.03 lum_bias.
  HD entities there are mostly normal_spec_detail* (75k tris of normal_spec_detail_dpm_tnt), whose detail maps
  gbuffer.frag did not reproduce.
- GTA (04926 normal_spec_detail; 04762 _tnt, 04990 _dpm_tnt, 04515 diffspec, 04221 normal_detail, 03879
  default_detail): t = D(uv * detailSettings.zw) - 1 + D(uv * 3.17 * detailSettings.zw) per channel x/y; mask = spec
  alpha (diffuse alpha for diffspec, 1 for effects without a spec map); albedo and spec intensity times
  1 - detailSettings.x * mask * t.x; bump xy += detailSettings.y * mask * t.xy before * 2 - 1. No distance fade.
  4784 materials, detailSettings mean (1.10, 0.13, 7.4, 7.5).
- Ported (7499688e, DrawData 176 -> 192 bytes, DF_DETAIL 1 << 27, DF_DETAIL_DIFFUSE_MASK 1 << 28).
  oracle_emdecal_all -> oracle_detail_all: mae .0216 -> .0215, ssim .9369 -> .9376, psnr 30.79 -> 30.81, 30 better,
  3 worse (<= .0002). The Legion Square bias stays (+.0158 -> +.0155): not the detail maps.
- GTA's live EV at these cameras equals the engine's (traffic 1300 EXTRASUNNY -2.481 / -2.47, car 1300 OVERCAST
  -1.808 / -1.81, overview 1300 OVERCAST -1.748 / -1.70), so the excess is in the lit scene. Per pixel the engine is
  too bright on horizontal surfaces in shade (overcast: all ground; sunny: the shadowed ground, sunlit ground
  neutral), vertical facades neutral or darker. Next: the live lighting_globals (gta_postfx_peek now also records
  the fn_3fd790 uploads through fn_1c11170) against the engine's.
- Sheet data/scratch/engine-render/detail_sheet.jpg.
- Live lighting_globals (gta_postfx_peek, fn_3fd790 uploads, car 0800 OVERCAST): gLightNaturalAmbient0/1,
  gLightArtificialExtAmbient0/1, gDirectionalAmbientColour equal the engine's tc_dump to 5 digits (interior
  ambient differs; unused outdoors). deferredRaytracedAOBakePower (lighting_locals +376, the exponent on GB3.x in
  09872) is 1: fn_3d5d00 stores 1.0 at 0x3d5e1d (1 - x only when fn_318230 and a flag hold). Variable table of the
  deferred lighting locals at .data 0x28884c0 (index = edx of the fn_3d79c0 setter: 19 AOBakePower, 20
  raytracingFlags, 21 deferredIndirectLightParam).
- The Legion Square excess is local, not a lighting constant: on gta_raycast_car the floor next to the yellow wall
  matches in every condition, the open floor (same dt1_13_build1 normal_spec_tnt, dt1_13_rsn_mc_groundz_tint) is
  +6 % sRGB in every condition (1930 all shaded too), uniform over red bands and tiles (blue +7 %). The open-floor
  ambient or occlusion differs; GTA's exposure equals the engine's.
- RenderDoc capture of GTA (layer enabled per session through tmux update-environment): device creation under the
  layer succeeds; "Failed to initialize thread" is vkd3d-proton's "dxgi_vk_swap_chain_create_surface: Surface is not
  supported for presentation" (VKD3D_DEBUG=warn), the gamescope WSI layer under RenderDoc. DISABLE_GAMESCOPE_WSI=1
  gets the swapchain, then the game recompiles its pipelines (7059 pipeline library misses) and passes boot.py's
  300 s menu deadline; the next try (1500 s deadlines) stalled in PlayGTAV.exe at RenderDoc frame 1 for 13 min
  (the game exe never started). Parked: each try holds gta5 10-25 min.
- Engine with ao = 1 in lighting.frag (gta_raycast_car/traffic): open floor changes < 1 % (car 1300 OVERCAST floorR
  .666 -> .669, GTA .627), so the engine's occlusion is not what makes the open floor brighter. GTA with
  SSAOType 0 is darker on the floor (.627 -> .515) and brighter on walls (+11 %): not AO = 1, no conclusion.

## 10-02 foliage ambient

- The overview's worst pixels were the trees (prop_tree_eng_oak_01, trees_normal_spec). Linear GTA / engine over
  the right tree: mean 0.85 (1300 OVERCAST), 25th percentile 0.70, 90th 0.91; 1930 / RAIN 0.6-0.7. GTA's canopy
  interior is darker; the tips match.
- 09872 for gb3.a <= 0.5 (foliage, raytracingFlags.y >= 1): the occlusions skip SSAO, then the ambient is
  multiplied by SSAO x max(x, (c + (b + a x) x) x), x = SSAO^4, a = 2.0404 alb - 0.3324, b = 0.6417 - 4.7951 alb,
  c = 2.7552 alb + 0.6903 (alb = linear albedo). Ported in lighting.frag.
- 36 shots (overview, traffic, car; both runs on a reflink copy of the 13:58 cache, foliage_ab.sh): mae .0336 ->
  .0329, ssim .9095 -> .9123, bias +.0155 -> +.0130; overview 1300 RAIN .0445 -> .0396, 1930 OVERCAST .0401 -> .0359.
  Sheet data/scratch/engine-render/foliage_sheet.jpg.
- Legion Square excess, located: the ratio map (ls_ratio2.jpg) is grey on sunlit floor (sharp shadow edge) and +6 %
  on everything in shade (floor and walls; 1930 is all shade). So the ambient-only term is high, not the sun.
- Not the per-draw ambient scales: live hook (amb_peek, car 1300 OVERCAST, 3 frames) on fn_b2fed0 (xmm1 natural ->
  fn_c03c80 globalScalars.z at .data 0x28b1798, xmm2 artificial -> fn_c03eb0 .y) has no calls; fn_c03c80 is called
  12 times, all 1.0 from fn_b6a2d0. Not the floor's G-buffer program: 04715 PS_DeferredTextured (normal_spec_tnt)
  writes what gbuffer.frag writes (spec, fresnel, gb3 = sqrt((ArtIntAmb0.w + gs.z COLOR.r) / 2), sqrt(COLOR.g / 2),
  0, 1.00188). Left: GTA's SSAO value on open shaded ground (engine ~1 there) or an unported pass; needs a capture.
- Not the SSDO constants: live hook (ssdo_peek) on the cbuffer copy fn_2479f10 from fn_34e540 / fn_34f620 /
  fn_346e30 at car and traffic 1300 OVERCAST: gSSAOParams0 (1, 8, .02, .1), gSSAOParams5 (.25, 1, .05, .5),
  projParams, upscale dither 4 and the temporal set equal renderer.cpp's ssdoConstants.
- Not the tone curve: the live composite cbuffer (car 1300 OVERCAST) has Filmic0/1 = A .22 B .3 C .1 D .2 E .01
  F .3 W 4 with EV -1.808, the engine's Bright/Dark set and EV. Engine and GTA EV agree, so the HDR mean agrees.
- Not 09872's indirect path: GTA settings.xml has every RT option off, and the live lighting_locals setter fn_3d79c0
  (car 1300 OVERCAST, overview 1930 OVERCAST) sets raytracingFlags (var 20) 0 and deferredIndirectLightParam
  (var 21) 0; AOBakePower (var 19) 1.
- Per-draw ambient scales: fn_c01550 (reached by pointer) writes globalScalars.z = natural, .y = artificial from
  u8 indices into the i/255 table .data 0x28b1370; the draw executor fn_3bfad0 passes draw command +0x1f / +0x2c
  (command word +0x1c indexes the entity pool [0x444af90], stride 8). Live, ~780 draws per frame: ~64 % carry a
  ymap value (ambientOcclusionMultiplier, artificialAmbientOcclusion; LOD entities mostly artificial 0), ~10 %
  ymap x 223/255, the rest other values (computed). Exterior artificial ambient is 0 by day, so not the Legion
  excess. Engine A/B with the ymap values per draw (132 shots, frozen cache): mae .0210 -> .0210, no shot moves
  1e-4 (night street_level: 0.4 % of pixels > 2/255). Not kept. data/scratch/engine-render/amb/entamb_peek.py
  maps the scales to entities, for when the computed ones matter.
- Head 132-shot reference (foliage ambient included, cache of 15:08): mae .0210, ssim .9410, bias +.0062
  (day .0198, night .0222); data/scratch/engine-render/oracle_head.

## 10-02 17:30 reflection map stage 2 (the world in the cube)

- Per face: sky (stage 1), then the opaque visible entities into a 512 px face G-buffer (reflection_gbuffer.frag,
  the reflection techniques 03744 / 03745 / 06114 / 06463), then cs_directional_cube (12224) as
  reflection_light.frag over it (sun x nat^4, ambients x nat^2 / art^2, fog from the centre; sky texels kept).
- RE: centre = cam + 0.1 forward (fn_44a980); face clip space is mirrored, so front faces are clockwise; near
  0.05 (0x2888804) dither not ported; gReflectionTweaks (1,1,1,0) and its setter 0xc062c0 has no caller, so
  emissive 0. reflection_lod_range / slod_range and the reflection_tweak_*_amb / emissive vars: no reader found
  (byte scans of the timecycle frame offsets 0x600-0x61c), so the main view's list and ambients stand in.
- Shared code: terrain.glsl (layer blend for gbuffer.frag and the cube), skyfog.glsl surfaceFog (fog.frag and
  the cube).
- 132 shots vs oracle_head: mae .0210 -> .0205, ssim .9410 -> .9453, psnr 30.95 -> 31.32, 65 better / 41
  worse; street_level 12/12 better (-.0029, the glass now shows the next building), car 8/12 worse (+.0010,
  uniform brighter floor; head's floor already +.027 over GTA). Stage 1 alone vs stage 2 on car: .0341 -> .0298.
  Sheet data/scratch/engine-render/refl2_sheet.jpg; renders refl2_all.
- Next: stage 3 local lights in the cube; the car-plaza floor brightness.

## 10-02 18:10 reflection map: coronas per face

fn_44c220 @0x44cd8b queues the corona thunk fn_b22620 with view type 3 per cube face (main view: fn_442340 @0x4458c8, view 1,
same (1.0, 1.0) floats .rdata 0x247b390); fn_b3b0b0 builds the quads from the face viewport. The engine now builds quads per
face from the cube centre (90 degree face, 512 px) and draws VS_corona into each face after the lighting, occluded by the
face depth (corona.vert spec constant kReflectionCube reads reflDepth). Oracle 36 shots (persp_street_level, gta_raycast_car,
persp_fib_iaa_close): mae/ssim unchanged at 4 decimals, 0 better 0 worse; daytime has no coronas (0 quads). gta_raycast_car
2300_RAIN: 471 px change by > 4 levels (distant-light streaks on the wet floor near the horizon), their error against GTA
15.9 -> 10.9 levels. Sheet: data/scratch/engine-render/corona_sheet.jpg (night overcast/rain, GTA left, engine right).
Night fog colours checked live (lg_peek, fn_c06200 upload ret 0xc062b1, street 2300 EXTRASUNNY): globalFogColor/E/N/Moon equal
the engine's to 5 decimals, so the street-level night haze is not the fog colours.

## 10-02 18:20 reflection map: local lights in the cube

fn_3ef140 adds each culled entity light (after the main frustum / occlusion tests at 0x3ef465..0x3ef50c, which drop
it before any list) to the main list (fn_3fa7b0) and to three side lists by render phase: list 0 for the reflection
phase (.data 0x2e9e7a8, constructed by fn_449fa0 with vtable .rdata 0x25eb380) when within 100 m (d^2 < 10000) of the
camera, lists 1, 2 for phases 0x3d6ac78 / 0x3d723f8. fn_3face0 packs the 15-word record (skips flags 0x12000, up to
768, importance = falloff at +0x21c0c); fn_310220 keeps the top 128 by falloff / distance (fn_4add90 sorts
descending). fn_451450 dispatches deferred_cube (fn_3de9a0: list 0, face, normal offset [2].z = 0). The shader adds
per light: closest point on the capsule segment, a = clamp(1 - d^2 / r^2), a / (a (1 - k) + k), cone
clamp(L.-dir x scale + offset), N.L, luminance clamp 200; interior texels get none.
Oracle 36 shots against the corona run: 3 better 0 worse (gta_raycast_car 2300 x3, mae -0.0002..-0.0003); changed
pixels (> 4 levels) of raycast_car 2300 RAIN 3247 px, error vs GTA 11.7 -> 10.8; OVERCAST 1163 px, 12.7 -> 8.3.
Sheet data/scratch/engine-render/cubelights_sheet.jpg (GTA | before | after | diff x8).

## 10-02 19:05 night brightness: the bloom composite does not blend

At 2300 every oracle camera had engine pixels at level 64 and above 13-35 levels brighter than GTA, with matching
exposure (mazebank GTA EV 0.957, engine 0.95), fog colours and postfx constants. With bloom off the brights fell into
line but the midtones went 6-20 levels too dark, so GTA's bloom is wider and flatter than the engine's additive sum.
fn_2d5d70 sets no blend state for the 0x62 composites and the blit fn_2c5360 sets none either; the postfx effect's
pass records (LIGHTING_CONSTANTS section 9, Pass states) give PS_BloomComposite blend state 0, and the chain's code
state is blending off (fn_2c3870 binds 0x2884dbe, created disabled in fn_2cf060). Each composite now overwrites its
target. Oracle (street, raycast_car, mazebank; 36 shots vs the head baseline): 12 better,
10 worse; 2300 MAE in levels mazebank 7.24 -> 5.04, 9.10 -> 7.35, 9.46 -> 8.67, raycast_car 8.67 -> 7.67,
9.29 -> 8.62, 11.89 -> 11.82; street 7.26 -> 7.64, 9.63 -> 10.28, 13.07 -> 13.83: street midtones (32-64) are 9-12
levels darker than GTA, which the stronger bloom had covered. Day shots change by less than 0.2 levels, 1930 RAIN
brights by 3. Sheet data/scratch/engine-render/bloom_sheet.jpg (GTA | before | after, 2300).

## 10-02 19:40 night street-level sky haze: ruled out

GTA's night sky at persp_street_level is grey (2300 OVERCAST 36,38,42 vs engine 19,25,39; GTA - engine +17 R, +13 G,
+3 B), with the veil also over the distant towers; day and the 250 m cameras match. Ruled out:
- Distance fog on sky pixels: PS_DepthEffects has no sky skip and maps depth 0 to the finite dofProj.z / (1 +
  dofProj.w), but fogging the engine's sky at fogEnd made all 24 shots worse and the night sky darker (GTA's night
  fog colour is below the sky), so GTA does not fog the sky this way.
- Lens artefacts (platform:/data/effects/lensartefacts.ymt, 8 ghosts; on in GTA, not ported): 7 of 8 ghost colours
  are blue (ARGB ff1951fa, ff0e2eb0, ff000fb8, ff1932ff x3, ff0514ff; the 8th ff80a4ff), so their veil is blue, not
  the warm haze. Their chain: fn_2e99f0 0x56 bloom buffer -> "Bloom Buffer Unfiltered" 0x2ed3010 (source), fn_309940
  binds the level buffers (0x2ed3100 = bloom level 0, 4x/8x/16x 0x2ed3110/20/30) and the final buffer 0x2ed3170
  (1/2 screen), fn_296960 draws (fn_296fc0 downsamples, fn_2972b0 per ghost with technique 0x73, fn_298010 streaks
  0x75-0x77, combine 0x74), and the composite adds weight x final buffer with weight
  (3 - 2.8 clamp((exposure + 3.5) / 8.5)) x 0.2 (live LensArtefactsParams0/1/2; TEXCOORD.z = exposure multiplier).
- lightpolution (22-03 h over downtown) sets fog_col / fog_near_col orange, fog_hdr and fog_horizon_tint_scale 4;
  the engine applies it and the live fog colours match. Still needs a GTA render-target capture.

## 10-02 20:00 LOD lights whose HD light is in the frame are skipped

- lights peek gta_raycast_car 2300 (gta5b, data/scratch/engine-render/lights_car.json): 0 CLightSources, 496 / 512
  LOD lights; the visscan has 286 light entities (136 collected). The engine draws 28 entity lights + 526 LOD lights.
- persp_street_level 2300 (lights_peek.json): the 5 HD lights with a LOD light at the same position (0.00 m) have that
  LOD light left out of GTA's drawn list.
- The rule (fn_2c15c0 @0x2c1adf..0x2c1c0d): a LOD light (hash: CLODLight array +0x48) is skipped when its hash is in
  any of three sorted u32 lists. List A = the frame's light sources: fn_3fa7b0 stores fn_b63b20(owner) per added
  light at 0x3d37690 (count 0x3d38690; 0xffffffff without an owner). List B 0x3d386a0 (count 0x3d388a0, written by
  fn_3fa3f0 / fn_3fa4d0), list C param block 0x3d57ed0 +0x1a8 (count +0x1b0): not traced.
- fn_b63b20: the light entity's parent ([+0xd0]); world AABB of its archetype box (+0x30 / +0x40) under the entity
  matrix (centre transformed, half extents by |rows|); words int(10 min.xyz), int(10 max.xyz), [light entity +0xec]
  >> 16; fn_787480 = lookup3 hashword(words, 7, 0). The engine's version matches the imported LOD light hash for 26
  of the 28 Legion lights (light index = position in the drawable's light list; the two misses are on drawables with
  several lights).
- fn_2c1360 (the job) passes job +0x10 / +0x18 (byte counts +0x78 / +0x7c) and param block +0x1a8; the job block
  is .data 0x3d58090, filled by fn_314200 @0x314653..0x314721. fn_404210 is the draw (instance buffers 0x3d4bde0 /
  be20 / be60 for point / spot / capsule).
- The index ([light entity +0xec] >> 16) is the light's position in the archetype's 2d effect list: its ytyp
  extensions first, then the drawable's lights (dt1_13_build2: 8 extensions, light 5 -> 13). New world.tsc section
  archetypeeffects (importer World.cs). Legion: 28 / 28 lights match.
- Whole cache (data/scratch/engine-render/hashpy.py, float32 in fn_b63b20's operation order): of 20367 HD lights
  15105 have a LOD light at the same position (2 cm); 11105 hashes equal, 4000 differ. 3088 of the 4000 match with
  min words -1 / max words +1 (GTA's box 0-0.1 m larger, not one margin per axis), the rest need up to 3 words.
  Matches and misses are mixed within one archetype in one ymap (45 archetypes), so the difference is per entity
  (not the ytyp box, not the ymap version, not the drawable box, light positions or bounding sphere). Likely the
  LOD lights were baked from older HD entity transforms, so GTA's own hash misses them too and both are drawn; not
  checked against a GTA list A read.
- GTA's scan has no light entity for 8 of the engine's 28 Legion lamps (12-30 m, positions in the 20:00 board post);
  the engine's frustum, box occlusion and light occlusion tests all keep them. Their owners (7 x
  prop_dt1_13_walllightsource lodDist 30, 1 x prop_dt1_13_groundlight, light-only props with 0.1-0.2 m boxes) are
  not in GTA's visible list: of the 66 such props within 45 m every one projecting inside the screen is listed
  (mask 0x8000 or 0), every one outside is not, except 25975 (mask 0x1, another view). So a light needs its owner in
  the scan; the engine now tests the owner's world box against the main frustum (view-mask bit 0 entries not
  ported: 2 of GTA's 20 Legion lights, 25975 and the one at 211.97, -935.11).
- occlusion_oracle.py depth on lights_car2.json: the GTA cells start at the pyramid's offset 0 (not 0x300; corr
  0.98 vs 0.80). GTA = engine x 10033 (k = 1e-4), test bias 1e-4 in GTA's units; coverage 9074 / 9216.
- Oracle, all 132 shots vs base1002 (data/scratch/engine-render/lodhd, cache_ab = shared cache + archetypeeffects):
  MAE 0.02036 -> 0.01972, SSIM 0.94470 -> 0.94559, 12 better, 0 worse (day shots unchanged). 2300 MAE:
  raycast_car 0.0294 -> 0.0187 / 0.0329 -> 0.0217 / 0.0455 -> 0.0341, raycast_traffic 0.0269 -> 0.0160 / 0.0286
  -> 0.0179 / 0.0309 -> 0.0232, raycast_overview 0.0268 -> 0.0202 / 0.0294 -> 0.0223 / 0.0366 -> 0.0291,
  street_level 0.0301 -> 0.0299 / 0.0404 -> 0.0402 (EXTRASUNNY / OVERCAST / RAIN). Sheet lodhd_sheet.jpg: the
  traffic road loses the uniform orange of HD + LOD light on the same lamp; GTA's pools remain.
- gta_lights_peek.py's light count (0x3d39ecc) and list A count (0x3d38690) read 0 at random moments (reset during
  the frame); single counter peeks are not reliable.

## 10-02 22:40 lens artefacts and light streaks

- Traced fn_296960 / fn_2972b0 / fn_298b90 / fn_29a660 (LIGHTING_CONSTANTS section 9); live constants from
  gta_postfx_peek.py --lens (range widened to 0x296800-0x29b700) at persp_from_east 1930, raycast_car 2300,
  persp_from_south 0800: all 8 ghosts equal lensartefacts.ymt, now imported into timecycle.tsc `lensartefacts`.
- 132-shot A/B vs lodhd: mae .01972 -> .01962, psnr 31.40 -> 31.46, ssim .9456 -> .9463, 34 better / 15 worse
  (worst +0.10 levels gta_raycast_traffic 0800). Best: street_level 2300 OVERCAST, mazebank_close 2300 -0.45.
- Sheets lens2_sheet.jpg (GTA / main / lens) and lens2_added.jpg ((lens - main) x 8): night adds a blue ghost of
  the lit towers and their mirrored ghosts, up to 19 levels; dusk adds at most 11 levels.
- The dusk sun glow GTA shows (round, ~300 px, washing out the nearby clouds; lens1_suncrop.jpg) is not a streak
  and the lens chain does not make it: next is the sun disc's HDR value into the bloom bright pass.

## 10-02 23:30 dusk sun glow: GTA's screen-space light rays (SSLR), traced, not yet ported

- persp_from_east 1930: GTA's sky is +15..28 G / +30..50 B levels over the engine within ~400 px of the sun,
  round. Ruled out: the sky table (cloud_oracle comparison; colours are raw in the table, squared at upload),
  BloomParams / Filmic / exposure (live cbuffer: EV -1.90 vs engine -1.75), the bright pass formula (09521:
  mean RGB), a brighter disc (x8: narrower halo, worse). Bloom x4 matches G at every radius (diagnostic only).
- Live cbuffer: sslrParams (light_ray_add_reducer 2.5, light_ray_length 9.25, 1, postfx block +0x404 10000),
  sslrCenter = camera + 10 x sun direction, lightrayParams = light_ray_col x 2.592 (0.864 x light_ray_mult 3;
  0.864 not traced), the composite's copy x 4 (0x2fe45a). Composite 09492: hdr += SSLRTex.x^8 * lightrayParams.
- Chain in fn_2ebd10, live frame order 69, (72), 96, 97, then CalcBloom0:
  - Cutout 0x2fd635: pass 0x45 PS_SSLRMakeCutout_TAA (0x2ed24e8 set, fn_2ff410 false) into "SSLR Cutout"
    0x2ed3078 (256 x 256): BloomTexture.x * PostFxTexture2.w; PostFxTexture2 = render target array 0x3d58350
    [table 0x3ed6098 + 0x58] (0x2fcfc7), BloomTexture is whatever was bound last (not resolved).
  - Rays: pass 0x48 PS_SSLRExtrudeRays into "SSLR Intensity2" 0x2ed3068 (W/4 x H/4), cleared, blend off; a
    4-vertex strip (fn_1c104c0 / fn_1c106f0 x 4) at sslrCenter +- camera right/up x light_ray_blit_size (8.5),
    uv (0,0) (1,0) (0,1) (1,1). 15 taps of the cutout towards the sun, 3 x 3 dither, ^0.25.
  - Blur: GaussBlur9x9 H (0x60) into "SSLR Intensity" 0x2ed3070, V (0x61) back into Intensity2.
- fxdb resource records: [02 01 reg] + joaat name; t13 gbufferTextureSSAODepth, t14 PostFxTexture2, t25
  BloomTexture, t31 SSLRTex. Handles: BloomTexture 0x2ed2d9c, PostFxTexture2 0x2ed2d60, SSLRTex 0x2ed2cd4.
- fn_2e99f0 binds BloomTexture = its r14 (the bright-pass HDR source) for CalcBloom0. 0x2f7763 binds
  BloomTexture = 0x2ed2f48 (bloom level 1) before the composite's constants; whether that is the composite's
  bloom input (the engine reads the bloom buffer) is open.

## 10-03 00:10 light rays: traced to the end, not ported (they add nothing)

- Fade (fn_2e06b0 @0x2e2949): light_ray_col * mult * (1 - min(1, max|sun NDC| / 1.3)^3), rays off at 0. Live
  lightrayParams at 3 cameras (persp_from_east, sslr_probe_a/b, 19:30): fades 0.86388 / 0.98849 / 0.99988, the
  formula gives 0.86387 / 0.98849 / 0.99988.
- Texture bind log (gta_postfx_peek.py --textures, recording postfx_10022335_persp_from_east_1930_EXTRASUNNY): bloom
  level 1 bound to BloomTexture at 0x2f778b, then pfx_set ret 0x2f8024 and the inline bind at 0x2f802b (SSLR
  Intensity) before the cutout (pass 69). Nothing else writes SSLR Intensity: a cleared start stays 0.
- SSLR targets are 8-bit (fn_2c9530 @0x2ca607).
- Engine trials (persp_from_east 1930, base mae 4.494): cutout from bloom L1 in RGBA16F 35.2 (a yellow disc over
  the city); in R8 4.55; seeded feedback (12 iterations from 1) 4.63. Both light the buildings 5-11 red levels
  at 200-400 px where GTA matches the engine within 1. Code reverted; the chain is in LIGHTING_CONSTANTS section 9.
- Sheet data/scratch/engine-render/sslr/sheet.jpg: GTA's three shots (silhouetted towers, round halo, at probe b a
  large radial-streaked glow), engine base and the two ray variants (orange tower faces).

## 10-03 00:40 row 15: tse_play frame time

- Setup: tse_play offscreen (SDL_VIDEO_DRIVER=offscreen) at the high_swings spot (-337.5 -809.5 53.8 h241.9),
  1400_EXTRASUNNY, no pad input; script data/scratch/engine-render/play/run.sh. The machine runs other agents'
  jobs, so whole-run means vary 27-100 ms; the split below is from timers inside one run (170 steady frames).
- Before (main f8390a9b): step 0.6 ms, render 23.2 (draw list on the CPU 10.8, command recording 1.1, GPU 8.3 with
  the 8 TAA passes, readback 1.1, the rest ped skinning), SDL upload and software blit 2.8.
- perf over the steady frames (main thread 97 %): Renderer::render itself 9 %, WorldView::visibleEntities 9 %
  (it scanned every entity for LOD roots), Occlusion fill/triangle/aabb 7 %, PedModel::skin 3 %,
  Streamer::texture 2 %, Streamer::stats 2 % (it walked every resident drawable), lodLights/lodCoronas 3 %.
- Done: targets kept per output size and per-frame buffers grown and reused (3 oracle shots byte-identical to
  main); LOD roots listed once; streamer byte counters kept on load and evict.
- Two frames in flight: per-slot frame set, buffers, command buffer and fence; globals uploaded in the command
  buffer; a full barrier at each frame start (the targets are shared); the streamer evicts only what neither this
  frame nor the previous one used. Renderer::present leaves the output image in the shader-read layout; tse_play's
  SDL Vulkan renderer runs on the renderer's device and wraps it (no readback), the suit menu drawn over it.
- The streamer's texture array binding was declared for the vertex and fragment stages only, while ssdo.comp reads
  the blue noise from it: an undefined read. With COMPUTE added, the 3 oracle shots (persp_from_south / _east /
  mazebank_close 1930) change on 13-20 % of pixels (max 13 levels) and all move closer to GTA (mae 1.844 -> 1.814,
  4.494 -> 4.487, 2.883 -> 2.877). Without that one flag the frames-in-flight build is byte-identical to main.
- Validation (TSE_VALIDATION=1, 20 frames): ours fixed (overlapping vertex / compute push constant ranges merged;
  the scene depth made read-only at target creation, corona.vert's cube variant declares it; ldr image usage
  + transfer dst for SDL's view). Left: VkSwapchainPresentModeInfoKHR (SDL), swapchain_maintenance1 without
  surface_maintenance1 (gamescope's WSI layer adds it to our device).
- tse_play needs a display: NVIDIA does not present to SDL's offscreen driver (VK_EXT_headless_surface), so the
  runs use a headless gamescope (data/scratch/engine-render/play/gs.sh).
- After (gamescope 1280x720 60 Hz, vsync): tse_play --frames 120 20.2 ms mean (the first frames stream the
  world); 300 frames 19.6. Steady frames (241): step 0.5, Game::present 10.8 (CPU list 8.6: entity loop 3.1,
  occlusion raster 1.9, globals + LOD walk 2.0, lights 0.7, ped meshes 0.5, buffer fill 0.3; recording 0.9),
  SDL present 3.0 waiting for vsync: frames run at the 16.7 ms vsync period.
- Sheet data/scratch/engine-render/play/fif_sheet.jpg: 8 frames, Trevor standing on the roof, towers behind.

## 10-03 02:25 row 15: CPU draw list, output-identical cuts

- WorldView: roots in buckets per LOD level and 32 m cell with the box of their positions and their largest
  lodDist (a bucket is skipped when its box is farther than that range; the sqrt compare keeps it exact), roots
  keep their position and lodDist beside the index, children their lodLevel (a child's lodDist is the parent's
  childLodDist), entity matrices computed once at load. persp_mazebank_close: 25788 orphan roots tested per scan
  with 256 m cells, 2897 with 32 m.
- Occlusion::build skips a box or occlude model whose points are all behind half the raster near distance or 5 %
  past one screen edge (its triangles cover no sample); 10-90 % fewer triangles rasterized.
- Tried and dropped: a per-row span bound in the rasterizer (exact, with a float error margin): the double maths
  per row cost more than the samples it skipped (fill 28 -> 42 % of tse_occlusion_dump).
- Identity: tse_occlusion_dump over the 11 lens2 cameras, main vs branch, every .f32 buffer and .entities list
  byte-identical; the 3 oracle shots (1930) byte-identical to the frames-in-flight build.
- tse_occlusion_dump user time per camera (300 cameras): main 3.9-4.2 ms, branch 2.1-2.3.
- tse_play steady frames (241, load average 30-40): globals + LOD walk 2.00 -> 0.78 ms, occlusion 1.94 -> 1.65,
  entity loop 3.13 -> 2.78, Game::present 10.82 -> 8.56; SDL present waits 4.9 ms for vsync. tse_play prints the
  first frame (world streaming) apart from the mean of the rest.
- Sheet data/scratch/engine-render/play/cpu_sheet.jpg: 8 frames, Trevor standing on the roof, as before.

## 10-03 11:20 row 2: sun exposure and CLensFlare draw capture

- Resumed Cursor handoff on clean b9739d1b; its composite BloomTexture provenance merged as 08dbd6c2.
- Recovered inline sun exposure at 2e308f..2e30ca: `exposure += max(0, min(1, lightIntensity / 64)) * visibility * tweak` (float32 operation order: tweak*visibility, weight*scale, add). Visibility is CLensFlare +0x64 (415ed54, b5ec50 query); lightIntensity 3d38918, visualsettings Adaptation.sun.exposure.tweak -2.
- First gta5b run crashed after clock change: hooking the four-byte store at 2e30ca covered the branch target 2e30ce. Moved commit probe to 2e30ce and ignore cut frames that skip the sun term; corrected take completed.
- Six shots in data/scratch/engine-render/flare/live/peek.json, recordings postfx_10031116_* (six frames requested each). Exposure checks: east1930 7, south1930 7, mazebank1930 6, street1930 7, east0800 7, east2300 7: 41 checks, 0 mismatches, compared bitwise. East1930 visibility 0.1332915, intensity 21, exposure offset -0.08747257. Other views visibility 0.
- CLensFlare::Draw b602b0 runs on 6 east1930 frames and none of the other shots. Immediate primitive hooks show four-vertex strips and 178-vertex rings. Vertex hook also sees other immediate draws; its total is not a flare-only count. Source b5f980 captures Trevor's 44 XML entries (0x3c each), dt and time for the geometry replay.
- Contact sheet inspected: data/scratch/engine-render/flare/live/sheet.jpg. Static city cameras, player hidden/frozen; sun-facing dusk shows the large radial glow, other dusk/morning/night views do not. These are diagnostic oracle shots, no traversal demo or acceptance claim. gta5b stopped and lock released.
- Next: translate b602b0 geometry through the shared SIMD header, compare its strip vertices/UV/color to this take, then put the draws into the HDR frame. The exposure term needs the ported sun visibility query; no guessed visibility is added to the renderer.

## 10-03 11:49 consolidated rendering checks

- Continuing engine-render and inherited webline-render as one owner; both saved worktrees were clean, all saved renderer/hero commits are on main. No inherited renderer job or owned game remained alive. Shared merge and verify12 are owned elsewhere.
- Shared fb43d44a `tse_lensflare_replay` on GTA postfx_10031129_persp_from_east_1930_EXTRASUNNY: 7 complete draws, 350 batches, 16,016 vertices, 18,837 checks, 0 mismatches. Checks include the original 176-direction recurrence, mutable effect phases, topology, texture binding/intensity, scale/bias, positions, UVs and packed colours. Source functions b602b0 and ccde50 translated through simd.h; GPU commands are collected at their backend boundary. This geometry take completed only its first view (later camera name was invalid); no runtime flare fix or renderer verification claimed.
- Inherited runtime suit draw on the same shared build: `msm2_hero_test` 6/6 transforms, 12 meshes each, 9,071–9,159 covered pixels, 0 differing colour/depth words vs independently expanded triangles. Logs data/scratch/engine-render/hero/draw.log, images frames/frame0..5.png. Inspected sheet.jpg: Peter's red/blue suit in a static bind pose, turning through six orientations; unlit G-buffer albedo, diagnostic only.
- Next: persistent GPU hero targets and direct image descriptors for deferred lighting; native current/prior pose remapping, then scene lighting/frame integration. Current oracle runner uploads/readbacks targets per mesh and cannot serve the playable frame as-is.

## 10-03 12:30 native hero GPU residency

- Consolidated source work kept intact; new work is on engine-render. Resident targets, image descriptors, full-key pipeline reuse and per-model native pose mapping are on main. `WebLook::coneBind` exposes native Empty(0) bind matrices and their model hashes for lead's cone adapter; shared a560b4d7 assets test PASS. Empty(0) writes no local hash table, so the reader names those matrices from the original rig metadata. anim-blend has fixed the general pose API separately.
- Shared e9e290ed `msm2_hero_test`, TSE_VALIDATION=1: 6/6 frames, 12 meshes each, indexed/expanded/GPU-resident colour and depth every word equal. Three frames use the native clip decoder + pose VM on stand_chargejump_idle_spiderman.animclip, current and prior entity matrices remapped by hash; shuffled rig order preserves matrices, a missing helper is rejected. The other three exercise bind rotations. Sampled GPU albedo/depth -> storage compute outputs also exactly match CPU readback. No Vulkan validation errors.
- HeroGpu holds static managed buffers, subsets, weights/skin records, current/prior skin output and deduplicated material textures in GPU memory. Globals can use resident textures. Programs batches current/prior skin dispatches, all meshes and the sampled-image compute pass in one submission. All six frames assert zero in-batch texture uploads/image readbacks and no pipeline rebuild after the first frame (9 pipelines). Dynamic matrix buffers are updated in command order; shader modules/layouts stay cached.
- Under the same validation setting: former target-only path 563–704 ms/pass; resident/batched path 29–42 ms/pass, including completion wait and sampled-image compute check. This is a 256x384 diagnostic, not playable-frame timing. Uploaded records/descriptors still allocate each frame; same-device external command recording and scene lighting/composition remain next.
- Inspected contact sheet data/scratch/engine-render/hero/resident/sheet.jpg: Peter's red/blue suit in three bind turns, then a crouched charge-jump idle pose sampled at three times; unlit albedo only. Logs resident/run.log and resident/regressions.log. Skin arithmetic regression PASS. Lighting regression retains the pre-existing Skin differences (up to 2e-7 of the pixel); all 85 per-case outputs match published fb43d44a exactly (lighting_baseline.log). Other four lighting programs remain exact. No renderer/Feel completion claim.

### 2026-10-03 12:40: remove replaced suit shader path

Removed the hand-port suit_aniso VS/PS, their shared globals include, and the isolated G-buffer/VS-varying test after the 12:09 board notice expired without objection. Runtime graph translation plus msm2_hero_test now own suit draw records and indexed/expanded/GPU-resident comparison; the original 16-case hand-port evidence remains in git history. Skin arithmetic, material subset and deferred lighting oracles remain active. CMake no longer builds the deleted path.


## 10-03 12:56 native lighting queues and resident dispatches

- Shared01338f7e hero6/6 PASS with alternating owned batches/borrowed renderer command buffers; temporary descriptors/records survive through caller completion. Every indexed/expanded/resident colour/depth word is equal. No validation errors, texture uploads/readbacks in batch. Inspected data/scratch/engine-render/hero/external/sheet.jpg: Peter in three bind turns, then three native charge-jump idle samples, unlit diagnostic. Command-recording API is ready; Renderer frame-slot wiring is not yet implemented.
- Fixed the runtime translator's append/consume counter binding: set7, binding=UAV register, texel UAV. Cache layout version2 prevents loading a module with the old counter map. Ordinary shader translation is unchanged.
- Runtime LightingPrograms loads CS_GenerateHalfResFlags (#622), CS_GenerateGBufferFlags (#618), CS_GenerateGBufferWorkQueue (#620), and material lighting programs from the install. Half flags include the original per-material/SSR decisions, tile flags include the border's bit128, and the original append counter is the first word of {x,1,1,0}, used directly by GPU indirect dispatch. All stages stay on the same device with command barriers; no CPU queue count/words readback in a batch.
- Shareda3f6bb6e msm2_queue_test TSE_VALIDATION=1: 2,285,482 checks/0 across64x32,67x39,9x7,127x65,256x384,1x1, two world feature modes and10 masks each including empty-after-nonempty reuse. Independent CPU material flags/tile reduction/sorted queue words match. An independent32-thread queue consumer checks every output pixel through DispatchIndirect. No validation errors or in-batch buffer/image readbacks/texture uploads. Log data/scratch/engine-render/hero/queues/run/queue.log.
- Sharedf4b2ee85 msm2_lighting_test --resident TSE_VALIDATION=1:119 cases/23,396,352 words/0. Seven original models: Std, Skin, Cloth, Hair, DualAniso, Foliage, Subsurface;17 cases each exercise key/local lights, shadows, probes/grid/SSR/SSGI, feature flags and histories. Every scene input stays resident; native flag classification/append/indirect lighting in one submission equals an independent direct dispatch over all tiles with the original program, every HDR/auxiliary output word. Log data/scratch/engine-render/hero/lighting/lighting.log. This tests GPU plumbing, not a captured gameplay frame or GTA scene input conversion; historical lifted Skin tolerance remains a separate open item.
- Remaining: translate GTA camera/lights/shadow/env inputs into the MSM2 record layouts, native material/object records, Uber BRDF batch queues, skin SSS follow-up, forward-only materials, G-buffer depth sharing/HDR composition and Renderer frame-slot lifetime. Chosen-model native pose/cloth is available, but Game still draws a GTA-retargeted ped. No standalone render/Feel verification claim.

## 10-03 13:16 scene depth/HDR seam

- Shared31631ebe msm2_hero_test TSE_VALIDATION=1 passes six baseline draws (indexed/expanded/resident all words equal) and six world-occlusion/composition cases, every colour/depth word equal to independent CPU expectations. Three masks (left half, upper half, checker tiles), each with conventional and GTA reversed-Z projection. Native GPU draws preserve seeded world hardware depth; composition replaces only visible native HDR pixels, preserves world alpha, and copies visible hero depth back for world fog/post effects. Original7-model lighting arithmetic is tested separately: the HDR colours in this seam test are constant fixtures.
- All six composition cases assert one submission and zero in-batch texture uploads/buffer or image readbacks. Validation reports no errors. Visible pixels per mask2644/5690/2463 under both depth conventions. Log data/scratch/engine-render/hero/composite/resident/composite.log; earlierd024ca76 seam baseline also passes.
- Inspected12-frame sheet data/scratch/engine-render/hero/composite/resident/sheet.jpg: three Peter bind turns, three native charge-jump idle samples, then the crouch partially hidden by half-screen/checker masks in both depth conventions. Diagnostic albedo, not a GTA scene render or Feel candidate.
- Persistent static material constants/bindless heap/LOD hint and u16 indices are now in HeroGpu; CPU draw references stay unchanged. Shared31631ebe phase26–34ms at256x384 with validation+completion/sample check (not playable frame timing). GPU pipelines distinguish depth convention, clear far depth0/reversed or1/conventional, and borrowed renderer resources remain retained until caller completion. Actual Renderer frame wiring and scene globals are still open.

### 2026-10-03 13:42 — native material GPU record builder

`ec633263` merged `cd217654`: `msm2MaterialGpu` reads the placed material/graph fields of `0x2ae7140` and emits the 96-byte registry record. It handles native graph height/pass values, bit fields, fade endpoints, signed shader field, half floats, explicit packed BRDF and the native default BRDF (`0x2ae7736` default block through `0x2ae35c0`). The executable oracle adapts only device calls and constant-buffer allocation. Shared Linux/Windows builds pass; `msm2_material_oracle` runs 200,064 records / 4,801,536 words / 0 mismatches including random/special binary32 inputs and 0–3 graph passes. Log: `data/scratch/engine-render/material/oracle.log`.

Asset bridge next: `e1275683` material header, `bc93fb5e` graph pass metadata (0x120-byte serialized / 0x280-byte runtime), `77d77983` material BRDF values+mask, graph defaults `bb85a495`. Native `2ae6f70` merges first64 bytes with graph defaults under the second64-byte mask. Material depth/fade configuration globals are initialized indirectly (file image zero); exact next-take inputs handed to msm2-harness. No runtime or Feel claim.


## 2026-10-03 14:07 — material assets through native initialization

The runtime asset bridge preserves material scene header `e1275683`, graph pass metadata `bc93fb5e`, signed graph default `1a915d8d`, graph BRDF defaults `bb85a495`, and material BRDF values/mask `77d77983`. `msm2MaterialGpu(asset, settings)` performs the numeric initialization of `2ae5dc0`, relevant ready-graph fields of `2ae5160`, and packed BRDF mask merge `2ae6f70` before the GPU upload builder. Settings come explicitly from the scene's render configuration; file-image zeros are not asserted as game defaults. Harness will include `img+c144158` / `0x88` in the next natural hero take.

Shared `0f6073ec` `msm2_material_oracle`: 200,064 random/special placed records / 4,801,536 words / 0 differences; 2,290 unique installed material asset IDs across all 90 suits / 264 looks include 2,282 standard materials and eight native fur materials. Two settings fixtures cover all standard materials: 4,564 native initializer/upload cases / 109,536 words / 0 differences. Aliases deduplicated by asset ID. The original asset initializer reads actual DAT1 bytes; only graph compilation/residency, allocation and texture/constant rebinding are adapted. Zero unexplained standard graph dependencies. The eight fur materials have flag28 and `d9b12454`; the generic scene bridge explicitly rejects that specialized family, which needs its own native renderer. Shared `msm2_assets_test` PASS. Logs `data/scratch/engine-render/material/{final-asset-oracle,assets-test}.log`. No gameplay or Feel claim.

Native scene object initializer `2b16b20` and 128-byte GPU builder `2b18450` queued in `8dbfe842`, not yet checked against the executable. Dither reads the installed fixed binary16 table at `a018890`; no game code executes at runtime and no game table is committed.


## 2026-10-03 14:15 — native scene object records

Shared5508ec04 `msm2_object_oracle` PASS:400000 cases in both FTZ/DAZ modes,128000000 initialization bytes +12800000 GPU words /0 differences. `msm2InitSceneObject` matches320-byte initialization `2b16b20`, including preserving unwritten fields, existing exact `ledge::MatrixClass`, native position dither seed and all packed defaults. `msm2ObjectGpu` matches128-byte packing `2b18450`: original normal-scale helper `3115200`, signed model fallbacks, optional selected volume fields, fixed dither and special default-model dither, half conversion and mode flags. The oracle executes original code with actual Wine roundf; numeric helpers are not adapted. Runtime reads only512 bytes of installed PE data for the fixed dither table (`a018890`), never executes the PE, and no table bytes are committed. Random/special binary32 matrices and native initialized/arbitrary placed records cover both modes. Log data/scratch/engine-render/material/object-oracle-ftz.log. Actual scene/global bridge and Renderer frame wiring remain.


## 2026-10-03 14:44 — native configuration and GTA camera bridge

Sharedcc79670b material oracle:200064 random/special GPU records/0 and6846 installed asset initializer/upload cases/164304 words/0 (2282 standard materials under three settings fixtures). The third fixture uses the actual reflection initializers: DeformableSettings2fec860, MaterialLodSettings2feca60 and RayTracingSettings2fec590. Their six material fields are24,10,20,20,0.32,0.44. All605 readable hero_update records in dev/swing-seed-inputs match those six globals bitwise; harness supplied the captured snapshot at data/scratch/msm2-harness/render-material-globals.json. Eight specialized fur materials remain separate; no generic graph dependency is hidden.

The sharedcc79670b native-records hero test uses actual suit material records:6 draws +6 depth composition cases /0 differing indexed/expanded/resident words, validation clean, one submission and no batch texture uploads/readbacks. Inspected12-frame data/scratch/engine-render/hero/native-records/sheet.jpg: bind turns followed by native charge-jump crouch/raised arm, then partial world occlusion. The scene's lighting inputs are still diagnostic fixtures.

Sharedc797eeb6 introduces msm2Viewport: graphics-independent packing of current/prior GTA eye/target/FOV into native camera-relative viewport, positive view depth, reversed-Z infinite projection and actual GTA NDC jitter. Independent double-precision GTA projection + native depth/reconstruction equations pass589824 checks (max0.000060 pixels/0.000558m); actual native graph rasterization passes46572 linear/hardware depth samples (max relative1.60e-7). Six camera/FOVs, native initialized/packed scene transform, real material records and rig-order current/prior poses. Existing six draw/composition comparisons still exact, validation clean. Inspected6-frame data/scratch/engine-render/hero/viewport/sheet.jpg: Peter's charge-jump crouch shown from six viewpoints. Diagnostic unlit albedo, no gameplay/Feel claim. Log data/scratch/engine-render/hero/viewport.log.

Native scene lookup discovery: scalar blue noise required/textures/bluenoise/scalar/bluenoise_scalar_128.texture equals frame14555 t107 byte-for-byte (2097152B); char-skin-profiles-srgb_1d.texture equals t88(512B). TextureDefaultsInit2d9f630 assembles t63 RGBA16F64x64x4 from RG table82b19b0, layer1 at9f81870 and layer2 at9f89870, with layer3 zero. The assembled131072 bytes equal frame14555 t63 exactly. Runtime loader and captured-binding replacement replay queued; final GPU evidence follows.


## 2026-10-03 15:27 — native lighting tables and world records

Sharedde9241d9 captured lighting replay passes with all three native tables from the install. Frame14555 t107/t88/t63 equals2228736 unique bytes; repeated Skin+DualAniso binding checks cover4325888 bytes. Seven outputs total7419600 words: zero unexpected differences for original SPIR-V, runtime DXIL translation and the lifted shaders. Native Skin half-tile write races remain explicitly counted (u5:9/10/12 alternative values); optional u1 writes zero words in the game and still compares every word. The test now requires work per dispatch instead of wrongly requiring work in every optional output. Log data/scratch/engine-render/material/captured-lookups.log. Shared7467ee5d hero actual-noise test passes with46572 depth checks; inspected six-frame data/scratch/engine-render/hero/lookups/sheet.jpg: native charge-jump crouch from six views, unlit diagnostic.

Native GlobalWorldCB writer2c62bc0 (called by2c662f0 for1184-byte b6) now runs in portable C++. Sharedd6ed5cca msm2_world_oracle passes200000 cases across both FTZ/DAZ modes,59200000 words,0 differences. Optional inputs include66862 null views,66560 null atmospheres,66408 null key lights;46926 cases active shadow selection. Original exposure expf, HDR powf, normalized colour helpers and default ray-region2c49980 run unmodified in the oracle. Only placed scene/atlas queries are adapted:375408 cascade outputs from2a89f50,58996 selected volume queries,100122 debug-region queries. The API exposes these resolved inputs explicitly; the atlas helper itself is not claimed ported. Unwritten output bytes are initialized randomly and compared too. Wine domain/overflow paths use the existing oracle's Win32 thread-storage boundary.

The first numeric comparison found the native UCOMISS/JNE unordered timer fallback, VCOMISS/JAE NaN weather branch, three missed fallback-matrix zero words, force-field bias0.5*edge size (not dt), and the true sense of the FX blend. Fixed against the chained disassembly, then the full two-mode oracle passed. Default settings now come from RenderSettingsUser2fec560/2ff2370 and RayTracingSettings2fec590; sharedbc9bae9d compares their13 scalar fields against native initialization with0 differences; the200k-case world oracle still passes. Live frame/performance/HDR state still comes from the scene. Runtime code executes no game executable; scene source spans are bounds checked. GPU frame wiring, actual GTA shadow/local-light/probe bindings, Skin final SSS and forward/fur materials remain open.

## 2026-10-03 15:55 — GTA shadows on native hero receivers

`2739ba8f`/`f6fa5a8a` merged `eda9adf1`; derivative correction `1016b43d` merged `c0f866da`.
`gta_shadow.glsl` shares the existing GTA CSM/cloud/fog-height evaluator between the world raster resolve and the native hero receiver adapter. `resolveHeroShadow` samples the hero hardware depth with the same GTA camera/projection/TAA jitter, then writes native t99 low22 bits as UNORM22; native DualAniso/Skin/Std select it with GlobalWorld RTFlags bit8. This is GTA's shadow result consumed by native MSM2 lighting, not an MSM2 ray-tracer implementation. Std's upper10-bit auxiliary LoD has no GTA-native value and stays zero. Hair's different shadow path still needs the cascade bridge. Existing GTA resolve gaps (receiver-plane bias, margin dither, particle/contact shadows) remain documented; none is filled with different math here.

Shared `c0f866da` `msm2_shadow_test` PASS with validation:24 external raster frames,284256 packed comparisons/0 against the existing GTA world resolve. The test includes cloud mip chains/implicit derivatives, all cascades, distance/edge/height fades, jitter and absent depth, and verifies no extra GPU submissions, texture uploads or readbacks inside the frame batch. Maximum UNORM22 decode error1.1920929e-7. The first adapter used a conditional around absent depth; its helper derivatives differed from GTA's discard path. Matching the discard fixes every packed word. Log `data/scratch/engine-render/shadow/shared-shadow.log`.

Six world views (south/east/Maze Bank,1930 and2300 EXTRASUNNY, recorded sky/hats/wet inputs) are byte-identical to published `f88ab0b2` before sharing the evaluator. Logs `shadow/world-{before,after}.log`; contact sheet inspected `shadow/world-sheet.jpg`: static downtown dusk/night cameras, character hidden. No traversal/Feel/READY claim. Persistent Renderer frame recording, actual scene illumination bindings and public suit/pose API remain next.


## 2026-10-03 16:20 — native model fields and 16-bit suit skinning

Model placement `2afbfc0` copies DAT1 header `283d0383` +14/+12 into Model +80/+a4; `assets::Model::sceneFields` retains both signed fields for SceneObjectGpu fallbacks. Shared4f8068de object oracle executes the original placement prefix through those stores for all95 unique suit/cone models:190 fields/0 differences. The same run passes400000 numeric object cases in both FTZ/DAZ modes,128M initialization bytes +12.8M GPU words/0. The prefix stop adapter uses CALL at the interior boundary to preserve MSABI stack alignment. Log `data/scratch/engine-render/material/model-fields-shared.log`.

The catalogue audit exposed a stale loader rejection of cluster bit20. Original CS_ModelSkinning uses absolute u16 joints (no running base), plus u8 weights for multiple influences; single-influence clusters contain only u16 joints. The loader now keeps those bytes, and the arithmetic comparison supports the native encoding. Shared4f8068de skin test12/12 PASS: Peter233 joints/2894 u8 clusters and A-Punkalyptic485 joints/2840 u8+771 u16 clusters; all92450+115364 vertices match native output words in six skin modes, including offsets/remaps/in-place/position-only. CPU blend max0.500 quantization steps. Runtime still executes original translated DXIL. Assets PASS. Log `skin-u16-shared.log`. No render/Feel claim; actual FrameSlot wiring remains open.


## 2026-10-03 16:25 — per-part native scene binding

`msm2HeroScene` packs material records with native initialization/settings, one object per suit model using its real header fields, and each previous world matrix as the native DynamicSceneObjectGpu48-byte layout. Raw placed inputs and selected volume stay explicit; no object mode is inferred from animation. `drawHero` now selects the part's object index. Shared22173454 hero PASS: native current/prior poses, six indexed/expanded/resident frames and six world occlusion cases have0 differing words;46572 GTA camera depth checks max relative1.60e-7. Two independently placed/prior-moving parts render24 meshes matching separate per-part draws across884736 words. Batch retains one submission/no texture uploads/readbacks. Viewed six-frame `data/scratch/engine-render/hero/part-records/sheet.jpg`: bind turns, native charge-jump crouch/raised arm from six views. These are unlit diagnostic G-buffer renders; frame globals/light mapping and actual Renderer remain open.


## 2026-10-03 17:28 — resident native lighting and Skin kernel

Shared2a803558 `msm2_lighting_test --frame` with validation passes34 cases (17 each Skin/Subsurface),4,822,016 HDR/auxiliary words/0 differences. The runtime uses one submission with no texture upload or readback inside the batch. The independent reference dispatches original DXIL with CPU-filtered, independently read native classification flags and carries outputs between passes. It never consumes the runtime append counter/list. `2ab5430` dispatches Std/Hair/DualAniso/Foliage/Cloth/Skin; `2ab68c9` chooses Skin or Subsurface for kind1 from RenderSettingsUser +1b6, while kind6 is Uber. The earlier119-case resident comparison's Subsurface fixture used kind6-majority pixels, hiding this wrong selection because those tiles still contained scattered Skin pixels. The fixture now uses kind1.

The full-frame comparison also found the actual UAV layout (u1 specular/u2 mask), Hair's independent u2 target, and invalid all-tile reference dispatches on tiles without a lightable pixel of a kind. None of these fixes adds a float tolerance; every output word must match. The first incomplete runs remain in scratch as diagnostic logs. `data/scratch/engine-render/hero/frame-pass5.log` is the completed pass.

Native SkinSSSCBuffer numeric setup is in2ab739f..2ab740f, not its generic registered constant-buffer instance: `{1/maskWidth,1/maskHeight,0.5/viewToScreenX,0.5/viewToScreenY}`. `msm2SkinKernel` runs strict SIMD divisions/conversions. Shared50bc0df6 `msm2_world_oracle` executes this original interior block with its live registers placed,800000 kernel words/0 across200000 cases in both FTZ/DAZ modes; the native world writer retains59,200,000 words/0 and13 reflection defaults/0. The initial oracle lacked the native RDI width pointer; that was corrected before the passing run. Log `data/scratch/engine-render/material/skin-kernel-shared2.log`.

`HeroFrameGpu`/`recordHeroFrame` (mergedeb51aa15) own the selected resident suit, frame-size G-buffer/shadow/deferred targets and cached original programs. Within an existing batch they copy world depth, draw native current/prior skin, resolve GTA receiver shadows, run native deferred/SSS and composite HDR/depth. Scene globals and posed/placed inputs remain explicit, and the caller retains Recorded resources to its fence. Shared2d808627 combined real-suit external-frame validation passes6 frames/589824 geometry and composition words/0; corrected resident lighting passes119 cases/23396352 words/0. Actual Renderer/Game, GTA ambient/env/local-light bindings, Hair cascade mapping, forward/fur/Uber paths and suit helper-pose assembly remain open.


## 2026-10-03 17:46 — complete native suit external frame

Shared2d808627 `msm2_lighting_test --hero-frame` passes6 retained external command-buffer frames/589824 geometry and composition words/0. Each frame draws12 real Peter body meshes with current/prior native charge-jump poses, native material/object records, GTA receiver-shadow bridge, original Skin/Subsurface deferred/SSS and HDR/depth composition. No image uploads/readbacks or submissions occur inside the frame batch; temporary resources stay alive through its fence. Visible hero pixels225/102/0/224/122/135 include half/full occlusion. The independent reference preserves world alpha, as the real composition shader does; its earlier alpha-copy assumption caused731 differences and was corrected without altering runtime math. GPU validation reports0 errors.

Viewed `data/scratch/engine-render/hero/complete/sheet.jpg`: Peter crouches and raises one arm; foreground masks hide half or all of his body. These frames use explicit synthetic scene-light/shadow fixtures, not an actual GTA scene or Feel evidence. Logs `hero/{complete-frame2,resident-corrected}.log`; the corrected119 resident lighting cases pass23396352 words/0. Actual Renderer frame/global bindings and native part helper binding remain open.

## 2026-10-03 18:04 — local-light writer located

LightBuffersInit2ab40d0 allocates128-byte light/volume records atbd4d9f0/bd4dac0. Upload2ab9e10 calls2aae630 for each resolved LightLookup entry. Its numeric record reads axes80/90/a0, radiance70, positionb0, bulb geometryf0/f4/f8, attenuationdc, coned0/d4, cut110/114, depth118/11c, flags104 and volumetric factor ec. It appends clip/projector/gobo/shadow volumes separately. `msm2UnshadowedLightGpu` ports the point/spot/capsule numeric path and explicitly rejects optional-volume sources; native whole-function oracle queued298b7a9a. No checked result or GTA mapping claim yet.


## 2026-10-03 19:30 — native suits in the persistent GTA frame

Sharedf0316075b `msm2_renderer_test` passes12 Peter/Miles frames using each installed default SuitLook, each hero’s own Graph/Clips/Rig and current/prior entity poses. Peter draws10 native suit meshes, Miles13. The same Renderer records asynchronous presentation, 512x288→384x256 resize, suit/rig replacement, sunny13:00/dusk19:30 and wetness0.5 without Vulkan validation errors or warnings. Native skin, material/object records, exact helper Initialize/retained binding, original graph G-buffer/deferred/SSS and GTA HDR/depth composition are in one frame submission before fog/post. Fence-owned resources persist until completion; static native samplers are shared on the device. Source Rig is owned by asset ID, avoiding a dangling reference after Game changes hero. Resized images reset tracked layouts. No image upload/readback or submission is allowed inside the native batch.

Viewed eight-frame `data/scratch/engine-render/native-scene/sheet3.jpg`: Peter red/blue and Miles black/red crouch with one arm raised above the downtown roof, under sunny and dusk scene lighting. This is deliberately placed shader/pose diagnostic evidence, with no traversal/Feel/READY claim. `renderer3.log` is validation-clean; earlier renderer2.log is invalid despite its final test line because samplers and resize layouts were then wrong. Independent `msm2_lighting_test --hero-frame` on the same shared build passes6 external frames/589824 geometry and composition words/0. Log `native-scene/hero-regression.log`.

Warm snapshot times with validation are247–315ms; asynchronous presentation305–413ms; first suit pipeline use6.6–7.0s and resize4.9s. These are not playable performance. Next: dynamic native viewport/scissor to keep shader pipelines across resize, then one actual scene/AO sample per live frame instead of snapshot’s8/32 warmup; preserve snapshot comparisons and report actual sampling policy. Shared generated-program caches belong under data/, never worktree root. Forward-only/Uber/fur/Hair-cascade paths, native cloth and web-line draw, hero shadow casting and temporal history reprojection remain open.


## 2026-10-03 20:00 — live frame sampling and retained resize assets

Shared1eacd7b68 makes native viewport/scissor dynamic; all eight snapshot PNGs are byte-identical to f0316075b, and warm/resize native pipeline builds are zero. Shared92be97d53 then records one unjittered scene and one SSDO step for present(), while render() retains the static eight-sample/32-step reference. With no previous-view AO reprojection, live history blend is zero. These are explicit live quality settings, not a claim of native temporal history. Static suit assets and native program readers now survive target resize. Actual pipeline/texture-upload counters enforce zero on warm and resize frames.

Validation-clean12-frame Peter/Miles test passes with asynchronous presentation, snapshot readback, resize and hero replacement; all eight snapshot PNGs remain byte-identical. The test independently reads actual presented images on the renderer device and restores their sampled layout after completion. Viewed12-frame `data/scratch/engine-render/native-scene/live/sheet.jpg`: both heroes crouch/raise one arm over sunny/dusk roofs; the two middle views per hero are actual live samples. Resize falls from4.9s to0.31s in these validation runs. Log `native-scene/live.log`. This is a shader/pose diagnostic, not traversal/Feel acceptance.

Completed-GPU timing without validation on shared92be97d53: each hero30 live1280x720 frames, three warmups excluded, queue idle before/after measured interval. Peter27.04ms/frame, Miles33.99ms/frame; pipeline builds/texture uploads zero. CPU pose evaluation is included after the first measured frame, and actor/camera remain at the diagnostic rooftop view. This is renderer throughput, not end-to-end gameplay timing. Log `native-scene/performance.log`. Actual Game ground render remains visual FAIL (held Run pose); lead/anim-blend own its graph/probe fix. First suit still6.5s because ExeProgram rereads183MiB per native compute program; source-index WIP now compares all1003 named DXIL entries against independent13,396,524-byte extraction and source invalidation tests before a speed claim.


## 2026-10-03 20:05 — native program indexing and camera up

Shared806a03288 indexes all named installed IGSH/DXIL records once per source size/mtime, using one block read; the183MiB PE image is released and only named DXIL retained. The portable translator remains Vulkan-free. Independent NumPy whole-table extraction produced1003 unique names/13,396,524 DXIL bytes with source SHA256 and native table offsets in `data/scratch/engine-render/programs/exe-reference/source.json`. Shared `msm2_programs_test --exe` compares both lookup orders:26,793,048 bytes/0 differences. A separate copied source confirms cache identity, same-size mtime invalidation and preservation of the original installed source. Copy is deleted after the test; installed game unchanged. Entire check0.239s, `programs/index-check.log`.

Camera::up now carries actual camera orientation to world globals, native current/prior viewport (including world records/light bounds), and CPU occlusion projection. Static callers default to worldZ and retain their existing image. Lead owns Game camera row1 conversion/logging; the renderer never infers roll from a requested angle. Shared0a749f3e0 scene test:32 independently rotated/oblique/near/behind views,68,986 visible light-volume points covered;6 environment frames196,560 half channels within the same1-step tolerance,1836 mask words0, no in-frame image upload/readback/submission. `native-scene/rolled-scene.log`.

Sharedd6bfebdfa12-frame renderer test passes with±0.55-radian supplied-up actual presentation cases for each hero, Vulkan clean, zero warm/resize pipeline builds or static texture uploads. All8 level snapshot PNGs remain byte-identical to92be97d53. Viewed12-frame `native-scene/rolled/sheet.jpg`: Peter/Miles crouch with one arm high, and the skyline and character rotate together in the two rolled live views per hero. Diagnostic inputs only, no claim that Follow’s pre-effects up matches MSM2’s final camera effects. With indexed shader-source loading, first suit frame measured2.72s Peter/3.04s Miles vs6.72/7.01s in previous validation test; resize0.23/0.36s. Log `native-scene/rolled.log`. Actual Game Run visual failure and Swing velocity/pitch remain domain-owner tasks; no Feel claim.


## 2026-10-03 20:20 — real committed GPU buffers

Shared402033498 provides `tse/gpu_buffer.h`: native heap properties/flags, named resource descriptor fields and initial state feed owned Vulkan storage. COM identity/HRESULT/lifetime adaptation stays boot-owned. Supports default, upload, readback and custom native L0/L1 CPU-access choices; invalid texture/heap/node/state contracts fail explicitly. Logical addresses are real GPU virtual addresses aligned to64KiB using an interior offset in a padded buffer; internal Vulkan consumers receive that same offset. Map/Unmap serializes nested/concurrent mapping, returns resource base, validates ranges/subresource, and flushes/invalidates noncoherent memory on declared accesses. Device lifetime and GPU completion are caller-owned.

`gpu_buffer_test` on the published renderer device:27 heap/size cases execute address-based compute, followed by transfer and CPU readback;9,450,837 words/0 mismatches. Covers upload and custom write-combine/write-back sources; default and custom CPU-inaccessible L0/L1 destinations; readback remapping,8 concurrent nested maps per case, address arithmetic inside resources, unsupported-input rejection and mapped destruction. Native4MiB/COMMON descriptor tested with an explicitly selected L1 heap; actual startup final heap remains unobserved. Vulkan validation clean; Linux/Windows headcheck PASS. `data/scratch/engine-render/buffer/gpu-test.log`. Noncoherent branches exist but memory-type coverage is device-dependent; no claim of original-D3D resource-oracle equivalence or boot return.


## 2026-10-03 20:34 — actual window and shared live presenter

`tse/platform_window.h`, backend `vk_platform_window.cpp`, provides a real owned SDL Vulkan window, display/client/border queries, window-state operations and bounded poll/wait event conversion. Keycode/scancode/modifiers remain explicit SDL values; no Win32 guest callback is fabricated. Boot owns native class/style/handle/message adaptation and original window/pump CPU state. SDL can query borders only for an existing window; precreation AdjustWindowRect remains an explicit integration boundary.

WindowPresenter uses the renderer's instance/device/queue and wraps its actual output image, with no production readback/upload. It retains paused frames and rewraps image/size changes after previous commands complete. Sharedc8bdc9f49 moves tse_play onto this service and removes its duplicate Vulkan setup. Menu textures now die before presenter, presenter before Game's device, through RAII declaration order.

The initial test used SDL_RenderReadPixels: pixels matched but validation identified SDL reading swapchain images without TRANSFER_SRC usage. This was a failed validation result, retained in window/check.log. The corrected test observes the actual X11 window after presentation; no SDL readback. Shared74f15deea:6 displayed frames,566,784 RGB bytes/0, resize/image replacement/paused retained frame/UI overlay, distinct window ownership and event wait PASS; Vulkan validation clean. Viewed6-frame `window/presented/sheet.png`: RGB fields and white overlay retain correct proportions, second blue frame retained; no character in this service fixture. Log `window/presented.log`. X11-specific observation test is conditional on X11 development libraries/display, not a runtime platform dependency.

Actual native `tse_play` sharedc8bdc9f49 under owned Xvfb:180frames,rc0,Vulkan clean,51 actual-window captures. Viewed6-frame `window/live/sheet.jpg`: sunny rooftop initially empty while first native pose/suit loads, then Peter stands Idle. No controller input, movement/Feel or performance claim; validation and concurrent X11 capture give106ms/frame and are unsuitable for a throughput baseline. Exact argv/exit/capture times in `window/live/run.json`, log `window/live/play.log`. All test processes finished.


## 2026-10-03 20:54 — shared device and boot window inputs

Shared901b73db9 introduces owning GraphicsDevice independently of world/cache loading. PlatformVideo starts video/display queries and supplies Vulkan extensions before native window creation. Renderer can borrow that same RenderDevice, retaining its own command pool while the external owner retains instance/device/queue lifetime. Destruction of a sibling borrowed context leaves real GPU-buffer compute and presentation usable. Device/buffer test27cases/9,450,837words0 and X11 window566,784RGBbytes0 remain validation-clean.

Native12-frame current/prior Peter/Miles renderer over the shared device passes; all12 PNGs byte-identical to prior owned-device rolled test. Viewed `native-scene/shared-device/sheet.jpg`: both heroes crouch/raise one arm over sunny/dusk roof, with city and hero rotating together in supplied-up views. No traversal acceptance. Log `native-scene/shared-device.log`.

Shared3e35e9fb1 window service additionally supplies real default cursor, visibility/capture/focus state, mouse positions/warp, client/screen coordinates, SDL scancode state and caller-decoded RGBA icon copy. Boot retains native class/icon asset ownership, Win32 key/DPI/message conversion and ShowCursor count. Independent X11 checks use actual server key presses/releases, pointer queries, XTranslateCoordinates and the window's ARGB icon property after caller data is cleared. All pass with clean Vulkan validation. Six actual presented images remain exact; viewed `window/complete/sheet.png`: colour fields and white UI, no character. `window/complete.log`.

Fresh dev/swing-ray-position contains12,197 render_world calls. All16 checked material/world configuration floats match native reflection defaults in every call (195,152 words0), including exact gloss bit patterns. All world outputs readable. The216 absent view/atmo dumps are actual null pointers in their ctx, with null shadow/cloud/light/probe/wind too, not missing source data. Full recorded writer replay still needs frameIndex/fastSSR and nonnull nested scene inputs. `world/settings-audit.json`; no full-replay claim.

Warm CPU profile901b73db9:300 live frames/hero, final6seconds of Miles main thread separated from startup/driver compiler threads. Bound::HostBuffer3.99% inclusive and destructor4.71%; pipeline key-map comparator6.67% self plus key-vector construction2.57% inclusive. Full48MB profile includes startup and must not be described as warm-only. `native-scene/profile/{cpu.data,warm-main.txt,run.log}`. Next change: recycle host/descriptor buffers only after Recorded's frame fence retires them, with allocation counters and existing pixel/fence tests. No pool implementation or speed claim yet.


## 2026-10-03 21:19 — fence-safe transient buffer reuse

Shared39282e6a5 recycles uniform, descriptor and temporary host-visible coherent buffers only when their Bound/Recorded owner is released after GPU completion. Allocations stay mapped, are keyed by power-of-two capacity and usage, and have their entire capacity cleared before reuse. The128MiB free-pool budget counts physical allocation bytes. External device and recorded-frame lifetimes remain caller-owned. NativeBufferAllocations exposes actual driver allocation counts; steady measured frames require zero.

TSE_VALIDATION=1 native renderer:12 current/prior Peter/Miles frames, present/readback, resize and hero replacement PASS; Vulkan clean. All12 PNGs byte-identical to shared-device reference at the same invocation (benchmark disabled). Viewed `data/scratch/engine-render/native-scene/buffer-pool-reference/sheet.jpg`: both heroes crouch/raise one arm above sunny/dusk roofs, city and character roll together. The first comparison incorrectly inserted33 Peter live frames before Miles, changing exposure/history; the matching invocation resolves every difference. Both logs and comparison JSON retained. This is diagnostic render evidence, no Feel claim.

Shared targeted GPU regressions4/4 PASS: skin arithmetic6/6; queue/indirect2,285,482 checks0; resident lighting119cases/23,396,352words0; hero indexed/resident and multipart24meshes/884,736words0. `native-scene/buffer-pool-regression.log`, detailed CTest output copied beside it. CPU outputs and resident batch lifetime paths remain exact.

Completed-GPU rooftop benchmark without validation:300 live1280x720 frames/hero, three warmups excluded, GPU idle before/after interval, actual one-scene/one-AO sample. Peter5.93ms/frame, Miles6.76ms/frame, warm driver allocations/pipeline builds/texture uploads all0. `native-scene/buffer-pool-performance.log`. Previous profiled300-frame Miles run35.67ms included perf instrumentation and concurrent work; these are observed renderer timings, not an isolated ratio or gameplay/Feel acceptance. First-suit setup remains2.5–2.7s. Next: marshal boot worker platform requests to UI without entering guest scheduler locks.


## 2026-10-03 21:36 — UI marshalling for native graphics worker

Shared29138f14e PlatformExecutor binds to the caller’s UI thread. Worker invoke() queues a synchronous request; pump() executes one request without acquiring any guest scheduler lock or dispatching a guest WndProc. Result storage and exceptions become visible before invoke returns. Owner reentry executes immediately. close() rejects new requests, wakes pending workers with an exception and allows an already-running operation to complete. Caller must stop/join workers before destroying the executor. SDL event conversion remains separate; Game/boot owns pumping and native message handling.

platform_executor_test:2048 ordered requests from4 concurrent workers, synchronous results, exception type/message, owner/reentry guards, pending cancellation and concurrent close during an active operation PASS. Published platform_window_test additionally creates, queries and destroys an actual second SDL Vulkan window through worker requests while the UI pumps; original window survives. Shared Linux/Windows headcheck PASS. Existing X11 input/icon/focus tests and6 actual displayed frames pass566,784RGBbytes0 with clean Vulkan validation. All6 PNGs byte-identical to previous complete window check. Viewed `data/scratch/engine-render/window/worker/sheet.png`: colour fields and white UI; no character. `window/{executor,worker}.log`. Native graphics worker owns the guest turn during its request; boot runs off UI and the host/UI pumps independently. Boot/window-class/resource integration remains ambient-owned and has not returned.


## 2026-10-03 21:46 — native upload queue and GPU completion

Shared5014b6d52 `tse/gpu_queue.h` supplies actual DIRECT/COMPUTE queue descriptors measured in native init ({0/2,0,0,1}), buffer command lists, close/reset/execute and monotonic GPU timeline fences. Both logical queues currently use the device’s queue0; external callers, including Renderer, serialize submissions. GPU buffer-copy commands use their real aligned interior offsets and explicit transfer/host/shader memory dependencies. Submitted command pools and timeline storage remain owned by the queue until completion, even after client interfaces are released. Reset/resubmission of a busy list fails. Device and referenced buffer resources must outlive pending work.

This implements the measured native upload consumers1e88efa/1e7ef21 (ExecuteCommandLists+Signal of increasing counters), not all D3D12. COM identity, native command-allocator/list methods, resource-state decoding and guest event scheduling stay boot-owned. CPU signals, repeated/nonincreasing fence signals, cross-queue waits and other command methods are explicit gaps. A GPU waiter must not call unsynchronized boot hostSetEvent from an external thread; native pending event registrations need processing during guest-owned scheduler turns.

Published GPU tests2/2 PASS with Vulkan validation:64 real DIRECT/COMPUTE uploads,1,048,396 words0, nonzero buffer offsets, completion values/timeouts, close/reset contracts and client release. A real host-signalled Vulkan timeline gate deterministically holds GPU work: completedValue stays at initial value, zero-time wait fails and busy reset/resubmission rejects; releasing the gate allows actual completion. Buffer BDA test remains27cases/9,450,837words0, nested maps and native4MiB coverage retained. `data/scratch/engine-render/buffer/queue{,-detail}.log`. Native12-frame current/prior pose renderer also passes, all12 PNGs byte-identical to buffer-pool-reference, Vulkan clean. Viewed `native-scene/queue/sheet.jpg`:Peter/Miles crouch/raise arm over sunny/dusk roof, rolled views intact. No boot return, native command-list COM adapter, full-catalogue or Feel claim.


## 2026-10-03 21:59 — native buffer upload barriers and byte copies

Sharedb0a042506 adds bufferBarrier(resource,before,after,subresource,flags) for the native32B type0 transition records at1e88e31/1e88ec2. It records real VkBufferMemoryBarrier2 over the logical resource's aligned interior range, mapping COMMON, UAV, COPY_DEST and supported combined buffer reads. Flags0 and all-subresources/buffer0 are supported; split barriers, textures and other states fail explicitly. Native resource-state and object ownership remain the boot adapter's responsibility. Buffer barriers carry no image-layout state.

Shareda8eff338c removes an unnecessary four-byte copy alignment restriction after checking the installed Vulkan validusage registry. CopyBufferRegion is a byte-range operation. GPU queue test now checks64 odd-byte source/destination copies with131,072 surrounding bytes0,256 native transitions across64 uploads/1,048,396 words0, plus retained held-GPU completion/reset/client-release contracts. Existing real-buffer BDA27cases/9,450,837words0 passes. Tests2/2 PASS, Vulkan validation clean; Linux/Windows headcheck PASS. Logs `data/scratch/engine-render/buffer/barriers{,-detail}.log`. Native COM allocator/list/fence event adaptation remains ambient-owned; no integrated upload or boot-return claim.

Sharedb84825e44 ports procedural bounds packing2b59d90 through existing portable roundf/CVTT/ceil SIMD helpers. Whole original native outputs match1,600,000 checks across normal/FTZ modes and random/special centres/extents/scales. Static asset-subset3,200,240 checks0 remains. `world/procedural-bounds.log`. Procedural tube GPU subset2b17040 is queued for its whole-job oracle; actual web rendering and instance placement remain pending.


## 2026-10-03 22:24 — procedural web records and installed material draw

Sharedf56a0c793 whole native tube builder/job oracle passes20,000 ropes/19,976 built,319,616 GPU subset words plus geometry and664,502 knots0. Procedural2b17040 uses placed stream offsets, independently ported UV exponent nibbles and2b59d90 bounds. Native4/6 vertex modes, position scale and binary16 bias order are retained. Shared30cf44dc5 exposes existing ledge/model SetHeader2cf5bd0 after lead's narrow transfer:400,000 native calls/78,000,000 header/dirty-bit checks0 across special/random/FTZ matrices; native192B header preservation and dirty registry neighbours are checked. Existing scene init128M bytes/object12.8M words and95 installed model headers0 remain. No curve/hunter behavior changed. Logs world/{tube-subset,tube-placement}.log.

Packed procedural Msm2Mesh uses native vertex16V/colour8V/secondUV4V/index2I layout and aligned allocation. The first shared packing run failed39,952 words: my record swapped colour and UV references while all defined raw bytes matched. Shared2542b5073 correction passes the entire20,000-rope oracle:19,976 built/319,616 subset words/663,486 native-address-seeded knots0 plus all defined managed-buffer bytes. Earlier failure remains in tube-packing.log; corrected tube-packing-fixed{-detail}.log. Registry id3ffff is unallocated at the isolated job boundary; the independent draw owns subset0, and only those id bits are normalized in comparison. This is the native first-frame layout, with no previous spline stream; no motion-history claim.

Sharedfebdeb6a3 GpuCommandList::inFlight() reads actual pending binary VkFence status without changing the list. The real host-timeline GPU gate holds the queue busy: repeated query reports pending, reset rejects, completion releases it and query reports idle. Existing native queue/barrier/byte-copy guards retained; validation clean. buffer/inflight.log. Ambient owns allocator generations, COM identity and HRESULT adaptation.

Installed core and knot materials share gbl_webline_spline_core.materialgraph, with GBufferPs8/GBufferVs10. The actual PS requires g_FrameBuffer t32 and native material textures; refraction input remains explicit, no white substitute graph. Msm2MaterialLoader shares the existing suit graph cache; DrawGpu shares material/texture/descriptor residency. Shared5323c8aea msm2_web_test passes six first/static procedural draws:13,271,040 colour/depth words0 against independently expanded triangles,1,900–2,269 covered pixels/frame, native linear depth agrees with real reversed-Z camera projection. Persistent batch has no in-frame texture uploads/readbacks and one submission. Existing msm2_hero_test passes, Vulkan validation clean. Viewed world/web-draw/sheet.jpg: white curved and linear tubes on a dark field, no character. This checks materials on tube geometry, not actual knot instances or gameplay webs. Logs world/web-draw.log and material-residency-regression{-detail}.log.

Shared8cef3e6c3 NativeCharacter::webs / NativeWeb snapshot and persistent scene-core integration pass the12-frame Peter/Miles renderer: native points/radius/tile/mode enter the existing G-buffer/lighting/shadow/composite batch, current scene HDR supplies refraction, pooled host buffers are retained through the frame fence. Lead owns actual per-simulation hand locators/rope update and Game feed. Rebuilt-spline previous geometry, knot placement/draw, cone instances and exact final-frame refraction history remain open. No Feel acceptance or full-set verification claim.

Runtime web-core test uses actual installed InnerRadius/TileDistance with four controlled MSM2-world points, one core on frames0..4 and an empty release on5. Both native suits draw10/13 meshes; live1scene/1AO, snapshot8/32, warm pipeline/texture/buffer driver allocations0 and resize/hero replacement pass. Vulkan validation is clean. Independently repeated no-web scene has zero differing RGB pixels on both released frames; active frames differ and the viewed Peter0 difference isolates the curved tube above the hero. Viewed12-frame `data/scratch/engine-render/native-scene/web-core/sheet.jpg`: Peter/Miles crouch/raise an arm above sunny/dusk rooftops, thin white core above them, rolled views preserved. Logs web-core{,-base}.log and web-core/pixels.json. This is controlled scene geometry, not the live Game producer, native prior-spline history, knot/cone instances or Feel acceptance. NativeWeb API handed to lead for actual simulation snapshots.

## 2026-10-03 23:34 — suit ownership, retained ropes and native projection

Shared e775fcf10 consumes simulation-owned `pose::SuitPose::Part(i).Current()/Previous()` in native model order, then applies the model's actual inverse bind. NativeCharacter requires this SuitPose and checks source AssetId, part paths and count. Renderer-owned source Rig, SkinBinding and pose history are removed. Lead owns per-simulation production, hero/suit reset, actual gravity/wind/controller inputs and Game provenance. The default12-frame renderer retains all twelve web-core PNGs byte for byte,10/13 suit meshes, clean validation, warm pipeline/texture/buffer allocations0. Viewed `native-scene/suit-pose/sheet.jpg`: raised-arm crouch and thin core above sunny/dusk roofs. The Arachnight/classic-Miles12-frame check passes15/13 meshes, resize and hero swap, with installed PhysicsConfig and native ModelsPlaced gravity only. Viewed `native-scene/suit-cloth/sheet.jpg` and Peter4: hooded Peter's folded cape follows the raised arm; Miles wears his classic suit. No runtime wind/controller or Feel claim. Lead's later Game producer is separate evidence.

Shared4c2ed9775 ports native retained spline controls, ready-mesh CRC and previous-position packing. The old spline is fit using the current mode and sampled on the new ring grid/current radius, with native unclamped parameter accumulation and {1,1,1} previous up. Quantization scale retains the larger old/new range. Native previous positions are duplicate four-i16 records; their subset address refers to the full managed buffer. Full original20k-chain oracle on790a41d9b:19,965 first meshes/319,440 subset words,19,953 rebuilds/319,248 words and7,672,867,180 defined GPU bytes0; bound previous-buffer range checked. Native seed-dependent knot count varies with executable-address layout. Logs `world/tube-history{,-binding}.log`.

Shared790a41d9b retains renderer rope geometry by real handle/generation, clears it on release or source AssetId replacement, and reuses the mesh only when the native CRC matches. GPU bytes remain fence-owned through the existing pool. Current/prior object matrices use their respective native tube centres. The12-frame test asserts actual rebuild/reuse/prior/release counts, including an unchanged-key frame and source-hero replacement: PASS, Vulkan clean, zero warm driver allocations. Viewed `native-scene/web-history/sheet.jpg`: both heroes hold raised-arm crouches over sunny/dusk rolled roofs, thin core visible until release. History advances on draw preparation, not on hidden simulation steps; final-frame refraction history and temporal reprojection remain open.

The new independent motion check first failed because I decoded the R32G32_SFLOAT target as binary16 (`world/web-history.log`). Correcting the reader exposed a real bridge error: native clip matrices had Vulkan-flipped Y, while native PS motion/refraction still assumed upward clip Y (`world/web-history-fixed.log`). Sharedc767cf78e retains native clip Y and uses a negative-height Vulkan viewport for native graph draws. Six independently reconstructed world/depth projections cover stationary/prior-translated geometry and prior camera translation, direction, roll and FOV. Motion error is0.00167–0.00214pixel, below the unchanged0.06pixel packed-position bound;13,271,040 indexed/independently expanded/resident target words0. No in-frame upload/readback, validation clean. Viewed `world/web-native-projection/sheet.jpg`: alternating curved/linear white tubes on a dark field. All twelve scene PNGs are byte-identical to790a41d9b; viewed `native-scene/native-projection/sheet.jpg`: raised-arm crouches/thin webs in the same sunny/dusk rolled views. Cache/lifetime counters still pass. Independent scene geometry/environment checks pass32 views/68,986 visible points,196,560 half channels within one native step,1,836 mask words0. Logs `native-projection{,-scene}.log` and `native-projection/pixels.json`. No traversal/Feel claim.

## 2026-10-03 23:34 — actual confinement and knot prerequisites

Shared126ff673d exposes optional client-coordinate PlatformWindow mouse rectangles through actual SDL confinement, with nullopt release; boot owns global Win32 RECT conversion and guest callbacks. The X11 test generates real relative motion against the server barrier, proves it cannot escape, releases it and proves motion resumes. Empty rectangles reject. Six presented frames remain566,784 RGB bytes0, existing cursor/focus/capture/coordinates/keyboard/copied-icon checks pass, Vulkan clean. Viewed `window/confinement/sheet.png`: coloured fields and white UI boxes, no character. `window/confinement.log`. UI-only thread marshalling is unchanged.

After anim-blend/lead narrow ownership ACKs, assets::Model retains header283d0383 sphere+20/half+30 and ledge::SetHeaderClassified exposes the native2cf5cb0 writer. Shared126ff673d:102 installed suit/cone/knot models,918 original placed-header fields0;400k classified calls/78M whole-header and dirty-registry checks0. Original general placement,128M initialization bytes and12.8M GPU words still pass across both FTZ/DAZ modes. Shared1957fd109 extends native knot generation with its actual six-plane frustum test and template dither remainder; the original adds the model centre to the spline position without rotating it. Whole20k original chains emit330,859 model/transform/dither matches0;400k special/random native frustum returns0. Changed inputs retain19,955 prior rebuilds/7,596,444,060 defined GPU bytes0. Logs `world/{classified-model-bounds,knot-cull,knot-frustum-objects}.log`. Actual knot model placement/batching and cones remain open.


## 2026-10-04 00:04 — installed knot models and keyboard mapping

- Shared1aabd5a79818a3f994b922e26d8365a00c27b805: native ModelInstanceData constructor2b122f0 now checked over200k controlled/random templates,64M complete bytes0. Original2b19ac0 rigid placement followed by2b18450 packing matches6.4M GPU words; only external instance storage and registry notification are stubbed. All numeric placement/model-flag mapping/halves/dither run original code. Installed102 model headers1122 fields0, including header flags and scene kind. Classified78M/frustum400k checks0 retained. First test omitted original CRT294fa0 identity initialization: world/rigid-objects.log retains2.2M template mismatches; corrected world/rigid-objects-initialized.log PASS, port unchanged.
- NativeWebKnots retains actual Rope878/87c..89c/8a0 plus explicit installed KnotListConfig AssetId. Zero count remains absent; unknown/nonmatching list is rejected. Renderer uses the actual stable320B tube-instance address modulo65535, checked native knot generator/cull/dither, model bounds and GPU source records. Static model/index/material/texture buffers remain resident and share the frame fence. Actual Game manager still has listcount0; lead producer preserves it. No positive live Game knot claim.
- Twelve Peter/Miles --knots scene frames:10/13 suit meshes, core+5–14 installed knots on active frames,0 on release; retained core cache/prior/resize/hero replacement PASS. Warm/resize shader pipelines and texture uploads0; validation clean. Viewed native-scene/knots-checked/sheet.jpg: raised-arm crouches above sunny/dusk roofs, rolled views, thin knotted web. Failed first scene test used zero near/far in the new frustum bridge; native-scene/knots.log retains it. Fixed bridge uses scene near0.25/far10000.
- Independent installed-model GPU check: all7 actual LOD0 knot models compare indexed/resident against separately expanded native packed triangles, plus6 core/history cases.28,753,920 target words0;1400–16098 covered pixels per knot, no in-batch image upload/readback/extra submission; Vulkan clean. Viewed world/knots-draw/sheet.jpg: three loose white ring forms and four compact knots on a dark field. Log world/knots-draw.log. Diagnostic only, no traversal/Feel acceptance.
- Shared11f8472d0e168e534e1c8da9cfdcf21a40815863 actual keyboard backend: PlatformVideo::keycode(scancode,mods,keyEvent) and KeymapChanged expose SDL mapping. Private X11 server A→q→A mapping mutation/restoration and shifted-key lookup/event proof pass; real key down/up retained. Six presented frames566784RGB0, Vulkan clean. Viewed window/keymap/sheet.png: colour fields/white UI, no character. Native HKL/Win32 mapping remains boot-owned.
- Next: installed cone draw from actual ordered current/prior model-space joints and actor matrices. WebRopes Splat/ConeCalls live model/query producer is absent; no inferred endpoint pose. Final refraction history, special suit lists/materials, forward/fur/hair and hero shadow casting remain open.


## 2026-10-04 01:25 — cone source, lifetime and Uber lighting frontier

Shared ef7e957b5 requires an actual 320-byte SceneObject on NativeWebCone; its first64 bytes must match the supplied actor matrix. The renderer copies the source and packs native model flags without manufacturing colour/fade/activation fields. Current/prior model-order joints are mandatory. Static cone geometry/materials are shared while every instance owns resident current/prior GPU skin streams retained through the frame fence. Absent handle/generation releases the cache independently of the rope. GPU fences reset only immediately before queue submission; all source validation precedes rope/cone history changes. Earlier failed history ordering remains in native-scene/cones.log.

Twelve Peter/Miles frames pass asset/prior/duplicate/object/world negative guards, retry after each rejected source, 1→2→1→0 controlled cone instances, resize and hero replacement. Two actual host-timeline GPU gates hold draw and release before completing their frame fences; both pass. Warm/resize pipelines and texture uploads stay zero; no allocation/performance claim for this fixture. Viewed native-scene/cone-snapshots/sheet.jpg: both crouch/raise an arm above sunny/dusk rolled roofs with dark cone fans beside their heads. Diagnostic appearance failure, no live producer or Feel claim. Logs native-scene/cone-snapshots.log.

Native skin18 cases/Peter+Apunk+cone all GPU arithmetic exact, independent blend within its existing0.5-quantization bound; the cone has27002 vertices,845 native clusters,9 joints (world/cone-skin.log). Shared56e9af3cd six cone poses plus6 core and7 knot draws compare indexed/resident against independently expanded native geometry:42,024,960 target words0, clean Vulkan. Covered cone pixels43,396–59,998 are all lightable kind6 (Uber). The scene previously dispatched only kinds0..5, directly accounting for the missing cone lighting. world/cone-flags.log. No shader colour substitute.

Graph compute selection follows native2aeffaf..2af0086 tags2427efc4/6b98165f/3974047d and its24-byte descriptor. The cone graph hash1733eef1 is absent from the optional global specialized table and uses its embedded IGSH DXIL. Shared814f1c5bc compares all75052 independently extracted cone DXIL bytes0 and translates them. Original Uber programs now drive four32-bit shader masks per tile, eight append queues/counters per batch, t52 material lookup, 48-byte b2 and per-graph compute. FinalHDR u6 is separate from diffuse u0; the subsequent native SSS queue uses mask0x42. No completed lighting/appearance verdict yet.

Shared2ecbc6762 queue compares2,311,082 independent CPU flags/packed append words0 but Vulkan reported missing StorageTexelBufferArrayDynamicIndexing. Shared e6236ae56 enables it: same queue checks pass with clean validation. Full-frame34 baseline Skin/Subsurface cases remain exact; first generic Uber random fixture stopped with deviceLost. Build's random bitstream only defines Skin fields, so the fixture now uses complete installed cone MaterialGpu layouts for Uber. That authored run also stopped. The actual deviceLoss cause was a descriptor collision: Bind retained the SSS t52 texture while appending Uber lookup t52. Later texture descriptor write overwrote the buffer. Shared552889da0 replaces the native per-pass slot in runtime/reference and passes all102 cases/14,466,048 output words0 (baseline, generic Uber, mixed actual cone graph/missing material, Skin/Subsurface), clean validation. Failed logs remain in lighting/uber-frame*.log; passing lighting/uber-frame-bindings.log.

Actual paint shared648b1b6ad supplies RGB only to an actual one-shot SDL/Vulkan presenter; boot retains native brush/COLORREF/class and guest WndProc semantics. Six private-X11 brush fields/resize/release589824 RGB bytes0 plus six old UI frames566784RGB0, clean validation. Viewed window/paint/paint-sheet.png: black/blue/white/plum/green fields, no character. Shared814f1c5bc adds UI-only nonconsuming PlatformVideo::pumpEvents. Actual X11 key refresh, queued event retention and direct-worker rejection pass; all12 window/paint PNGs byte-identical,1,156,608 RGB bytes0, clean Vulkan. Viewed window/pump/sheet.jpg: colour fields/white UI and brush fields. Logs window/{paint,pump}.log.


Shared2ce99b881 rejects duplicate (set,binding,element) before creating a shader pipeline/submitting GPU work; different elements of a mutable descriptor array remain legal. Independent Uber queue flags/128 mask bits/eight arrays/cropped bounds/empty reuse2,311,082 checks0 remain validation-clean with the ambiguous texture+buffer negative guard. The first guarded scene exposed existing graph sampler overwrite: graph draws now explicitly replace their native sampler slots3:0..15/4:0 and per-draw CBV/SRV records, retaining the former last-write values. Original failures remain in native-scene/cone-lit.log.

Sharedb0e13bba5 persistent native scene passes12 Peter/Miles frames/10 and13 suit meshes,3 or6 cone meshes, required source negative guards, rope/knot/cone prior/reuse/release/resize/hero replacement, both held-GPU draw/release gates and clean validation. Warm/resize native pipelines and static texture uploads remain zero. Viewed native-scene/cone-lit-checked/sheet.jpg: raised-arm crouches above sunny/dusk rolled roofs; white sunny and pink dusk cone fans replace the black forms. This is actual installed BRDF/lighting with controlled poses/source objects, not a live cone producer/reference match or Feel claim. The same shader graph serves native rope core/knots.

Program catalogue on shared2ce99b881 reads264 looks/2287 materials/501 graphs and translates+caches2004 original graph programs. Eight graphless fur materials remain unsupported. No complete-catalogue draw claim. Logs programs/uber-catalogue.log. Independent embedded cone compute75052 bytes0/translation retained. Completed300-frame1280x720 b0e warm-cost measurement, validation disabled: Peter6.95ms/frame, Miles7.87ms/frame, three warmups excluded; one scene/oneAO sample, zero warm native pipelines/texture uploads/driver buffers. Static rooftop/pose diagnostic with CPU pose and completed GPU included, no Game/controller/whole-city throughput claim. native-scene/uber-performance.log.

## 2026-10-04 02:14 — checked shader identities and warm lookup cost

The original full-SPIR-V pipeline key lookup took11.57% self in the b0e warm main-thread profile. Shared445a40006 replaced those large keys with program IDs: a byte hash selected buckets, but owned complete shader equality defined identity. Same-address/same-size executable mutation, restoration and an equal copy at another address passed independent GPU pixels and pipeline-build counters. All12 controlled cone PNGs matched the pre-ID b0e run exactly. Its first300-frame timing was slower (Peter8.40/Miles9.15ms); the fresh445a profile showed full-byte hashing9.32% self, so this intermediate result was not reported as a speed gain. Logs native-scene/content-{key,performance,profile}.

Shared44c7b1831 now uses a bounded word sample only to choose the bucket, then checks the entire owned shader before reusing an ID. The queue fixture deliberately changes an operand outside that sample, producing a same-bucket shader collision with different executable output; mutation→restore→equal-copy pixels and1/1/0/0 pipeline builds pass. No pointer/hash-only identity. Queue2,311,082 independent flags/append/indirect checks0 and102 complete lighting cases/14,466,048 words0 remain validation-clean. Twelve Peter/Miles frames retain source-negative guards, prior/release/resize/hero replacement and both held-GPU draw/release gates; all12 PNGs byte-identical to b0e, warm/resize native pipelines and texture uploads0. Viewed native-scene/sampled-key/sheet.jpg: both raised-arm crouches above sunny/dusk rolled roofs, with white/pink controlled cone fans. No live cone producer, reference or Feel claim.

Adjacent alternating500-completed-frame1280x720 runs, validation disabled, include native CPU pose and GPU completion, exclude three warmups and retain one scene/oneAO sample with no warm driver allocations: full-byte hash Peter6.04/6.04ms, Miles6.78/6.83ms; bounded sample Peter6.00/5.99ms, Miles6.80/6.72ms. These small frame-time differences do not establish a throughput improvement. A fresh six-second sampled-profile main-thread slice reports programId0.22% self and residual unrelated std::_Hash_bytes0.09%, eliminating the former9.32% full-shader hash cost. Other scene/GPU costs still set completed-frame time. Evidence native-scene/sampled-key/{queue,frame,scene,timing0..3}.log,pixels.json and sampled-profile/warm-main.txt. No Game/controller/whole-city performance claim.

## 2026-10-04 02:37 — native material shadow selection and queued key provenance

Shared800749265 passes the whole original material-shadow entry2ae8830 with its original2ae8150/2ae7ef0/2ae80b0 helpers:200,000 randomized actual-layout pass arrays,3,000,000 packet/return/order checks,0 differences. The oracle adapts only terminal device bindings. It includes600,313 ordered resource/pipeline/pixel calls,139,776 pass-index clamps,32,120 debug27 overrides,150,153 displaced passes and3/3 missing/short/overflow source guards. Msm2ShadowPassGpu retains the native40-byte pipeline packet and opaque pixel state; source pass records and t32/t33 views remain real caller-owned inputs. Native2c64e90 establishes the packet as VS/HS/DS/GS, then IA input-layout index and primitive topology (4 triangle list,35 three-control-point patch), not a geometry-shader requirement. No GPU shadow casting or runtime pass placement claim. Evidence shadow/native-caster/{build.txt,oracle.log,oracle.rc,pipeline-submit.asm,graph-program-placement.asm}.

Shared992ba28d9 preserves optional original X11 keyboard-event metadata across SDL queue delays. SDL3.4.16 X11_GetEventTimestamp returns processing-time SDL ticks rather than the original server timestamp; WindowEvent.timestampNs remains that SDL value. A UI-owned native-event hook and enqueue correlation retain actual XKeyEvent.time/x_root/y_root in WindowEvent.native with explicit X11ServerMilliseconds clock provenance. Synthetic keys, worker posts, focus events and unsupported backends remain unavailable; no later cursor query supplies their point. The independent second X11 connection observes the same actual key, then two later warps occur before pumping/consuming. Native time/root point match exactly, synthetic/worker/focus negatives pass. The complete real-window suite retains1,156,608 RGB comparisons0 and all12 PNGs byte-identical to the prior pump test, clean Vulkan. Viewed window/native-event/sheet.jpg: six colour fields with white UI and six solid brush fills, no character. Native clock conversion, Win32 sent/posted policy, guest callbacks and boot return remain ambient-owned and open. Evidence window/native-event/{build.txt,check.log,pixels.json,sheet.jpg}.


## 2026-10-04 03:44 — native suit shadow atlas and indexed graph programs

Shared5810a111b /05e5a7e30 reads all indexed graph passes and native availability DWORD+12, with last-pass clamp. Actual catalogue264 looks/2287 materials/501 graphs/525 passes translates+caches2126 programs,26 authored shadow VS/PS,0 displaced passes; eight graphless fur materials stay unsupported. Original2af0380 hull selection executes installed static initialization and actual lookup table:200k/1M retained-state/order checks0, including50127 no-write and16646 missing-program cases. The first native descriptor fixture used seven arguments for six-argument2cae2b0; corrected test ABI only, failed logs retained in shadow/graph-programs. Existing original2ae8830 material pass oracle3M0 retained. These establish source/selection, not the complete native GPU graph-placement scheduler.

Native shadow VS uses authored slot13, or installed VS_CustomMaterialMulti/LS_CustomMaterialMulti according to original2aef9b8..9e8; PS/DS stay absent when their actual availability is zero. Graph defaults are original DXIL translated through the existing cache. MatDrawCB/actual material/object/subset/current-prior GPU streams are shared with the colour path. Native projection bridge replaces only current/prior clip matrices, preserving eye origins and other viewport metadata;1,520,000 independent exact projection/unchanged-word checks0. GTA/world reconstruction589824 checks retains max0.000060 pixels/0.000558 metres.

Shared93bf03370 six native body poses: actual default shadow VS and G-buffer VS at the same positive atlas viewport give identical D32 words. Indexed resident caster vs independently expanded CPU-posed native triangles589824 depth words0. Opposite-sign viewports produce206–308 differing samples/1–6ULP and identical coverage; the original failure remains in shadow/native-depth/check-fixed.log. No numeric tolerance was added. The old occlusion fixture then returned FAIL solely because the top-half mask leaves243 visible pixels below an arbitrary1000 threshold; all reference colour/depth words were exact. Occlusion now requires nonempty visible AND hidden reference coverage, preserving all pixel comparisons. Six conventional/reversed masks, actual GTA cameras46572 depth checks and multipart884736 words0 all pass. Viewed shadow/checked/geometry-sheet.jpg: deliberately inverted standalone fixture bind/charge pose, partial masking and real GTA-camera views; not a gameplay video.

Borrowed D32 atlas service uses LOAD/store, nullable fragment stage, bounded dynamic region, exact pipeline-state identity and frame-fence retention. Six independent atlas/guard/overlap/reverse/negative-viewport frames225234 exact depth checks0;10 pre-GPU guards include nonfinite bias. Real hardware bias0.25/0.250029802/0.250059605 increases then restores,187695 uniform/restored sample checks; no driver-specific numeric bias formula is assumed. Existing GTA/native shadow receiver284256 packed words0. GPU validation clean and no in-batch uploads/readbacks/submissions. Viewed shadow/integrated/geometry-atlas-sheet.jpg shows depth bands and overlap guards. Full core/knot/cone regression after MainPaint/MainColor resident views42,024,960 target words0; viewed web-sheet.jpg white curves, authored knots and cropped white cone legs.

Persistent renderer now skins the suit once, records four original native suit caster passes into the existing GTA atlas, then reuses the same current/prior resident skin in all colour samples. GTA cascade matrices and existing1000constant/2slope,LESS_OR_EQUAL policy remain the atlas owner. Displacement/DS and unavailable t32/t33 requirements reject before fence reset; no substituted shader or resource. Caster descriptor/uniform resources remain in FrameSlot.nativeRecorded until its fence. Twelve Peter/Miles frames40/52 native shadow draws,source/prior/rope/knot/cone/cache/resize/hero-swap/two held-GPU gates PASS; warm pipelines/textures0 and Vulkan clean. Viewed shadow/checked/scene-sheet.jpg: both raised-arm crouches above sunny/dusk rolled roofs, lit white/pink controlled cone fans. Diagnostic only, no Feel/reference acceptance or full-catalogue draw claim. Completed-frame300-run timing is separate under shadow/performance; do not infer a throughput gain from these checks.


## 2026-10-04 03:53 — actual current platform clock

Sharedc2c896ea7 adds PlatformVideo::nativeClock() returning optional WindowClockSample{clock,timestampMs}. X11 queries a real PropertyNotify timestamp through an owned separate connection and unmapped InputOnly query window; it works before an SDL application window exists and consumes no SDL/native application event. The same uint32 server domain/wrap is preserved as captured XKeyEvent.time. No interpolation/frame tick/SDL timestamp substitution. Unsupported backends explicitly return unavailable. Xlib symbols load only inside the Linux vk backend; no mandatory Xlib dependency elsewhere. Direct worker calls reject; PlatformExecutor marshals the actual operation to the UI owner. Last video owner releases the server connection.

Independent second-X11-connection requests bracket27 actual current-clock samples, including pre-window; clock advances26ms, retained multiple video owners and direct-worker/UI-marshalling contracts pass. Actual queued key time and current clock share the same domain; delayed queue/pointer proof remains exact. Complete private-X11 platform_window_test passes1,156,608 RGB bytes0, all12 PNGs byte-identical to prior native-event baseline and clean Vulkan. Viewed window/server-clock/sheet.jpg: six colour fields/white UI and six solid brush fills; no character. Ambient owns native TimeGetTime/MSG conversion and posted-source lifecycle; no native clock conversion or boot-return claim from this backend proof.

The initial shadow performance/profile launcher set TSE_VALIDATION=0, but vk.cpp enables the validation layer on variable presence. Thus reported12.52/13.87ms and lock-heavy profile are validation-enabled, incomparable with earlier unvalidated~6/~6.8; logs retained under shadow/{performance,profile}. Corrected launchers explicitly remove the variable under shadow/{performance-novalidation,profile-novalidation}. No performance-regression or descriptor-optimization claim until those complete.

Corrected shared93bf03370 UNSET-validation300 completed1280x720 frames: Peter6.72ms/Miles7.79ms, actual CPU pose +completedGPU, three warmups excluded,1scene/1AO and four suit cascades. Warm native pipeline/texture/driver-buffer allocations0. This adds about0.7/1.0ms against the prior nearby~6.0/~6.8 runs; not a throughput gain or whole-city/live Game guarantee. Fresh six-second unvalidated profile has no validation-layer frames or rwlock hotspot; descriptor-write0.51% self and layout0.77%, so the proposed descriptor/pool rewrite was not made. Larger current CPU costs are Renderer/Occlusion/world visibility. Exact logs shadow/{performance-novalidation,profile-novalidation}. Both jobs finished.


## 2026-10-04 04:25 — fur batch and actual shell instance draw

Shared46584cb0c extends Programs::Draw with actual instance count and first instance for both indexed and nonindexed Vulkan draws. Dynamic counts do not enter the shader pipeline key. Original complete batch2b08850 executes unchanged numeric/control flow with terminal device/program/texture/uniform services only:200,000 cases/3,800,001 exact model/material/count/VS/PS checks0. Native b4 writes32bytes,b2 writes only24bytes; its last8bytes remain supplied prior allocation contents. Raw binary32,subnormal,signed zero,infinities/NaNs and positive/fractional/invalid counts are retained. Unordered comparison also selects wind VS. Empty/negative batches emit no draw. No fur geometry/material fallback or runtime draw is added. Evidence fur/checked/{build.txt,fur.log,fur.rc}.

Actual original/portable numeric record helper uses placed nine authored words plus runtime wind strengths, original CVTTSS2SI64 and native SSE clamp/order. GPU instancing independently checks12 indexed/CPU/resident/nonindexed count0..3/base0..2/reverse-depth cases450,468 whole target depth words0; native gl_InstanceIndex changes shader-produced depth. Warm instance changes reuse pipelines. Existing atlas2252340,hardware-bias187695 and receiver2842560 checks retain clean Vulkan. Viewed six-band atlas-sheet.jpg:no character,guards/overlaps visible.

Persistent scene12 Peter/Miles current/prior/cache/release/resize/swap/two real held-GPU fences PASS,Vulkan clean. Initial comparison with shadow/checked knot images differed; same-build repeat also differed. Native knot RNG seed is actual tube instance address modulo65535 (vk_renderer.cpp1425), so separate process allocation addresses legitimately change authored knot placement/dither. No seed override was made. Controlled core+cone runs without knots on before10b6e8eec and after46584cb0c give all12 PNGs byte-identical. Viewed fur/checked/fixed-sheet.jpg:both heroes raised-arm crouches above sunny/dusk rolled rooftops,controlled lit cone fans and white core curve. Diagnostic,no Feel/reference promotion. Failed whole-knot preservation logs/difference.png retained.

Installed catalogue has8 graphless fur materials (MilesTheEnd hood variants,Peter/MilesFlyFresh fabric, MilesStreetwear hood). D9B12454=52bytes:original2ae6375 copies first9words then four DAT1-relative texture paths into material+58 owned0x50 fur parameters; runtime wind+24/+28 zero initially. Native2b08850 selects installed VS_ModelFurShellGBufferDeferred/Wind and PS_FurShellGBufferDeferred. Reader handed to anim-blend; no common-reader edits. Producer2b4961e within2b45460 resolves overrides and scale/view/distance LoD, writes draw layers/length+70/+74, then queues pass0x25. That original producer still needs port/oracle/runtime source ownership before any fur draw claim. Raw assembly/inventory/DXIL translations retained under fur/.


## 2026-10-04 04:48 — fur LoD, procedural layer map and full material creation

Shared6e081f914 checks200k original2b49710..498c9 producer numeric blocks with untouched native2c92540/2b4b370/2b597e0/2b596e0 helpers:400006 raw layer/length words0,including18182 forced-single-layer cases and exact installed settings defaults. Actual scalar view/actor/material/subset records and caller override are required by Msm2FurLodInput. Original reduction constants40155555/40555555 and layer ceil are preserved. First native SEGV2b497e2 came from fixture collector+10 missing its object-pointer indirection; corrected fixture. Initial manually decoded unit ratios were incorrect and corrected before any verification claim. Source/output logs fur/lod retained. No native scene collector/lifetime or live fur hosting claim.

Shared57189171e original2d9ebd9..2d9f01b generator/default group executes unchanged with actual307eba0/default RNG and307ec20 draws, installed UCRT memset/memcpy, and original live RNG restoration. Only allocation/texture/temporary-resource services adapted. Portable msm2FurLayerMap uses existing public anim::Xorshift128, private default state and original binary32 arithmetic; generates128x128x32 DXGI61/R8 layers and4mips in0xaa000 bytes. Four FTZ/DAZ modes2,785,296 byte+preserved-global-RNG checks0. The first fixture expected4created records but original emits furarray+four8x8defaults=5; corrected guard only, initialabort/GDB saved. Exact logs fur/texture/corrected.*,corrected-build.txt. No replacement authored image or per-frame GPU texture claim.

Shared691901dc9 material records200064/4,801,536words0; original2ae5dc0+2ae5160 creation and2ae7140 writer over all2290 installed materials x3settings=6870 cases/164880words0. All8 graphless fur materials now included:24 creations/240 authored+zero-wind words/96 original texture lookups. Native2ae35c0 default BRDF is used before authored override masks, instead of an absent graph's zero defaults. Fur initialization skips ready-graph processing as native;bit27 other specialized families still reject. Original four texture lookups execute with terminal service returning their native fallback handles; those handles are not read by MaterialGpu numeric packing and this is not texture-loader/GPU proof. Anim-blend's separate installed reader fingerprints cover72raw words/32actual paths/3102bytes. Native fur shader loading, raster/samplers/default resource binding, independent GPU draws, per-frame LoD+wind producer and fur shadow pass26 remain required. Exact logs fur/material/{build.txt,oracle.log,oracle.rc}. No runtime catalogue or Feel promotion.


## 2026-10-04 05:29 — native fur fixed states, authored samplers and Vulkan raster

Shared5794471fb executes original three state-creation loops2c8867f..2c888ec with only terminal device creators/debug services adapted:172 native creations across conservative-feature0/1,200k actual ordered fur draw selections/1,005,238 checks0. Blend0 disables blending and writes all channels. Raster indices0..3 preserve back/none culling and native front-CCW selector; depth0/12 uses GREATER_EQUAL and the optional native stencil EQUAL branch. The first fixture incorrectly treated overwritten root rbp+500 as a texture pointer rather than the mesh entry;249117 failures were retained, actual source corrected. Stencil source is entry+2e bit2/reference+37; runtime stencil targets remain unsupported, never silently ignored. Logs fur/state/corrected.*.

Shared60e55bb37 adds actual first32bytes of Texture4EDE3593, with short-section rejection and absent headers for generated textures. Independent Python DAT1 extraction covers32 installed fur textures/1024bytes FNV11c9af25c7acc2ec; assets test PASS, existing pixel/mip chains unchanged. Original header descriptor block2d984e5..2d98598 plus whole factory2d9ad70 executes200k cases across four FTZ/DAZ modes/2.6M raw words0. Native primary factory adds constant50 at52FD0F8 when resource class6/c9bit2 is set; native creation derives that bit from header19bit3 clear. This is primary creation proof, not final view-selected sampler/update proof. 9F95784 belongs to explicit later setter2da2970; no runtime bias/clamp was guessed. All9 original default samplers from2c884a0 also execute; state proof becomes1,005,355 words0. Initial native SEGV occurred because the artificial block CALL return occupied original factory caller home space; fixture now enters the original slice by JMP with an explicit continuation, untouched descriptor/factory code. Failed log/GDB retained in fur/sampler-raster.

Programs::Draw carries caller cull/front-face state in its immutable pipeline key. Shared e634e95c7 tests64 actual viewport-sign/index-winding/front/cull combinations against independent full coverage:4,804,992 colour+depth words0; four strict/inclusive conventional/reversed equal-depth cases300312 words0. Second pass restores every cached state with zero pipeline builds. Existing instance/atlas/bias/receiver checks remain exact; Vulkan validation clean. Persistent12 Peter/Miles current/prior pose scenes/core/cone/cache/release/resize/swap/two held GPU fences PASS and all12 PNGs byte-identical to fixed46584cb0c baseline. Viewed fur/sampler-raster/scene-sheet.jpg: raised-arm crouches over sunny/dusk rolled rooftops and white/pink cone fans. Atlas six-sheet shows guard/depth bands and inset rectangles, no hero. Diagnostic only; no traversal reference/Feel claim. Native fur resource/final-view bindings, runtime LoD/wind producer, full fur GPU draw and shadow pass26 remain open.


## 2026-10-04 05:45 — complete sampler fields on the GPU

Shared b7ee69716 preserves effective U/V/W addresses, minification/magnification/mip filters, bias, minimum/maximum LOD, border and explicit comparison enable in Programs sampler creation and its13-word immutable cache key. Existing aggregate callers retain their previous effective defaults. Device scalar limits and unsupported filter/address/compare/border enums reject before recording commands or creating resources; no native50 bias or unsupported custom border is silently clamped/substituted. msm2Sampler maps actual supplied13-word D3D records; minimum/maximum reduction, mirror-once and arbitrary custom borders remain explicit unsupported edges. No native final-view producer is inferred.

New shared msm2_sampler_test supplies one actual resident8x8x8 RGBA32 float volume/fourmips. It checks768 restored-state combinations of independent U/V/W wrap/mirror/clamp/border, nearest/linear filters and three standard float borders. Addressed texels and eight exact half-weight neighbours are computed independently from requested modes, rather than reading the converted sampler fields. Twelve implicit-derivative cases test actual sampler bias and LOD bounds with integer mip references. All780 cases/199680 exact channels0; restoring the full matrix rebuilds zero samplers and pipelines. Five bad-state requests fail before any submission/creation. Vulkan validation clean. Logs fur/sampler-gpu/{build.txt,sampler.log,sampler.rc}.

Persistent Peter/Miles12-frame current/prior pose,core/cone,resize/release/hero replacement/two held GPU fence regression passes; all12 PNGs byte-identical to e634e95c7 (sampler-gpu/scene-comparison.log), Vulkan clean. Viewed sampler-gpu/scene-sheet.jpg:raised-arm crouches above sunny/dusk rolled roofs with white/pink cone fans; samples-sheet.jpg has six nearest/linear brown colour grids,no hero. These are controlled diagnostics, not a Feel/reference verdict. Native final sampler view/update, per-frame fur LoD/wind inputs, fur GPU drawing and stencil/shadow pass26 remain open.


## 2026-10-04 06:20 — full texture sampler descriptors and stencil targets

Shared63d2f1f3e replaces the primary-only texture-header helper with one five-descriptor API. Original whole2d9ad70 returns the primary and all four quality variants; resource type/kind controls anisotropy halving, kind3's fixed2 value and disabled/point branches. Four FTZ/DAZ modes,200k original header/factory cases,13M raw descriptor words0; original batch/state/LoD/layer-map proofs retained. Logs fur/quality-samplers/{build.txt,test.log,test.rc}. This is creation proof, not final live view/streaming state.

Shared63ff10821 adds real retained D32_SFLOAT_S8_UINT images, with separate depth sampling and combined attachment views. Native depth12's KEEP/EQUAL/masks255/reference is explicit pipeline state; missing stencil attachments and invalid references reject before commands. Depth and stencil planes copy separately. Colour-only clears preserve both, diagnostic depth/stencil reads use their own planes, and borrowed attachments retain ownership. Independent GPU160cases cover enabled/disabled equality,0/1/127/255 references, conventional/reversed and equal depth, two draws per seeded copy:566618 exact colour/depth/stencil checks0,6 guards and restored pipeline builds0. Existing cull/instance/atlas/bias/receiver tests remain exact; Vulkan validation clean. Twelve native Peter/Miles scenes are PNG-byte-identical to b7ee69716. Viewed fur/stencil/scene-sheet.jpg:raised-arm crouches above sunny/dusk rolled rooftops with controlled white/pink cone fans; stencil-sheet.jpg has six white/black inset gates,no character. This is controlled backend evidence, not a native fur draw/Feel verdict. Fur resource/per-frame/shadow26 hosting remains open.

Harness frozen Run14's renderer134 came from CTest's build/tests/render cwd:relative data/engine/cache/world.tsc exists only under its frozen source root. Registration6ef24ff6e merged d8a7b6dc2 now sets the source working directory, which headcheck rewrites to each published pin. Exact current routing/cache checks and renderer+hero CTests2/2PASS27.58s; saved logs ctest-root/{routing.json,test.log,test.rc}. Frozen Run14 is unchanged. Its hero viewport exception also uses the obsolete positive clip-Y reader; original frozen file/source diff confirms the already-published5eff21190 correction. The later589824 projection/reconstruction proof remains valid; no failed historical result was relabeled.


## 2026-10-04 06:24 — native D3D11 sampler shim marker decoding

Shared1a0fc0f22 executes the complete installed D3D11Device shim2cd43e0, including untouched CRC307afa0 and concrete sampler object creation. Terminal cache/heap/descriptor/D3D12-device services are controlled with actual argument/order/owner checks. Original GetDesc2cd5940 retains the thirteen authored descriptor words at object+18; only the actual D3D12 descriptor subtracts50 when original VCOMISS25/SETB marks bias>25 or unordered. The sampler object/physical/cache/ref/handle/index proof covers200k cases/four FTZ/DAZ modes/8.4M raw words0,70195 marker branches. This is not full streaming/cache-release lifetime proof. Source spans multiple PE unwind chunks; the full2cd43e0..45ea source was read, rather than only its first29-instruction chunk.

The portable msm2DeviceSampler uses canonical SIMD comparison/subtract semantics before Vulkan sampler conversion. It resolves the encoded primary bias without a guessed clamp. Eight actual implicit-derivative GPU cases with encoded50..53 reuse the equivalent physical0..3 sampler cache; the total788 cases/201728 exact channels0,decoded/restored cache rebuilds0 and5 guards pass with clean Vulkan validation. Persistent native12-frame scene/current/prior/resize/release/two-held-fence regression passes, all PNGs byte-identical to63ff10821. Viewed fur/device-sampler/scene-sheet.jpg:Peter/Miles raised-arm rooftop crouches above sunny/dusk rolled roofs with white/pink cone fans; sampler-sheet.jpg shows six enlarged brown addressing/filter grids,no hero. Logs/build pins/rcs in fur/device-sampler; no runtime fur draw or Feel claim.

Native fur loader/resident primitive now in development:explicit installation supplies named ordinary/Wind shell VS and original PS; the actual four authored texture paths and procedural FurLayerMap bind without a replacement graph/default. Per-mesh batch/state remains required. Actual Game catalogue rendering explicitly rejects this family until native producer and shadow26 are hosted. The actual authored-suit comparison subsequently passed on shared6d72327cf; see the result below.


## 2026-10-04 06:49 — resident original fur shell draw

Shared6d72327cf loads VS_ModelFurShellGBufferDeferred, its Wind variant and PS_FurShellGBufferDeferred from the installed executable through the existing translated-module cache. Four actual authored optional texture paths are retained; absent paths require native default service and reject rather than receive a replacement. FurGpu retains native2D views at t0/1/3/4, the exact procedural128x128x32 R8 four-mip t2, fixed s1/s3 and primary authored samplers s5/6/8/9 through checked native shim decoding. This family keeps ordinary graph programs empty; public whole-suit and actual renderer preflights explicitly reject missing per-mesh producer/shadow26 inputs instead of silently skipping fur. No Game/Actor producer changed.

The primitive consumes supplied native Msm2FurGpu batch/state output. Original b4/b2 writes and caller-preserved b2 tail are copied into their actual RDEF extents; only unused padding is zero. GREATER_EQUAL/reversed viewport, indexed instance count, wind program, cull/front and native KEEP/EQUAL stencil12 are explicit. Negative/overflow instance counts, absent GPU targets and incompatible state/depth reject. Source material/device outlive residency; recorded resource snapshots remain fence-owned. No per-frame LoD or wind is guessed.

New independent msm2_fur_test resolves the actual TheEnd/PeterFlyFresh/MilesFlyFresh SuitLooks and their authored material overrides, uses their own fur geometry/joint order, native Empty bind-pose interpreter and original CS_ModelSkinning, then compares resident indexed shells against independently expanded packed triangles and separately assembled resources. Twelve isolated part frames cover1/8/32 shells, ordinary/Wind VS, back/none culling and depth0/12. Every colour/depth/stencil word matches:14,745,600 checks0,18 strict input guards, nonempty coverage on all frames. Native resident phase performs0 image upload/readback/internal submissions. Existing hero test PASS and12 persistent ordinary Peter/Miles scene PNGs byte-identical to1a0fc0f22; Vulkan validation clean throughout. Viewed fur/draw/fur-sheet.jpg:isolated dark hood rotates slightly, then small blue Peter and purple Miles glove meshes rotate; scene-sheet.jpg:raised-arm rooftop crouches above sunny/dusk rolled roofs with controlled cone fans. These are unlit controlled part images, not full-suit/game/reference/Feel acceptance. Logs/build/rcs/comparison in fur/draw. Native shadow26 and live per-mesh producer remain open.


## 2026-10-04 07:00 — correction: pass0x26 is fur voxelization

Earlier notes called2b08dc0/pass0x26 a fur shadow pass. That label was wrong. Original registration2c7e1d1 resolves its installed string to ModelFurVoxelize; the actual graphless pass3 route2ae81c0 binds installed GS_DefaultMaterialVoxel (initializer271a80), PS_DefaultMaterialVoxel (2731c0) and VS_DefaultMaterialForward (276df0). Full source and native table packet decoding2c64e90 confirm a real geometry stage. This does not alter the checked G-buffer primitive/pixel results. Current preflight messages now name missing graphless caster inputs without incorrectly calling voxelization a shadow. True graphless shadow selection and native voxel services remain separately open. Source audit in fur/shadow-batch.asm and helper-*.asm; no new native/GPU verdict from this read-only classification.

Next prerequisite2ae02d0 is material parameter placement, not automatic environmental wind. It copies the actual0x50-byte placed fur block, then applies two scalar/texture override blocks in native order and filters nonzero targets by subsetId. Actual15 case-sensitive names include Fur_WindStrength and Fur_WindTurbulence; native layer count uses max(value,0) then signed64 CVTT/low32. New API retains native32/32/16 copy order for overlapping base/output and requires each resolved block's own byte extents. Full original numeric/TLS-warm oracle is in development; no live Actor parameter producer is fabricated.


Shared09005e05f full original2ae02d0 initialized-TLS numeric path passes200k cases/9.6M raw memory words0 across four FTZ/DAZ modes. Original307b620 computes installed15 names untouched; only cold CRT name-guard initialization is outside this proof. Both actual parameter buffers are independently random, with scalar/texture duplicate precedence, subset0/matching/nonmatching filters,33572 native null blocks and26256 negative-count edges.171428 overlapping base/output placements preserve original32/32/16 copy order; all192B controlled backing storage compares exactly, including bytes outside the output. Five malformed extents reject before output mutation. Texture identities are copied, not resolved. Existing batch/state/LoD/layer-map/sampler proofs remain0. Logs fur/parameters/{build.txt,oracle.log,oracle.rc}. An explicit portable-SIMD target and parameter→GPU composition are now queued; no native Actor buffer/override producer has been added.


## 2026-10-04 07:12 — portable fur placement and composed GPU proof

Sharedb84f199b0 adds the portable-SIMD original executable oracle target. Original batch3.8M/state1.005M/LoD400006/layer-map2.785M/five-samplers13M/device-shim8.4M/placement9.6M exact checks all retain zero differences; the same installed PE runs untouched on the native side. Runtime numeric placement uses the canonical portable SIMD path, including all four FTZ/DAZ modes and ordered base/output aliases.

The authored fur GPU fixture now places actual Fur_WindStrength/Turbulence entries through msm2FurParameters rather than directly writing those words. Original resident indexed versus independently expanded reference remains12frames/14,745,600 exact colour/depth/stencil words0,18 guards, clean Vulkan. All12 PNGs are byte-identical to the prior6d72327cf primitive. Viewed fur/composed/sheet.jpg:an isolated dark hood rotates slightly, followed by small blue Peter and purple Miles glove meshes. This controlled proof does not supply live Actor parameters, per-mesh native collector or voxel/caster services. Build pins/logs/rcs/comparison in data/scratch/engine-render/fur/composed; portable.rc and fur.rc both0.


## 2026-10-04 07:36 — original graphless caster selection, records and atlas primitive

Sharedd451b1a03 introduced the pass4 path; final sharedc2780b2b4 includes the corrected descriptor-name fixture and explicit Fx service. Whole original2ae81c0 executes native ready/force/texture guards and installed static registrations277390/274d20, then binds VS_ModelShadowCaster and PS_ShadowCaster. Controlled terminal program/device services retain exact arguments and ordering. Both native and portable targets pass200k selections/3M words+order0,66667 forced defaults and the ready-graph guard. Graph-based material selector3M0 and hull1M0 remain exact.

Native2ae7db0 requires2dd61e0 Fx binding before alignment and b1 allocation. That dependency is mandatory in Msm2CasterServices; msm2CasterEntries separately names only its numeric prefix-copy slice. Whole caller/composition proof has400k retained storage cases/52M words+order+flags0,22223 zero-count lists,318353 source/output aliases,101157 type5 writes and193785 aligned flags. The first pointer-list slot remains required even for count0. Whole original2aea600 has200k state roots/600k raster/blend/cache checks0,100000 special blend24 branches, actual raster table4/5/6 versus mode41 table7/8/9, and native service ordering. Both targets pass; Fx numerical body itself is not included yet. Original fixed-state creation now checks all ten loaded shell/caster raster descriptors, retaining the whole172-state creation proof. Logs fur/caster/checked/{native,portable,fur-numeric,fur-portable}.log.

Resident draw uses original ModelCaster b1(object/subset-material/alpha/dissolve), not graph MatDraw; original PS is retained, including its depth write. Twelve actual authored TheEnd/PeterFlyFresh/MilesFlyFresh meshes with native bind-pose skinning compare1,474,560 exact orthographic clipped-atlas depth words0 against independently expanded vertices/resources,5 strict guards/nonempty coverage/guard-band preservation. Caller-submitted resident phase has0 image uploads/readbacks/internal submissions. This primitive uses controlled source entries/raster inputs and does not claim live mesh collection, Fx binding, raw D3D raster translation or voxelization. The accompanying12 fur frames retain14.7456M colour/depth/stencil0/18guards; ordinaryhero and12 persistent current/prior/resize/swap/release/two-fence scenes pass. All24 fur/scene PNGs are byte-identical to the6d72327cf baseline and Vulkan validation is clean. Viewed fur/caster/checked/{caster,fur,scene}-sheet.jpg:hood/glove depth silhouettes rotate slightly, coloured isolated parts rotate, Peter/Miles hold raised-arm rooftop crouches above sunny/dusk rolled roofs with cone fans. Diagnostic only,no Feel/full-catalogue verification.

Both failed fixtures remain saved: initial table-name adapter incorrectly read the descriptor pointer as a string(rc-6), corrected by GDB's actual name field+10; the next allocator guard exposed original pass4's Fx call(rc-6). No production selector/numeric instruction was changed for either correction. Exact logs/GDB/pins in fur/caster and fur/caster/corrected. Final seven-job suite all rc0 in fur/caster/checked; no rerun of unchanged whole traversal tests.


## 2026-10-04 07:45 — unpatched caster Fx composition and entry-mode routing

Sharedddb09b403 implements2dd61e0's b11 numeric writer with actual borrowed extended entry/material/optional buffer registry IDs, preserves unwritten+7c and the entire192/384B allocation tail, and retains ordered native scalar/eight/thirty-two-byte loads/stores. Mode56 copies the raw c1444cc word; other modes write zero. Optional-view IDs remain required resolved sources. Plain-view flag/count/signed shift branches retain native wrapping and low32 results. Full pass4 entry/state caller tests now execute original2dd61e0 unpatched, rather than a controlled Fx stub. Both native and portable pass400k calls/38.4M raw retained Fx words0,266666 extra-view branches/66666 buffer-ID aliases to output and4 strict extents/ref guards. Entry storage/order/flags103.2M0 and state/cache600k0 remain exact. Only terminal alignment/uniform/device services adapt. Exact shared pin/rc/logs in fur/caster/fx; native.rc and portable.rc both0. Previously passed GPU primitive/regression is unchanged; no new renderer run was needed for this as-yet-unconsumed numeric helper.

Full2ae8f20 source distinguishes its pipeline pass(EDX) from its entry mode(R8). The graphless pass4 branch2ae98d7 passes R8 onward as2aea600/2ae7db0 EDX; ordinary callers supply0. Therefore Fx binding is required for entryModes2..5, while0/1 instead have a shader-type2 extra-clear branch. Prior explicit2ae7db0 pass4 proof remains correct; it is not a universal requirement for every shadow draw. The next owned API will expose actual entry mode and whole graphless caller orchestration. Source helper-2ae8f20.asm+caster-entry.asm contains complete jump tables; no guessed default or live Actor producer was added.


## 2026-10-04 07:56 — whole graphless material caller and explicit entry modes

Shared11037351e preserves whole2ae8f20's graphless pipeline-pass4 route with mandatory raster/blend/cache/uniform services and explicit separate entryMode. Source0/1 conditionally allocate/clear b11 only for shaderType2;2..5 bind actual Fx;>5 skip both. Native2adfea0's allocator and3133b60's zero-qword body now execute unpatched, alongside original2dd61e0. The prefix writer uses actual flags0x11 for this root, and preserves raw arbitrary flags for direct2ae7db0 tests. The API returns native null pass and refuses ready graphs unless the actual force-default flag selects this route.

Both original and portable targets pass200k whole2ae8f20 roots/1.2M state-cache-result checks0,11765 controlled post-raster entry mutations proving the actual blend reread, and two rejection guards before service calls. Across400k direct+parent retained cases:103.2M entry storage/order words0 and38.4M Fx/clear retained words0;12212 original extra-clears,168416 Fx paths and219372 skip paths,126312 extra views/31578 output-ID aliases. Only terminal device/alignment/uniform allocation adapts. Existing ready-graph/hull/selectors remain exact. Evidence fur/caster/modes/{build.txt,native.log,native.rc,portable.log,portable.rc}; both rc0. No production Game/frame producer was added and no unchanged GPU scenes were rerun. The earlier c2780b2b4 GPU primitive and all24 exact scene/fur PNGs remain the latest render evidence.

The ordinary fur G-buffer binder2aea040 is a separate fixed-one-entry body. Complete58-instruction source shows flags17/1 and the same type2 extra-clear/type5 source-bit write before its16B b1 copy. It can reuse the checked entryMode0 numeric/services path; its original parent batch currently adapts this binder, so complete batch-b1 composition is the next check before native collector/runtime wiring. Current explicit test primitive provides an actual MatDraw b1 layout; these source reads do not claim the live packet producer.


## 2026-10-04 08:20 — native fur b1 composition and resolved frame collector

Shared1fd6f8c7c Linux/Windows PASS. The original whole2b08850 batch now executes unpatched2aea040 before its b4/b2 writes; only terminal device/alignment/uniform services adapt. The existing canonical entry-mode0/flags17 binder provides the same16B prefix operation without another production implementation. Two hundred thousand whole-batch calls check12.4M raw allocated/source/order words0 in native and portable targets, including25k type2 original192B clears and25k type5 source-bit writes. Guard tails and the original b4/b2/program/state/count proofs remain exact:3.8M batch words and1,005,499 creation/state/order checks0.

The portable resolved collector names only2b4961e..49902 of2b45460, after the real parent selects sources. It consumes the frame arena's actual remaining head/end range and0x70 mesh template cursor, copies ordered32/32/32/16 bytes into128B storage, optionally places actual parameter blocks into another128B allocation, computes native LoD and queues pass0x25 with sort-key bit47 and frame flag8. Null override allocation retains the base; primary allocation is required. Queue and overflow services own their storage/lifetimes through the submitted frame fence. Cursor advance happens after the queue and even for non-fur; retained queue callbacks may modify flags/cursor. Override subsetId is explicitly from the separate16B resource descriptor+8, rather than the LoD ModelSubsetData.

The actual native collector branch runs with original2ae02d0/name hash/LoD helpers unpatched. Four FTZ/DAZ modes cover50k branches/29,243,748 whole arena/pool/cursor/queue/source checks0 per native/portable target,43,748 queued entries,49,576 overflow calls,1,888 actual null overrides and12,500 template aliases. Source storage, unwritten128B tails, optional override80B tails, selected pointer identities and service order are compared. Warm name/TLS initialization remains the already documented scope. Full2b45460, its real Actor/registry packet producer, frame-source lookup and runtime allocator/queue binding remain open; these helpers do not enable fur catalogue draws by inventing authored LoD/wind.

First failures are retained with pinned GDB. Random prefix subset bits initially referenced a missing subset in the fixture's one-subset registry, correctly skipping the native draw(rc-6); the fixture now uses actual subset0 with random material bits. Next the b1-only service log included the subsequent b4 alignment call, yielding200k order differences; its capture now ends at b1 allocation. The collector fixture then restored REX48 instead of the original49 at its earlier isolated LoD stop, incorrectly reading the entry as the frame context(rc-11); it now saves/restores the actual byte. Finally the parent read separated override resource ID and LoD subset records in both API and original wrapper before final publication. No production arithmetic, tolerance or draw guard was relaxed.

Evidence data/scratch/engine-render/fur/collector-inputs/{build.txt,native.log,native.rc,portable.log,portable.rc}:both0. Earlier prefix/collector/collector-corrected pins and GDB logs remain. Existing GPU primitive and contact-sheet evidence remain c2780b2b4; no pixel or frame path changed in these new CPU callers, so no unchanged renderer rerun was made. Diagnostic only,no full-catalogue runtime/Feel claim.


## 2026-10-04 08:35 — required native MatDraw prefix and resident fur packet

Shared2a801e8b5 checks the complete numeric2b4613d..461f3 MatDraw prefix. Actual placed material+6c/+70, ModelSubsetData+10, optional object+90, explicit object-index override/EBX flags and XMM10/8/11/9 alpha inputs are required. Ordered writes0/8/4/12 precede the native material-scale reread, preserving source/output aliases. Original sign-bit conditional branches,4096 scaling and signed CVTT/low16 packing remain unchanged; no alpha clamp or invented source/default is added. Native200k cases across16 rounding/FTZ/DAZ modes compare38.4M whole768B storage words0,171424 aliases/50000 inherited objects/four malformed-extent guards. Portable50k cases across its four supported nearest-only FTZ/DAZ modes compare9.6M words0,42856 aliases/12500 inherited objects. The first portable rc-6 is the explicit common SIMD directed-rounding guard; its GDB/pin is retained, and no SIMD contract was relaxed. Logs fur/draw-prefix-supported; both final rcs0.

Shared4ea3a0480 makes drawHeroFurMesh require the actual four-word MatDraw packet. The fur primitive no longer manufactures object/subset/material indices; supplied IDs must reference the real allocated frame object/dynamic/material/subset records before recording commands. Ordinary graph and caster packet layouts remain separate. The fixture computes the packet through the native writer and compares an independently assembled full-opacity packet/expanded triangles. Two actual duplicate object/dynamic records alternate IDs0/1, proving selection without supplying an empty fallback. This does not prove that these shaders use alpha fields; those raw fields are covered by the CPU oracle.

One published three-job GPU/hero/persistent-scene suite passes:12 authored fur frames/14,745,600 colour-depth-stencil words0/27 guards,12 actual graphless caster atlas frames/1,474,560 depth words0/5 guards, ordinary hero PASS and12 persistent current/prior/resize/hero-swap/release/two-held-fence scene frames PASS. All36 PNGs are byte-identical to c2780b2b4, warm resource counters remain zero and Vulkan validation is clean. Viewed fur/packet-gpu/{fur,caster,scene}-sheet.jpg: isolated dark hood and blue Peter/purple Miles glove parts rotate slightly; depth silhouettes rotate; Peter/Miles hold raised-arm rooftop crouches over sunny/dusk rolled roofs with cone fans. Evidence fur/packet-gpu/{build.txt,comparison.log,fur.log,hero.log,scene.log},all three rcs0. Full Renderer fur preflight still requires the actual parent/Actor per-mesh packet, LoD/wind, graphless caster and frame-lifetime providers. These are controlled backend diagnostics, not full-suit/runtime/reference/Feel acceptance.


## 2026-10-04 08:48 — original geometry stages in resident frames

Shared6b49fa0b5 Linux/Windows PASS. The MSM2-capable device enables actual geometryShader. Programs::Draw accepts an explicit optional GS, creates stages in VS/GS/FS order, and includes both presence and whole-content program identity in the retained pipeline key. Empty supplied GS rejects before allocation. Descriptor stages and fence-owned Recorded snapshots retain their existing contracts; no native voxel shader is replaced. The installed GS_DefaultMaterialVoxel chooses the triangle normal's dominant axis, emits three projected vertices at depth0.5, carries all five incoming attributes and emits original position plus b8-scaled normal. Its complete219-line translation was read. The installed PS_DefaultMaterialVoxel still requires six real volume UAVs and its fragment-store/resource state; the new stage alone does not implement that pass.

The new stage fixture supplies controlled clip-space triangles, then independently projects their source vertices on the CPU. Twelve axis/winding/clip-Y/constant variations compare all seven RGBA32F varying targets plus D32:5,880,852 raw words0,nonempty2125/2127 pixels. Actual GS_ModelShadowCaster's eighteen-vertex strip compares its sixteen independently expanded triangles; voxel/caster/absent/restore depth pipelines compare101394 raw words0 over six more frames, warm pipeline builds0. One empty-program guard and caller-submitted resident frames preserve0 image uploads/readbacks/internal submissions. This is actual named native GS execution on controlled stage inputs, not native character/voxel fragment composition.

The three-job geometry/fur/persistent-scene suite passes with Vulkan validation clean. All36 fur/caster/scene PNGs are byte-identical to4ea3a0480. Viewed fur/voxel/checked/{geometry,scene}-sheet.jpg: coloured triangles flip between projected views; Peter/Miles hold raised-arm rooftop crouches above sunny/dusk rolled roofs with cone fans. Logs/pin/rcs/comparison in fur/voxel/checked,all three rcs0. Installed dxc -dumpbin first failed its allocHungoffUses assertion before output; the empty gs.asm and observed error are retained in voxel/dxc-first-failure.log. Existing dxil-spirv decoded the original VS/GS/PS successfully, with no unchanged dxc retry.

Next backend prerequisite is persistent3D UAV/SRV storage. The complete installed CS_CopyVoxels source uses six float volumes and one uint volume, actual b2 source/destination offsets,4x4x4 dispatch cells and xyzx/xyxx stores. Native fragment-volume state, actual environment/Actor sources, complete frame orchestration and Feel acceptance remain open.


## 2026-10-04 09:08 — persistent native 3D voxel storage

Shared1d6091794 Linux/Windows PASS. Programs::Volume owns an actual3D image/view with UAV/SRV/transfer usage and explicit depth even when depth=1. Device format/extent/resource limits reject before allocation. Creation leaves contents uninitialized; required explicit zero or full tightly packed source uploads establish the image contents. Full upload snapshots use the existing mapped pool and Recorded fence owner; caller retains each Volume through its submitted frames. Same-format GPU copy preserves all depth slices. Diagnostic byte readback rejects inside a batch or before initialization. Surface carries depth/image type; raster attachments remain2D and reject volumes. Existing2D creation/layout/depth-stencil/destruction behavior remains exact.

The complete installed CS_CopyVoxels runs on seven resident source/UAV images with controlled RGBA32F/RG32U formats, actual b2 source/destination origins and4x4x4 thread groups. Twelve retained frames vary each offset and dispatch extent, preserving every untouched cell and copying the native xyzx/xyxx active channels. Two more frames submit distinct full source snapshots behind a real timeline queue gate; caller memory is overwritten after recording, both fences remain pending, second-frame staging allocates without recycling first-frame owners, and both results/source restoration match after release. The existing character QueueGate was extracted once into the shared test header, rather than duplicated.

The exact total is557700 seven-volume words0 (regular+held/source checks),68704 whole3D clone/depth-one words0,seven malformed extent/source/uninitialized guards. Regular frame phase performs0 volume allocations/image uploads/readbacks/internal submissions; warm pipeline builds0. One four-job volume/geometry/fur/persistent-scene suite passes, all36 prior fur/caster/scene PNGs byte-identical and Vulkan clean. Viewed fur/voxel/volume-checked/{volume,scene}-sheet.jpg:colour cells change across copied volume slices; Peter/Miles hold raised-arm rooftop crouches over sunny/dusk rolled roofs with cone fans. PNG slices come from actual readback, after full raw equality checks. Logs/pin/rcs/comparison in fur/voxel/volume-checked,all four rcs0. These controlled backend proofs do not supply the real voxel environment, fragment program, Actor/material packet/frame orchestration or Feel acceptance.

The next concrete fragment-store prerequisite uses the installed diagnostic PS_InvalidMaterialVoxel, whose complete75-line source writes six native Uint3D volumes with b0[33] dimensions and b8 limits/flag bits. This will test the physical fragmentStoresAndAtomics feature and resident write/barrier boundary. It does not replace the regular PS_DefaultMaterialVoxel or make valid suits use a diagnostic program.


## 2026-10-04 09:22 — original fragment writes to six resident voxel volumes

Shared70d95418a Linux/Windows PASS. The MSM2-capable device now enables fragmentStoresAndAtomics, required by native volume-writing pixel programs. The existing stage fixture executes installed GS_DefaultMaterialVoxel plus installed PS_InvalidMaterialVoxel on controlled clip inputs, six real persistent RG32_UINT UAV volumes, actual b0[33] dimensions and b8 limits/raw flag bits. This is the native diagnostic program as a test of the physical fragment-write boundary; regular material selection still requires PS_DefaultMaterialVoxel and its real environment sources. No production suit uses a replacement diagnostic shader. The complete75-line pixel source was read.

Twelve retained frames compare all73728 active payload words0 plus768 exact D32 words0. Pixel centres and the original +/-0.000577350263 cell offset exercise six paired-adjacent-plane and six single-plane cases. Native min/max packing includes upper<lower and negative/overrange finite inputs, raw flag OR and half1 payload. Every untouched voxel retains its initial/prior value. Each frame uses original geometry-stage output, negative viewport orientation, native pixel UAV writes and the existing whole-image layout/barrier path. Warm pipelines/volume allocations/image uploads/readbacks/internal submissions remain0 during recording.

The four-job geometry/volume/fur/persistent-scene suite passes; prior5.88M geometry attributes/depth,557700 volume/68704 clone/singleton words, two held snapshots,14.7456M fur and1.47456M caster words remain exact. All36 fur/caster/scene PNGs are byte-identical to1d6091794 and Vulkan validation is clean. Viewed fur/voxel/fragment-checked/{fragment,scene}-sheet.jpg: packed volume planes change colour across the retained slices; Peter/Miles hold raised-arm rooftop crouches above sunny/dusk rolled roofs with cone fans. Actual volume readback supplies the diagnostic slice images after whole-storage equality checks. Logs/pin/rcs/comparison in fur/voxel/fragment-checked,all four rcs0. Actual native pass3 material binder/state, regular voxel environment/resources, Actor/collector/frame orchestration and Feel acceptance remain open.


## 2026-10-04 09:35 — whole native pass-3 voxel material binding

Sharedde2369d93 Linux/Windows PASS; native and portable shadow/voxel oracles2/2 PASS. The complete2aea880 source and graphless2ae8f20 jump table at2ae9954 were read/decoded. Pass3 calls2aea880 with binding flags0x11. Installed constants52f5cb8/52f5cbc/52f9598 are +1/-1/2. New Msm2VoxelServices requires actual depth/raster/blend/alignment/uniform and existing Fx services. The port snapshots the first entry+28 header before any state callback, binds native depth1/ref255, caches/binds blend12, selects raster2/23, allocates b8(32 bytes,slot8,stage2,aligned1/unaligned31), preserves ordered writes, then reuses the checked2ae7db0/Fx entry tail. The graphless wrapper retains native ready-graph/forced-default selection and null return. No missing Actor/material/provider defaults are fabricated.

Each backend compares200k whole original2ae8f20(pass3) roots and73.8M complete storage/state/cache/order/uniform checks with0 differences. This includes133334 uniform/source aliases,18182 header mutations during the native depth callback, zero-count pointer lists, varied native shader types/entry modes, clear/Fx paths, alignment flags, inherited storage and six explicit extent/ready/pointer/output guards. Original2aea880 and its numerical tail execute unpatched; only terminal device/service boundaries are controlled. The existing600k composed entry/Fx cases have154.8M whole-storage/order and57.6M Fx words0, prior selector/hull/caster and1.2M state checks0. Logs/pin/rcs in fur/voxel/binding-checked; native+portable rc0. These CPU proofs supply no actual Game source or regular voxel environment.

Native voxel depth1 is ALWAYS with depth writes disabled. Raster23 requests conservative overestimate while raster2 uses ordinary coverage; the physical backend must express these actual states before consuming this binder. Regular PS_DefaultMaterialVoxel/environment, Actor/collector/frame orchestration and Feel acceptance remain open.


## 2026-10-04 09:51 — original voxel states in resident GPU draws

Source db1e3be6d mergedc248ff92a; strengthened depth/cache test30a5e7e20 merged3a2c3f0bb, Linux/Windows PASS. The physical Vulkan device enables conservative rasterization only when advertised, and RenderDevice retains that enabled capability for borrowed Contexts. Programs::Draw now exposes explicit depth comparison, depth writes and conservative overestimate; all three states are in the actual pipeline key. Unsupported conservative requests and invalid comparisons reject before GPU allocation/recording. Native state2ae880 depth1 is ALWAYS/no-write; raster2 ordinary/raster23 hardware overestimate with zero extra dilation. No shader dilation or estimated substitute is used.

The old partial Msm2FurFixedStates type was replaced, in the same commit, with the complete Msm2FixedStates native24 blend/25 raster/39 depth tables plus existing nine samplers. Only one table reader remains. Actual2c88630 disables each conservative flag when the device feature is absent. Both native and portable original-state oracles compare all172 creations, feature0/1 variants and200k ordered draws:1,009,857 checks0 each; inherited sampler/batch/entry/collector/prefix proofs remain0.

The existing six-volume stage fixture retains its prior twelve explicit-limit frames unchanged and adds twelve original-binder-fed frames. Controlled placed headers feed msm2BindVoxelMaterial, its exact b8 output becomes the actual GPU uniform, required service order is checked, and selected native raster/depth descriptors feed the physical pipeline. Original GS_DefaultMaterialVoxel plus PS_InvalidMaterialVoxel compare73728 whole-volume payload words0 and768 preserved depth words0, six conservative/six ordinary modes. Clear depth alternates0.25/0.75 and remains exact under ALWAYS/no-write. Six paired/six single voxel-plane cases and inherited untouched cells pass. Warm GPU volume allocations/transfers/internal submissions/pipeline builds0 after both variants warm.

Independent subpixel depth coverage was strengthened after the first published six-job check: six ordinary/overestimate/LESS/ALWAYS/restore frames compare384 D32 words0. A triangle inside one pixel misses its centre, giving ordinary0/conservative1 covered pixel; LESS rejects its0.5 depth against0.25, ALWAYS accepts. Cached restoration must distinguish both comparison and conservative state. Three descriptor/comparison guards reject before GPU work. Source3a2c3f0bb reran only the changed geometry test; native shader/state code and prior six completed jobs were unchanged.

Sharedc248ff92a state-native/state-portable/geometry/volume/fur/scene6/6 PASS; final geometry on3a2c3f0bb PASS. Vulkan validation clean. All60 prior fur/caster/scene/geometry/explicit-fragment PNGs are byte-identical to70d95418a; all36 final geometry/explicit+native fragment PNGs matchc248ff92a. Viewed voxel/state-final/native-fragment-sheet.jpg: magenta/purple native payload planes change over retained slices. Viewed voxel/state-checked/scene-sheet.jpg: Peter/Miles hold raised-arm crouches above sunny/dusk rolled rooftops with cone fans. Actual volume readback supplies the sheet after full equality checks. Logs/pins/rcs/comparisons in fur/voxel/state-{checked,final}. The canonical regular material program/environment and actual Actor/collector/frame producers still remain required; diagnostic PS never replaces a production suit program. No live-world/Feel claim.


## 2026-10-04 10:10 — native voxel program and primary-view packet selection

Sourcef5f57d621 mergedec5686572, Linux/Windows PASS; native/portable packet oracles and changed geometry3/3 PASS. Complete2ae81c0 source and its graphless jump table2ae87d4 were read/decoded; pass3 goes to2ae86a7. Original static initializers276df0/271a80/2731c0 register actual named VS_DefaultMaterialForward/GS_DefaultMaterialVoxel/PS_DefaultMaterialVoxel descriptors. The packet selector accepts actual cached VS/GS/PS identities and retains VS/0/0/GS/triangle4. Runtime ready-graph and forced-default semantics stay explicit. Primary texture selection reads actual override material+88 when present, otherwise base+80; selected metadata+80&70 must10/20, other kinds use native default9f93e80. The sixteen-byte view at selected texture+40 stays borrowed; its owner and all program owners must survive the frame fence. Short/unresolved views reject; no fabricated default is used.

Each backend executes200k whole original2ae81c0 roots, with native registrations and only terminal GPU lookup/bind services controlled:49.6M complete packet/source/order checks0. Cases select16708 base/33577 override/149715 native-default views,26666 source aliases, varied active device slots and forced/runtime flags; four unresolved/ready guards pass. Original source material/base/override/default storage remains word-exact after the parent. VS/GS/PS name identities are checked from their native registered descriptors. Prior material-shadow/hull/caster/entry/Fx/voxel binder proofs remain0. Logs/pin/rcs in fur/voxel/selection-checked,all3rc0.

msm2GraphlessVoxelProgram loads those three actual installed modules through the existing Vulkan-free DXIL translator/disk cache. The geometry regression consumes its GS; regular VS/PS are loaded and selected but are not drawn in this diagnostic. Original GS + test-only PS_InvalidMaterialVoxel remains the controlled fragment backend proof, with all36 geometry/explicit/native-fragment PNGs byte-identical to3a2c3f0bb and Vulkan validation clean. Viewed selection-checked/sheet.jpg: magenta/purple packed voxel planes change across retained slices; this stage test has no character. Full regular VS/PS/environment/Actor/frame draw remains open.

Source audit of enclosing2b08dc0 reveals a separate fur-specific pixel override: original271d80 registers c0ba9d4=PS_BaseMapMaterialVoxel. The fur caller first invokes generalpass3, then binds this pixel program and replaces t0 with actual placed-fur+30 base-map view. Decoded PS_BaseMapMaterialVoxel is5961 lines and shares the full lighting/volume-hierarchy resource contract. My first board inference that this removed the environment dependency was wrong and was explicitly corrected; no reduced shader/environment claim. Next work is the complete enclosing batch ordering/late reads/registry draw contract, before an actual environment-backed shader draw.


## 2026-10-04 10:46 — complete fur voxel batch ordering

Sourcefae533231 merged7955fb5ad; fixture-only correction316a578a6 published429c7d4b0, Linux/Windows PASS. Complete original2b08dc0 and cleanup2ae7b60 were read. New msm2FurVoxelize requires actual placed material/buffer/fur/subset owners and explicit GPU/cache/readiness services. It clears the native material cache before beginning, captures material before callbacks, selects general pass3 then overrides with the original registered PS_BaseMapMaterialVoxel, rereads the buffer owner and prior entry bits after readiness, binds actual fur+30 texture view, invokes the canonical material binder, rereads low18 subset/range afterward, and preserves signed wrapped range comparison, null descriptor skip, original draw arguments, conditional flush and unconditional null-texture/pass/pipeline/material cleanup. No environment, Actor or actual streaming completion is supplied by this numerical port.

The existing oracle executes the complete original parent, selector2ae81c0, binder2ae8f20 and cleanup2ae7b60 unpatched; only required readiness/source service and terminal GPU boundaries are controlled. Native and portable each compare100k roots/210,247,824 whole-storage/source/order/draw checks0. Cases include391302 entries/315350 draws/13044 nonpositive counts/10871 repeated-entry lists/326079 ready calls/6689 late subset mutations/5116 actual null tables. Callback mutations replace the buffer owner, change prior bits/material/fur fields and alter subset indices/ranges during binding. Material capture, late reads, source ownership and all GPU arguments are checked; four malformed list/entry/view/descriptor guards reject before draw. Prior49.6M selector/154.8M entries/57.6M Fx/73.8M material binding checks remain0.

First shared native fixture failed2aea96b because synthetic active slot4 collided with actual blend cachec0bc790; the cache write12 destroyed that fake device pointer. Restricted the new batch fixture to slots0..3 preceding the adjacent cache. Production port unchanged; failed7955 build/native.rc and GDB log remain in voxel/batch-checked. Corrected native/portable/geometry3/3rc0 are pinned in voxel/batch-address-fixed. All36 geometry/explicit/native-fragment PNGs byte-identical toselection-checked, validation clean. Viewed batch-address-fixed/sheet.jpg: magenta/purple packed planes and projected triangles change, no character. This is a controlled GPU regression, not an environment-backed fur voxel shader draw, runtime Actor/frame proof or Feel acceptance.

Next prerequisite is original2b3e450 buffer readiness/transfer ordering; complete76-instruction source read. Immediate2c7dd60 uses native global GPU synchronization state, not a per-buffer allocation. Its full split source was also read. Actual streaming/device/fence services remain required; no retry/capture requested.


## 2026-10-04 11:13 — native buffer readiness and actual device upload routing

Source38a662ce1 merged2b3131a70; actual immediate-gate simplificationbf92e23de mergeda6d0416f7; original device-router fixture7a4a5e7e5 merged659255571, all Linux/Windows PASS. Complete2b3e450 and2c901e0 sources were read. New msm2BufferReady borrows the actual placed buffer: bit1 absent returns true, bit10 absent false; incomplete bit20 uses actual signed fence slot+2e or native progress; positive wait does not invent a completion-bit check. It rereads flags, snapshots source+18/destination+10, publishes40 before loading owner+8/block count+4, and preserves block*16 wrapping. New msm2BufferCopyGpu reads actual registry+40 resource/+48 mapped base, sign-extends the source offset into wrapping64-bit address arithmetic and builds the exact24B box{dest,0,0,dest+bytes,1,1}. Fence/progress/allocation/upload sources remain mandatory; no live completion is supplied.

Full split2c7dd60 source has a literal-false feature query2c836a0 (xorAL,AL/ret), so this install's immediate path has no synchronization effect. The initially controlled synchronization callback was removed from the public service and oracle. Original helper/gate now execute unpatched over varied disable/state bytes and preserve them exactly. Original2c572b0 router also stays unpatched: it overwrites the unused caller flag1 argument with resourceRDX, loads actual devicec0afc60 and tails vf48(+180). Only that terminal device method is controlled; subresource/row/slice pitches are0. No extra no-op adapter is kept.

Native/portable2/2 PASS each200k retained three-call chains/600k original readiness calls/22,821,590 whole-state/copy/order checks0. Counts300000 immediate/30003 fence waits/10716 progress calls/38935 copies/63637 aliased source owners/14553 actual aliased copies/150000 false returns. Owner alias makes native40 publication part of the subsequent block-count load; native copy observes the flag before upload. Callbacks change flags/owner/offsets, clear40 after upload, and can leave20 unset after a positive wait. All256 initial flag patterns, positive/negative slots, signed source offsets, size/destination wrap and repeated lifetimes pass. Four buffer/fence/allocation/registry extent guards preserve required pre-error ordering. Original readiness/copy/immediate-gate/device-router bodies remain intact. All earlier batch/selector/binder proofs remain0.

Initial controlled-sync source2b3131a70 also ran geometry regression:3/3rc0/all36 stage PNGs byte-identical tobatch-address-fixed, Vulkan clean. Viewed buffer-checked/sheet.jpg: purple/magenta packed planes and projected triangles change, no character. Final gate/router changes touch only CPU source/API/oracle, so only changed native/portable checks were repeated, not the unchanged GPU shader tests. Pins/logs voxel/buffer-{checked,native-gate,device-router}; all finished0. This proves numerical control/packet routing with mandatory external fence/device services, not physical GPU upload, Actor/environment/frame or Feel.

Existing frame14555 resource inventory found482 extracted modules/191 pixel but0 geometry/0 pixel storage3D modules. Float-constant best0.948 is not shader identity; no existing voxel draw is claimed. Actual lighting input exports remain at data/render/captures/14555/{8810,8847,8892,9023,9250} (3.3GB), discovered before replay/new recording. Next audit those real global views/CBs and absent versus merely unused descriptors for an environment-backed regular voxel shader fixture. Never use old std_probe garbage73/74 or missing zero bindings as actual environment. No new game/capture requested.

## 2026-10-04 11:49 — explicit physical native-null sampled views

Source b58377ea8/f031ca810 and guard cleanup 2ab9b3204 published on shared4d2c990c4. Programs::Resources::nullSampledImages declares actual native null SRVs explicitly; missing data, missing/uninitialized resident images, duplicate null/resource slots and absent enabled-device capability reject before mutation. VkDescriptorDataEXT NULL pSampledImage creates the hardware null descriptor, per [Vulkan specification](https://docs.vulkan.org/refpages/latest/refpages/source/VkDescriptorDataEXT.html). Context/GraphicsDevice/Renderer carry the actual enabled nullDescriptor capability, including borrowed devices. No black texture replaces a native null and no missing input becomes null.

msm2_volume_test now also checks12 regular/null/restored frames plus two actually pending-fence submissions:6272 float/integer/array/3D fetch and filtered-sample words0, six guards, zero warm pipeline/host allocations. Prior native CS_CopyVoxels557700 seven-volume words0, clone/singleton68704 words0 and seven guards remain. Shared volume/geometry/fur/scene4/4PASS, Vulkan validation clean. Every72 prior PNGs byte-identical (36 geometry against buffer-checked;24 fur and12 scene against fragment-checked). Viewed voxel/null-checked/sheet.jpg: Peter and Miles crouch/raise an arm above sunny/dusk rooftops in controlled poses, including rolled views. No runtime Actor or Feel claim.

Offline RenderDoc14555 query/export succeeds after correcting the metadata-only probe's stride assumption to actual16-byte access stride. Eleven known resource/view IDs and byte ranges match before querying missing globals. Seven nonnull globals62/65/69/71/72/73/74 exported at pre8809,35,703,872 bytes with SHA256/view metadata;99 is actual Resource0, explicitly null. Global73/74 are actual1024-byte RGBA32UInt views into Resource933, not prior garbage/R32 placeholders. Existing11 global resources and CB0/6 stay referenced in data/render/captures/14555/8810, no large duplicate export. Full provenance under voxel/capture-environment-{stride,export} and environment/provenance.json.

The regular PS_BaseMapMaterialVoxel controlled fixture shares the existing lighting capture reader, with a strict mode rejecting zero placeholders and incomplete binary words. It uses those19 global views, actual CB0/6 with explicitly controlled voxel viewport dimensions, captured65 as a controlled primary texture choice, installed samplers, native pass3 state/b8 and native GS versus independently projected source vertices. Initial shareddf731ca78 stopped before drawing: installed sampler5 has float border10000 in every channel, and the backend rejected unsupported custom borders. Log/rc134 retained. Physical formatless custom-border feature/colour cache and independent border checks queued fe4080baf; numerical shader proof pending. Frame14555 contains no captured voxel draw, so this is not a captured-voxel, actual Actor/frame or Feel comparison.


## 2026-10-04 12:20 — physical native borders and full-environment regular voxel PS

Custom-border source3fc43e466→fe4080baf publishes actual advertised+queried formatless feature through GraphicsDevice/Context/borrowed contexts. Sampler optionalfloat4 values use native FLOAT_CUSTOM_EXT and UNDEFINED format, retained in raw18word cache key; invalid pairing, unsupported feature and nonfinite colour requests reject. Installed sampler5's all10000border is exact, no clamping or stock substitute. Shared eedb9924a sampler fixture checks768 prior address/filter combinations +512 custom cases +2 actual fixedsampler5 +20 bias/LOD cases:333312 raw channels0/nine guards, restored warm pipeline/sampler creation0. Volume/fur/persistent-scene pass, all72 previous PNGs exact to null-checked and Vulkan validation clean. Actual enabled state, not merely supported device state, is propagated.

Shared strict capture reader retains required actual files and FILE RAII. Frame14555 seven new environment views35,703,872B (perfile SHA/view provenance) supplement eleven existing views without copying3.3GB. All19 actual globals, actual CB0/6, installed samplers2/4/5, actual null99 and native pass3/b8 bind regular PS_BaseMapMaterialVoxel. Primary uses captured actual white65 as a controlled choice. Native GS versus independent source projection through the SAME full pixel shader compares all six RG32UInt3D outputs/depth; this checks GS/backend composition, not independent light arithmetic or a captured voxel draw (14555 has none).

Test-only source474066f3e→f4834c0e9 removes duplicateNoContraction decoration, asserts fixture idempotence and collapses only byte-identical complete capture records (9250 reports heap65302 three times with identical view/path/hash). Conflicting same-slot records still backend-reject. Shared captured Hair8847/Dual8892/Skin9023/SSS9250 all nonracing output words0, same established captured half-tile arbitration retained; installed lookup bytes8,651,776 equal. Skin physical source test PASS, validation clean. Default synthetic lighting still fails16Skin cases on both old4d2c990c4 and current builds; no tolerance change or wholelighting pass claim.

Finite audit source7e04d2290→b35811e51 adds actual half unpack and requires finite-positive RGB, emits raw six-volume snapshots and true HDR-tonemapped PNGs. Twelve controlled frames74496 six-UAV+depth words0,152 written/152 finite-positive RGB cells/all6directions,0nonfinite/two malformed-input guards/warm0. Actual viewport dimensions8cubed; first6 retained far18000, next6 explicit local far8.1 (actual eye/basis/lighting/GI/files unchanged). Earlierboard RGB0 was MY old PNG byte-unpacking error, not shader; both ranges actually light. Independent Python struct '<e' raw audit agrees perchannel ranges (.168..9.219), retained environment-range.json. Viewed twelve-frame lighting-finite/environment-sheet.jpg: small bluefar/warmnear voxelplane marks, no character. Controlled diagnostic, no actualActor/frame/fullsuit/Feel.

New synthetic failure details show u1 red and copiedalpha differ1–2floatULP, other channels/programs exact. Shader source regenerates byte-identically from installed DXIL. Precise original/lifted modules validate with spirv-val, arithmetic/source audit under voxel/skin-arithmetic; output/intermediate audit pending. Recorded input shaders remain exact. Source/scene/null/border/render/lifetime proofs remain separately scoped; do not relabel shader fixture as actual native voxel frame.

## 2026-10-04 16:12 — authored packed native voxel draw

Source2169231e4 adds drawHeroVoxelMesh: original installed VS_DefaultMaterialForward/GS_DefaultMaterialVoxel with caller-selected native PS_BaseMapMaterialVoxel, retained skinned mesh/index buffers, actual MatDraw prefix and count/firstIndex/baseVertex/firstInstance. Supplemental b3/b8/b11/t68, primary, samplers2/4/5 and six cubic RG32UInt3D UAVs are explicit required inputs. Missing/procedural/multi-entry inputs reject; nothing manufactures an environment or Actor packet. Native raster2/23 and depth1 decode reuse the existing checked fixed tables. drawMesh forwards special resident/null image resources; normal paths retain output.

First8aac run stopped beforedraw because fixture required exact152-word b0 while native capture allocation is192; correction3ab627aa8 preserves full allocation. Correctedf4be packed12 comparisons were exact but Vulkan reported legacy ShaderViewportIndexLayerEXT capability. Both failed logs retained. Source9b1d271c6 now promotes only modules declaring that legacy capability to SPIR-V1.5 core Layer69/Viewport70, with complete global entry interfaces. Instruction/type/resource bodies unchanged; translated-module cache layout3. Vulkan queries/enables actual core features. Official rule: [Khronos shader features](https://docs.vulkan.org/guide/latest/extensions/shader_features.html#vk_ext_shader_viewport_index_layer).

Shared9b1d271c6 Linux/Windows PASS; six independent checks layer/packed/programs/volume/geometry/scene0, all Vulkan logs clean. Core layer fixture compares9,799 original executable/type/resource words0 and cache MISS/HIT exact. Whole catalogue264looks/2,287materials/501graphs/2,126translated programs/525indexed passes PASS;18core-layer modules independently spirv-val Vulkan1.3 PASS. Authored three fur families (TheEnd hood, Peter/Miles FlyFresh gloves), four native skin poses each:12 actual largest-triangle indexed draws versus independently expanded original packed data,592,896 six-volume+depth words0,828cells/828finite-positive RGB,8preGPU guards,warm pipelines0. Nonzero index ranges/baseVertex/firstInstance and ordinary/conservative states covered; no-write depth preserved. Existing fur14,745,600 and caster1,474,560 words0 retained;96prior PNGs byte-identical across fur/caster,projected geometry/environment,scene and newvoxel cases.

Viewed12frame layer-checked/scene-sheet.jpg:Peter/Miles raised-arm rooftop crouches,sunny/dusk/rolled views. Viewed12frame packed-sheet.jpg:small authored lit voxel marks; prior composite shows hood/gloves alone,not full characters. These are controlled actor/projection/triangle fixtures using actual14555 environment,not a captured voxel pass. Actor/native per-frame LoD/wind/caster/collector/environment scheduling remain explicit producers owned with lead. No runtime/full-catalogue/Feel acceptance. Evidence data/scratch/engine-render/fur/voxel/{packed,packed-viewport,layer,layer-checked}, source fingerprints/build/rc/body/validation/pixel files. Synthetic Skin16 prior red/alpha1–2ULP failures unchanged,not repeated or widened.


## 2026-10-04 17:12 — bounded suit reuse and actual page backing

Source1a5999316→5017f281b retains the two most recently used owning Msm2Hero/HeroFrameGpu pairs. Keys retain actual part model/type/skin fields and authored material overrides. Cache hits retain static textures, meshes and translated programs without a device idle; a third key waits for frame fences and drops the least recent owner. Models are owned independently of Game Rig lifetime. Size changes still rebuild only targets. Actual per-frame source poses/part bindings are consumed on every hit; no cached gameplay pose.

The first image assertion compared restored frames with earlier frame5 world/shadow history and failed1197 RGB bytes. Failed plain logs/core retained. Independent scratch one-test-unit timelines linked against old shared9b1d271c6 (uncached) and22dcc3ee8 (cached), same actual inputs and frame positions, produced18 images/6,488,064 RGB bytes exactly equal. This established the fixture error before changing its gate. Source171f42de2→187f38241 compares explicit same-row uncached reference bytes, without a numerical tolerance. An absent reference reports unavailable. Reference generation is a scratch fixture linked to the old published libraries; it does not validate cache counters. Its inherited counter/zero-comparison log literals are not evidence.

Frozen sharedb8bacba69 tests plain and Arachnight cloth both pass: six alternating cached snapshots, six completed cached live switches, two queue-held switches and actual third-authored-style LRU eviction. Each compares six restores plus style/Miles/Peter reload, together5,308,416 independent RGB bytes0;36 reference/new PNGs contain12,976,128 exactly equal RGB bytes. Entries stay2; Miles hits after Peter eviction and Peter reloads, with actual draws10/13 or15/13. Cache-hit pipeline/texture builds0; completed live switches native host allocations0. Vulkan validation clean. Viewed12frame native-scene/cache-checked/sheet.jpg: alternating Peter/Miles hold raised-arm crouches above dusk roofs; Arachnight cape folds behind Peter. Diagnostic only, no Actor/Feel acceptance.

Snapshot return cost falls from2.07–2.41s to36.7–50.5ms (8scene/32AO). Validated384x256 completed live switches16–20ms (1/1); these are not1280x720 timing. Actual physical device-local usage reports3.705GB plain/3.767GB cloth, a device-wide driver estimate including scene/other users, not suit-owned VRAM. Independent no-validation5090 profile on9b1d271c6 gives300 completed1280x720 frames per hero: Peter6.61ms/Miles7.73ms including sampled native pose work; zero warm pipelines/textures/host allocations. Whole-run CPU profile includes cold loading (GDeflate21.9% self), not a warm-only profile. Viewed native-scene/5090/sheet.jpg: raised-arm crouches and ropes/cones over sunny/dusk rolled roofs; the extra300 Peter frames change Miles world-history rows, so that sheet is not claimed wholly byte-identical to the shorter timeline.

Sourcea4312742d→e83b37cc1 adds independent tse_platform_memory/PlatformMemory: actual host page size, owned inaccessible reservation, first/repeated commit, readonly access, decommit-to-zero at the same virtual address and base-only release. POSIX uses anonymous mappings/mprotect and validated MAP_FIXED zero replacement; Windows uses actual VirtualAlloc/Free. Host errors are returned per operation; unsupported write-combine fails explicitly on POSIX. Raw MSM2 flags/diagnostics/quanta remain lead-owned; native heap arithmetic was not copied. Primary contracts: Microsoft VirtualAlloc and The Open Group mmap documentation.

Sharedb8bacba69 actual Linux page4096:28,763 checks0, independent access/readonly/owner/range/overflow/recommit/teardown probes.64 canonical LinearHeap→real OS backing chains:4222 allocations,3970 capacity failures,1408 commits,64 decommits/releases; stable addresses and fresh-zero data pass. Linux/Windows headcheck and Windows backend syntax pass; Windows runtime and ARM remain untested. Required Actor/metadata/startup, native per-frame fur LoD/wind/caster/environment collection and whole-runtime/Feel acceptance remain open. No game/recording job was started.


## 2026-10-04 17:40 — completed cached 1280 timing and reservation extent

Test4fb56e926→8271fad57 pins the two owning native suits and retains each hero's actual last current/prior SuitPose, actor and camera after its sampled300-frame run. Three hundred subsequent alternating-owner renderer-only frames at1280x720 complete in7.20ms/frame, cache2/hit1, native draws10/13 and1scene/1AO, with zero shader builds, static uploads or native host-buffer allocations. This excludes a new simulation/cloth step. The per-hero300 completed CPUpose+render runs measure Peter6.66ms/Miles7.81ms on the only remainingRTX5090; Vulkan validation is unset for timing, not reported clean from this run. Prior independent validation/fence/pixel proofs remain unchanged.

All12 startup PNGs contain4,718,592 RGB bytes exactly equal to the prior9b1d271c6 5090 timeline. Viewed native-scene/cache-timing/sheet.jpg:Peter/Miles hold raised-arm crouches over sunny/dusk roofs, with rolled views and rope/cone fans. This is renderer performance evidence, not a new Actor/gameplay/Feel result. Source fingerprints, exact published build, launch, timing, rc0 and pixel comparison retained there; job finished, no duplicate needed.

PlatformMemory reservationBytes(base), source3202ed5c6→c2f651eb9, returns the actual rounded owner-map extent only for original reservation bases; foreign/interior/null/released pointers remain absent. This supports lead's native VirtualFree(base,0,MEM_DECOMMIT) without a second guest map. Changed shared04cb2e259 platform_memory_test1/1PASS2.09s; existing range/readonly/zero-recommit/owner/LinearHeap chains retained. Raw native flags and wrappers remain lead-owned.

New packet metadata claim ACK17:30/ambient17:33: public/backend X11 pointer retention and independent RECORD tests are renderer-owned; native CPU bridge/server/desktop/input producers remain ambient. Source0f21e4e25→011922f53 retains serial/window/root/localXY/original core or GenericEvent type/XI2 subtype/detail. First shared observer fails while decoding RECORD generic data, before packet comparison; original source fields are not yet independently proven. Diagnostic fixture work preserves its failed events.log and pin. No positive metadata/posted input claim.


## 2026-10-04 17:56 — original pointer packet metadata checked

Retention0f21e4e25→011922f53 plus corrected observer/core fixture0762e0df7/ae22e→77dfaff17 are published on frozene3ded8ff17e43c3d8e0b2957253440d4fdce7492. WindowNativeEvent::x11 carries the original uint64 serial/window/root, double client coordinates, XEvent kind, optional XI2 subtype and native detail. Core motion/crossing have no button detail. Generic35 retains the actual XI2 subtype rather than the core type used internally for SDL correlation. Values copy while the original event/cookie is live; UI-worker synthetic and relative inputs remain unavailable. Existing aggregate callers stay compatible through an appended optional value. Ambient owns native message/server/desktop/input composition.

Shared three jobs pass: default8core+89XI2 packets, core-only97 packets, plus existing platform_window_test. The96 original timestamp/root/state cases/576 checks remain0 in each profile; one new native window relocation after an original motion proves client coordinates survive later window movement. Ten UI/worker synthetic records remain absent; default actual relative event remains absent. Disabling XI2 makes SDL report relative mode unsupported, explicitly unavailable rather than a passing relative check. RECORD independently checks delivered serial low16/window/root/kind/subtype/detail. Core localXY is directly recorded; this server records only32 bytes of GenericEvent, so XI2 localXY is checked against actual recorded device root minus independently measured original fixed window origin. Upper serial bits and fractional local coordinates are retained but not independently exercised. First generic-payload decode failure remains in packet-fields, before any numerical comparison; the corrected observer rejects unexpected generic payload extents rather than reading unrecorded bytes.

Existing window/key/clock/cursor/focus/capture/coordinate/icon+brush proofs pass, Vulkan validation clean. Twelve PNGs/1,156,608 RGB bytes exactly equal server-clock baseline. Viewed window/packet-checked/sheet.jpg:colour fields with white UI rectangles and native brush fills,no character/Feel. All jobs finished; frozen source fingerprints, launch profiles, logs, rc0 and comparison retained. This proves platform ingress metadata, not actual native server/posted-message runtime startup.


## 2026-10-04 18:04 — exact program-first pipeline keys, no frame gain

Sourcee61d39bca→57581ef8e moves whole-content-checked program IDs before the resource layout in the exact pipeline key. Every previous layout, attachment and state field remains present; no hash or borrowed address defines shader identity. Shared9706d940fe6b0f0323ec929da5caf482c32e799e plain/cloth native scene, volume/null and completed timing jobs all pass. Both independent uncached same-row references remain exact;36 saved native scene images/12,976,128 RGB bytes equal prior cache-checked. Held submissions/LRU and warm0 counters pass; Vulkan validation clean. Volume retains6272 null/restore words0,557700 volume/copy words0,68704 clone words0 and all source guards.

Viewed key-order/sheet.jpg12frames:Peter/Miles hold raised-arm crouches over dusk roofs,Arachnight cape behind Peter. Completed1280 alternating renderer-only7.19ms versus7.20ms before; no measurable frame improvement is claimed. The original6.67% map-key profile was901b73db9, before compact shader IDs83793b3ae; it cannot attribute that cost to current layout comparisons. Board correction posted immediately after this audit. Existing9b5090 perf is newer and already uses compact IDs: whole-run profile is dominated by cold GDeflate/Tile::Copy/Code::Build, while CPU frame work includes Occlusion::fill3.29% self/light selection1.27%. Whole-run percentages include cold loading, not a warm-only profile. All key-order jobs finished, no repeat required.


## 2026-10-04 18:13 — manual occlusion SIMD dropped before publication

Evaluated four sample lanes through existing canonical portable simd.h, preserving strict edge/depth arithmetic and std::max first-operand behavior. Single owned occlusion unit linked against frozenb4a0ec3bf published libraries compared original11 cameras plus297 controlled altitude/yaw/FOV views. Each native and portable implementation matches308 complete128x72 float buffers and620075 entity visibility rows,616 files/16,505,567 bytes0. This is a development comparison of one changed unit, not a published production result.

Native CPU time0.276s versus baseline0.235s for the whole extraction/visibility run; portable1.683s. These small whole-run timings include setup and verdict output, not renderer frames. Inspection shows Clang already emits eight-lane code for the original fill (261 instructions versus384 in the manual object); the experiment offers no measured improvement. Restored only my uncommitted occlusion change, no renderer/SIMD body modification or test queued. Failed launcher /usr/bin/time was unavailable and ran no binary; corrected Python process accounting logs preserve that failure. All probes complete; outputs/provenance retained in occlusion/lanes. Current scalar-source renderer remains unchanged.

Next cold-loading prerequisite is Archives::Archive's single cached DSAR block: actual renderer whole-run profile is dominated by GDeflate/Tile::Copy/Code::Build. Lead and anim-blend18:16 transferred narrow private BlockData cache/stats and Archives constructor/stat declarations. Decoder/model/Actor/DAT1/header parsing stay unchanged. Evaluate a bounded owning cache keyed by actual archive/block indices; retain exact extraction fingerprints and independent zero-retention reads, budget/eviction/oversize proof, then real native scene images and cold timings. No actual native streaming/AssetManager provider is replaced by this file-reader optimization.


## 2026-10-04 18:40 — bounded archive cache, delivery session next

Private DSAR block ownership ae08e00a1 (bundle129828b05) replaces the single per-archive retained block with one owning LRU across actual archive/block indices, default64MiB. Retained capacity is bounded; zero-budget and oversized blocks decode through the unchanged path without retention. The archive file streams and cache are serialized; extracted vectors own their bytes. This changes decoded-block retention only, not compression, TOC/DAT1/model/Actor parsing or native AssetManager services. Stats measure retained decoded vector capacity, excluding transient decode and returned extraction copies.

Published8bac3bf3eea313bd389362f9f853aabe5ca9412b msm2_assets_test passes:18,590,112 whole extracted bytes compare exactly across bounded, evicted, zero-retention and oversized paths. Actual262144-byte budget/peak,2 cache hits/28 evictions; fresh/oversize each31 block decodes and zero retained capacity. Four independent known extraction fingerprints and existing Actor/model/config/fur checks remain unchanged. Linux/Windows headcheck passed; no speed, runtime AssetManager or playable improvement is claimed from this check. Frozen source fingerprints/argv/result/log are in archive-cache.

The user delivery direction supersedes further renderer refinements. Next assigned gate is the actual live tse_play first-frame/menu/SDL input session on the only5090, using the unseeded downtown cache/position/tuning/graph. The real Actor creation gate remains lead-owned. Native window/input/frame evidence must distinguish actual simulation/render from retained menu images and report same-frame native draws. No new shader family or replay-only input provider.


## 2026-10-04 18:54 — actual live SDL/Vulkan/controller session

Optional live --trace observer c89e83f77→317c7ca89 is published. It records actual completed window frames, controller samples/focus/report packets, native step index, placement/camera basis, current/prior pose sizes, positive native played class/weight and actual same-frame suit draws after Game.present/WindowPresenter.present. Menu frames explicitly have no new step/draw/playback and report retained_image. This is observation only, no state or pose seeds and no native input/provider substitution.

Frozen28725dafe611cfe0be76227badf0b1cfc1a62913 actual tse_play runs the existing unseeded downtown setup195,-933,30.6973/heading150 with native ground, installed high_swings tuning/hero graph, private X11 and the5090. A single actual uinput/evdev controller drives SDL LivePad; event transitions are asynchronous live input, not a promised frame-identical recorded pad replay. Controller/device/window and preference state are owned by this bounded session; games are not running during its globally visible controller window. No guest Actor identity or replay state is supplied.

The session finishes rc0:1464 presented frames,1378 native simulation steps and86 retained menu frames. Peter1157 steps, Miles221; all simulation rows have actual234/240 current/prior pose joints, positive played class/weight, native draws10/13 and msm2_native_pose source. Controller remains connected/focused; actual completed-report packets advance1..20. Every menu row preserves simulation step count and reports zero new character draws. The real flow reaches Idle/Run→charged Jump→Fall/AirDive→Swing→release→JumpLandIdle→Idle/Run. First landing763 stays grounded397 steps; this numerical contact check is not a native Actor/ragdoll or reference acceptance claim. Camera forward/up remain actual supplied basis; max squared-length errors4.61e-7/dot6.07e-8.

Viewed all12 captures in live-play/first/sheet.jpg: Peter stands/runs, crouches to charge, goes airborne above the plaza and stands/runs after landing; authored Peter/Miles suit lists and icons open; Miles renders and runs after selection. First completed frame8.74s, subsequent mean43.3ms/warm42.3ms with Vulkan validation enabled. Validation log is clean. This is the actual window/input/Game/render path, but Game still lacks manager-backed Actor creation and no matched MSM2 reference or Feel acceptance exists. Do not report this as the delivery milestone or production-frame timing. Launch/source fingerprints, kernel events, same-frame CSV, bounded screenshot frame ranges and checks are retained.

Observed menu handover failure: A held to confirm Miles closes the menu atdisplay1242; A leaks into native gameplay at1243 and triggers an unrequested Jump1246. Lead19:03 transferred the narrow release gate. Source11912dd7f queued46f3100a4 suppresses only menu-held UI buttons until their actual release; movement/triggers/raw SDL/native snapshot and simulation timing stay unchanged. Trace adds actual gameplay_buttons and safely leaves absent post-swap state empty. Native syntax/format check passes; same real evdev integrated confirmation remains pending after harness releases its reference take. No result is claimed for the gate yet.

Final-view source audit for the Phase1 repair: caller2c4ce3b belongs native RayTracingManager::UpdateKick, while2c6603c is a generic per-context writer also reached from GrabFrameCommon/scaled view setup, and2c660fc has61 pass callers. These return addresses alone do not select the displayed primary camera. Proven path2c7ad75 supplies actualc0b17a0 view to2c65d60 (argument6), copies0x530 bytes to context+40 atscale1 then emits b5; that proves source flow, not display-role identity. Untouched complete source excerpts/call graph/hashes are in final-view/role-audit.json. Host owner is auditing the global view producer; harness alone owns capture changes. No nearest-eye substitution or new hook/default is made.


## 2026-10-04 19:42 — menu confirmation fixed in the actual live loop

Published36c715a79bbb81bb1480d92896a31118ec67895a confirms the held menu-button release gate through the same actual kernel evdev→SDL controller path, unseeded Game/graph/pose and1280x720 X11/Vulkan window. Harness19:38 released the global controller window; driver421299/app421306/device ended cleanly and were returned19:41. The driver observed1511 rows before shutdown; final CSV has1513 actual completed frames,1409 native steps and104 retained menu/swap frames. Peter1184/Miles225 steps each draw10/13 native meshes with234/240 current/prior joints and positive actual played class/weight. Sixteen Miles gameplay rows retain raw A4096 while gameplay_buttons suppresses A; he stays grounded Idle until genuine walk→Run→Idle. Peter's earlier real A/RT charge still passes. Every paused frame preserves native step count and reports no new draw/playback.

Viewed all12 live-play/release-gate/sheet.jpg captures: Peter stands/walks, crouches to charge, falls above the plaza, lands and runs beside a pillar; authored Peter/Miles menu icons and lists render; Miles stands after confirmation, walks and stops. All17 integration checks pass. Contact stays grounded399 Peter steps after first landing785. This remains graph/pose Game rendering without a real manager-backed Actor or matched native reference, not the delivery acceptance milestone. No rigid reaction/ragdoll or Feel acceptance is inferred from grounded/contact fields.

Validation is disabled for completed-frame timing: first measured frame2716.5ms, subsequent simulation mean24.31ms, warm24.36ms/p9938.91ms. Constructor work precedes this first-frame timer. Earlier43ms validation-on run and cached rooftop renderer-only7.20ms have different conditions; no gate/cache speedup is attributed to this comparison, and this timing run is not a fresh validation-clean claim. Actual live24ms frame cost is the next observed playability blocker: profile original published Game→renderer→WindowPresenter before changing dominant work. Preserve exact input/time/pose; no new shader family/refinement.

Native Phase1 source audit now identifies index0 PrimaryView via2af6620/View+f94/native table9f16520 before scene submit2cfbc60. RenderContext construction2c65d60 copies actual argument6 View0x530 into context+40;2c65fb0 emits the B5 leaf from that per-pass source. Generic ctx_view is a different global current-view pointer and cannot establish the owner. Whole repaired recordingbd79f056:100209 native outputs copy the first64 bytes of R9 exactly,87766 source pointers differ fromgeneric currentView. Same-frame PrimaryView deduplicates to1 basis on1724 frames,2 on1;67843 generic-role0 leaves include6816 different bases. Direct R9==generic PrimaryView pointers cover1394 frames only. This is coverage, not final/display-source selection. Exact ordered pointers/basis/projection digests and source excerpts retained in final-view; owner-context PRE/POST capture remains harness-owned at next natural take after cadence repair. No nearest-camera/phase shifting or invented producer.


## 2026-10-04 19:58 — real live cost attribution, no VSync change

Optional observer653f25314→b4cc8f6dc adds actual CPU wall durations for input/menu selection, native step, scene preparation/submission, SDL draw/menu enqueue and final presentation. It does not change the native timer/step/input/physics. Scene time includes prior-slot reuse waits; current-frame GPU completion is asynchronous and SDL presentation also waits on queued GPU work. No timestamp here measures GPU-only pass duration. Wording correction5b4cb905b→d06c56fc7 makes this explicit.

Original36c live1200 neutral-actual-SDL frames at1280x720 on the same Xvfb downtown view: all draw10 and Idle, warm20.97ms. Perf attaches only after actual60 completed rows, through930;1938 user-cycle samples/zero lost. 51.08% self clock_gettime and78.16% inclusive stripped NVIDIA wait-chain do not identify the specific Vk/WSI cause. Viewed6 profile/sheet.jpg frames: Peter stands in the plaza. No virtual controller/provider or pose seed is used.

Changed publishedb4cc observer run360 actual Idle rows: warm20.97497ms = input0.00725, step0.17667, sceneCPU/submit2.58005, SDL draw0.00110, menu0.000081 and final present18.20931ms. Stage sum differs from total by less than0.0043ms; all values nonnegative, native draw10/positive playback. Viewed6 stages/sheet.jpg: Peter stands in the same plaza. No real manager-backed Actor/reference/Feel acceptance. Presentation includes current queued GPU work, so it is not18ms of proven VSync delay.

One-unit development experiment changes ONLY WindowPresenter constructor vsync=false and links the pinned publishedb4cc libraries; it is not a private whole build or a production change. Same360 neutral rows: warm mean21.10535ms and final present18.31291ms. Viewed6 vsync/run/sheet.jpg: same standing Peter/plaza. No measured improvement. Experiment is dropped; fixed1/60-step loop is not sped up or given a replacement timer/pacer. Native input/QPC/simulation and production VSync remain untouched. Source hashes, exact compile/link, flags, CSV, launch and actual image bounds retained.

Next diagnostic compares unchanged publishedb4cc at the same1280 downtown position under GPU-backed gamescope/Xwayland rather than software Xvfb. The job is queued behind harness's actual reference quiet window via heavy.sh; no global controller or second game is created. Do not attribute20ms to renderer shader work until this platform comparison finishes. Actual Actor creation remains lead/physics/anim-owned; final main-view owner proof waits harness's newly added native2c65d60 source-owner captures and actual producer sequence/ready time.

## 2026-10-04 20:28 — GPU-backed live presentation and external teardown

The unchanged published b4cc8f6dcbb215ae989829e2f5791710f36ecd35 live loop completes360 neutral actual-SDL frames on the sole5090 under stock gamescope3.16.31, at1280x720/60Hz. The initial XGetImage screenshots were all black under redirected presentation; that failed visual evidence remains in live-play/compositor. Switching only capture to the actual owned gamescopectl endpoint shows Peter in the plaza, but the optional gamescope WSI layer produces Vulkan validation failures: it injects swapchain-maintenance without its instance dependency and a present-mode structure with swapchainCount0. Matching official SDL3.4.16 RenderPresent creates pNextNULL and swapchainCount1. These failed logs remain in compositor-check; no renderer feature or validation rule was changed.

Using the layer's documented DISABLE_GAMESCOPE_WSI=1 opt-out only for this owned launch, while retaining Vulkan validation, gives app rc0/360 rows, actualdraw10/positive played layer/current-prior234 on every row and no Vulkan validation errors. Warm completed-frame mean16.64630ms at60Hz; CPU API means step0.28041/scene6.89494/present9.45517ms. Scene includes preparation/submission and previous-slot waits; present includes current queued GPU work. These are not GPU timestamps or scanout measurements. Viewed all6 compositor-standard/sheet.jpg frames: native Peter stands in the sunny Los Santos plaza. No shader, simulation timestep, input, production VSync or pacing change. This is diagnostic live platform evidence, not real Actor or matched-reference acceptance.

Stock gamescope still SIGSEGVs after the app exits successfully, including with the WSI opt-out. Saved first core PID448961 proves libc exit→CVulkanDevice destructor→CVulkanCmdBuffer destructor→vkFreeCommandBuffers through device+0x208; the target0x7f5085dd4100 is absent from the saved mappings and equals the retained dispatch pointer. Official3.16.31 rendervulkan.cpp:1599 matches that call, and installed binary offsets0x1401b1/0x152738 identify both destructors. The library-unload owner and cause are not established; no app fix or clean outer-compositor exit is claimed. Core, disassembly, pointers, source hashes and exit-proof.json are retained under live-play/compositor. All own app/controller/compositor jobs have ended; no unchanged rerun is needed.

Native final-view source role is now independently complete on the fresh c9342d reference: harness/host's exact parent clock joins cover769/769 script rows, one assigned Primary basis per tick; capped B5 coverage remains labeled and actual display/image identity is still open. Host owns the Present/fence producer audit and harness owns hooks/mapping. Ambient20:13 owns narrow PlatformWindow X11 Display/defaultVisual64/context save/find/delete hunks; renderer has no conflicting WIP there. Lead owns actual manager-backed Actor acquisition, which remains the next live consumer gate. Live menu release17 checks, native pose/binding and standard-Vulkan presentation are ready for that changed integration run.

## 2026-10-04 21:04 — actual shared-file backing for the reached Expose allocator

Ambient20:51 assigned the physical file operations required by the first Expose12 native shared allocator. New PlatformFile/tse_platform_file borrows actual POSIX/CRT descriptors and owns only the shared mappings. Installed wineserver alloc_shared_object38520 calls pwrite(fd,&zero,1,grown), ftruncate(fd,grown), then mmap(NULL,grown-old,READ|WRITE,SHARED,fd,old); the complete source is retained under world-population/input-server-alloc_shared_object.asm. Backend pwrite and ftruncate preserve the descriptor position; mappings retain their physical backing and existing data through file growth. Explicit unmap accepts only an original live address of this owner; destruction unmaps remaining views without closing borrowed descriptors. Actual result/error values are returned, with no anonymous/readonly/private replacement.

Source c0dcd5ea3→8a281387f merged3c6be2d398b6f42310d3ad7c28ddadeea9df570b. Linux/Windows shared build passes; native and Windows syntax passes with Wall/Wextra/Werror. One pinned shared platform_file_test passes1/1 in0.01s: actual page4096/36,979 checks0. Independent pread/stat/position/mincore plus two separately mapped views and a forked writer prove initial offsets, file-byte preservation, one-byte zero extension, truncate/growth, cross-view/cross-process visibility, non-page-length mapping, scoped teardown and real invalid/closed/readonly descriptor errors. Original fd remains open and its offset137 unchanged. Native raw64 negative offsets/sizes reach the actual POSIX syscall error path. Test creates/removes only its own file under project scratch; no game or virtual input needed. Frozen source fingerprints/launch/log/rc retained in platform-file.

Windows resize/shared views compile, with page offsets adapted to actual allocation granularity; Windows runtime and macOS runtime are untested. Positioned writing remains an explicit operation_not_supported on Windows: synchronous WriteFile with OVERLAPPED still updates its file pointer, and seek/write/restore would race borrowers. No such approximation was added. This limitation does not block the current Linux native server path. Native session mapping/object layout, actual fd-object producer, temporary-file creation and runtime binding stay with ambient/world; the file service alone is not a boot return or Actor/playable acceptance claim.

API handed ambient/world21:03. Offered the next reached temporaryFile leaf if they supply its exact native source/path/lifetime contract; no new provider defaults or metadata created. Previous vsync diagnostic binary/object removed after the19:59 notice matured; source/hash/CSV/contact-sheet evidence remains. No own tests/jobs/controller or locks survive the completed shared-file check.

2026-10-04 21:12: the reached create_temp_file36650 first uses memfd_create with the actual installed8ad90 name wine-mapping and raw flags0x10. Added only physical createAnonymous(name,flags) and closeDescriptor leaves to the existing owned PlatformFile; native constructor/directory fallback policy stays ambient/world. Source8e0d→557a1268c mergedbb54ba3118d4c58c4dc0ed3520c7b7bc33c19bbd. Changed shared platform_file_test1/1PASS0.01s: all36,979 prior checks retained,4,108 new/41,087 total checks0. Actual fd/readlink/flags/stat and two mapped views prove caller name/flags, real OS failures and backing lifetime after descriptor close. No temporary-directory or anonymous-file substitution. Linux/Windows build/syntax positive; memfd is explicitly unsupported on non-Linux, where the native parent's fallback remains required. No new rendered session or bootstrap/Actor claim. Frozen pin/source/launch/log under platform-file/anonymous; job finished. Offered the complete36650 parent+original proof21:12 if its current owner transfers that reached integration task; no peer source edit before transfer.


## 2026-10-04 21:37 — temporary-file parent and actual kernel leaves

World transferred complete wineserver create_temp_file36650 at21:13 to unblock the same first Expose12 session mapping. New input_temporary_file.h/.cpp preserves the memfd-first path, actual temporary/server/configuration directory FD cache, execution checks, name-helper calls, ignored ftruncate/fchdir/close/unlink returns and error/cleanup order. Every reached service is mandatory; make_temp_file36140, check_current_dir_for_exec36590 and file_set_error remain explicit providers. No directory, name generator or FD identity is invented. Complete sources for all three functions were read; only the parent is ported here.

Source2bfd merged d5d521bda initially fails the two new tests at ordered name arguments: my controlled 16-byte name fixture omitted its terminator, so original code read adjacent stack bytes. Failed shared logs and changed-test-only order probe are retained in temporary-file/failed-d5d521bda and order-probe.log. Corrected fixture supplies15 characters+NUL with a compile-time16-byte assertion. Production parent unchanged. Corrected ef2ad merged4bab04b4a76144f78568b7eec27bee8c6a705fce passes native/portable2/2 in0.02s: each24000 original roots,318209 differential checks and24695 real physical composition checks,342904 total0. Original384-byte parent remains intact. Controlled callbacks exercise9167 error paths,3307 execution checks,10182 directory changes and10567 fallback names, retaining cache/error history across calls and exact non--1 negative FD/short-write comparisons. Nine missing reached services reject; unreached fallback callbacks stay unused on the fast path.

Actual original and ported parents each create four real wine-mapping memfds at rawflags0x10 for extents0,1,page+17,2pages, using checked PlatformFile leaves. Independent stat/pread, two separately mapped views and lifetime after caller descriptor close prove returned FD/extent/zero bytes/shared visibility/teardown. Actual scratch-directory descriptor is acquired and closed; physical fallback is not exercised or claimed. Parent API returned ambient/world21:26 for native session38430→37920; runtime binding remains theirs.

Ambient21:11/21:18 requested physical open/ioctl/epoll/futex leaves needed by checked native process/thread FD startup. Source34940/34a60 and subsequent2ba80/cold read in full; added only PlatformFile openDevice(path,rawflags), ioctlEvent(fd,request,input8B), createPoll(size), controlPoll(epfd,operation,fd,packed12B), probeFutexWait and errorNumber. Caller retains environment/strtol ordering, support/cache selection, native object metadata, error translation and descriptor ownership. Requesting-thread errno is read directly, never globally cached. ioctl copies the8-byte input because native caller ignores writeback. Linux uses actual syscalls; unsupported non-Linux kernel services remain explicit.

Sourceab1c merged a29a3a8ac3ceda05a6815df58880eea74f96d4c6: Linux/Windows headcheck and native/Windows Wall/Wextra/Werror syntax pass. One shared changed+retained2/2PASS0.01s: actual /dev/ntsync device identity/CLOEXEC, four auto/manual/signaled event FDs independently read/set/reset, epoll_create128 flags and packed12-byte ADD/MOD/DEL/readiness/index/zero plus failure returns, five-zero futex_waitv(-1/EINVAL) and three simultaneous requesting-thread errno values.61 new checks0; prior41087 physical-file checks unchanged. Each owned event/poll/device descriptor and pipe is closed and independently checked. Artifacts/pins/source fingerprints/logs in platform-file/kernel; no rendered run or boot return claimed.

Both watchers finished rc0, named PIDs dead, no own game/controller/GPU/lock jobs. APIs handed ambient21:37 for the same first Expose boot. Native object/session/thread/Desktop/token binding is still required and owned by ambient/world/vehicle/audio; lead owns actual Actor Create/Place. Live render/menu gates remain ready for that changed consumer run. No unchanged shader/session rerun or new helper-family expansion is needed. Narrow physical provider/consumer failure offer remains open.


## 2026-10-04 22:05 — real UID for the reached SID/Admin startup

Ambient requested the physical UNIX getuid leaf at21:53 and resumed this owner at21:59. The current actual cold process path reaches init_user_sid687f0 and token_create_admin69380; their installed source calls getuid directly. Added PlatformFile::userId() returning the actual POSIX UID, preserving requesting-thread errno. Non-UNIX hosts throw a required-service error rather than inventing a UID or using an OS/guest process ID. Native SID construction, standard file/unsigned parsing and security descriptor policy remain ambient/audio-owned.

Source b16b4ebe4→da3c451b1 merged26f619f2ab78d8bdca6f054e06a4bc38eac921b7. Native/MinGW Wall/Wextra/Werror syntax and shared Linux/Windows headcheck pass. One changed shared platform_file_kernel_test1/1 passes0.01s: actual UID1000 matches /proc/self/status and independent getuid, four different prior errno values survive the call. Seven new identity checks plus61 retained physical device/event/poll/futex/thread-errno checks pass with0 mismatches. The unchanged file suite was not repeated for this leaf-only change. No identity changes, game, rendered frame, native token or boot-return claim.

Frozen source hashes, published pin, launch and logs under platform-file/uid. Watcher finished rc0 and named PID is dead; no own locks or game/GPU/input processes. API returned ambient22:05 for the same actual SID/Admin bootstrap. Live rendering still awaits lead's actual Actor Create/Place/normal Scratch integration; previous continuous SDL/Vulkan session evidence remains diagnostic. Resume for the next concrete renderer or physical provider failure, not unchanged captures or later shader refinement.

## 2026-10-04 23:05 — observed BODY model manager startup

Lead22:36 transferred the first actual BODY referenceA4070B70 requiring ModelManager9f16630. New owned msm2/model_resources.h and actor/model_resources.cpp compose original static2653f0, full vf0 startup2b20140 and record2b044b0; canonical UID/AssetStorage/bitmap reused. Required live RenderEnable/ModelSubsetGpuRegistrySize plus Scene.ModelSkinSubsetMax remain explicit. Installed ctor identities/raw16B bitmap constants and caller scope/lifetime are supplied. No cold default-record substitute, loaded-state promotion or forced disabledGPU. Full sources read; complete copied-record and call-order proof includes overlapping16B copies, partial allocation failures, live allocator mutations, zero/negative/large capacities, qword-rounded GPU lookup and ignored false default-builder result. Linux/Windows headchecks positive. Shared8c7f91586 native/portable model_manager2/2PASS1.95s; each5000 original ctors+12000 aliasrecord+6000 startup roots/114000 whole-state/result/order checks0;8 complete original body guards intact. Physical allocator/GPU/default/CRT services controlled, not actual GPU/Actor startup.

Lead22:48 then assigned concrete GPU/default producers. Complete2c8a6e0 and2b04250 parents now compose resource creation, profile save/restore, SRV/UAV cleanup/live rereads/zero-clear and six ordered primitive builds, fallback copies/borrowed names/material rows/unit headers. Original parents remain intact; actual resource/device/profile and geometry children are mandatory typed services, never default answers. Original GPU initial-data stack slot writes preserve retained caller value. Native default raw AL is accumulated before comparison7. Shared d863e6216 new model_registry native/portable2/2PASS0.76s, each30000GPU/210000+20000default/140000 whole-state/order checks0,22500 releases/5000 clears; partial allocation, authored string bytes and retained arena/heap tails checked. No new render/capture, loaded Actor/boot/GPU/Feel milestone claimed.

API returned lead in data/scratch/engine-render/model-manager/runtime-handoff.md. ActualRender containera002608/nameRender/objectc144400/metadataa000690,size2d8/178fields: byte0 RenderEnable, signed+20 ModelSubsetGpuRegistrySize. Bootstrap+100 Init2fedbe0 ->2ff2370; +D8 Reset2fec560 ->2ff2370; +E8 fieldreset2fed360 ->2fef030 (earlier callback label corrected on board). Scene c144bc0+8 ModelSkinSubsetMax supplies budget. Anim-blend owns Render defaults/source, lead sole container/registry. Mandatory GPU creation2cdb260/contextc0afad0, SRV/UAV/resources/profile and geometry children2b02280/2b026d0/2b032e0/2b002a0/2b01460 remain live binding prerequisites. No unbounded helper expansion before the actual consumer names its next reached child.

Frozen source hashes/launch pins/test.log/rc in model-manager and registry. Both watchers finished0/dead; no own app/game/GPU/controller/quiet locks. RootSTOP/DONE absent; platform socket pair narrowhunks transferred ambient22:49, no overlap with model work. Prior live360-frame/current-prior renderer and physical-file/UID evidence retained; real manager-backed Actor remains lead integration task.


## 2026-10-05 00:29 — required Model GPU services and physical backing

The normal BODY ModelManager consumer still requires live GPU context/resources before loaded Actor placement. Renderer owns that context/device/view/lifetime binding. Existing model manager/registry parents remain checked; vehicle's five default geometry builders are now published at0e9469900, with actual managed upload/material/bounds and Sphere Havok services still required. Lead owns Acquire/loader/Place and actual Settings/TLS; no manager state or disabled-GPU fallback is supplied.

Native buffer descriptors, object creation and realization now compose2c52af0/2cb0410/2cb01c0/2cd17e0/2cd0b70/28f5380. Shared descriptor4c7a101f9 nativeportable2PASS, each200k roots/1.6M checks0; object08574911b nativeportable2PASS0.73s, each24k/192k0; realizationa1ccefc1c nativeportable2PASS0.75s, each30k/210k0. Upload/reuse/map/residency/lazy registration/destruction providers remain required. Failure outputs/order/live rereads and reference counts retain native semantics. Actual GPU clear and heap restrictions were independently checked on the5090: correctedc9e4a1c96 gpu_buffer_test108 cases/37,803,348 words0. Shared77a937463 actual placed-heap+retained buffer+queue3PASS0.75s:27 real GPU copy/clear frames/101,035 words0,247 guards; retained37.8M+1.18M words0, validation clean. A single real heap owns shared Vulkan storage; offset/capacity/aliasing and mapped lifetime remain caller/native allocation decisions. No forced committed-allocation fallback.

Full owner constructor/allocation31cd810/31d2320, init31dcbe0, budget31dba20 and counter2a4ee20/31dbce1 are ported in gpu_owner.h. Shared0afe6fa41 nativeportable2PASS0.84s, each22k original roots/84k whole-arena/result/order/fault checks0; nine original bodies intact. Device2/Device3/Adapter4 queries, actual Architecture feature, locks, budgets, fence and counter providers are mandatory. Shared e4e7e4bd9 gpu_device_memory_test1PASS0.18s physically queries the actual5090: five usable memory types, eight independent driver-bracketed samples/52 packing+attribution checks0 and five guards. Real DEFAULT/UPLOAD4MiB allocations/releases change actual usage; all sampled fields equal both independent brackets on this pin. VK_EXT_memory_budget is required; no fixed VRAM fallback. Wine/vkd3d architecture/reservation semantics were checked against primary source. This physical API proof is separate from the native owner's controlled-service comparison.

Full CreateResource2cdb260 now composes checked BufferDescription and typed texture/reuse/profile/device/log services in gpu_factory.h. Shared83dd83ef7 nativeportable2PASS0.75s, each24k original roots/96k whole-state/output/result/order checks0:7481 reuse/no-profile calls,2355 buffer/10656 texture paths,8739 failures. Original factory and buffer-description bodies remain intact. Partial output/HRESULT/profile restoration, callback mutation and positive nonzero HRESULT are retained. Required texture providers are explicit, not default implementations. All tests used matching published shared builds; frozen launch/source hashes/logs are under model-manager/{buffer,object,realization,heap-flags,placed-heap,owner,device-memory,factory}. Completed watcher PIDs are dead; no own locks/games/captures. This batch contains CPU and physical-buffer checks, not a new rendered session or loaded Actor/boot/Feel claim.

Remaining normal runtime binding: actual GPU allocator/cache31cf450/31d1c90/31d17a0, tracked object allocation30f7460/free30f74e0 and stats, SRV/UAV/lazy/residency/lifetime services, then owned Msm2GraphicsResources bound to Game's real GraphicsDevice and borrowed SettingsHost/Heaps. Character's allocator transfer returned to lead00:26 after unsupported-model failures; no retries or model/auth changes. Physics CPU-cache handoff requested00:20, awaiting ACK. Renderer continues its own reached view/context path. No unchanged rendering or component replay is needed before the changed consumer reaches these services.
