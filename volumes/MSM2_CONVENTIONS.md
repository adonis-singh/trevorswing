# MSM2 swing-volume designer conventions (measured) and the GTA v1 rules derived from them

All MSM2 numbers are measured from the baked SwingVolumes (`data/msm2/attach/swing_volumes.npz`, 116-byte records,
Y up) against the decoded Midtown geometry (101 tiles of 128 m, `volumes/msm2/measure_conventions.py` and
`volumes/msm2/extra_conventions.py`; outputs in `data/gta/msm2_conventions/midtown_{summary,extra}.json`). City-wide
numbers use all 100,280 records. "Street" = the tile's 10th-percentile ground height (Midtown streets are at y = 1).
Percentiles are written p5 / p50 / p95. Section numbers match the comments in `volumes/gen_volumes_v1.py`.

GTA v1 results come from `volumes/compare_stats.py` (same `tile_metrics` code on the GTA collision converted to MSM2
axes), full table in `volumes/compare_v1_stats.md`. "High-rise" = the 15 GTA tiles whose mean building height is at
least Midtown's p5 (38 m); "urban" = 144 tiles with > 20% of their area built up.

Flag values, city-wide: 0 boxes 38,611; 2 panels 23,773; 17 27,168; 16 5,816; 1 4,817; 3 95.

## Flag semantics (from code, not from names)

From the attach query (docs/re/attach-points.md sections 4.1 and 5): bit0 adds the bottom face, but only if bit1 is
clear; bit1 restricts the volume to its +Z face (a one-sided panel); bit4 makes the side faces two-sided and adds a
downward plane at the top (six faces), only if bit1 is clear; bit3 is anchor mode; bit2 is not read. So flags 3
behaves like flags 2. v1 emits only 0, 1, 2 and 16.

## s1 Facade panels (flags 2)

| measurement | MSM2 Midtown | rule in v1 |
|---|---|---|
| thickness | 0.4 m in 93.3% (p95 0.5) | 0.4 m |
| outer face vs wall (flat walls) | p25 / p50 / p75 = 0.00 / 0.00 / +0.06 m (wall found for 70%) | outer face on the ray-snapped wall plane, box extends 0.4 m inward |
| bottom vs street, walls rising from the street | p5 -1.44, p50 -1.00, p95 0.00 | bottom = local street - 1 m |
| bottom vs street, setback walls (facade starts > 8 m above street) | p50 -1.00; 68% at the street, 12.6% stop on the lower roof | setback tiers also go down to the street: every tier's panels start at its runs' local street - 1 m |
| panels reaching the street (bottom <= street + 1) | 87.8% (82.5% on the compare_stats sample) | follows from the two rows above |
| top vs roof of the wall | p25 / p50 / p75 = -0.03 / 0.00 / 8.0 m | top = tier roof (p90 of the tier heights) |
| top above street | p1 6.15, p5 16.15, p10 20.15, p25 32.15, p50 56.16 | tiers under 6 m above their street are not wrapped |
| width | p5 1.0, p50 10.1, p95 43.0, max 139 | one panel per facade run, split into equal pieces above 60 m |
| width on facades > 43 m | p50 33, p95 60 | split limit 60 m |
| panels per facade run | p50 1, p90 2, p99 3 | one per merged run (runs merged when collinear within 1.5 m) |
| width cover of the facade | p50 0.93 | runs follow the simplified tier outline (1.5 m tolerance) |
| neighbouring panels, same bottom / same top | 89.7% / 5.2% | same street bottom per tier; tops per run |
| facade coverage by height band 0-10 / 10-30 / 30-60 / 60-120 / 120+ m | 0.25 / 0.62 / 0.71 / 0.72 / 0.63 | (outcome) |

