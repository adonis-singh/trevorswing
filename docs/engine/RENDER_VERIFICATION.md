# Render verification

How the engine renderer is compared with GTA V Enhanced, which metrics are used, what tolerances count as a pass,
and which parts of GTA's rendering are reproduced.

## Oracle workflow

1. The gta workstream captures oracle shots in the game (`gta/harness/oracle_shots.py`): every camera in
   `engine/tools/cameras.txt` at times 0800, 1300, 1930 and 2300 in weathers EXTRASUNNY, OVERCAST and RAIN.
   The world is frozen (clock paused, no ambient peds or vehicles, no wind, player hidden), HUD and radar are
   hidden, and the scripted camera is set exactly. Output: `data/gta/oracle_shots/<camera>/<HHMM>_<WEATHER>.png`
   (1920x1080) and `oracle_shots.json`, which records the camera the game reports it rendered
   (GET_FINAL_RENDERED_CAM_COORD / ROT / FOV) and the clock and weather read back per shot.
2. `volumes/.venv/bin/python engine/tools/oracle.py` converts the rendered cameras to
   `data/engine/oracle/cameras.txt`, renders every shot with `tse_render_views` into
   `data/engine/oracle/renders/<camera>/<HHMM>_<WEATHER>.png`, and runs `render_diff.py batch` into
   `data/engine/oracle/diff/` (`summary.md`, `summary.json`, one panel and one JSON per shot).
3. The panel per shot shows reference | engine on top and |difference| x4 (max channel, per-tile MAE printed) |
   1-SSIM below.

Capture requirement: with the clock paused, GTA's light direction (render timecycle frame +0x6f0, which drives the
directional light and the shadows) does not follow SET_CLOCK_TIME; it is taken again only at a camera cut, while
the sun vector (+0x6d0, sky) follows at once (gta_lights_peek.py, data/engine/oracle/sun_peek.json, 2026-10-01).
Every shot must therefore be cut to its camera after its clock is set. The 2026-10-01 04:41 capture
(oracle2-20261001-044147) set the clock after the cut, so its shots are lit by the light direction of the clock at
the cut; its tier results understate the renderer at day (engine against the fresh-session 1300 repeat set:
lum_bias within +-0.024 on all 11 cameras, against up to +0.189 on that capture). The current capture,
oracle3-20261001-233931 (`data/gta/oracle_shots`, cut after the clock set, per-shot sky and cloud hat peek), against
the engine at cd6d78e8: 132 shots
ssim 0.7692, mae 0.0420 (0.7344 / 0.0796 on the 04:41 set), tier 1 28/132, tier 2 72/132 (5 and 36 on the 04:41
set); tier 1 fails on grad_corr in 104 shots.

GTA draws its scene slightly larger than the requested camera's projection, by an amount that depends on the
camera: against the ideal camera its visible LOD lights sit at x / y scale 1.0018 / 1.0039 (persp_from_south, 1517
lights), 1.0010 / 1.0012 (persp_mazebank_close), 1.0005 / 1.0021 (persp_street_level), the same in two sessions,
while the engine's sit at 1.0000 / 1.0001; SIFT matches of geometry give 1.003-1.005 horizontally, 1.006-1.017
vertically. A forward eye offset of 0.2-2 m fits GTA's lights better than a scale. Not the cause: the game viewport
(eye, 1 / tan(fov / 2) at 0x142e97860 / 0x142e97874), GET_FINAL_RENDERED_CAM_COORD and the occlusion viewports all
have the requested camera; every full-screen quad of the frame samples (0, 0)..(1, 1) (gta-re/hook/specs/quad.spec);
GTA renders at 1920 x 1080 and the window is 1920 x 1080 at 0, 0. Rescaling the engine render by 1.003 gives ssim
+0.04 and grad_corr +0.085 on 33 shots (grad_corr >= 0.6 in 23 instead of 11), so most tier 1 grad_corr failures
come from this offset, not from shading.

