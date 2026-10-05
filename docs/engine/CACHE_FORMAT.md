# Engine cache format (version 1)

Written by `engine/importer` (C#), read by `engine/src/core/cache.cpp` (C++) and `engine/tools/tsc.py` (numpy).
The authoritative struct layouts are in `engine/include/tse/cache_format.h`; each has a `static_assert` on its
size, and the importer checks every section's element size when it closes the section.

## Container

```
offset 0   char[8]  "TSECACHE"
       8   u32      version (1)
      12   u32      section count N
      16   N x SectionEntry { char name[24]; u64 offset, size, count, elemSize; }   (56 bytes each)
      ...  payloads, each aligned to 64 bytes
```

Little-endian throughout. `elemSize` 0 marks byte blobs (`strings`, `texdata`). Strings are u32 byte offsets
into the file's own `strings` section (NUL-terminated UTF-8). Indices are into sections of the same file unless
noted; `0xFFFFFFFF` (`kNone`) means none. Matrices are row-major 3x4 (rows give x, y, z; column 3 is the
translation). World space is GTA's: metres, Z up, right-handed.

## Files

| File | Sections (element size) |
|---|---|
| `world.tsc` | `ymaps` (64), `archetypes` (96), `archetypeeffects` (4, u32 per archetype: its ytyp extension count), `entities` (92), `tcmods` (52) |
| `drawables.tsc` | `drawables` (96), `models` (64), `geoms` (48), `materials` (32), `params` (28), `values` (16, float4), `vertices` (48), `indices` (2, u16), `lights` (216), `uv2` (8, float2: uv2 of every grass_fur_mask vertex), `uv2geoms` (8: geometry index, first `uv2` row) |
| `textures.tsc` | `textures` (64), `texdata` (bytes) |
| `fxtextures.tsc` | `textures` (64), `texdata` (bytes) |
| `sky.tsc` | `skyverts` (28), `skyindices` (4, u32) |
| `collision.tsc` | `bounds` (60), `parts` (116), `polys` (32), `verts` (12, float3), `materialnames` (4, string per BoundsMaterialType index), `collisionmaterials` (16), `ybnresources` (32: a static bound's .ybn and its page flags), `ybndata` (bytes), `boundslots` (8: the static bounds store's file slots in GTA's order, name hash and `ybnresources` row) |
| `timecycle.tsc` | `samples` (16), `regions` (4), `tcvars` (4), `weathers` (24), `weatherfields` (8), `tcvalues` (4), `mods` (24), `modvalues` (12), `visual` (12), `visualvalues` (4), `xmlkv` (8), `lensartefacts` (48) |
| `heightmap.tsc` | `grid` (32), `minheights` (1) |
| `peds.tsc` | `ped` (24), `bones` (100), `components` (32), `skin` (12) |
| `clips.tsc` | `clips` (28), `anims` (48), `tracks` (12), `seqs` (16), `trackops` (8), `ops` (6), `seqdata` (bytes) |
| `import_report.json` | counts, sources, every failure with its asset |

`data/engine/cache_host_world` is the GTA plugin's map collision for the whole map (`tsimport --collision <gta_dir>
<out_dir> -16000 16000 -16000 16000`, 130 s): `world.tsc` and `collision.tsc` only, empty `drawables.tsc` and
`textures.tsc`, and hard links to `data/engine/cache`'s region-independent `timecycle`, `heightmap`, `fxtextures`,
`sky` and `cloudhats` (tse::Cache maps every file). LOD archetypes get no collision there (no HD or orphan-HD user).

## World

- `Ymap`: name, hash, parent ymap index, flags (1 scripted, the ymap or an ancestor; 2 map-data group (IPL);
  4 has a cache.dat node), group name, source RPF path, its entity range, its timecycle-modifier-box range,
  entity extents. Entities of a ymap are contiguous and ordered as in the ymap (`CEntityDef` index).
- `Archetype`: hash, name, kind (0 base, 1 time), drawable index in `drawables.tsc`, txd, physics dictionary,
  flags (`CBaseArchetypeDef.flags`: 16 suppress HD TXDs, 2048 shadow only, 65536 double-sided, ...),
  asset type, time flags, special attribute, collision bound in `collision.tsc`, lodDist, hdTextureDist,
  bounding box and sphere.
- `Entity`: archetype, ymap, LOD parent (entity index, -1 when none or not imported), numChildren,
  position, `CEntityDef.rotation` xyzw as stored (world to object; `entityMatrix` builds GTA's matrix from it),
  scaleXY (local x and y), scaleZ, lodDist (0 = use the archetype's), childLodDist, `CEntityDef` flags, lodLevel
  (`rage::eLodType`), priority level, ambient occlusion multipliers, tint, guid, flags2 (1 = inside the
  region plus margin, otherwise imported as a LOD ancestor; 2 = archetype flag 0x200 with a clip dictionary).
- `TcModBox`: timecycle modifier boxes placed in ymaps (name, box, percentage, range, hours).

## Drawables

- `Drawable`: hash, name, source path (`file.ydd#entry` for dictionary entries), kind (ydr, ydd, yft), four
  LOD distances and model ranges (high, medium, low, very low), material range, bounding box.
- `Model`: model-to-drawable transform (bone pose for skeletons and fragments, identity for skinned models),
  geometry range, render mask, flags (1 skinned).
- `Geom`: material, vertex and index ranges (indices are local to the geometry's vertex range), CodeWalker
  vertex type of the source, bounding box.
- `Material`: shader name hash and name, shader file hash and name, render bucket (0 opaque, 1 alpha,
  2 decal, 3 cutout, 6 water, ...), parameter range, owning drawable.
- `Param`: name hash and name, type (0 texture, 1 vector), texture index (`0xFFFFFFFF` = named but not
  found in the lookup chain, `0xFFFFFFFE` = empty slot), texture name, float4 range in `values`.
- `Vertex` (48 bytes): position float3, normal snorm16x4, uv0 and uv1 float2, colour0 and colour1 RGBA8
  (as stored), tangent snorm8x4 (w = handedness). Missing source channels: normal +Z, colours white, texture coordinates and tangent zero.
  Texture coordinates are copied as stored, including 354 NaN and 11 infinite uv0 values present in the
  downtown source data.

## Textures

- `Texture`: name hash, name, dictionary hash, dictionary source path, `VkFormat`, source
  `rage::sga::BufferFormat`, component swizzle (four `VkComponentSwizzle` bytes, 0 = identity; A8 is stored as
  R8 with swizzle 0,0,0,R), width, height, mip count, usage, and the byte range in `texdata`. Mips are
  consecutive from largest, each with D3D pitch (BC formats in 4x4 blocks).
- `fxtextures.tsc` has the same two sections, with the engine-global textures the renderer reads by index. From
  `update\update.rpf\x64\textures\graphics.ytd`: 0 `cloudnoise` (cloud shadows), 1 `distant_light` (LOD light
  sprites), 2 `waternoise` (LOD light sprite twinkle). From `x64a.rpf\textures\skydome.ytd`: 3
  `basePerlinNoise3Channel` (the sky's perlin noise map), 4 `NOISE16_p` (cloud detail), 5 `dither` (sky dither).

## Sky

`sky.tsc` (tsimport `--sky`) holds the sky dome from `x64a.rpf\models\skydome.ydd` (one drawable, one geometry):
`skyverts` (28: position float3 on the unit sphere, uv0 float2, uv1 float2) and `skyindices` (4, u32, triangle list).

## Collision

- `Bound`: hash, name, source, kind (0 static ybn in world space, 1 archetype bound in archetype space),
  layer, flags (1 interior: an MLO instance's interior ybn, one bound per instance, placed at the instance; 2 map
  group, 4 `hi@` weapon-detail layer, 8 `ma@`, 16 an archetype bound with a composite root, 32 that composite has
  per-child type/include arrays), group, part range, box.
  Static bounds, like every other file, come from the RPFs story mode mounts (`engine/importer/StoryMode.cs`:
  setup2.xml change set groups without `GROUP_MAP`, the MP map).
- `BoundPart`: a leaf of the flattened composite: part-to-bound transform, type (geometry, box, sphere,
  capsule, cylinder, disc), composite type and include flags, material, vertex and polygon ranges, and shape
  parameters `p[8]` (box min/max; sphere centre, radius; capsule and cylinder centre, half length along local
  Y, radius; disc centre, half width along local X, radius).
- `BoundPoly`: type (triangle, box, sphere, capsule, cylinder), material index, material flags, vertex indices
  local to the part, radius.
- `verts`: part vertices with the geometry's `CenterGeom` already added.

## Timecycle

- `samples` (time.xml): name, hour, duration, underwater modifier. `regions`: GLOBAL, URBAN (union over the
  weather files). `tcvars`: variable names in file order.
- `weathers`: name, hash, source file, `weatherfields` range (weather.xml values), and the start of its block
  in `tcvalues`, laid out `[region][var][sample]`; NaN where a weather file has no value.
- `mods` / `modvalues`: timecycle modifiers (later files override earlier ones with the same name), each
  value (var, v1, v2).
- `visual` / `visualvalues`: visualsettings.dat keys and their floats. `xmlkv`: every weather.xml field as
  (name string, float).
- `lensartefacts` (`LensArtefact`, from `x64a.rpf\data\effects\lensartefacts.ymt`): per ghost its source bloom level,
  scale, offset, ARGB colour, intensity, fade axis, fade start / end, streak kind and enabled flag.

## Height map

- `grid` (one `HeightmapGrid`): cell counts and z bounds of `common:/data/levels/gta5/heightmap.dat` (50 m cells).
  `minheights`: the file's min-height byte per cell, decoded from its row runs (0 outside a run), row-major from the
  min corner. The game merges heightmapheistisland.dat into the same grid; the cache has the main map only.
  `tsimport --heightmap <gta_dir> <out_dir>` writes this file alone.

## Player ped

Written by the full import when its 8th argument (the outfit JSON from `engine/tools/gta_outfit.py`) is given.

- `PedHeader`: model hash and name, bone and component counts, the ped's vertex range in `skin`.
- `PedBone`: skeleton tag, name, parent index, parent-relative rest pose (rotation xyzw, translation, scale) and
  the bind pose's model-to-bone matrix.
- `PedComponent`: component slot 0-11 with the outfit's drawable / texture / palette indices, the drawable in
  `drawables.tsc` (`kNone` when the slot is empty), the source files and the chosen diffuse texture.
- `SkinVertex`: per vertex of the ped's component drawables, four skeleton bone indices and weights (/255).

## Clips

`tsimport --clips <gta> <out> <dict|file.ycd>...` (or the full import, for Trevor's clip sets). The sequence data is
GTA's own, so the engine evaluates it with the ported rage code (`engine/src/core/anim.cpp`).

- `Clip`: dictionary hash and name, clip hash and name, duration in seconds, animation range.
- `ClipAnim`: the clip's start, end, rate, the crAnimation's duration, frame count, frames per sequence, flag bytes
  +0x10 | +0x11 << 8 (0x10 has a mover, 0x100 sequences carry root motion refs), sequence and track ranges.
- `ClipTrack`: bone tag, track (0 bone translation, 1 rotation, 2 scale, 5/6 mover translation/rotation),
  quaternion flag.
- `ClipSeq`: byte range of one sequence in `seqdata` (its 32-byte header followed by its data, 16-byte aligned) and
  the first `ClipTrackOps` of the sequence (one per track of the animation).
- `ClipTrackOps` / `ClipOp` (6 bytes, packed): the channel ops of one track in one sequence, in channel-type order:
  type 0-8, component (for cached quaternions the reconstructed component), data dword offset, frame bit offset.
