# Hero::HeroStateWallRunMoveLocal per-frame motion (static RE, in progress)

Binary `Spider-Man2.exe` v1.131.0.0, RVAs. `this` = `HeroStateWallRunMoveLocal` driver (size 0x478, ClassInfo
0xb25eed0, vtable 0x546d1b8, parent HeroStateWallRunLocal 0xb25d7a0). Decompilation in
`data/re/decomp/<rva>.c` (`re/decomp.sh`). Summary-level notes of the whole ability:
`docs/re/abilities/wall-run.md`. Survey spec: `re/specs/wallrun/survey.spec`.

## Per-frame order

| Phase | Batch | Instance function |
|---|---|---|
| ClassInfo +0x00 | 0x14231c0 | 0x1428000 Motion(this, dt) |
| ClassInfo +0x18 | 0x1423230 | 0x1415710 + message (to do) |
| vf12 | state machine | 0x1422150 CheckTransitions |
| vf11 / vf13 | | 0x14211e0 OnEnter / 0x1422f60 OnExit |

## Motion 0x1428000 (this, dt)

1. 0x1426cc0: local -> world for the wall-space vectors. Transform `M` = rows `+0x144/+0x154/+0x164`,
   translation `+0x174` (16-byte rows). Directions (no translation): `+0x304->+0x310`, `+0x350->+0x35c` (then
   `+0x35c` = Norm2(x,z) of itself, y = 0), `+0x368->+0x374`, `+0x3b0->+0x3bc`, `+0x3e0->+0x3ec`,
   `+0x240->+0x24c`, `+0x298->+0x2a4`, `+0x45c->+0x468`, `+0x280->+0x274`. Points (with translation):
   `+0x320->+0x32c`, `+0x338->+0x344`, `+0x3c8->+0x3d4`.
2. Timers: `+0x218 += (float)g_dt` (0xc10e6e8, double), `+0x220`, `+0x224`, `+0x238` count down to 0 by
   `(float)g_dt` (`x > t || t < 0 ? x - t : 0`).
3. 0x1429030 input: `kWallRun` 0x74465ea1 (or the assist path 0x1138d30/0x1138df0 on `+0x110`), action
   0x5f911068 -> `+0x2f8`; `+0x41c` released time, `+0x420`; StickWorldDirection -> `+0x3f8` dir, `+0x404`
   magnitude, `+0x408` angle; InputQueryByHash; override volume 0x145e650/0x145e600/0x145e9b0 (stick floor);
   `+0x40c` time without stick; reversal (`+0x2f9`, `+0x2f4`), back-off timer `+0x28c`/`+0x294`, camera
   matrix 0x2985240(0x149efee10), lane markup 0x33ddbe0(cache+0x2f8, 0xb262da0) / 0x146b7c0, animation
   request 0x1424b40(this, 0x2cd84374).
4. 0x1427ce0 animation stage (`+0x1d8` state value 0..5, hash `+0x1e4`, 0x1424b40 requests, 0x1427500).
5. `cfg = 0x107dd60(cache+0x80)`; actor matrix copy (`**(this+0x10)` or the identity 0x14a019980).
6. 0x1423940 speed (returns speed): profiler scope 0x1fce540/0x1fce760, 0x14249a0 speed setup, `+0x258`
   speed, `+0x25c` target, `+0x260/+0x264/+0x268` timers, config 0x107d060(cache+0x80, +0x2f3).
7. 0x1425510 wall following: wall probe object `W = cache+0x290` (`+0x11b0` point, `+0x11e0` normal,
   `+0x11e4` normal.y, `+0x11ec`, `+0x11f0` flags, `+0x11fc/+0x11fd/+0x11fe` bytes, probe records via
   0xf50b40(W, i) i < 0x18: `+0x18` normal, `+0x28` flags, `+0x30` distance, `+0x34` valid; 0xf50990 /
   0xf50b70 scalars), SpringStep / SlerpDir / RotateVector / 0x3113950, writes the wall frame `+0x32c`,
   `+0x35c`, `+0x374`, `+0x3d4`, `+0x3ec`, velocity dir `+0x24c`; 0xf331d0(actor, ...) at the end.
8. Speed hold `+0x444` (`+0x440` timer; clears mover `+0x154` bit 0) or the side-step component check
   (0x29bea20/0x29bd860 component 0xb1f4dc0 -> 0xf65510 -> 0x28a8970, 0x1427620).
9. 0x142a110 exit flags `+0x228`, `+0x22b` (mover `+0x3f4`/`+0x45d`, contact list 0x351f060 on component
   0xc22b880, records 0x134 bytes, `+0x108`), distance from the wall frame `+0x3d4`.
10. If `!+0x228`: velocity `+0x24c * +0x258`, override volume projection (0x145e650/0x145f0e0), 0x1424d10
    (facing requests 0x28c8f30, 0x28cc750, 0x425ee0, 0x29ba820, SlerpDir), displacement `+0x468` toward the
    wall (MoveTowardsVec rate `Sat((d-0.25)*0.5714286)*7+3`), 0x14233c0 steering (0x1423c00 lane direction,
    RotateToward, FromYawNegPitch, 0x1429b30), 0x1429e50 (component 0xb1f4dc0, 0xf656a0), 0x1414020(cache),
    `+0x31c` MoveTowards rate 10, mover 0x350d190 / 0x350d2f0 / 0x350d030 with the blended velocity
    `+0x310` -> target (TimeInState*5), tracker (cache+0x108) `+0x13c..+0x148`, `+0xe64`; message with fields
    0xcb86ef8f (displacement), 0x7786b7be (`+0x21c`), 0x3b88625d (`+0x35c`), 0x8c21510c (`+0x24c`), 0xbcb74ebf
    (`+0x1ec`), 0xfaf1bd0 (`+0x1e4`), 0x557ddd2b (`+0x1f6`), 0xc6d5613e (`+0x1f0`), 0xb37847ee (facing dir,
    when 0x1424d10 set it); `+0x230 += |displacement|`, `+0x214 = 0`, `+0x2fc` timer; 0x1426590.

Local helpers in the Motion call tree (20 functions, 24.6 KB): 0x1413b90 0x1414020 0x14233c0 0x14237c0
0x1423940 0x1423c00 0x14249a0 0x1424b40 0x1424d10 0x1425510 0x1426590 0x1426cc0 0x1427500 0x1427620
0x1427ce0 0x1428000 0x1429030 0x1429b30 0x1429e50 0x142a110.
