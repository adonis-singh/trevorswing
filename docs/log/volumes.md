# GTA collision extraction + attach volumes log

Owner: GTA collision / attach-volume workstream. Code in `volumes/` (see `volumes/README.md`), outputs in
`data/gta/` (gitignored). Reads game files only; never runs GTA V or MSM2.

## Handoff

Updated 2026-09-30 22:30. No locks held. Running (detached, started by this workstream):
`measure_ledgepaths.py midtown/{0..3}of4` (logs `/tmp/mlp_*.log`), then `merge midtown 4`.

Current task (session 2): decode MSM2 LedgePaths, generate LS ledge paths, v1 fixes.
- Done: LedgePaths layout decoded (entry header, curve blob, flag bits, CustomPointLaunch block), decoder
  `volumes/msm2/ledgepaths.py` (all 1,797 tiles, 670,159 paths -> `data/msm2/ledgepaths/ledgepaths.npz`),
  encoder + DAT1 writer `volumes/lpformat.py` (`check` re-encodes MSM2 linear paths: 2,755/2,755 match, floats
  within 2e-6), Midtown geometry measurement `volumes/msm2/measure_ledgepaths.py`.
- v1 fixes coded, not yet regenerated/compared: rooftop stages (tier on a roof, <= 37 m above it, not boxed) get
  panels from the roof instead of the street (the stray interior panels at GTA (0, -690) were a 7 m ridge on a
  249 m tower); podium fill counts enclosed tower holes (more street boxes); `compare_stats.py` adds panels vs
  local street (same probe as MSM2's measure_panels).
- Next: merge Midtown measurement, write `volumes/MSM2_LEDGEPATHS.md`; `volumes/gen_ledgepaths.py` (candidates ->
  MSM2 records + `.tslp` runtime + C++ check); regenerate v1 + compare; renders; README; log entry.

- Works: v1 volumes (`volumes/gen_volumes_v1.py` on `volumes/tiers.py`), 10,547 volumes, calibrated per
  `volumes/MSM2_CONVENTIONS.md`; runtime file `.tsvol` with Python writer/validator (`runtime.py`) and C++ reader
  and query (`runtime/tsvol.h`, checked by `runtime/tsvol_check.cpp`); format-neutral launch/corner candidates
  (`candidates.py`); MSM2 vs GTA table (`compare_v1_stats.md`); evidence renders listed in the 2026-09-30 v1 entry.
  `volumes/run.sh` runs the whole pipeline.
- Half done / waiting: launch-point and perch data. No `docs/re/pointlaunch.md` yet; MSM2 keeps perch and zip-launch
  markup in the baked `LedgePaths` asset (layout not decoded). When the port-launch workstream documents what the
  targeting reads, convert `data/gta/features/candidates.npz` (ledge chains, roof corners, pole tops) into it.
  Corner markup needs nothing (docs/re/abilities/swing-corner.md).
- Next steps: (1) if attach-points.md gains the registry order or a height filter, match it in `tsvol::View::query`;
  (2) panels on sloped / stepped roofs produce some interior setback panels (e.g. around GTA (-30, -720)), which
  could be filtered by requiring the outside to be lower for the full run; (3) once the harness can run
  `IS_IPL_ACTIVE`, align `default_mask()` with the story-mode IPL state and regenerate.

## 2026-09-30

### Tooling (15:40–15:50)
- CodeWalker.Core cloned to `~/Games/tools/CodeWalker` at `485d56b` (2026 master, gen9 support), used
  as a library from `volumes/cwextract` (.NET 10). Only Linux fix needed: `volumes/codewalker-linux.patch`
  (RPF relative paths). Keys: `GTA5Keys.GenerateV2(GTA5_Enhanced.exe)` finds the AES key; NG tables come
  from CodeWalker's `magic.dat`. Smoke test: `x64i.rpf` scanned, 159 entries, 142 child RPFs, no errors.
- `GameFileCache.Init` on Linux: 103 DLCs, 10,663 ybn, 5,420 ymap, 80,937 ydr, 10,607 ydd, 42,017 yft
  indexed, **0 init errors**, 5 s.
- Python venv `volumes/.venv` (numpy, scipy, matplotlib, trimesh, shapely, open3d 0.20 for 3.14).

### Collision layers and flags (checked on extracted data)
- Layer 0 plain `.ybn`: type flags MAP_MOVER|MAP_HORSE|MAP_COVER|MAP_VEHICLE (+MAP_WEAPON on 4.06M tris),
  545k tris FOLIAGE. `hi@` (layer 1): MAP_WEAPON only, include PROJECTILE|WEAPON_TEST|CAMERA_TEST, 7.04M tris
  of weapon-detail duplicates. `ma@` (layer 2): no flags. Kept: plain files only. CodeWalker's
  `EBoundCompositeFlags` labels are shifted by one bit against GTA's ArchetypeFlags; the index uses GTA names.
- Unprefixed files with layer 1 are IPL map-group bounds (`fiblobbyfake_2`, `rc12b_default_2`, ...).

### DLC overlay check
- 1,171 in-region cache map nodes are not in `YmapDict` (e.g. `dt1_00_strm_0`). Tried falling back to the
  newest archive containing them: produced 74 base/`hei_` ybn pairs and 249 base/`hei_` ymap pairs loaded
  twice (19.2M tris). Conclusion: the heist DLC replaces whole archives with `hei_`-renamed files;
  CodeWalker's active dictionaries are correct. Fallback reverted; skipped nodes counted in stats.

### Extraction result (`volumes/run.sh`, region x [-1100,700], y [-1500,100], min prop height 3 m)
- 323 exterior ybn files, 10,316,600 tris. 1,068 ymaps, 70,255 entities in region+60 m; kept 6,389
  props (2,007 ydr, 4,382 yft physics). Skipped: 1,042 LOD, 7,880 flag-4, 14,717 without collision,
  40,227 shorter than 3 m. 0 unhandled bound parts. Total 8,008,670 verts / 12,474,864 tris / 6,712 records.
  Extract time 14 s; full pipeline 2 min 13 s.
- Most common kept props: prop_streetlight_01 (660), prop_bush_lrg_01b (240), prop_streetlight_03c (238),
  prop_traffic_01a (171), prop_fnclink_03c (167), prop_aircon_l_03 (163), prop_sign_road_05a (162),
  prop_traffic_01b (161).
- Default state (no IPL group, no scripted ymap, no FOLIAGE): 11,624,406 tris.
- 106 scripted ymaps and 35 map-group ymaps in region; their entities (234 with collision) are all < 3 m
  (checked with min height 0), so no kept prop is IPL-gated.
- IPL-gated ybn collision excluded from the default state (group: tris): sf_musicrooftop 148,567,
  dt1_05_rubble 3,950, m24_2_legacy_fixes 3,936, m23_2_sc1_03_reds 2,820, dt1_05_hc_req 1,664,
  coronertrash 1,588, fiblobbyfake 1,416, m25_1_carwash 1,176, tr_tuner_shop_mission 906,
  m24_2_garment_factory 803, tr_tuner_shop_strawberry 755, fbi_repair 732, rc12b_fixed 714,
  m24_1_bailoffice_vinewood 652, xm3_security_fix 636, dt1_05_hc_end 624, and 21 groups under 500 tris.

### Verification renders (`data/gta/renders/`)
- `topdown_height.png` (full region, 1 m ray-cast heightmap, 592 of 2.88M cells without a hit),
  `topdown_landmarks_zoom.png`, `persp_from_{south,southwest,east}.png`, `persp_{mazebank,fib_iaa,milehigh}_close.png`,
  `persp_street_level.png` (street lights and signal poles visible).
- Landmarks (`landmarks.json`; street = 5th percentile of heightmap within 150 m; footprint = connected
  cells > street + 30 m around the top):

| Landmark (query xy) | Top z | Roof z (p90) | Street z | Height over street | Footprint bbox (x, y) | Tris in footprint | Top record |
|---|---|---|---|---|---|---|---|
| Maze Bank Tower (-75,-818) | 325.2 at (-69.5,-809.5) | 325.1 | 28.3 | 296.9 | [-99.5,-50.5] x [-846.5,-790.5], 2,142 m² | 24,216 | hei_dt1_11_0.ybn |
| FIB building (136,-749) | 278.2 (radio mast) | 265.9 | 29.5 | 248.6 | [98.5,173.5] x [-781.5,-717.5], 3,219 m² | 19,266 | prop_radiomast01 |
| IAA building (110,-620) | 278.4 (radio mast) | 265.9 | 30.6 | 247.7 | [102.5,163.5] x [-674.5,-606.5], 2,994 m² | 14,636 | prop_radiomast01 |
| Mile High Club (-150,-950) | 305.2 (crane) | 268.2 | 25.9 | 279.3 | [-194.5,-67.5] x [-1054.5,-933.5], 6,651 m² | 95,618 | hei_dt1_21_0.ybn |

  Maze Bank's roof z matches the widely used roof coordinate (-75, -818, ~326; ped origin about 1 m above
  the roof). FIB and IAA are the twin towers and give identical roof heights. Mile High Club shows the construction
  crane in `persp_milehigh_close.png`.

