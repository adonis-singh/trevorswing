# MSM2 LedgePaths: format, statistics, and the conventions used for Los Santos

MSM2 keeps ledges, perches, beams, railings and point-launch spots as baked ledge paths: one zone inner asset of
kind `kLedgePaths` per open-world tile ground zone. Everything below comes from the executable
(`Spider-Man2.exe`, RVAs relative to the image base) and from decoding all 1,797 tiles
(`volumes/msm2/ledgepaths.py`). The Midtown statistics come from ray-casting the decoded Midtown geometry
(`volumes/msm2/measure_ledgepaths.py`, `analyze_ledgepaths.py`, `ledge_inset.py`). Numbers are in
`data/gta/msm2_conventions/ledgepaths_summary.json`.

## 1 Where it lives and who reads it

- Zone DAT1 section `0x4D7BC1C7` lists inner assets `{u32 kind, u32 size, DAT1}`. `kLedgePaths = 0x4F904192`, and
  the inner DAT1 has type `0xD8CC8FD1` (`assets/msm2lib/zone.py`).
- `LedgePathPoolSystem::vf1` (0x1461d90) registers the load callback 0x1463490 (which jumps to 0x1463740) and the
  unload callback 0x14634b0 for that kind, via 0x2e3a150.
- Count and data reader: 0x1463190. Block registration: 0x1461ff0 (data pointer and count).
- Entry walk and pool assignment: 0x14623f0. Pools: 7 pools with capacities `2 << i` points (2 to 128), chosen by
  the point count.
- Spawn/apply walk: 0x1463a20. Despawn: 0x1462d20. Block removal: 0x1463070.
- Header to component copy: 0xf9c2a0. Curve init: 0x29e7c90, then 0x3110ab0 and 0x2cf5bd0.
- CustomPointLaunch apply: 0xf984e0 (ClassInfo 0xb1f88f0). Targeting helper: ClassInfo 0xb215a00 (0xfa5030,
  0xfa50c0).
- Authoring side: `LedgePathPrius` (size 0x58, reflection hash e49686c8) is packed into the baked flags by 0x42edd50.
  Authored actors (0xf98d30) copy PerchType (+0x44) to component +0x87 and Material (+0x48) to +0x82.
- Consumers:
  - Point launch reads component +0x78 bit 15 and +0x87 (2 = railing, 9 = wall crack, which requests
    `HeroStateZipToWallCrack` 0xb258c80); see `docs/re/pointlaunch.md`.
  - Pole swing and perch targeting use `LedgePathHunter` (0xf9de30, 0xf9e500, 0xfa24f0);
    see `docs/re/abilities/pole-swing.md`.

## 2 Asset layout

The DAT1 has two sections: `0x752C4A43` (u32 count, at body +0x40) and `0x5804E6D5` (entries back to back, at
+0x50). The name string "LedgePaths" sits at +0x28. Entries have variable size:

| offset | type | meaning |
|---|---|---|
| E+0x00 | f32[4][4] | world matrix, row-vector (rows = local X, Y, Z, position), MSM2 space (Y up). Rotation is identity in all 670,159 entries |
| E+0x40 | u64 | actor id (to 0x28a62e0) |
| E+0x48 | u64 | link id, 0 = none; nonzero goes to 0xf9b470. Set on all PerchType 1 street-light perches, which sit on dynamic breakable lights |
| E+0x50 | u64 | flags, copied to component +0x78 (section 3) |
| E+0x58 | u16 | material, copied to +0x82 (0 in all but 3 entries) |
| E+0x5a | u8 | flags2, copied to +0x86 with 0x80 ORed in: bit2 DynamicConnectionsFront, bit3 DynamicConnectionsBack, bit6 NoConnections or no beam walk |
| E+0x5b | u8 | PerchType, copied to +0x87 (the loader also sets +0x80 = 0xffff, +0x88 = 10) |
| E+0x5c | 4 bytes | padding; the baker leaves one float per tile (1.8635, 1.9225, 1.9375, 0.0, ...) |
| E+0x60 | curve S | size = `u32 S+0x7c & 0x7fffffff` |
| then | 0x78 bytes | CustomPointLaunch block, if flags bit 25 |
| then | 4 bytes | targeting-helper bytes, if flags bit 24 (byte0 to 0xfa5030, byte1 to 0xfa50c0) |

