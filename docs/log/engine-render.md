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