GTA v1 (high-rise tiles, after the rooftop-stage fix): width p50 7.4 m (p95 33), panel height p50 28 m, 56% reach the
tile street but 88% reach their local street (MSM2 93%; urban tiles 92.5%). The local street is measured the same way on
both sides: the first surface below a point 4 m out from the panel face and 3 m above its bottom. The tile street
misreads sloped LS tiles and rooftop stages. Facade coverage: street faces 0.51, setback faces 0.61 (MSM2 0.45 / 0.68).
Rooftop stages (a tier standing on a roof, at most 37 m above it, not boxed) start their panels 1 m below that roof
instead of the street; before this fix, a 7 m ridge on a 249 m tower at GTA (0, -690) produced panels that cut
through the whole tower (218 tiers affected).

## s2 Boxes (flags 0)

MSM2 Midtown has 4,348 flags-0 volumes: 1,260 are point-like (<= 2.5 m, see s3), 3,088 are building boxes.

| measurement | MSM2 Midtown | rule in v1 |
|---|---|---|
| street-standing boxes (base <= street + 1) | 1,797; height p5 9 / p50 49 / p95 232 m | tier_box: tier footprint fills >= 85% of its min rotated rectangle, long side <= 55 m, short <= 28 m -> one box street to roof |
| street box footprint long / short side | p50 17.8 / 7.6, p95 55.0 / 28.0 m | the 55 x 28 m limits above |
| street box top vs geometry top | p50 -0.03 m | top = tier roof |
| street box side faces with a coplanar panel | 0 faces: 1,018 of 1,797 | boxes replace panels (a tier gets a box or panels, not both) |
| elevated boxes (base above street) | 1,291; height p5 0.5 / p50 12.2 / p75 37 m; footprint long p50 8.8, p95 41 m | roof_box: tier with >= 80% of its boundary on a roof >= 4 m above street, long side <= 41 m, 2-37 m above that roof, fill >= 0.7 -> box from the roof to its top |
| elevated box base vs surrounding roof | p25 0.11, p50 4.2 m | base = support roof height |
| contents of boxes | HVAC 1,475, building kit 692, roof access 296, water tower 122, sign 169 | rooftop structures -> roof_box |
| boxes stacked on another box | 356 | upper tiers of stepped towers get their own panels/box down to the street |

Why v1 has far fewer street boxes (GTA high-rise 23 street / 65 elevated, urban 196 / 571, vs 1,797 / 1,291): most
Midtown boxes wrap rectangular kit-built blocks. Downtown LS buildings are irregular (curved Maze Bank, chamfered FIB),
so few tiers pass the rectangle test, and they get panels instead; coverage is similar (above). Podium fill now counts
towers standing inside the podium as filled footprint. That raised street boxes from 179 to 196 (urban); most LS
podiums are larger than MSM2's 55 x 28 m street-box range.

## s3 Point volumes: trees, lights, antennas, flags

| measurement | MSM2 | rule in v1 |
|---|---|---|
| point sizes | flags 0 points p50 0.75 m (p95 2.0), flags 2 p50 0.51 m | per kind below |
| trees marked by height, 0-8 / 8-12 / 12-16 / 16-20 / 20-60 m | 1.6% / 3.8% / 57.6% / 63.9% / 67.4% | trees >= 12 m tall (entity bbox) |
| marked tree nearest marked neighbour | p10 7.2 m (cg_tree_stock_16m_14m_n) | greedy tallest-first, >= 7 m apart |
| cubes per marked tree | usually 4 (115 of 154 in the main family); narrow trees 1 | 4 cubes if crown >= 8 m wide, else 1 |
| cube top gap below tree top | p50 -3.49 m (4-cube family), -2.69 m (1-cube family) | same |
| horizontal offset / half crown width | p50 0.44 | cubes at the 4 diagonals, 0.44 x half width |
| cube height spread within a tree | p50 3.9 m | heights alternate +-2 m |
| cube size | p50 1.0 m | 1 m |
| tree flags | street-tree family 16 (601 vs 11), larger park families 0 | flags 0 for trees >= 15 m, else 16 |
| plaza lights (5 m) | 528 of 580 marked, 0.75 m cube 0.25 m below top, flags 0 | GTA has no equivalent prop class; not generated |
| street lights, traffic signals, flag poles at street level | 0 marked (jn_tall_street_light, ctg_un_flagpole, ...) | not generated |
| cellular antennas on roofs | 93 of 160 marked, cube top 1.16 m below antenna top, flags 0 | mast_point: 2 m cube 1.16 m below the top of every mast/antenna standing >= 4 m above ground |
| aviation lights | 63 of 157, flags 0, 0.2 m below top | covered by mast_point where they are separate props |
| roof flags (mo_flag_newyorkcity) | 30 of 70, 0.5 m flags 2 panel 0.22 m above the top | flag_point: same on prop_flag* |