Game settings of the capture (from the prefix's `settings.xml`, read only): 1920x1080, TAA (AAType 2, sharpen 1.0),
anisotropic filtering 4x, shadow quality High with soft shadows level 2, SSAO type 2, depth of field on, motion
blur 1.0 (no effect with a still camera), all ray-traced features off.

## Metrics (engine/tools/render_diff.py)

All metrics are computed on 8-bit sRGB images scaled to [0, 1], over the pixels not excluded by the mask.

| Metric | Definition | What it detects |
|---|---|---|
| psnr | 10 log10(1 / MSE) over RGB | overall error, dominated by large differences |
| ssim | mean SSIM of luma (Rec. 709 Y of the sRGB values), Gaussian window sigma 1.5, K1 0.01, K2 0.03 | local structure and contrast |
| mae | mean absolute error over RGB | average error |
| p95 | 95th percentile of the per-pixel max-channel error | the error of the worst 5 % of pixels |
| lum_bias | mean(engine Y - reference Y) | exposure / brightness offset (signed) |
| grad_corr | correlation of Sobel gradient magnitudes of Y | geometry and texture alignment, insensitive to global lighting |
| tiles | mae and ssim on an 8 x 6 grid | where the error is |

Masks: rectangles in reference pixels can be excluded per shot (`exclude` in the manifest). The oracle shots hide
the HUD, so no rectangle is excluded by default.

## Tolerances

The engine cannot match GTA bit for bit: GTA's frame has temporal antialiasing with jitter and history,
depth of field, dithering and animated clouds, and the scene contains things the engine does not draw
(see the lists below). Tolerances are therefore statistical, per shot, in two tiers.

**Noise floor.** A shot captured twice by the game differs by TAA jitter, dithering and cloud motion. The floor
for a camera is the metric between two game captures of the same shot (`oracle_shots.py` run twice; the diff
tool's `pair` command on the two captures). Until repeated captures exist, the floor is taken as PSNR 40 dB,
SSIM 0.98.

**Tier 1, geometry and textures (required for every shot):**

| Metric | Tolerance |
|---|---|
| grad_corr | >= 0.60 |
| tiles with ssim >= 0.4 | >= 80 % |

This tier checks that the same objects, LODs and textures are drawn in the same places. It is independent of the
lighting model.

**Tier 2, lighting (per shot, for the reproduced lighting features):**

| Metric | Tolerance |
|---|---|
| lum_bias | within +-0.03 |
| ssim | >= 0.70 |
| psnr | >= 22 dB |
| p95 | <= 0.25 |

A shot passes tier 2 when all four hold. A failure is attributed to a feature by the per-tile error map (for
example, tiles over water or sky) and recorded in `docs/log/engine-world.md` with the shot name.

These numbers are the targets set before any oracle comparison. They are revised only with evidence (the noise
floor from repeated captures, or a measured contribution of a not-reproduced feature from a shot where the feature
is absent), and every revision is logged with the reason.

## Reproduced

Ported from the game's shader bytecode (fxdb `sga_win32_60_final.awc`, decompiled to GLSL with dxil-spirv and
spirv-cross; see `engine/tools/shaders/`). File and container numbers refer to `data/engine/shaders_glsl/`.

| Stage | GTA program | Engine | Status |
|---|---|---|---|
| G-buffer, most world effects | PS_DeferredTextured* (03727 default, 04580 normal_spec, 03969 normal, 05315 spec, 06580 decal, 05766 emissive, 05995 emissivenight, 05240 cutout, 06836 decal_emissive_only, 06872 decal_emissivenight_only, 03879 default_detail, 04221 normal_detail, 04926 normal_spec_detail, 04762 / 04990 its _tnt / _dpm_tnt, 04515 normal_diffspec_detail_dpm_tnt) and VS_TransformD | gbuffer.vert / gbuffer.frag | albedo, bump normal, specular intensity / exponent / fresnel, tint palette, vertex ambient occlusion with distance fade, emissive, decal alpha, alpha clip; detail maps (two DetailSampler taps at detailSettings.zw and 3.17 times that, masked by the spec map alpha, the diffuse alpha for diffspec or 1, scaling albedo and specular intensity by 1 - detailSettings.x times mask times the tap sum and adding detailSettings.y times it to the bump; oracle 132 shots mae .0216 -> .0215, 30 better, 3 worse by at most .0002); the emissive-only decals (the night window overlays of the downtown LOD towers) with their fxdb blend state 0: albedo rgb and GBuffer3 b by source alpha |
| Directional light and ambient | PS_directional_standard (09872) | lighting.frag | specular remap, fresnel, normalised Blinn-Phong, natural and exterior artificial ambient, directional ambient, emissive, 4-tap shadow average; gb3.a > 0.5: SSAO on both ambient occlusions; gb3.a <= 0.5 (trees, billboards; raytracingFlags.y 1): ambient times SSAO times max(x, (c + (b + a x) x) x) with x = SSAO^4, a = 2.0404 albedo - 0.3324, b = 0.6417 - 4.7951 albedo, c = 2.7552 albedo + 0.6903 (linear albedo per channel) |
| Fog | PS_DepthEffects (09504), PS_FogRays (09516, pass 73 drawn live; 09517 High only at PostFX 3) | fog.frag, fograys.frag | distance fog with height falloff, sun / moon / east / near colours, haze; colour scaled by the fog rays (half-resolution sun visibility over 8 cascade taps along the view ray, depth-aware upsample) times fogray_intensity (globalFogRayParam.x, live 0.914 / 0.948 at 08:00 / 13:00 EXTRASUNNY; 0 in rain and at night). globalFogRayFadeParam is the live constant, its source not traced |
| Exposure | PS_Lum* chain (09443-09447), PS_CalculateExposure (09551) | exposure.comp | mean luminance and exposure curve, adapted state |
| Tonemap and grading | PS_CompositeMBHighDOFExtraFX (09492, postfx technique 1 pass 49) with VS_PassthroughComposite (02784) | tonemap.frag | lens distortion (timecycle vars 197..200) with chromatic aberration on red, filmic curve blended bright / dark by exposure, vignette, desaturation, colour shift / correction, gamma 1 / 2.36; live cbuffer from engine/tools/gta_postfx_peek.py; lens artefacts and light streaks (PS_LensArtefacts 09557, PS_LightStreaksBlurLow/Med/High 09559-09561, the 8 ghosts of lensartefacts.ymt, LIGHTING_CONSTANTS section 9) added by the composite: 132-shot A/B MAE 5.03 to 5.00 levels, night shots up to -0.45. Dithering is on in GTA and not reproduced |
| Trees and foliage | PS_PropFoliageDeferredNC (06105 trees, 06143 trees_normal_spec), PS_PropFoliageDeferredLod (06122), VS_PropFoliageDeferred (01151, 01252) | gbuffer.vert / gbuffer.frag (DF_TREE) | alpha test on 2 x alpha x AlphaScale, normal blended to +z by UseTreeNormals, unsquared spec, SelfShadowing in GB2.a, ShadowFalloff in GB3.a (foliage lighting branch); no wind. The tree programs do not read gAlphaRefVec0, so their cutout bucket (3, every tree material) adds no alpha > 0.5 test (it did before: thinner canopies); shadow casters clip as PS_CascadeShadows_texture (06119, 06207, 06227) |
| trees_lod2 billboards | VS_PropFoliageDeferredLod2 (01275), PS_PropFoliageDeferredLod2 (06221 / 06222), VS_Cascade_PropFoliageLod2 (01281) | billboard.vert, billboard_shadow.vert, gbuffer.frag (DF_BILLBOARD); importer packs uv0 = (uv0 - 0.5) x uv2, col1 = uv2.x, tan = uv3.x (cache_format.h) | corners offset by treeLod2Params along the camera right/up blended by uv3.x to the horizontal axis and world up; entity rotation cancelled as in GTA (gWorld transposed, then gWorldViewProj); normal treeLod2Normal; GB2 (0, 1, 0.4999, 1). The cascade pass uses the engine's cascade axes (the cascade setup is inferred) and pushes the quad 0.3 x size away from the sun. 44,895 materials, 1,592,952 vertices. Oracle (stale 04:41 capture, against the 18:24/19:04 runs, with the tree alpha change): 132 shots ssim 0.7258 to 0.7277, mae 0.0802 to 0.0801 (46 better, 44 worse); gta_raycast_overview better in all 12 conditions (ssim +0.008 to +0.018) |
| Sky | vs_sky_velocity_sun_moon_clouds (03025), ps_sky_normal_sun_moon_clouds (09750; 09766 has the same colour), ps_perlin_main (09807); variant as fn_b1cca0 | sky.vert / sky.frag / perlin.frag | the skydome.ydd mesh at 20000 m centred at (cam.x, cam.y, horizonLevel): azimuth and zenith gradient, sun glow (Cornette-Shanks with sunConstants), dome fog, clouds (perlin noise map drawn each frame, NOISE16_p edge and overlay detail, small clouds, cloud colours, sun and moon scattering, dither); stars as ps_sky_velocity_all (09767): the starfield texture (skydome.ytd, fn_b745e0) at the dome's second uv x 12, clamp(2 t - 0.1) x sky_stars_iten (fn_1c2cd60 sky table +0x4f4) x (1 - cloud cover), none inside the moon (1 - n.moonDir < 0.000545). persp_mazebank_close 2300: 25 of GTA's 74 stars within 1.5 px of an engine star after a 2-3 px shift, the shift growing towards the top of the frame (the moon is about 4 px off too): the dome centre height horizonLevel (0x1441526a4) is taken as 0, the peek records GTA's value |
| Sun shadows | PS_ShadowRender_CSM_ST_CLOUDS_POISSON16_RPDB_GNORM (10109) resolve (technique 19 read live) | shadow.vert / shadow.frag / shadow_resolve.frag | 4 cascades in a vertically stacked atlas, cascade splits of fn_42a270 (0.93 log + 0.07 uniform from 0.5 to 256 m times dir_shadow_distance_multiplier, along the frustum corner ray; equal to the live table at 4 cameras), cascade selection with texel margin, 16-tap Poisson PCF, edge fade and the distance fade of gCSMShaderVars_shared rows 0.w / 1.w (view depth F/2 to F, F the last split, 0x42c137; equal to the live values), result squared, times the cloud shadow (cloudnoise at world xy / 3500 through the gCSMSmoothStepTexture curve of fn_42f890) and the fog shadow height term (fog_shadow_*), multiplied into GB2.a |
| Face culling | rasterizer records of the fxdb effects (after the five program lists: u32 count at +0x5c, 16-byte records fill, cull (1 none, 2, 3 back), ...) | renderer.cpp pGbuffer / pDecal (back), pGbufferTwoSided (trees) | the map effects (default, spec, normal_spec, decal, ...) have no record, so the default state, back-face culling; the trees effects carry cull-back and cull-none records and are drawn two-sided (which record their deferred passes select is not decoded); terrain, emissive and water carry one cull-2 record, taken to belong to mirrored passes (inferred). Before: the inward-facing shell of dt1_21 (the tower under construction east of the Maze Bank) covered its facade, whose normals then faced away from the roof spotlights (persp_mazebank_close 2300: MAE 0.0636 to 0.0519, facade region 0.130 to 0.074) |
| Entity LOD selection | fn_312f30 (scan), lodDist at load (entity +0xa8), per-level scales 0x1442e2ba0 (fn_c580a0, overrides fn_1c26750) | core/world.cpp visibleEntities | lodDist = the LOD parent's childLodDist, else floor(1.5 x own) for orphan HD, else own (entity or archetype): 395 of 395 entities of visscan persp_mazebank_close 2300; range lodDist x scale[lodLevel] + 20 from the LOD parent's position, alpha 255 to 0 over the last 20 m, a parent hidden once all its children are in range and kept at 255 while one fades in: 298 of the 323 in-frustum, in-range entities are in GTA's list (the rest: the scan's occlusion, next row). Scales 0.95 / 0.95 / 0.9 / 0.7 / 1 / 0.9 / 1 (HD, LOD, SLOD1-3, orphan HD, SLOD4) as both gta_lights_peek shots read them |
| Occlusion | box test fn_1ef9c20 (silhouettes 0x142945aa0, projection and clip fn_1f02460, samples fn_1f037f0 with the edge tests fn_1f04430 / fn_1f04b60); callers fn_2c0c20 (entity lights, from fn_3ef140), fn_2c15c0 (LOD lights: the falloff cube, bias 0), fn_946680 (scan entities: the world box, when scan +0x114 bit 2) | occlusion.cpp, lights.cpp, renderer.cpp | ymap box occluders and occlude models rasterized into a 128 x 72 depth buffer (64 x 36 cells of 2 x 2 samples); boxes, light volumes and entity boxes tested against it as GTA does. Visscan persp_mazebank_close 2300 (`occlusion_oracle.py entities`, view-mask bit 15 as the main view): 379 of 383 matched entities agree (GTA visible 325, engine keeps 322; GTA occluded 58, engine occludes 57; the misses are 3 LOD emissive boxes and one slod3). Street level 2300: 686 LOD lights against GTA's 698 (1575 without occlusion). LOD lights with flag bit 25 make no light (8,628 of 52,496). Buffer against GTA's (`occlusion_oracle.py depth`, gta_raycast_car 2300): log-depth correlation 0.979, 9074 of GTA's 9216 covered pixels covered, uncovered 0 in both; GTA stores the engine's inverse depth x 10033 (p5-p95 9953-10172; the raster viewport's k is 1e-4), so its light test bias 0x142ea00a0 (1e-4) is 1e-8 in the engine's units (the engine uses 0). Near planes (0.1 m) and the test rectangle (the full buffer) are not checked |
| Entity lights | PS_pointCM_exterior (09968), PS_spotCM_exterior (09889), PS_capsule_standard (10004); light list fn_310410 / fn_3ffa50 / fn_3fa7b0 | light.vert / light.frag, lights.cpp | drawable and fragment lights of the drawn entities: attenuation, cone, capsule segment, culling plane, specular. Each light is a light entity in range while its centre (a spot's box centre, half the falloff down the cone) is within the owner's lodDist x 0.9 + 25 m (visscan: distances of the listed light entities to 0.1 m, alpha-0 entries up to 4.9 m past the range). An archetype light with a nonzero lightHash takes the owning entity's CExtensionDefLightEffect instance with the same hash (2,741 instances in the import; the dt1_21 roof prop_wall_light_11 lights have intensity 0 there). Exterior lights carry CLightSource flag 2 (fn_400560), so the owner's alpha fades only lights with a light fade distance (fn_3fa6b0). A light without a light fade distance (and without flags 0x6000018) fades out over 40-50 m from the eye (fn_3f4600, 0x14288866c), the others over the 10 m before their fade distance (with the 1000 m default before: persp_mazebank_close 2300 MAE 0.081 to 0.054 in all three weathers, persp_street_level 2300 0.060-0.073 to 0.054-0.067, no other shot of the two cameras changed) |
| LOD lights | PS_{point,spot,capsule}CM_instanced; fn_404210 | light.vert / light.frag, lights.cpp | CLODLight + CDistantLODLight of the loaded lodlights ymaps, category distances 250 / 750 / 2500 m with the camera-height scale, time and distance fades, diffuse only |
| LOD light sprites | VS_DistantLights3d (00049), PS_DistantLights (00187); fn_406700, fn_b405d0 | distant_lights.vert / distant_lights.frag, lights.cpp | medium and large LOD lights as camera-facing distant_light sprites beyond 180 / 1250 m, hour fades 20:00-06:00, minimum size, fog, distance boost, waternoise twinkle |
| Coronas | VS_corona / PS_corona (00033 / 00164); CPU: fn_400100 (entity lights, after fn_3ef140), fn_2c15c0 (LOD light job, fn_314200 parameter block 0x143d57ed0), fn_b3a850 (record), fn_b3b0b0 (per view), fn_b3b9b0 (quads), fn_b22640 (draw); settings misc.coronas.* / lodlight.* (fn_b3cab0) | coronas.cpp, lights.cpp, corona.vert / corona.frag | entity light coronas (coronaSize, coronaIntensity x sprite_brightness, the interior size blend and small-LOD fade) and LOD light coronas within lodlight.*.corona.range (rgbi intensity x hour fade x coronaIntensity x 32/255, spot facing test); per view the cone fade (intensityScaleGlobal), size x sizeScaleGlobal x 0.5 plus the screen-space expansion, z-bias towards the eye, size ramp-up facing a spot; quads of the corona texture (r^4) added to HDR without depth test, occluded by 24 depth taps in the vertex program, faded at the screen edge, near the eye and by fog; layer multipliers 0.5 + 0.5 (LOD coronas one layer). persp_mazebank_close 2300 (corona_peek): GTA's 28 records are 7 entity coronas (the 6 dt1_21 roof spots of dt1_21_top_shell within range, b0fffc at intensity 10, and prop_worklight_03a at 0.4), 17 LOD light coronas at the same roof spots and 4 others; the engine makes the same 7 entity coronas at the same positions, colours and intensities. Brightness at the six roof dots (sum over 30 x 35 px, GTA / engine): 114/121, 127/127, 148/143, 157/147, 143/141 (the spots draw no deferred light at that distance in either: the 50 m cutoff of the entity lights row) |
| Sun and moon discs | vs_moon / ps_moon (03059 / 09800), vs_sun / ps_sun (03061 / 09803); fn_b1cca0 (fans, blend sky + 0x65c, depth-stencil sky + 0x660) | skydisc.vert / skydisc.frag | after the dome: moon then sun, each a 90-vertex fan (radius disc size x 250) turned to face the camera at direction x 20000 + dome centre, drawn on sky pixels and added weighted by the sky's alpha; sun colour sunDiscColorHdr mixed with the dome fog, moon the moon-new texture lit by the lunarCycle phase, faded near the horizon and by fog. The moon direction, cloud scroll and lunar phase depend on the clock date (`render_views --days`; the story save used by the captures is at day 3516, 2009-08-17: GTA's sky timer and moon direction match it on every peeked shot, cloud_oracle.py checks both). persp_mazebank_close 2300 EXTRASUNNY (04:41 capture, day 3516): GTA's and the engine's moon cover y 75-165 / 79-168, x 803-850 / 803-850 (3,354 / 3,388 px), same phase; engine 5% brighter (mean rgb 139,164,212 vs 132,156,205). The sun disc is not yet in any shot |
| SSAO (directional obscurance) | effect ssdo, technique SSDO_Compute (fn_33b970) run by fn_346e30 for SSAO technique 12 (setting 2, fn_339fe0 0x142886448): 12271 DownscaleInputRandom (pass 25, fn_4a41c0), 12251 6samples_dualRadii_2SSRO (DO pass 3, from 0x142fa61e4), 12257 UnpackUpscaleTemporal (pass 10, fn_34f620); state read from the dump (resolution index 0 at 0x142fa61e0, divisor table 0x1424a6658) | ssdo_downscale.comp, ssdo.comp, ssdo_upscale.comp, ssdo.glsl, renderer.cpp ssdoConstants, lighting.frag | one random depth per 4 x 4 output-pixel block (blue_noise_64 layer 0 offsets) to linear depth; at quarter resolution the checkerboard min / max depth of the 2 x 2 gather, the 6-sample spiral at two radii (obscurance_radius_min / max scaled by the projection and clamped to screen_space_width_min / max), the bent-normal sun term and ssao_inten x 0.25 as the exponent, packed with the half depth and normal; upscaled per pixel from the best of 4 dithered taps by normal and depth cost (upscale_dither_radius) and, where that tap is within 0.002, blended with the history clamped to the taps' mean +- 1.5 sigma (ssdo.temporal_blend_taa_on 0.8, two alternating history targets). Each render runs 32 frames of the three passes with the frame phase 0-15 (0.8^32 = 8e-4 of the first frame left), GTA's steady state for a static camera, for which the history reprojection is the identity. Lighting multiplies the natural and artificial ambient occlusion by it where GB3.a > 0.5 (09872 with raytracingFlags.y 1). Constants: SSAOParams0 / 3 / 4 / 5 and projParams as fn_346e30 builds them, from visualsettings ssdo.* and the timecycle. Oracle, all 132 shots against the run without SSAO: ssim 0.7277 to 0.7344, mae 0.0801 to 0.0796, better in 97; every camera's mean better (persp_street_level +0.015, gta_raycast_traffic +0.012), 2300 shots unchanged on average (-0.0005). On persp_street_level and persp_mazebank_close the first frame alone gave 0.7283 against 0.7322 for the 32 temporal frames |
| Cloud hats | VS 03071 / 03075 / 03068, PS 09828 / 09820 / 09824 / 09841 / 09814 (clouds_fast, anim, animsoft, soft, altitude); fn_b28320 / fn_b28e90 (draw), fn_b14c10 / fn_b2cd00 (settings) | cloudhat.vert / cloudhat.frag, renderer.cpp hatDraws, src/core/cloudhats.cpp | clouds.xml frags and layers (v_clouds.rpf drawables) drawn after the fog, alpha over, depth-tested in the shader (infinite variants on sky pixels only, soft variants faded by scene depth); world matrix from mRotation, the frag angle, mScale and mCamPositionScaler; settings from cloudkeyframes.xml by weather and time (tse_hat_settings: 6 peeked shots, worst difference 3.8e-6); which frags are active, their angle and uv scroll and the layer alphas are game state (`render_views --hats` from gta_lights_peek.py hat_state) |
| Temporal antialiasing | PS_Temporal (09643; TemporalAA technique 0 pass 0, fn_350630 from fn_300010 @0x302362, cbuffer read live by gta_taa_peek.py) | taa.comp, taa_resolve.frag, renderer.cpp kTaaFrames, globals.glsl eyeRay | the 8-frame jitter cycle, frame i sampling (H2(i) - 1/2, 1/2 - H3(i)) pixels from the centre (projection shear and eye rays); per frame the current-frame reconstruction over the 3 x 3 taps with GTA's weights exp(-3.571441 \|t + jitter\|^2) (fn_308db0 @0x30924f, the live UnjitterSampleWeights to 6e-8), each tap in the tonemapped space c / (1 + luma(c) x exposure); the output is the mean of the 8 frames, mapped back by c / (1 - luma x exposure). For a static camera the history reprojection is the identity and the history weights (TemporalAAParams0.zw) only set how fast the screenshot converges to that mean, so the mean over the cycle is the expected TAA output. SSDO's 32 frames are spread over the 8 (25 in the first). Replaces the 2x supersampling. Oracle, 132 shots against the supersampled run: ssim 0.7692 to 0.7888 (better in all 132), grad_corr 0.513 to 0.528, mae 0.0420 to 0.0421, tier 1 28 to 31, tier 2 72 to 73; render time unchanged (0.25-1.3 s) |
| Terrain layer blending | PS_TexturedDeferred of the terrain_cb_w_4lyr effects (06456, 06461, 06466, 06471, 06475, 06485, 06503, 06511, 06529, 06533, 06546, 06554), VS_TransformDeferred (01440, 01491) | gbuffer.vert / gbuffer.frag terrain() (DF_TERRAIN), renderer.cpp classifyTerrain | four layers weighted by colour 1 ((1-g)(1-b), (1-g)b, g(1-b), gb, times 1-r; saturated for albedo), by the lookup map (_cm) or lerp(lookup, colour 1, colour 0 alpha) (_2tex_blend); _2tex layers 1-3 at uv1; bump maps except _lod; _spm specular from the height maps' green; GB2.a the vertex self shadow (saturate(n . -L) - bumpSelfShadowAmount) x 9 plus the albedo term; _tnt tint. Dry. The 10 materials with unresolved textures stay on the generic path. Oracle, 132 shots against the TAA run: unchanged except gta_raycast_overview (psnr 20.46 to 20.51) |
| Fur grass shells | VS_FurTransformD_Zero..Seven (01118-01125, _mask 01126-01133), PS_FurDeferredTextured_Zero..Seven (06079-06086, _mask 06087-06094) of grass_fur and grass_fur_mask | gbuffer.vert / gbuffer.frag fur() (DF_FUR), renderer.cpp classifyFur; importer: drawables.tsc uv2 / uv2geoms | eight draws per geometry, layer k at the position plus k furLayerParams.x along the stored normal; discarded by the distance fade, dithered with GTA's interleaved gradient noise (gTemporalDitherEnableFlags 0xbeefb read live, frame offset gTemporalFrameNumber & 63) from furAlphaDistance.x to .y, none beyond .y; layers 2i and 2i+1 clip on fur_grass_rgba4_i green and alpha against furAlphaClip; albedo x lerp(furLayerParams.w, furShadow, fade x strength) with strength the vertex alpha (_mask: times furMaskSampler at uv1, and the albedo times diffuseHfSampler at uv2 x furUvScales.w); bump at furUvScales.z uv (sdiTrilinearWrapClamp), spec at furUvScales.x uv (sdiTrilinearClamp); GB1.a saturate(128 n.z - 127). No shadow technique, so no shadow casting. 380 grass_fur and 334 grass_fur_mask materials; the Legion Square lawns of the gta_raycast cameras are 20-80 m away, so GTA draws their shells only in the fade band and the base mesh shows through (before: the shells' pale texture drawn flat at every distance). Oracle, 48 shots of the four street cameras against the terrain run: gta_raycast_car psnr 21.63 to 21.86 (11 of 12 better), gta_raycast_overview 20.51 to 20.62 (12 of 12), gta_raycast_traffic 21.47 to 21.49 (10 of 12), gta_swing_roof unchanged |
| Reflection map | fn_44d110 (cube to paraboloid, mip blur), reflection phase vtable .rdata 0x25eb390 (BuildDrawList fn_44b420, UpdateViewport fn_44a980), per-face commands fn_44c220 / fn_44e1d0, corona thunk fn_b22620 / fn_b3b0b0 (VS_corona 00033); reflection G-buffer techniques of the map effects (03744 default and its _tnt / emissive / normal_spec, 03745 alpha clip, 06114 trees, 06463 terrain); deferred_cube cs_directional_cube (12224); PS_directional_standard (09872) lookup | renderer.cpp reflection block, reflection_gbuffer.frag, reflection_light.frag, terrain.glsl, reflection_parab.frag, reflection_blur.frag, lighting.frag | a 512 px cube (at 1920 x 1080) centred 0.1 m ahead of the camera, faces one at a time: the sky with the reflection pass's constants (hdrIntensity, sun and fog colours times reflection_hdr_mult), then the opaque world into a face G-buffer (diffuse squared, vertex normal, natural and artificial ambient scales packed as GTA's programs do; terrain unsquared with its bump normal; back faces culled, trees two-sided), lit by the sun and the natural / artificial / directional ambients (no shadow, no specular) and fogged from the cube centre, then the coronas added per face (fn_44c220 queues the corona draw fn_b22620 with view 3; quads sized for a 90 degree face, occluded by the face depth); then paraboloid level 0 and the 6-level mip blur, sampled by the lighting's reflection term. Oracle, 132 shots against head 687eeb52: mae 0.0210 to 0.0205, ssim 0.9410 to 0.9453, psnr 30.95 to 31.32 (65 better, 41 worse); persp_street_level better in 12 of 12 (mae -0.0029), gta_raycast_car worse in 8 (+0.0010, its plaza floor already too bright without the reflection) |

