# GTA collision extraction + attach volumes log

Owner: GTA collision / attach-volume workstream. Code in `volumes/` (see `volumes/README.md`), outputs in
`data/gta/` (gitignored). Reads game files only; never runs GTA V or MSM2.

## Handoff

Updated 2026-10-01 03:15 (swarm agent `volumes`). No locks held.

## 2026-10-01 10:55 LS parkour ledges and railings from placed props; perch density per roof-edge cell
- Point perches: per 100 roof-edge cells LS has 7.1 (p50) against MSM2's 5.5, so the per-tile gap (36 vs 78) is
  building density, not missed rooftop objects (`compare_ledgepaths.md`, new row).
- The main extraction keeps props only from 3 m tall, so small props were never in the collision. A second run of
  the extractor with 0.3 m (`data/gta/collision_props`, 42,305 records, 22 s; `run.sh` and README) gives their
  collision without changing the shared data.
- `gen_ledgepaths.py`: `prop_ledge` (MSM2 parkour-ledge header, PerchType 0 / InteractType 2, flags 0x19) loops
  around flat prop tops 0.4 to 2 m above the ground, and `railing` (PerchType 2, flags 0x40000ed) lines along thin
  long props; rules in the docstring and `MSM2_LEDGEPATHS.md` section 6. First pass had loops on the base
  footprint (support p50 1.04 m; tops are narrower than bases), trees and lamps (trunk tops under foliage) and
  cones and hydrants (no flat top); fixed by the top outline 0.1 m inside, the highest-vertex test and the
  quarter-centre flatness test. Result: 9,667 prop ledges (support p50 0.00 m, drops 1.16 / 0.80 m, length 2.04 m;
  MSM2 0.00, 0.95 / 0.72, 2.16) and 1,198 railings (chain-link and security fences); 23,843 paths in all.