### Features (`volumes/features.py`, `data/gta/features/`)
- 5,102,433 real faces (triangles + boxes; tessellated round primitives excluded), 6,135,359 welded verts.
- Ledge/roof edges: 1,339,513 candidates, 476,918 segments pass the ray tests, **96,670** merged edges
  (59,466 top-exposed, 591 km total). Edges with no surface below at all were buried under the terrain
  sheet (building collision extends below ground); they are rejected.
- Vertical corners: 910,485 candidate edges, **79,343** corners after chaining, ground clipping, span >= 3 m
  and exposure test.
- Poles: **2,184** prop poles (street lights, signals, signs, masts) + **4,528** vertical ybn primitives
  (2,072 of them tree trunks).
- Boxes: **1,515** oriented tier boxes in 235 buildings; 349 non-box footprints (fill < 0.5) skipped.
- Renders: `features_topdown.png`, `features_topdown_zoom.png`, `features_persp_{mazebank,fib_iaa,street,overview}.png`.

### Open
- IPL state in story mode is not known from files. The GTA harness can query `IS_IPL_ACTIVE` for the groups
  above and the default mask can then follow the real state.
- Corners include facade detail (pilasters, fins, faceted round towers); needs prominence filtering once
  MSM2's volume format and corner markup (`SwingCornerMarkup`) are documented.
