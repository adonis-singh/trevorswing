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

Slots (ew_memory.bin, 08:52 session): 14,700 of 16 bytes (`+0` object, u32 `+8` name hash, u16 `+0xc`, u16
`+0xe` flags; flag byte 0x81 free, 0x02 used), 9,532 used and contiguous, the same names in the same slots in
both dumps (08:52 and 06:20 sessions). Slots 0..8710 are the .ybn names in each RPF's entry order, a name already
registered keeping its slot, over these RPFs: first the `RPF_FILE_PRE_INSTALL` items of title update
`images.meta` (`update.rpf\common\data\levels\gta5\images.meta`; the 35 `_prologue` ones), then its other items,
each pass in the file's order (8,697 slots; `v_int_43/69/70/75.rpf`, which it does not list, register nothing);
then the DLC RPFs story mode mounts, in the reverse of `StoryMode.cs`'s mount order (14 slots, from the three that
add names: patchday27ng `dt_additions`, patchday26ng `vb_additions`, patchday3ng `dlc_replayeditor_casting`).
Slots 8711..9531 match no file name, ymap or archetype name and carry flag bit 13 (`0x2000`); 29 of them hold one
shared object (vtable `0x2613f80`, not a bound), the same 29 in both dumps. `0x93b6e0(store, slot, .., out)`
reads that bit and maps the slot through the store's maps at `+0x200` (slot -> id) and `+0x1f0` (id -> list);
its callers (`0xa22353`, `0xb0bd94`, `0xc6e965`, `0x105511d`, ...) are the open lead to who registers them.

`engine/tools/bounds/lift.sh` translates vf 44 with the placement (one file, 51 functions; the factory call site
`0x93b22e` has the one target `0x1055050`). `tse_bound_held_replay` runs it against GTA on a held call
(`bounds.spec` sb_set, `gta_ew_session.py --bounds`).

## Interiors

An interior's .ybns (the `_manifest` lists them per interior, `CInteriorBoundsFiles`) are in the interior's own
space. Their store slots carry bit 14 (`0x4000`: 260 of the 267 file slots of `levels\gta5\interiors`, 385 in
all), so the factory does not insert them into the level when they are placed; GTA's level holds them, at the MLO
instance's matrix (rotation as the CMloInstanceDef stores it, not inverted), when the interior is active. In the
10-02 12:11 dumps at the ray spots, `v_apartment_high` (instance at -260.88, -953.56, 70.02, 70 deg) and `v_gun2`
(247.37, -47.25, 68.94) are in the level, about 50 m from the player; their walls fill the openings of the
buildings' exterior collision. The importer places the interior .ybns of every MLO instance in the region at the
instance (flag `BoundInterior`); which interiors GTA activates, and when, is not taken from the game yet.

## Entity matrices

`fn_fec600(entity, CEntityDef, archetype)` (a vtable slot of the entity classes) builds the matrix an entity and
its physics instance use, from the definition's rotation q as stored (`+0x30` xyzw), position `+0x20`, scales
`+0x40`/`+0x44`:

- archetype animated (`+0x50` bit 1, set exactly for ytyp flag 0x200, and a clip dictionary: the component `+0x58`
  has u16 `+0x20` != -1): the rotation of the conjugate (-x, -y, -z, w);
- otherwise, |x| > 0.05 or |y| > 0.05, or CEntityDef flag 1 with x or y nonzero: the same;
- otherwise upright: heading h = `acosf(w) * (z < 0 ? 2 : -2)` (0 when w = 1), axes (cos h, sin h, 0),
  (-sin h, cos h, 0), (0, 0, 1).

Against the level instances of the four 10-02 12:11 dumps (1,763 matched to entities by position): 1,427 upright,
336 full; with CodeWalker's inverted orientation the 1,427 agree within 1e-3 rad. `entityMatrix` implements this.
Example: the palm `prop_palm_fan_03_c` at canals#258 (q 0.016, 0.031, 0.068) stands upright in GTA; the full
rotation put its trunk 0.7 m off at 10 m height.

## Archetype bound flags

`fn_132e3e0` (CBaseModelInfo vf 20, the archetype's physics set-up) gives the phArchetype its type and include
flags (`+0x28`/`+0x2c`): dynamic archetypes (`+0x50` bit 4) `0x2000` / `0x7f33ec4` (`0x7f33ec0` when `+0x52` bit 3);
otherwise model types 1 and 2 (`+0x9d` & 0x1f) with a non-composite bound `0x3e` / `0x7f3be40`; then when
`(+0x50 >> 26) & 0x1f` is 11 or 13 `0x80000` / `0x5f33ec4`. For a dynamic archetype with a composite bound the
per-child flags (`+0x90`, 8 bytes each) follow: all set to the archetype's when `+0x50` bit 19, else each child's
type ORed with the archetype's and its include replaced (bits 0x210000 cleared for children of type 0x10, whose
type masked with ~0x2000 is 0x10), children of type 0x40000000 keeping their type; the archetype's type becomes its
own ORed with the children's original types. A non-dynamic composite keeps the per-child flags of its file. The
engine (`CollisionWorld::buildBound`) gives every archetype bound part these flags; the importer marks composite
roots and those with per-child arrays (bound flags 16, 32).

