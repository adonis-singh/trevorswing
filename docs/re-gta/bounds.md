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

## Instances

After the placement the store's vf 44 `0x93a450(store, index, root)` stores the root in the slot (slot pool
`+0x40`, flag bytes `+0x48`, stride `+0x54`), grows the slot's box (`store +0xd8`, 0x20 bytes per slot) by the
composite's children, and calls `0x93b0e0(store, index, root)`. For a composite (type 10) that function allocates a
record {instances, u16 count `+8`, u16 index `+0xa`} and, for each child (`+0x70`, count `+0xa2`), calls the
store's instance factory `[store+0x1c0]` vf1 with the child, the index, its type and include flags (`+0x90`, 8
bytes per child) and bits 13 and 14 of the slot's u16 `+0xe`. The factory is a static object at `.data 0x28d4b48`
(vtable `0x2656f70`: vf1 create `0x1055050`, vf2 destroy `0x10553d0`), stored at `store+0x1c0` by the init code
at `0x10467f7`.

`0x1055050` makes a phArchetype (vtable `0x2658420`; `0x1081960`: `+0x18` the type name "Static" `img+0x27fbecb`,
`+0x20` the bound through `0x1081bd0`, `+0x28`/`+0x2c` type and include flags) and a phInst from the phInst pool
(`0x15a7c0`, constructor `0x15ace0`, vtable `0x2656870`: `+0x10` archetype, u16 `+0x18` level index, `+0x20..+0x60`
matrix through `0x1084730`). When the type flags are nonzero and the slot's bit 14 is clear it inserts the instance into the physics world
through the phSimulator `[.data 0x44696c0]` (`0x107f1b0`) and makes the game entity (0xd0 bytes, `0xc0b9a0` type
0xb, the store index in `+0xc8` bits 8..23) that owns the instance (`0xc1c170`). vf2 removes the level object
(`0x1079980`) and releases the entity.

`engine/tools/bounds/lift.sh` translates vf 44 with the placement (one file, 51 functions; the factory call site
`0x93b22e` has the one target `0x1055050`). `tse_bound_held_replay` runs it against GTA on a held call
(`bounds.spec` sb_set, `gta_ew_session.py --bounds`).

## Verification

`tse_bound_place_oracle`: the file's pages at the addresses GTA had them at in a memory dump
(`engine/tools/bound_pages.py` finds them from the level's bounds), placed by the translation, compared word by
word with the game's pages (image addresses as RVAs). The bound refcount (u32 `+0x3c`) is raised when a bound
enters the level, after the placement, and is counted apart.

| date | dump | resources | words | differ |
|---|---|---|---|---|
| 10-02 08:52 | ewb_memory.bin (06:20 session, Legion Square) | dt1_13_0, hi@dt1_rd1_9 | 95,232 | 0 |
| 10-02 10:00 | ew_memory.bin (08:52 session) | 59 (53 equal in every word) | 1,964,032 | 49 |

The resources come from the importer's collision.tsc (`ybnresources`, `ybndata`: each static .ybn's resource
bytes). `bound_pages.py` takes a page's live address from most of the game's pointers into it, and leaves out
resources whose root no longer holds a vtable (streamed out before the dump) and those whose pages would overlap
(their boxes equal bounds of another resource: the importer holds the heist DLC's `hei_dt1_23_0`, `hei_dt1_03_0`,
`hi@hei_dt1_12_0` and `hei_id2_14_0`, story mode had other files loaded there). The oracle counts apart the words
the placement leaves as the file has them and the game holds otherwise: 8,810 words in 6 resources (dt1_15_0,
lr_sc1_00b_0, hi@lr_sc1_rd_9, hi@hei_dt1_22_0, hi@hei_dt1_23_0, hi@lr_sc1_00b_0), all in BVH polygons (the area
float and index bits rewritten after placement). In 2 of them (lr_sc1_00b_0, hi@lr_sc1_00b_0) pointers into one
page also differ (47 of the 49 words), and in hi@hei_dt1_23_0 two pointers to the start of a page. Open: the code
that edits placed polygons.

`tse_bound_held_replay` on the held vf 44 calls (translation, original and game in every word the original
wrote; the allocator 0x13cba0 -> 0x13a550 runs translated):

| date | session | calls (store index) | words written | differ |
|---|---|---|---|---|
| 10-02 09:45 | ew-bounds, gta5b, tp to Del Perro (`ewh_sb_set_0..3`) | 1828, 1953, 1788, 1784 | 181, 192, 364, 126 | 0 |

The three type names the factory stores at archetype `+0x18` ("Static" `0x27fbecb`, "Archetype" `0x27f18ee`,
"Instanced" `0x27fa09f`) are GTA addresses (`--global` G(rva)), not copies of the constants. Not reached yet: the
slot bit 13 path (`0x93b6e0`).