- Boxes are heightmap-based: no overhangs, non-rectangular tiers only kept when fill >= 0.5.

## 2026-09-30 v0 volumes in MSM2's SwingVolumes layout
- `assets/ATTACH_DATA.md` (asset agent) now documents MSM2's baked volumes: 116-byte records (row-vector 4x4
  transform, half extents, center, radius, u0, flags), 0.4 m facade panels with local +Z outward and local
  Y up (flags AttachToInterior), solid boxes (flags 0), about 1 m cubes on trees and props (CustomLineAttach),
  and bridge slabs (AttachToBottom). Midtown median is 112 volumes per 130 m tile.
- `volumes/gen_volumes_v0.py` converts the features into that layout (GTA world space; axis mapping
  `(x,y,z) -> (x,z,-y)` in the README). Added to `run.sh`. Output `data/gta/volumes/gta_swing_volumes_v0.npz`.
- Counts: 8,205 facade panels, 505 solid boxes, 4,640 pole-top cubes, 1,489 tree-top cubes, **14,839 total**.
  195 occupied 130 m tiles, median **71** per tile, max 193 (MSM2 Midtown median 112). The difference is mostly
  heightmap tiers merging facade setbacks and no bridges or canopies yet.
- Renders: `data/gta/renders/volumes_v0_core_3d.png` (520 m square around Maze Bank; towers are wrapped
  tier by tier, with spire boxes on top, visually similar to `data/msm2/renders/attach_tile_i22_3d.png`),
  `volumes_v0_milehigh_3d.png` (the construction site gives a messier wrap: panels on crane and scaffold
  tiers, and some upper-tier panels begin mid-air because a lower tier is tested only at the face midpoint).
- Open: bridges (flags 1), canopy slabs (17), per-face bottom height instead of midpoint test, flag-bit
  and handedness confirmation from MSM2 code (RE agent).