## s4 Bottom-face slabs (flags 1) and flags 3

| measurement | MSM2 | rule in v1 |
|---|---|---|
| city-wide flags 1 | 4,817; thin (<= 4 m tall) 3,509 | deck_slab |
| thin slab thickness | p50 3.0 m (p25 1.0, p75 3.0) | 3 m |
| thin slab long / short side | p50 15.3 / 4.0, p75 25.0 / 9.0, p95 32.0 / 25.0 m | deck cut into ~150 m2 pieces (k-means), min rotated rectangle each: GTA p50 16 x 13 m |
| slab top vs deck surface | p25 -1.81, p50 -0.02, p75 +0.02 m | top = median heightmap height of the piece |
| clearance under the slab | p5 0.08, p50 6.2 m | bottom = max(top - 3, ground below + 1.5) |
| tall flags 1 (bridge towers / cable boxes) | 1,308, 18.5 m tall p50 | none (LS overpasses have no towers or cables) |
| deck lights | 0.95 m flags 1 cubes 0.2 m below the light top | deck_light: same, street lights standing on decks |
| Midtown flags 1 | 42 (one viaduct) | GTA downtown is ringed by freeways: 1,033 flags 1 on urban tiles, 18 on high-rise tiles |
| flags 3 | 95 city-wide, 44 in Midtown: 8 x 19.7 x 0.9 m signs/billboards | not generated (behaves as flags 2 anyway) |

## s5 Canopies and overhangs

Midtown overhang cells (a heightmap cell with open space under a roof) are covered by some volume at p50 58%, but by a
bottom-face volume at p50 0% (p95 2%). Designers do not mark canopies, awnings or building overhangs for underside
attachment; the 58% comes from facade panels and boxes that pass through them. v1 detects canopies in tiers.py
(thin slab, open below, within 15 m of ground, not road) only to keep them out of the building tiers, and emits
nothing for them.

Flags 17 (27,168 city-wide, 264 in Midtown) are small six-face cubes and slabs (thin ones 1-3 m tall, 2-13 m long).
In Midtown they sit in tree crowns (e.g. 18 of the 90 cubes of cg_tree_stock_21m_13m_n); they are not canopy markup.

## s6 Density and the hunter gather

| measurement | MSM2 Midtown | GTA v1 high-rise | GTA v1 urban |
|---|---|---|---|
| volumes per 128 m tile | 42 / 115 / 271 | 54 / 85 / 110 | 21 / 64 / 103 |
| volumes per 1000 m2 of facade | 0.63 / 1.96 / 4.57 | 0.88 / 1.57 / 2.84 | 1.15 / 3.94 / 8.71 |
| correlation volumes vs facade area / vs footprint | 0.38 / 0.08 | - | - |
| volumes overlapping a 65 m sphere at street + 30 m | 28 / 188 / 324 | 65 / 117 / 165 | 18 / 65 / 135 |
| gathers over the 128-record cap | 76.4% | 39.2% | 6.1% |

Density is driven by facade area, not footprint. MSM2 has more volumes per facade area mostly because of its
kit-built detail (1,260 point boxes, 356 stacked boxes, narrow 1 m panels on pilasters); v1 has one panel per
simplified run. The hunter gather (radius 62 + 3 = 65 m, stop at 128 records, docs/re/attach-points.md) saturates in
76% of Midtown positions and 39% of LS high-rise positions, so the cap binds in both.
