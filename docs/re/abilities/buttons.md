# HeroButtonCache

The hero's per-action button state. Every hero state asks it whether an action was pressed (with a time
window), is held, or should be consumed. Port: `msm2::input` (`port/include/msm2/buttons.h`,
`port/input/buttons.cpp`). Test: `abilities_buttons` (`tests/abilities/buttons_test.cpp`) on sessions recorded
with `re/specs/abilities/buttons.spec`.

## Layout

The component (ClassInfo 0xb21fc70; the TM keeps it at +0x60, the hero cache at +0x68) holds up to 64 slots
of 0x78 bytes at +0x9d8, count +0x27e8. A slot is registered for one action hash by 0x1057210 (the update's
first part registers the fixed list: kJump 0xd69724b0, 0x8eed688b, 0x2221b6d3, 0x46db23ab, kRoll 0x5f911068,
...) and found through the hash map at +0x48 (entries +0x58), which points at the slot.

| slot | type | meaning |
| --- | --- | --- |
| +0x00 | u32 | slot index |
| +0x08 | u64[3] | buttons of the binding (bit id 0 = MSB of the first word; ids from 0x2a28d80/0x2a28cb0) |
| +0x20 | u32 | action hash |
| +0x28 | ptr | input context ([+0x27d8 ctx]+0x50) |
| +0x3c | u32 | hash the context was bound for (rebind when it differs from +0x20) |
| +0x40 | f64 | presses ignored until (Consume) |
| +0x48 | f64 | down time |
| +0x50 | f64 | press time: -1 pending, -2 cancelled |
| +0x58 | f64 | release time, 1e30 while down |
| +0x60 | f32 | hold time |
| +0x64 | f32 | press delay (0.05 for slots in an overlapping binding, else 0) |
| +0x68 | u32 | bit 1 down, bit 2 input held |
| +0x70 | u64 | slots whose binding overlaps this one without being equal |

Cache: +0x27dc last pressed slot, +0x27e0 its time, +0x27ec u32[4] blocked hashes (count +0x27fc),
+0x2800 updates off, +0x2801 rebind pending (set every frame while byte 0xbb50cfa is set).

## Per-frame update 0x10573b0

Time is f64 0xc10e6f8 (clock +0x18), dt the input dt f64 0xc10e700 (clock +0x20, as float). For each slot with
a hash: the input state 0x29df650(context, &out, binding, 0) sums the binding's sources: byte 0 = a source rose
above its threshold this frame, byte 1 = a source is above it (threshold 0 by default, so a trigger counts
above raw 30, docs/re/input.md). The binding is 0x29e1050(context, &slot+0x28): the cached pointer +0x30 while
+0x38 equals the context's generation +0x248, else looked up by hash and cached. A slot without a binding (on
peter_tower: 0x00d85632 and 0x9207eef4, empty button masks) reads state 0. Then:

- bit 2 = held.
- Not down: an edge while now > +0x40 starts a press: hold 0, press time -1, down, down time now, release
  1e30, cache last press = (slot, now).
- Down: hold += dt; when no longer held: up, release time now.
- Press time -1 (or NaN) and now - down time >= delay: press time now, release max(release, now).
- Afterwards, for every slot whose overlap mask meets a slot that is down: slots with the same binding get
  +0x40 = max(+0x40, now) and the slot's press time becomes -2 (cancelled).

## Queries

- Pressed 0x1056720(cache, hash, window, evenConsumed, sinceDown): false when blocked or unknown; unless
  evenConsumed, false when +0x40 >= down time (consumed after the press). sinceDown: true when the press went
  down after now - min(window, (now - +0x40) - 1e-4) (window alone with evenConsumed). Otherwise press time
  >= 0 and >= now - window.
- Down 0x1056910(cache, hash, downOnly): flags & (downOnly ? 2 : 6).
- Consume 0x1056b90(cache, hash, window, skipHash, shared) -> 0x1056c30: every slot (except those of
  skipHash) with the same binding gets +0x40 = max(+0x40, now + window); with byte 0xbb50cf8 and shared also
  slots whose binding shares a physical input (0x14777b0 over both bindings' button ids, from the player's
  control settings).
- Block 0x1057040(cache, hash, on): appends to the blocked list (up to 4, no dedupe); off removes every
  occurrence.
- 0x1056f40(cache, hash, t): pressed and held for t: down, hold t, down and press time now - t, release 1e30.

## Pad bindings (measured, dev/port-abilities-buttons2)

Each slot's held bit (+0x68 bit 2) against the recorded pad of every frame: the button ids (MSB-first bits of
+0x08) are 1 Up, 2 Down, 3 Left, 4 Right (3 and 4 were not pressed; the d-pad order), 5 A, 6 B, 7 X, 8 Y, 9 LB,
10 RB, 11 LT, 12 RT (raw above 30), 13 LS, 14 RS. A slot with two ids is a chord (held while both are; slots
9 Y+B, 11 X+A, 34 RB+LB, 10/35/48 RS+LS). The state word model held = every id down, edge = held now and not on
the frame before reproduces all 81,720 recorded 0x29df650 results. On peter_tower: RT = kSwing 0x0cd07a28,
kWallRun 0x74465ea1, kSprint 0x83646ce7 (and 0x29fa2b69, 0x66a66e99, 0x1e18e58f); LT = kAim 0x514d1888; A = kJump
0xd69724b0 and kZip 0x8eed688b; Y = kWingsuit 0xa8f5e0e4; B = kRoll 0x5f911068.

The GTA host (gta/plugin/src/msm2host/tminput.{h,cpp}) runs this model over its pad, with the slots from
tools/buttons_tuning.py (the cache after the first update of a recording, press state cleared). The slots start
as never pressed at time 0, so the host clock must start above the longest press window.