Entry size = `0x60 + curve size + 0x78 * bit25 + 4 * bit24`. This walk ends exactly at the section end in every
tile.

Curve S (offsets relative to S):

| offset | type | meaning |
|---|---|---|
| +0x00 | f32[4][4] | copy of the world matrix |
| +0x5c | u32 | 0x04000010 in every entry |
| +0x70 | f32[3] | scale, (1, 1, 1) in every entry |
| +0x7c | u32 | curve size, 8-byte aligned |
| +0x80 | f32[3], f32, f32[3], f32 | local AABB: center, radius (= |half|), half extents, 0 |
| +0x9c | u16 | point count n (0 in 1,537 empty paths, whose array offsets are all 0xffff) |
| +0x9e, +0xa0, +0xa2, +0xa4, +0xa6 | u16 | offsets of points (vec3 × n, always 0xb4), up vectors (vec3 × n), coefficients (4 × vec3 per point), segment lengths (f32), arc-length samples (f32) |
| +0xa8, +0xaa, +0xac | u16 | sample count, coefficient count (= n), segment-length count |
| +0xae | u8 | looping |
| +0xaf | i8 | curve type: 2 linear (81.7%), 0 cubic (17.5%), 1 (0.8%) |

Points are local to the matrix; world = local + row 3. In 71% of paths the first point is the origin.

- **Linear curves (type 2):** coefficient block i is `a = p_i`, `b = p_{i+1} - p_i` (0 for the last point of an
  open path) and `c = d = 0`. Samples are the cumulative length at each knot (n + 1 when looping), and there are
  n - 1 segment lengths (n when looping).
- **Cubic curves:** `p(t) = a + b t + c t^2 + d t^3`, and the coefficients of one segment sum to the next point.
  The arc-length tables are denser (samples p50 4.5 per point).

`volumes/lpformat.py check` re-encodes MSM2's own linear paths from decoded fields. All 2,755 in four tiles have
identical layout and integers; the floats differ from the baked ones only by length rounding, under 2e-6 relative.

CustomPointLaunch block (0x78 bytes): the first 0x38 bytes are `PointLaunchExitData` from its +0x20: ExitSpeedMin 20,
ExitSpeedMax 38, InSpeedMin 20, InSpeedMax 38, BaseBoost 1, BaseBoostMax 1, BaseBoostCap 35, InputBoost 2,
InputBoostMax 1, InputBoostCap 40, TimeToPeak 0.35, JumpHeight 0.5, and two bonuses of 0. These values are the same
in all samples. +0x38 is a u64 that varies per entry (an actor reference). +0x48 holds a direction (0, 0, -1), then
1.0, two bytes set to 1, and 0x100. The Prius fields (`ExitReferenceActor`, `EntryAngleTolerance`, `DoTunnel`,
`PerchTargets`, ...) are in `data/re/reflect.tsv`.

## 3 Flag bits (component +0x78)

The packer 0x42edd50 maps `LedgePathPrius` fields to these bits. InteractType is not stored; it sets the low group:

| InteractType | bits set | notes |
|---|---|---|
| 1 | 0x21 | |
| 2 | 0x11 | plus bit11 PrimaryParkour, bit13 ParkourAtPointZero |
| 3 | 0x1021 | |
| 4 | 0x201 | |
| 5 | 0x10000000 | forces PerchType 5 |
| 6 | 0x2000000c | forces PerchType 0 |
| 7, or PerchType 10 | clears bit6 | sets PerchType 10 |

Other bits:

| bit | meaning |
|---|---|
| 2 | DoubleSided (also set with bit 3 by PerchType 2 unless DisableBeamWalk) |
| 3 | BackSideTargetable |
| 6 | PerchType ≠ 0 |
| 7 | beam walk (PerchType 2 or 3 without DisableBeamWalk) |
| 8 | DisableBeamWalkOff |
| 10 | WallRunPriorityGrab |
| 12 | DisableParkour |
| 14 | NoParkourBackBlock |
| 15 | DisablePointLaunch (the point-launch "ledge branch" bit) |
| 16 | ForcePointLaunch |
| 17 | DetachSurfaceOnLaunch |
| 18 | AllowUnderLaunch |
| 19 | ForceOverValid |
| 20 | PriorityLedge |
| 24 | baked: targeting-helper block follows |
| 25 | baked: CustomPointLaunch block follows |
| 26 | UseForLoading |
| 27 | DisableRoofLaunch |
| 30 | UseVehiclePrompt |
| 31 | UseAttachPrompt |
| 32 | ForceTutorialPrompt |

Bits 21 to 23 are unused. The enum value names of InteractType (0x5edf598e), PerchType (0xe98a4a2b) and Material
(0x10b3c4cf) are not in the executable's strings (a CRC32 search over all strings found nothing). The kinds below
are named from the packer, the consumers and the models the paths sit on.

## 4 What the kinds are (all tiles, and Midtown against geometry)

"Drop" is the first surface 1 m to either side of the arc midpoint, measured on the larger and the smaller side.
"Support" is the free space under the path. Heights are above the tile street (10th percentile of a 3 m
heightmap). Models are the smallest model instance whose box contains the path midpoint.

| kind (PerchType / InteractType, main flags) | all tiles | length p50 (p90), points p50, looping | Midtown: support p50, drop large / small p50, above street p50, open sky | sits on (Midtown top models) | what it is |
|---|---|---|---|---|---|
| 0 / 2, 0x19 / 0x1d / 0x11 | 360,992 (53.9%) | 2.6 (8.7) m, 4 pts, 44% loops | 0.0, 0.95 / 0.72 m, 21 m, 0.75 | bushes, HVAC units, mailboxes, lounge chairs, solar panels | parkour ledges on props (vault / climb), about 1 m high objects |
| 3 / 1, 0xed | 65,460 (9.8%) | 10.9 (62) m, 3 pts, 24% loops | 0.0, 12.3 / 0.25 m, 44 m, 0.78 | roof trims, tar roofs, residential roofs, wall caps, small HVAC | roof edges and parapet beams: the building-edge perch, beam-walkable |
| 2 / 1, 0x40000ed / 0xed | 61,001 (9.1%) | 3.9 (12) m, 2 pts, 2% loops | 0.0, 4.3 / 1.0 m, 33 m, 0.85 | roof railings, iron fences, walkway railings, road barriers | railings (double-sided beams; point launch accepts Kind 2) |
| 4 / 0, 0x410004c | 82,336 (12.3%) | 0.2 (0.5) m, 2 pts | 0.01, 2.3 / 1.7 m, 30 m, 0.86 | HVAC chimneys, closed umbrellas, skylights, park lamp posts, aviation lights, roof access | point perches on top of objects |
| 4 / 0 + CustomPointLaunch, 0x6011044 | 47,580 (7.1%; Midtown 928) | 1.0 m, 2 pts | 0.0, 17.2 / 0.7 m, 21 m, 0.18 | fire escapes (523 of 928), fire-escape platforms | point-launch spots, one per fire-escape floor, stacked at the same XZ |
| 1 / 0, 0x140048, link set | 6,169 (0.9%) | 0.44 m, 2 pts | no static support (5.31 m free below), 5.31 m, 0.98 | nothing static: the tops of dynamic breakable street lights | street-light perches (PriorityLedge, AllowUnderLaunch) |
| 0 / 3, 0x81029 | 20,740 (3.1%) | 4.7 m, 3 pts | 0.0, 4.1 / 1.4 m, 4.4 m, 0.61 | storefront awnings, signs | awnings (ForceOverValid) |
| 0 / 4, 0x209 | 10,631 (1.6%) | 15.8 (120) m, 2 pts | 0.0, 8.1 / 0.2 m, 8.4 m, 0.22 | first-floor building trims | cornice / trim ledges at the first floor |
| other | 15,250 (2.3%) | | | AC units, hydrants, billboard lights, water towers | |

