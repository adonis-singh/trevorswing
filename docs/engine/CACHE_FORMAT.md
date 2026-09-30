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
| `world.tsc` | `ymaps` (64), `archetypes` (96), `entities` (92), `tcmods` (52) |
| `drawables.tsc` | `drawables` (96), `models` (64), `geoms` (48), `materials` (32), `params` (28), `values` (16, float4), `vertices` (48), `indices` (2, u16) |
| `textures.tsc` | `textures` (64), `texdata` (bytes) |
| `collision.tsc` | `bounds` (60), `parts` (112), `polys` (32), `verts` (12, float3), `materialnames` (4, string per BoundsMaterialType index) |
| `timecycle.tsc` | `samples` (16), `regions` (4), `tcvars` (4), `weathers` (24), `weatherfields` (8), `tcvalues` (4), `mods` (24), `modvalues` (12), `visual` (12), `visualvalues` (4), `xmlkv` (8) |
| `import_report.json` | counts, sources, every failure with its asset |

## World

- `Ymap`: name, hash, parent ymap index, flags (1 scripted, the ymap or an ancestor; 2 map-data group (IPL);
  4 has a cache.dat node), group name, source RPF path, its entity range, its timecycle-modifier-box range,
  entity extents. Entities of a ymap are contiguous and ordered as in the ymap (`CEntityDef` index).
- `Archetype`: hash, name, kind (0 base, 1 time), drawable index in `drawables.tsc`, txd, physics dictionary,
  flags (`CBaseArchetypeDef.flags`: 16 suppress HD TXDs, 2048 shadow only, 65536 double-sided, ...),
  asset type, time flags, special attribute, collision bound in `collision.tsc`, lodDist, hdTextureDist,
  bounding box and sphere.
- `Entity`: archetype, ymap, LOD parent (entity index, -1 when none or not imported), numChildren,
  position, orientation quaternion xyzw (object to world, CodeWalker's `YmapEntityDef.Orientation`), scaleXY
  (local x and y), scaleZ, lodDist (0 = use the archetype's), childLodDist, `CEntityDef` flags, lodLevel
  (`rage::eLodType`), priority level, ambient occlusion multipliers, tint, guid, flags2 (1 = inside the
  region plus margin; otherwise imported as a LOD ancestor).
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

## Collision

- `Bound`: hash, name, source, kind (0 static ybn in world space, 1 archetype bound in archetype space),
  layer, flags (1 interior, 2 map group, 4 `hi@` weapon-detail layer, 8 `ma@`), group, part range, box.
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