### Timecycle to constants (verified)

`engine/src/core/lighting.cpp` is a float32 port of the game's timecycle update and constant setup as specified
in `docs/engine/LIGHTING_CONSTANTS.md` (function addresses in the exe dump): float16 keyframe storage with the
game's truncating conversion, time samples with hold durations, weather then time then region interpolation, the
`nextgen` modifier with the game's blend types, the visualsettings multipliers, the sun and moon orbit from
time.xml (sun weight, moon phase dimming, minimum light elevation), lighting_globals ambients and directional
light, all globalFogParams except [0].zw, fog colours, the tonemap curve selection, and the main-pass
sky_system_locals (sky gradient colours, zenithConstants, hdrIntensity, sunColorHdr, sunConstants).

Differential test: `engine/tools/tc_check.py` runs `tse_tc_dump` and the reference `engine/tools/tc_constants.py`
over 599 conditions (17 weathers x 17 times x 2 regions, weather blends, camera heights, dates, low-sun) and
compares 339,633 values bit for bit: 0 differences (2026-09-30). Spot checks of the specification against the
exe dump: the sun angle constants (6, 20, 14, pi/2, pi, 3pi/2 at 0x1c2b54f..0x1c2b5ce) and the
gLightNaturalAmbient stores (0x3f3782..0x3f37ec, `.w = 1 / (1 + wrap)`).

