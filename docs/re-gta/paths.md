# GTA V path nodes (CPathFind) — GTA5_Enhanced

RVAs are from `data/gta-re/GTA5_Enhanced.dump.exe` (base 0x140000000). Regions from paths.tsc:
`engine/src/traffic/paths.cpp`, `engine/include/tse/paths.h`, checked against a running game by `tse_paths_live`.
The queries below (closest node, FindNodePairToMatchVehicle) run inside the AI step's translation
(`engine/src/traffic/lifted/dd2140.inc`); their hand ports and oracle (5M and 2M queries, 0 mismatches) are removed.

## Global state

- CPathFind singleton at RVA 0x4426e10.
  - +0x1640: region pointer table, 2 x 1024 slots (VA 0x144428450). Slots 0-1023 are the map cells and slots
    1024-2047 are the island cells. Bytes +0x4be5 and +0x4be6 select the island half (area + 0x400).
  - +0x4d28 (byte): when set, the density filter of the closest-node search lets density-0 nodes through.
- Region grid: 32 x 32 cells of 512 m starting at (-8192, -8192). area = cy * 32 + cx.
- Node id = (index << 16) | area. 0xffffffff means no node.

## Region (NodeDictionary resource, nodes<area>.ynd), 0x70 bytes

| off | field |
|---|---|
| 0x10 | nodes ptr |
| 0x18 | node count (vehicle + ped) |
| 0x1c | vehicle node count. The vehicle queries scan only these nodes. |
| 0x20 | ped node count |
| 0x28 / 0x30 | links ptr / link count |
| 0x38 | junctions ptr |
| 0x40 | heightmap ptr |
| 0x50 | junction refs ptr |
| 0x58 | junction ref counts (u16 x 2) |
| 0x60 / 0x64 | junction count / heightmap count |

Vehicle nodes come first, then ped nodes. Each group is sorted by y on its own, and the binary searches depend on
that order.

## Node, 0x28 bytes

- +0x10 u16 area, +0x12 u16 index (u32 at +0x10 = the node's own id). +0x14 street name hash.
- +0x1a int16 first link index. +0x1c int16 x*4, +0x1e int16 y*4, +0x22 int16 z*32.
- u32 at +0x20 holds flags0, flags1 and z. Special type = (w20 >> 11) & 0x1f. Types 10, 14 and 18 are skipped by
  the vehicle search (mask 0x44400).
- u32 at +0x24 holds flags2, the link count (w24 >> 11 & 0x1f), flags3 and flags4.
  - Bit 7 means the node is switched off.
  - The low nibble of +0x27 is the density.

## Link, 8 bytes

- u32 target node id, then flags0, flags1, flags2 and the length byte.
- Lane-count bits are 0x1c0000 (one direction) and 0xe00000 (the other).
- The axis function checks bits 0x10000 and 0x20000.

## Natives

Handlers are listed in `data/gta-re/natives.tsv`.

- GET_CLOSEST_VEHICLE_NODE 0x1cfd5c0 calls wrapper 0x1cfbac0, which calls FindNodeClosestToCoors 0xf4df20 with
  maxDist 0x497423fe (999999.9). The native arguments map to the call as follows:
  - mode = (flags & 1) ? 2 : 0
  - arg7 = flags & 2
  - useHeading = flags >> 9 & 1
  - zWeight = p5 (default 3.0)
  - zTolerance = p6
  - arg19 = flags & 4
  - arg20 = flags & 8
- GET_NTH_CLOSEST_VEHICLE_NODE*: 0xf5b3a0 (not ported yet).
- GET_VEHICLE_NODE_POSITION: 0xf60d20.
- Node density and flags: 0xf5cbd0.
- LOAD_ALL_PATH_NODES 0x1cfdee0 calls 0xf4dd70, which checks whether the areas are loaded.

## Ported functions (bit-exact against the mapped exe)

| RVA | function |
|---|---|
| 0xf4df20 | FindNodeClosestToCoors. It clamps pos to a cell with SSE, searches the centre region, then rings 1-4 (left column, right column, bottom row, top row), and stops when the ring edge distance + 512 exceeds the best score. |
| 0xf58920 | Region scan. It binary-searches the vehicle nodes by y (with an optional y window), then walks down from mid-1 and up from mid. The scan stops early when abs(dy) * 0.3 > limit and the node's y differs from the centre y. |
| 0xf58730 | Distance from a point to a node, or to its nearest link segment. |
| 0xccffd0 | Squared distance from a point to a segment. |
| 0xf59330 | Heading alignment of a node with 2 links: abs(dot(dir, normalised neighbour axis)). |
| 0xf60d20 | Node world position. |

Score for each node:

- base = (zterm * zWeight + (abs(dy) + abs(dx))) * 0.3
- with heading: base += (alignment - 1) * -50
- base += 25 when preferred node ids are given and the node is not one of them
- final score = distance * 0.2 + base

Not ported:

- The zone filter (0x12d5070). The port treats zone >= 0 as fatal.
- The ground-height path for z <= -200 (0x104f790).

## Which .ynd set GTA loads

There are three candidate sets, which `tsimport --paths` reports per region:

- x64e paths.rpf: 259 regions
- update.rpf: 274 regions
- mpvalentines DLC: 247 regions. Its content differs from update.rpf.

The importer currently takes the last candidate in the order base, update, DLC. Which set the game really loads
is open: `engine/tools/gta_paths_probe.py` dumps the live region table to settle it.