Total: 670,159 paths, 2,245,013 points, 4,156 km. 1,345 of 1,797 tiles have paths. 61,883 paths carry a link id,
and 56 carry the targeting-helper bytes.

Roof-edge placement (350 PerchType 3 paths in 6 Midtown tiles, `ledge_inset.py`): scanning downward rays across the
edge at 0.05 m steps, the first sample past the edge lies 0.1 m outside the path (p50; p25 0.2, p75 0.05). The path
height equals the surface 0.3 m inside the edge (p50 0.00 m). So a roof-edge perch lies on the parapet or roof
surface, 0.05 to 0.1 m inside the edge.

## 5 Density and relation to building geometry (Midtown, 101 tiles)

- **Paths per 128 m tile:** p25 531, p50 698, p75 821. Most are parkour ledges on props (369 per tile). The
  number of paths follows the number of model instances (correlation 0.69).
- **Roof-edge cells:** a 1 m heightmap cell with a 4-neighbour at least 6 m lower, and at least 6 m above the
  street. There are 1,485 per tile (p50).
  - Any ledge path within 1.5 m (XZ) and 2 m (height) covers 0.66 of them (p25 0.53, p75 0.77).
  - PerchType 3 roof edges alone cover 0.55. Railings cover 0.09 and point perches 0.02.
- **PerchType 3 per tile:** 55 paths and 1,769 m (p50), which is 1.13 m of path per roof-edge cell. Only 66% have a
  drop of at least 6 m on their outer side; the rest mark lower steps, rooftop structures and parapets.
- **Long edges are not split.** Open roof-edge paths reach 552 m, and loops go around whole roofs (loop length p50
  21.5 m, 4 points). Points sit at corners: segment length p5 0.4, p50 3.9, p95 24.6 m.
- **Corners:** there is no separate corner markup. Corners are path vertices, and corner swings need no markup
  (`docs/re/abilities/swing-corner.md`).

## 6 Los Santos ledge paths (`volumes/gen_ledgepaths.py`)

Generated from `data/gta/features/candidates.npz` in MSM2's record format, with the header values of MSM2's
dominant combination for each kind:

| LS kind | MSM2 record | source and placement |
|---|---|---|
| `roof_edge` | PerchType 3, flags 0xed, flags2 0 | See below |
| `light_perch` | PerchType 1, flags 0x140048, flags2 0x40, link 0 | Street-light and signal props: a 0.44 m 2-point path on the prop top |
| `pole_perch` | PerchType 4, flags 0x410004c, flags2 0x40 | Other candidate poles (vertical collision primitives, flag and CCTV poles): a 0.2 m path on the top |
| `roof_perch` | as `pole_perch` | Free-standing rooftop objects (HVAC units, chimneys, roof access boxes): blobs 1 to 6 m above the grey opening (7 m window) of a 0.5 m height grid, at most 36 m², with nothing higher within 2 m and a drop on both sides along x or y; a 0.2 m path at the centre of the top |
| `prop_ledge` | PerchType 0 / InteractType 2, flags 0x19, flags2 0x40 | Placed props from the collision with props from 0.3 m tall (`data/gta/collision_props`): footprint 0.3 to 8 m, a flat top (centre and the four quarter centres within 0.3 m) that is the prop's highest point, 0.4 to 2 m above the ground beside it, 2 m free above; a 4-point loop 0.1 m inside the outline of the top vertices. Bins, dumpsters, aircon units, roof vents, news stands, electrical boxes, solid plants |
| `railing` | PerchType 2 / InteractType 1, flags 0x40000ed, flags2 0 | Placed props at most 0.35 m thick, at least 1.5 m (and 5 times their thickness) long, top 0.6 to 3.5 m above the ground beside them: a 2-point line along the top. Chain-link and security fences |

How `roof_edge` paths are built:

- One path per candidate roof-edge chain, with points at the corners (the intersection of consecutive runs).
  Closed chains become loops.
- A coarse snap moves each segment onto its edge with the probe from section 4, at 3 points per segment.
- A fine snap resamples at 2 m or less and snaps each sample (corners along the normal bisector) to 0.1 m inside
  the edge, at the height of the surface under it. The result is simplified to 0.1 m.
- Samples without an edge under them cut the path.

All paths are linear, with identity rotation, translation = first point and up = +Y. Not generated: CustomPointLaunch
perches (their block holds a per-entry actor reference and an exit direction not decoded yet, and LS has only 225
fire-escape props), InteractType 3 awnings, InteractType 4 first-floor trims, and railings that are part of building
models (GTA roof railings are not separate props).

Comparison on the same metrics (`volumes/compare_ledgepaths.md`; LS = 144 urban 128 m tiles):

| metric | MSM2 Midtown | LS |
|---|---|---|
| roof-edge cells per tile p50 | 1,485 | 583 |
| roof-edge cells covered by roof-edge paths p50 | 0.55 | 0.53 |
| roof-edge paths per tile p50 / length per tile p50 | 55 / 1,769 m | 27 / 577 m |
| roof-edge path length p25 / p50 / p75 | 4.5 / 14.9 / 36.7 m | 5.9 / 12.8 / 26.8 m |
| roof-edge points per path p50 / looping | 3 / 0.22 | 4 / 0.08 |
| roof-edge support p50 / p75 | 0.00 / 0.01 m | 0.00 / 0.01 m |
| roof-edge open sky / drop ≥ 6 m | 0.78 / 0.66 | 0.89 / 0.56 |
| street-light perches per tile p50 | 8 | 10 |
| point perches per tile p50 | 78 (mostly rooftop HVAC, umbrellas) | 36 (poles and rooftop objects) |
| point perches: drop 1 m out, smaller side p50 / open sky | 1.66 m / 0.86 | 1.04 m / 0.87 |
| point perches per 100 roof-edge cells p25 / p50 / p75 | 4.2 / 5.5 / 7.1 | 4.7 / 7.1 / 9.8 |
| parkour ledges per tile p50 / per 100 roof-edge cells p50 | 369 / 26.0 | 38.5 / 7.3 |
| parkour ledges: path length p50 / support p50 / drop 1 m out p50 (larger / smaller side) | 2.16 / 0.00 / 0.95 / 0.72 m | 2.04 / 0.00 / 1.16 / 0.80 m |
| railings per tile p25 / p50 / p75 | 16 / 35 / 83 | 0 / 1 / 5 |
| railings: path length p50 / drop smaller side p50 / height above street p50 | 3.98 / 1.00 / 33 m | 4.05 / 2.18 / 8.6 m |

- LS downtown has 2.5 times fewer roof-edge cells per tile than Midtown, and roof-edge coverage matches (0.53 vs
  0.55).
- The loop share is lower because edge-less samples cut loops.
- Roof-edge support matches since the path height is taken from the surface under the path (it was the surface
  0.3 m inside, which on thin parapets is the roof behind them) and samples are 2 m apart (4 m let straight
  segments leave curved edges): p75 0.49 -> 0.01 m.
- LS point perches are about half as dense per tile but denser per roof-edge cell (7.1 against 5.5 per 100), so
  the per-tile gap comes from LS having fewer and lower buildings, not from missed rooftop objects.
- Parkour ledges sit like MSM2's (on the surface, about 1 m above the ground beside them, same length) but are
  about a tenth as many: Midtown places many more separate props per tile, and GTA builds much of its street
  furniture into building models, which the prop rule does not see.
- LS railings are street fences (2 m and taller, at street level); MSM2's are mostly roof and walkway railings
  about 1 m high. GTA roof railings are part of the building models.

Runtime file `.tslp` and its C++ view: `volumes/gen_ledgepaths.py` docstring, `volumes/runtime/tslp.h`, checked
by `volumes/runtime/tslp_check.cpp`.