Still inferred (not traced in the game code): globalScalars (1, 1, 1, 1), globalScalars2.xyz (y = night emissive
switch from the visualsettings vehicle light times), ExposureParams0-3 (visualsettings exposure curve and the
timecycle exposure range), vignette off, the cascade boxes (bounding sphere of each slice; GTA's cascades 1-3 are
3-6 % smaller and its cascade 0 is a fixed 4.98 m box placed elsewhere, fn_429480 not ported), who writes the split
table, the shadow map resolution, the blend that combines the shadow resolve with GB2.a (multiply).

World box modifiers (step 1 of fn_1c25a80) are applied from the ymap boxes (world.tsc `tcmods`) with fn_cf72c0's box
setup and fn_cf5db0's weights at the camera (Timecycle::boxWeights). tc_check's second part compares the engine's
frame at the camera with GTA's live frame (gta_postfx_peek, data/gta/tc_live): 6 shots (milehigh, mazebank, street
0800 EXTRASUNNY, overview 1300 EXTRASUNNY, street 2300 OVERCAST, mazebank 2300 EXTRASUNNY), 406 variables each,
0 differences beyond 1e-4 relative (2026-10-02). These cover buildingTOP (dir_shadow_distance_multiplier 2.5),
reducewaterREF, reflection_correct_ambient, ReduceDrawDistanceMAP at partial weights and lightpolution at night
(ambient and fog colours, fog_hdr). Not compared: the filmic set, which GTA overwrites in the frame (unused while both
overrides are 0), and lod_mult levels (fn_1c26750 overrides, applied by the renderer). The modifier order is the
cache's (the timecycle_mods files'), assumed to be the game's index order.