Checked against the four `ewd_*` dumps: every loaded untyped archetype bound was a single sphere or box with the
flags above; the non-dynamic composites' children held their file flags; the two time archetypes with collision
(model type 3, outside the 0x3e rule) are dynamic.

## Verification

`tse_bound_place_oracle`: the file's pages at the addresses GTA had them at in a memory dump
(`engine/tools/bound_pages.py` finds them from the level's bounds), placed by the translation, compared word by
word with the game's pages (image addresses as RVAs). The bound refcount (u32 `+0x3c`) is raised when a bound
enters the level, after the placement, and is counted apart.

| date | dump | resources | words | differ |
|---|---|---|---|---|
| 10-02 10:55 | ewb_memory.bin (06:20 session, Legion Square) | 83 (every resource the dump holds) | 2,784,256 | 0 |
| 10-02 10:50 | ew_memory.bin (08:52 session) | 76 (every resource the dump holds) | 2,524,160 | 0 |

The resources come from the importer's collision.tsc (`ybnresources`, `ybndata`: each static .ybn's resource
bytes), imported from the RPFs story mode mounts (`engine/importer/StoryMode.cs`). `bound_pages.py` takes a page's
live address from most of the game's pointers into it, and leaves out resources whose root no longer holds a
vtable (streamed out before the dump). An import from CodeWalker's DLC set (every DLC's MP map change sets,
patchday27ng left out) gave other files than the game's for 10 resources downtown (`hei_dt1_23_0`, `lr_sc1_00b_0`,
patchday2ng's `dt1_15_0`, ...), so their words differed.

`bound_pages.py` also compares the store's slots with collision.tsc's `boundslots` (10-02 12:05 import): in both
dumps 8,711 of 8,711 file slots hold the same name hash, and the slot `boundslots` gives each resource holds its
root (76 of 76, 83 of 83).

`tse_bound_held_replay` on the held vf 44 calls (translation, original and game in every word the original
wrote; the allocator 0x13cba0 -> 0x13a550 runs translated):

| date | session | calls (store index) | words written | differ |
|---|---|---|---|---|
| 10-02 09:45 | ew-bounds, gta5b, tp to Del Perro (`ewh_sb_set_0..3`) | 1828, 1953, 1788, 1784 | 181, 192, 364, 126 | 0 |

The three type names the factory stores at archetype `+0x18` ("Static" `0x27fbecb`, "Archetype" `0x27f18ee`,
"Instanced" `0x27fa09f`) are GTA addresses (`--global` G(rva)), not copies of the constants. Not reached yet: the
slot bit 13 path (`0x93b6e0`).


## Standalone runtime boundary (2026-10-04)

`tse/physics_bounds.h` exposes `runBounds(LiftCpu&, targetVA, actualTeb)` for
9513d0 and93a450, reusing the existing61-function placement/instancing tree.
GPR4 is the native return slot on the caller stack;9513d0 reads R8=datResourceMap,
93a450 reads RCX=store,EDX=slot,R8=placed root. Every register and native stack
write is retained. The caller owns page storage, store/pool/simulator state and
the actual TEB/TLS slots; nested NativeTebScope restores the prior thread.

The caller supplies TrafficServiceScope: direct241aa30 stack probe,241a7bc TLS
initialization and1388f0/138920/138150/1381b0 locks; indirect installed targets
at28de4e8/28de4f0 and481fb40; imports5121374/51215ac/5121784/5121654. Callee
GPR4 is the actual pushed return slot (or the existing slot on a tail jump).
Missing providers fail explicitly. Serial lock and omitted placement-profile
answers belong only to bounds_fixture.h, never runtime.

The saved TSBP resource indices refer to the former727-resource catalogue; the
current cache has821. `tse_bound_place_oracle --memory original_memory.bin`
resolves the recorded root through the original static store's name hash and
current authored boundslots.resource. It rejects a different recorded image
base or an ambiguous/missing identity. It does not select a resource by the
expected output bytes. The83 spb references still have their matching ewb_memory
source (83/83 identities); ew_memory was overwritten on10-02 18:25, so the76 sp
references retain historical proof only until their exact catalogue/source is
recovered. No runtime receives these recordings or memory images.
