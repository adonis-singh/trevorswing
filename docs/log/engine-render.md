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