## Not reproduced

| Feature | Effect on the diff |
|---|---|
| Screen-space contact shadows | off in the timecycle (lights.screenshadow.numSamples 0) |
| Tree shadow alpha reference | gAlphaTestRef (g_more_stuff +0x60) of PS_CascadeShadows_texture is not read from the game: 0 |
| Tree wind and micro-movement | static trees |
| Cloud positions | the cloud scroll (speedConstants from the game's sky timer) and noisePhase (wind-driven) are game state: without `render_views --sky` (values from `gta_lights_peek.py` sky_state) they are 0, so the clouds have GTA's shapes and colours but not GTA's positions |
| Sky plane | not drawn |
| Cloud hat selection and animation | which frags are active (random per weather change), their rotation angle, uv scroll and layer fade alphas are game state: without `render_views --hats` no cloud hats are drawn |
| normal_diffspec*, terrain parallax | normal_diffspec* drawn with the generic G-buffer path; the terrain _pxm effects without their parallax (POM within 20 m of the point 8 m ahead of the eye, ShaderQuality 2), as with POMFlags.x 1 |
| Fur dither frame | the fur fade dither is offset by gTemporalFrameNumber & 63; the engine uses the TAA frame 1..8, GTA's frame number at the capture is not known, so the 15-25 m dither pattern differs |
| Water surface | not drawn |
| Reflection map contents | the cube draws the main view's entity list at the main view's LOD: the reflection phase's own selection (reflection_lod_range / reflection_slod_range, timecycle 0x600-0x60c) has no reader located in the Enhanced exe. The cube's coronas are the main view's frustum-culled corona records, so lights behind the camera have none. Not in the cube: local lights, cloud hats, sun and moon discs, decals, trees_lod2 billboards, grass shells, transparent objects. reflection_tweak_interior_amb / exterior_amb / emissive have no reader either, so the main ambients are used and the emissive term is 0 (gReflectionTweaks (1, 1, 1, 0), fn_bff6d0). The near-clip dither of gRTReflectCubeNearClip (within 1.25 cm) and the cube centre's vehicle-roof and water clamps are not ported. G-buffer formats RGBA8 (GTA's not read) |
| Water reflection | not drawn |
| SSAO frame phase and specular occlusion | the SSDO noise phase of the captured frame (frame counter 0x142e9722c & 15) is not known, so the dither of GTA's last frame is not reproduced (the engine ends on phase 15). AO.y (the SSRO specular occlusion) is not computed (no ported lighting program reads it). The SSDO samplers are taken as point / clamp (not read from the effect) |
| Corona flares, rotation and visibility lists | no lens flares (fn_b3bfd0); both layers drawn unrotated (GTA rotates them by a runtime phase); of the LOD light job's three hash lists only the frame's light sources (fn_3fa7b0, 0x143d37690) is applied, the other two (0x143d386a0, param block +0x1a8) are not traced; reflection views and underwater fades not drawn |
| Light selection after occlusion | lights_peek persp_street_level 2300: 7 entity lights against GTA's 6, 3 the same; the engine's occlusion buffer drops 2 of GTA's and keeps 4 that GTA drops (before the owner frustum test below); GTA's sixth (radius 18, intensity 8, at -261.1, -973.2, 47.9) matches no imported light. persp_mazebank_close 2300: none in either (the 50 m cutoff of fn_3f4600; 19 in the engine before). LOD lights with flag bit 31 are kept (fn_2c15c0 drops them under the setting bit 0x143d58070 & 2, not traced; 32 lights); the shadow-caster occlusion (a directional test against a second buffer) is not ported. A LOD light is skipped when a kept entity light has its hash (fn_b63b20: the owner's world box x 10 and the light's 2d effect index, lookup3); the hashes agree for 11105 of the 15105 entity lights with a LOD light at their position (the 4000 others have a box up to 0.3 m off, per entity, likely a stale bake, so both stay drawn). An entity's lights are made only when its world box is in the main frustum (the scan lists no off-screen owner: gta_raycast_car 2300, 8 of the engine's 28 Legion lights before); owners listed for another view only (view mask bit 0) are not ported, 2 of GTA's 20 Legion lights |
| LOD fade dither | fading entities (alpha < 255) are drawn opaque |
| LOD light sprite twinkle phase and occlusion texture | the twinkle noise is sampled at phase 0 (GTA: the frame timer); sprites behind the scene depth are dropped (GTA scales them by 1 minus an unidentified screen texture) |
| Car light streams (distantlights.carlight*, CDistantLights) | none |
| Lit windows of LOD buildings at night | darker far towers than GTA |
| Transparent objects (alpha bucket) | blended into the G-buffer instead of forward lit |
| Puddles (the GBuffer1 alpha mask), reflections on wet ground, rain particles | wetness darkens and raises specular as GTA's G-buffer programs do; no puddles, ripples or rain streaks |
| Depth of field, lens flares, dithering | none. The lens artefacts' ghost and streak blend states are not decoded (inferred: ghosts and composites add, blurs overwrite). Light rays (SSLR) are traced and add nothing in GTA: their cutout reads their own output, which starts cleared (LIGHTING_CONSTANTS section 9) |
| TAA history clip, sharpening and the mask paths | the history's variance clip (TemporalAAParams5, gamma 1.25) is not applied: the engine outputs the mean of the cycle, while GTA's last frame weights recent frames more (by frame time) and clips the history, so edges differ by the jitter phase of the captured frame. The stencil (_15), entity mask and velocity (_14) paths, the depth-dependent history weight and TemporalAAParams3/4/6 are not ported. The SharpenParams handle of the TAA object (word +0x32, fn_2d20d0) is read by nothing, so no sharpen is applied (an LDR sharpen of the engine renders lowered ssim) |
| Bloom: the bright-pass source | inferred (full-resolution HDR at 1 / screen texel offsets; docs/engine/LIGHTING_CONSTANTS.md section 9). The composite's blend state is traced (blending off, from the fxdb pass records); with the additive blend assumed before, night pixels above level 64 were 10-30 levels brighter than GTA (persp_mazebank_close 2300 MAE 7.2 to 5.0 levels, p90 109 to 98 against GTA's 90) |
| Interiors (MLOs), peds, vehicles, particles, batch grass | not imported (oracle shots have no ambient peds or vehicles); batch grass is the ymap grass instance lists (grass_batch, VS 01106 / PS 06076): 371 batches, 182,453 instances over the region, draw distances 30-100 m; no oracle camera is within range (nearest instance 96 m from persp_street_level), so the oracle has no batch grass pixels |
| Parallax, tessellation | flat surfaces |