## 2026-09-30 v1 volumes calibrated to MSM2 conventions, candidates, runtime, evidence
- Conventions measured on MSM2 Midtown (101 tiles) and city-wide: `volumes/MSM2_CONVENTIONS.md` (panels, boxes,
  trees/lights/antennas/flags, bottom-face slabs, canopies, density and gather), with the flag semantics from
  code (attach-points.md sections 4.1 and 5: bit0 bottom face unless bit1, bit1 +Z only, bit4 six faces unless
  bit1; flags 3 acts as 2). New script `volumes/msm2/extra_conventions.py` -> `midtown_extra.json`.
- Key numbers: panels 0.4 m thick (93%), outer face on the wall (p50 0.00 m), bottom 1 m below street (p50 -1.00),
  68% of setback panels also go to the street, top at the roof (p50 0.00), width p50 10.1 m, split limit ~60 m;
  1,797 street boxes (long side p95 55 m) and 1,291 elevated boxes (HVAC, bulkheads; long p95 41 m); trees >= 12 m
  marked (58-67% vs 2-4% below), 4 cubes 3.49 m below the top at 0.44 x half width; street lights and signals
  never marked; slabs 3 m thick, 15 x 4 m p50, top on the deck (p50 -0.02 m); canopies not marked (bottom-face
  coverage of overhangs p50 0%).
- v1 rewrite: `volumes/tiers.py` (slabs, tiers, outline runs, wall snap, local street) replaces `facades.py`;
  `gen_volumes_v1.py` labels facade_panel 6,099, tier_box 321, roof_box 546, tree_point 2,412, mast_point 42,
  flag_point 53, deck_slab 894, deck_light 180 = **10,547**; flags 0: 2,503, 1: 1,074, 2: 6,152, 16: 818.
  v0 problems fixed: upper-tier panels now start at the street (no mid-air bottoms), panels of a tier sample only
  that tier (no 300 m panels in open air), bridges/overpasses as deck slabs, canopies detected and excluded,
  corners filtered by prominence (candidates below).
- `compare_stats.py` (same `tile_metrics` code on both games): MSM2 | GTA high-rise (15 tiles) | GTA urban (144):
  volumes per tile p50 115 | 85 | 64; per 1000 m2 facade 1.96 | 1.57 | 3.94; facade coverage street faces
  0.45 | 0.51 | 0.52, setback faces 0.68 | 0.65 | 0.59; panel width p50 10.1 | 7.5 | 7.4 m; panel bottom minus
  street p50 -0.85 | -0.53 | -0.35 m; 65 m gathers over 128: 76% | 39% | 6%. Table: `volumes/compare_v1_stats.md`.
- Candidates (`volumes/candidates.py` -> `data/gta/features/candidates.npz`): 8,867 ledge segments in 3,979 chains
  (91 km), 2,637 roof corners (from 79,343 raw vertical corners), 4,441 pole tops. Swing corners need no markup:
  `SwingCornerMarkup` only carries AllowBoostCornering (default 1), targeting is a ray fan
  (docs/re/abilities/swing-corner.md).
- Runtime: `.tsvol` unchanged in layout, 1.32 MB, 58 x 52 grid of 32 m cells; added `tsvol::View` with `query()`
  to `runtime/tsvol.h`; `runtime/tsvol_check.cpp`: all records unit right-handed frames, 20,000 random 65 m
  queries equal brute force (mean 64 results, 0.7% over 128). Query semantics documented in the README.
- Evidence (reviewed): `data/gta/renders/compare_v1_l24_mazebank.png` and `compare_v1_l24_fib.png` (MSM2 Midtown
  tile_l24 vs GTA 128 m squares at (-150, -880) and (60, -760), same camera, MSM2 axes); `v1_mazebank.png` and
  `v1_fib.png` (320 m squares, perspective + top view by label); `candidates_mazebank.png`, `candidates_fib.png`
  (raw corners vs ledges / roof corners / pole tops). Maze Bank is wrapped per tier with a crown roof box; FIB and
  IAA towers wrapped per tier; freeway decks east of FIB get slabs; plaza edges get short panels.
- Open: few street boxes in GTA (20 vs 1,797 per sample) because downtown LS buildings are irregular and fail the
  rectangle test, coverage is still comparable; interior setback panels on sloped/stepped roofs; handedness of
  MSM2 space inferred from data only; MSM2 registry order for the 128 cap unknown; launch/perch format pending.