- `compare_ledgepaths.py` probes the LS side on `collision_props` (MSM2's side includes its props); existing kinds'
  numbers unchanged. New pairs ledge / prop_ledge, beam2 / railing.
- Checks with the new `.tslp`: `tslp_check` ok (DAT1 matches, 20,000 grid queries match brute force); `ledge_world`
  and `perch_host` pass; `launch_snap_oracle` 4 x 20,000 cases, `launch_host` 1,294 launches, `wallrun_contour_oracle`
  1,679,807 checks, 0 mismatches.
- Render `data/gta/renders/ledgepaths_l24_props.png` (MSM2 tile_l24 beside LS (-144, -1008), gold prop ledges,
  orange railings).
- Open: CustomPointLaunch spots (decode the block's actor reference and exit direction first), awnings, first-floor
  trims, roof railings inside building models.

Session 3: LedgePaths at runtime, ported with difftests (`docs/re/ledgepaths.md`, 2026-10-01 entry below).
- Works: `port/ledge/` (`msm2/ledge.h`): loader curve init, curve queries, LedgePathHunter constructor config,
  Update (list 3 range, spheres), filler (bounds, accept, side, entry), `HunterFrame`, LedgeRef refresh
  `RefreshEntry` 0xfa9d80. Host objects `volumes/runtime/ledgeworld.h` (`tslp::LedgeWorld`). Test-set spec
  `harness/hook/specs/testset/ledge.spec` (lp_ref/lp_refoff added after the 02:52 re-record); tests `tests/ledge/`
  (README) read it from the sessions in a test set file; all pass on dev/ledge-5 (`tests/ledge/dev.txt`).
- Open: (1) run the ledge difftests on the test set once the 02:52 re-record is promoted (ledge_ref needs the
  next re-record), then set the PENDING row; (2) who writes the list 3 range override +0x4c8b4 (50 in recordings;
  no direct field reference besides the constructor and Update).
- LS generation: roof-edge support p75 0.01 m (MSM2 0.01); point perches 36 vs 78 per tile (pole_perch +
  roof_perch). Not generated: railings, parkour ledges, CustomPointLaunch records; raised planters east of FIB
  get roof-edge loops.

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

## 2026-09-30 LedgePaths decoded, LS ledge paths + .tslp, v1 fixes
- Format (`volumes/MSM2_LEDGEPATHS.md`, loader and packer RVAs there): DAT1 type 0xD8CC8FD1, count section
  0x752C4A43, entry section 0x5804E6D5. Each entry is a mat4, actor id, link, u64 flags (LedgePath +0x78), u16
  material, u8 flags2, u8 PerchType, 4 padding bytes, then a curve blob (AABB, point/up/coef/length/sample arrays,
  loop, curve type), then an optional 0x78-byte CustomPointLaunch block (bit 25) and a 4-byte targeting helper
  (bit 24). Decoder walks all 1,797 tiles to their section end: 670,159 paths, 4,156 km, 1,345 tiles non-empty,
  47,580 CustomPointLaunch records. `lpformat.py check`: 2,755/2,755 linear Midtown paths re-encode (325 exact,
  rest within 2e-6; bytes E+0x5c are per-tile padding).
- Kinds measured against Midtown geometry (`measure_ledgepaths.py`, 101 tiles; `analyze_ledgepaths.py`): roof edges
  are PerchType 3 flags 0xed (55 per tile, 14.9 m p50, support 0.00 m, 0.1 m inside the edge, 66% over a >= 6 m
  drop); point perches PerchType 4 (78 per tile, 0.2 m, rooftop HVAC and umbrellas); street-light tops PerchType 1
  flags 0x140048 (8 per tile, 0.44 m, 5.31 m above the street); railings PerchType 2; parkour ledges InteractType
  2 (369 per tile); CustomPointLaunch on fire escapes (928 in Midtown).
- LS generation (`gen_ledgepaths.py`): 8,732 paths, 29,344 points; `validate` decodes the DAT1 with the MSM2 decoder
  (max diff 0.00012 m). `runtime/tslp_check.cpp`: "ok: 8732 paths, 29344 points, DAT1 4725648 bytes walks to its end
  and matches, grid 58x52 ..., closest point within 0.0000 m".
- MSM2 vs LS (`volumes/compare_ledgepaths.md`): roof-edge cell coverage 0.55 vs 0.53; path length p50 14.9 vs
  12.2 m; points p50 3 vs 3; support p75 0.01 vs 0.49 m (coarse snap alone 1.25 m, unsnapped 3.41 m); open sky 0.78
  vs 0.88; loops 0.22 vs 0.09; light perches 8 vs 10 per tile; point perches 78 vs 13 per tile.
- v1 fixes: rooftop stages get panels from their roof (218 tiers; ridge panels at GTA (0, -690) now span 241-249 m
  instead of 30-249 m, `data/gta/renders/v1b_setback_check.png`); podium fill (urban street boxes 179 -> 196);
  `compare_stats.py` measures panels against the local street: reach 0.929 MSM2 vs 0.925 urban / 0.882 high-rise
  (tile street 0.825 vs 0.589 / 0.557). Totals 10,231 volumes (panels 5,736, tier_box 345, roof_box 569).
- Renders (reviewed): `data/gta/renders/ledgepaths_l24_mazebank.png`, `ledgepaths_l24_fib.png`,
  `ledgepaths_fib_close.png` (MSM2 tile_l24 beside the GTA area, LS roof edges red, pole perches cyan, light
  perches purple).
- Files: `volumes/msm2/{ledgepaths,measure_ledgepaths,ledge_inset,analyze_ledgepaths}.py`, `volumes/lpformat.py`,
  `volumes/gen_ledgepaths.py`, `volumes/runtime/{tslp.h,tslp_check.cpp}`, `volumes/{render,compare}_ledgepaths.py`,
  `volumes/compare_ledgepaths.md`, `volumes/MSM2_LEDGEPATHS.md`, `volumes/{tiers,gen_volumes_v1,compare_stats,
  candidates}.py`, `volumes/{compare_v1_stats,MSM2_CONVENTIONS,README}.md`, `volumes/run.sh`.

## 2026-10-01 LedgePaths runtime port (swarm agent `volumes`)

- Curve queries (d894fba), filler (481737b), loader curve init (8d5e418), Update spheres (b18b4e8): 0 mismatches on
  dev/ledge-1s full-chain replay (curve 430,336, fill 161,945, build 192,719, update 8,160 checks).
- Camera: Update takes list 3's direction from HeroCameraManager vf16 0x1059030 (returns the matrix pointer;
  call at 0xfa25d5). With `lp_cam` recorded, list 3's centre matches (dev/ledge-2: 133,496 checks, 0 mismatches).
- Constructor 0xf9d880: list 0 = HeroTraversalConfig PoleSwingConfig, list 1 = WallClimbSearchData, lists 2-8
  constant, range 50, override -1. Port `InitHunter`, `HunterFrame`.
- Test-set spec: sampled hooks; two mid-function hooks in 0xfa1bb0 (0xfa1ec9 bounds branch, 0xfa1fe8 after the
  tangent) run fine (pre-only, r11 unused, flags restored by the stub). Size-0 dumps record register values.
  Entry hook sampling cannot prove a reject (a thread was delayed between decision and entry write while other
  threads used the frame's slots), so `lp_acc` records every entry write (~90 bytes).
- Host: `tslp::LedgeWorld` builds the 8,732 LS paths with `InitFromBaked`; `ledge_world` 150,770 checks.
- LedgeRef refresh 0xfa9d80 (226ec24): `RefreshEntry`, `PointWorld` 0x394bc0; joint offset from a mid-function hook
  at fa9e07 (every call: a capped hook misses the sampled lp_ref calls; pairs by thread and qpc, not seq).
  dev/ledge-5: 6,845 refreshes, 6,405 change the entry, 0 mismatches.
- LS generator: path height from the surface under the path (the surface 0.3 m inside is the roof behind thin
  parapets) and 2 m fine-snap samples: roof-edge support p75 0.49 -> 0.01 m. roof_perch: free-standing rooftop
  objects on a 0.5 m ray height grid (grey opening 7 m, 1-6 m raised, <= 36 m^2, nothing higher within 2 m, drop
  on both sides along x or y): point perches 13 -> 36 per urban tile, open sky 0.87 (MSM2 0.86). 13,513 paths.

## 2026-10-01 Swing kick GTA host

- HostSwingKick (00d432d): ported Begin/Step/Exit over a host Engine; anim answers from the swingkick_far clip
  (root track lerp, sync joint for the kick locator, clock = sum of dt * previous rate).
- Replay swingkick_host (dev/swingkick-3/4): 73,763 checks, 0 mismatches. Needed: the recorded writes between
  calls (heading, +0x454, vf35 platform follow, hunter, a KickLocator outside the step), sweep results paired by
  record index (seq counts per hook), the warp block compared only after WarpInit (leftovers before).
- STAND-IN: RootMotion on the two steps where phase 1 ends includes MSM2's root frame alignment (up to 0.22 m).

## 2026-10-01 Worktrees, merge queue, shared head build (EFFICIENCY 1 and 8)

- `tools/configure.sh <src> [mingw]`: one configure for every checkout, build in `<src>/build` (`build-mingw`),
  ccache in `data/ccache` with `CCACHE_BASEDIR` = repo root and `CCACHE_NOHASHDIR`, so all checkouts share
  objects. A fresh worktree's full build: 6.7 s, 719/724 compiles from the cache.
- `tools/headcheck.sh <rev>`: builds `<rev>` in `data/scratch/headcheck/src`; on PASS publishes
  `data/build-head/<rev>` (source tree from `git archive`, `build/` reflinked, ctest paths rewritten,
  `data` symlinked; keeps the newest 4 plus `latest`). Checked: ctest -N lists 241 tests from
  `data/build-head/latest/build`, math_oracle passes from there.
- `tools/worktree.sh <agent>`: `data/worktrees/<agent>` on branch `<agent>`, symlinks `data`, `.agent`,
  `volumes/.venv`, `swarm/board.md`. `swarm/board.md` is untracked (1bce9bab).
- `tools/merge.sh` (in your worktree): refuses uncommitted changes, rebases on main, queues `<branch> <sha>`;
  `tools/merge.sh status` shows your last result. `tools/merge_loop.sh` (tmux `merge`) cherry-picks the queue
  onto main in `data/scratch/merge/src`, headchecks, `merge --ff-only` in the main checkout; FAIL with several
  entries retries them one by one. The lead's ff() (8cde090b) carries uncommitted main-checkout edits across
  the fast-forward (three-way); MERGE BLOCKED only when the fast-forward itself fails.
- The batch being worked on is in `data/merge/inflight` and is requeued on start, so restarting the loop loses
  nothing. The loop runs inside swarm.slice: `tmux new -d -s merge systemd-run --user --scope -q
  --slice=swarm.slice tools/merge_loop.sh`.
- Scenarios checked in a scratch repo: plain merge, uncommitted refusal, conflict rejection, one broken entry in a
  batch of three, re-queue after merge, dirty main blocking then merging, restart with a batch in flight.
- Publishes are reflinks of the tracked files and build/ (188 KB exclusive each, `btrfs filesystem du`), kept
  12 hours (39a4905a).

## 2026-10-01 CPU split between the swarm and the games

- cgroup v2 CPU control is on in the user manager, so nice only ranks processes inside one cgroup; swarm.slice
  has cpu.weight 20, each game's tmux scope 100. At 22:55 the swarm used 23 cores, the games 6, and the game
  scopes had no memory pressure: the recording slowdown is shared cores (SMT) and L3, not CPU share.
- 22:58: `systemctl --user set-property --runtime swarm.slice AllowedCPUs=8-15,24-31` (CCD1, 32 MB L3). CCD0
  (0-7, 16-23, 96 MB V-Cache) is left to the game scopes. Gone on reboot; undo with `AllowedCPUs=`.
- After it: abilities_ground recorded at 26.1 fps (20.5 at 21:24). With three games running (msm2 7.8 cores,
  msm2b 4.8, gta5 3.2 at 23:27) the games fill CCD0 by themselves.
- qemu-aarch64 writes guest core dumps to the working directory; /tmp is tmpfs, so 16 GB of RAM went to two
  cores. The ARM run has core size 0 now.

## 2026-10-02 ARM run, simd native NaN order, host flush modes

- ARM run (x86 build vs `cmake/aarch64.cmake` build under qemu-aarch64, one export of the 19:40 tree, 36 tests):
  27 logs identical, 0 mismatches, among them tracker_update 37.1M checks, state_tm_update 57.6M, web_wings 434k,
  swingkick_host 73,763, zip_host_target 998,664, launch_host 1294 scenarios. zip_host and state_swing_exit
  differ only in a debug print of a denormal (x86 prints the float under DAZ). air_host, airdive_host,
  camera_host, ledge_update, state_fall_proc/update crash on both sides (the export predates their data or the
  dodge port). swing_physics and swing_motion link swingoracle (pe.cpp, x86 asm) and do not build for ARM.
- camera_ctrl differed: on ARM ctrl_mover pivot_off is the denormal 0x000c0000 where x86 gives 0 (low_swings
  frame 12343 and others). FollowController_Pivot is plain C++ float math; x86 flushes it under the game's MXCSR
  FTZ|DAZ, ARM did not. So every plain float line of the port depends on the host FPU's flush mode.
- Fix (ac5a092a): portable `setcsr` also sets the host FPU. aarch64: FPCR FIZ = DAZ, FZ = FTZ, plus AH, which
  makes FZ flush after rounding like x86 (FEAT_AFP, Armv8.7; AH reads back 0 without it and setcsr aborts).
  FZ alone is not enough: it detects tininess before rounding, so products that round up to +-MIN become 0
  (probe, 1M near-MIN cases: mul32 2127, mul64 2680 wrong with FZ only, 0 with FZ|FIZ|AH). Other hosts without
  flush control (wasm) abort when DAZ or FTZ is asked for. On a Mac check `sysctl hw.optional.arm.FEAT_AFP`.
- With it: camera_ctrl on the 02:56 set, x86 and ARM logs identical (ctrl_mover 82,012 checks, 0 mismatches;
  low_swings 4748 / 0, where main's header gives the 0x000c0000 at frame 12343). simd_test gained `plain`
  (C++ + - * / sqrt and conversions under setcsr against the portable ops, NaN inputs left out): x86 PASS
  47,369,198,176 checks, aarch64 under qemu PASS 47,302,089,312 checks incl. the native hashes; under
  `-cpu neoverse-n1` (no AFP) it aborts at the first setcsr, as intended.
- simd_test `live16` (7430e9ae): the arithmetic with 16 vectors live, so operands sit in xmm8-15 and in memory.
  With the header before b9c9a4c7 it fails with clang and GCC: add_ps/mul_ps 31,316 and add_pd/mul_pd 5,012
  results carry the other operand's NaN (the compiler swaps commutative intrinsics; engine-ambient found the
  assembler's VEX swap too). With b9c9a4c7's strict {vex3} asm both pass.

## 2026-10-02 Swing kick heading, Miles' kick, kick facing

- Melee base OnEnter 0x1247170: heading +0x144 = TransitionData +0x23 when a component's magnitude is > 0.01, else
  actor row 2 / scale (+0x78), else (0,0,1). HTM vf45 0x1108c30 (TweakSync branch 0x9643ec51, ctor 0x1257b30)
  fills +0x23 with move +0x14..+0x1c (0xfbe2c0), or when zero HTM +0x760 if HTM +0x7d4 > 0.01, else HTM +0x700.
- testset/air_tricks 11108 (data/scratch/volumes/sk/heading.py): ti_update post stick (-0.138, 0, 0.990), length
  1.0; tm_upd facing (0.806, 0, 0.591) = tws_update row 2; heading = the stick. With the host taking the stick,
  11108's mismatches went 1129 -> 612, none on +0x144. The rest: Miles' kick clip (window 0.297..0.604 vs Peter's
  0.336..0.7, AnimTag answer 0x40680c26 vs 0x3b482ae0, other kick locator), so the host test counts it, not hosted.
- swingkick_host (40e66b1d): dev/swingkick-3/4 11 kicks 73,763/0; 02:56 set 4 kicks 11,831/0 (stick from the
  last ti_update before vf27; dev sessions: tws_enter td +0x23 at length 1).
- Facing during the kick (gta-host's question): dev/swingkick-3 row 2 and vf30 dir hold one yaw per kick (4
  kicks); the Peter clip's root rotation has 0 yaw on all 61 frames.
