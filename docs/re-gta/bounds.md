# GTA collision bounds from .ybn resources

How GTA turns a `.ybn` (static map collision) into the phBound objects the physics level and the narrow phase use,
and how the engine does the same (`engine/src/physics/bounds`).

## The resource

A `.ybn` is an RSC7 resource of version 43 (0x2b, registered by `fwStaticBoundsStore` "StaticBounds" at
`.data 0x3ed8d80`, vtable `0x2612820`, from 0x954fa0). Its body, decrypted and decompressed (CodeWalker
`RpfFile.ExtractFile`), is the system pages then the graphics pages (none for bounds), each page of a size class
given by the entry's page flags (CodeWalker `RpfResourcePageFlags`; `tse::bounds::resourcePages`). Pointers in the
file are file addresses: `0x50000000 + offset` (system) and `0x60000000 + offset` (graphics). The root object, at
system offset 0, is a phBound: a composite (type 10) whose children (`+0x70`, count u16 `+0xa0`) are BVHs (type 8)
for static map collision.

GTA allocates each page by itself (the 06:20 memory dump has dt1_13_0's seven pages at seven unrelated addresses).
In the level, each child of the root is its own instance (phLevelNew `[img+0x44696b8]`, objects `+0x50`, 0x30 bytes
each, `+0x20` instance; instance `+0x10` archetype; archetype `+0x20` bound).

## Placement

`fwStaticBoundsStore` vf 12 PlaceResource 0x9513d0(this, index, r8 datResourceMap):

- datResourceMap (built by the loader): u8 system page count `+0`, u8 graphics page count `+1`, the root `+8`,
  per page `{u64 file address, u64 memory address, u64 size}` from `+0x10` (at most 128; `+0xc10` cleared after).
- 0x127bf80 builds a datResource on the stack (`+0` map, `+8` previous, `+0x10` name, `+0x18` the pages sorted by
  file address `{start, size | page index << 56}`, count u8 `+0x1018`) and makes it the thread's current one (TLS
  `+0x7c0`). The pointer fixup 0x127c280(rsc, p) returns the delta of the page holding p.
- 0x1ccae20(bound, rsc) -> 0x1cbb130(rsc, bound) switches on the type byte `+0x10`: the per-type resource
  constructors (geometry 0x1cbb2b0, BVH: geometry then the tree 0x1ccec10 at `+0x130`, composite 0x1cbb360 with its
  children) fix the pointers and write the vtables (composite `0x270bc80`, BVH `0x270baa0`, box `0x2658b20`, sphere
  `0x270c0f0`). Every one starts in the pgBase constructor 0x127bb30, which fixes the page map pointer (`+8`) and
  fills the map from the current datResource: count `+8`, then per page `memory address | size class` from `+0x10`.
- 0x1276360(map, 0) frees the graphics pages (none for bounds); 0x127c150 drops the datResource.

Translated whole by `.agent/swarm/engine-world/placelift.sh` (37 functions, `tse::bounds::placeResource`). The calls
through `.data 0x28de4e8` / `0x28de4f0` around the placement (vf +0x350 / +0x358 of `[.data 0x44c3950]`) do not
touch the bounds and are left out; the placement of types above 15 (`[.data 0x481fb40]`) and the on-demand TLS
initialisation 0x241a7bc are fatal in the translation.

## Verification

`tse_bound_place_oracle`: the file's pages at the addresses GTA had them at in a memory dump
(`engine/tools/bound_pages.py` finds them from the level's bounds), placed by the translation, compared word by
word with the game's pages (image addresses as RVAs). The bound refcount (u32 `+0x3c`) is raised when a bound
enters the level, after the placement, and is counted apart.

| date | dump | resources | words | differ |
|---|---|---|---|---|
| 10-02 08:52 | ewb_memory.bin (06:20 session, Legion Square) | dt1_13_0, hi@dt1_rd1_9 | 95,232 | 0 |
