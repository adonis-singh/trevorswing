# Euphoria (NaturalMotion) in GTA V Enhanced

GOAL Phase 2 item 5: the ragdoll (behaviour runtime, muscle controller, RAGE ragdoll solver) is lifted bit-exact from
recordings of the whole agent state. This file is the map: where the pieces are and what a one-frame snapshot needs.
Static RE so far (2026-10-01); the runtime probe is `gta-re/hook/specs/euphoria.spec` (sessions `nm_fall_*`).

## Tables

- Behaviours: 34 names at .data 0x29490c0, indexed by behaviour id (32 behaviours, then `invalid`, `directInvoke`).
  `gta-re/nm_tables.py behaviours` prints id, name, vtable and the activate / deactivate / tick / parameter-update
  slots. The vtables are 0x40 apart from 0x2731660; highFall (20, 0x2731ae0) and smartFall (31, 0x2731d30) also store
  a member's vtable at +0x40, pointGun (27, 0x2731c30) is built by its own constructor 0x21e0790.
- Messages: 74 messages with 1,174 parameters, name pointers from .data 0x29261f0 to `nmstring_end` (0x2928b40); each
  message name is followed by an empty entry, then its parameter names (`gta-re/nm_tables.py messages`). GTA's NM
  tasks (code 0x1711d80-0x175a7d0, also 0x1828490, 0x186d4c0, 0x186fa40, 0xc45300, 0xc458a0) read the names through
  the table slots. 0x221ed90 (51 KB) is not a handler: it is a static initializer (CRT initializer list, .rdata
  0x283ab10) that fills a reflection table at .data 0x4f45e50 (0x38 B entries: a hash, then `{type, size}`
  descriptors in .rdata from 0x272f7d8).
- Message parameters on Euphoria's side: `{entries, ?, count at +0xc}` with 0x48 B entries, the parameter name
  inline from +4 and its value from +0x28. Names are matched by Euphoria's own hash (`h = h*0x1003f + c`, e.g.
  0x2136610 matches d386a851, ff9dddec, 2ebe7b44), not joaat.

## Objects

- Engine: global pointer [0x4f45dd8]. +0x10 asset table (0x90 B per asset, name first), +0x30 free agent ids
  (count +0xb0), +0xb8 active characters (count +0x1b8), +0x1c0 characters by agent id (32), +0x2c0 the
  behaviour manager (+8: one 0x218 B block per agent), +0x318 allocator (vf0 allocate).
- Character (one per agent): 0x2880 B, constructor 0x2120b70 (vtable 0x2731640). +0x2570 part count, +0x2588 parts
  (+0x40 world matrix), +0x260c asset name (7 chars), +0x262c agent id, +0x2638 behaviour manager, +0x2648 its block,
  +0x2658 an optional listener (set by 0x21131f0), +0x2718 / +0x2720 incoming transforms (current / previous), +0x2728 their status, +0x272c count,
  +0x2730 / +0x2738 the buffers they point into.
- Per-agent behaviour block (0x218 B): +8 the 32 behaviour objects by id, +0x108 active behaviours sorted by id,
  +0x210 active count. A behaviour object has its vtable at +0 (vf2 activate, vf3 deactivate, vf5 tick, vf6
  parameter update), +8 id, +0x20 character, +0x28 the block. 0x213f9e0(behaviour) activates it (insert into the
  active list); the vf6 functions call it.
- fragInstNM (the ped's ragdoll instance, vtable 0x2730c50, constructor 0x2112c00, derived from fragInst 0x2656bf0):
  +0x78 fragment type, +0xb8 an index read with the type through 0x10079e0, +0xd0 agent id (-1 when
  none).

## Standalone boot dependencies (2026-10-03)

The original init path is already in engine-ambient's translated boot tree. It
must run before the four NM entries above; the held life dumps are test fixtures,
not a way to initialise the runtime.

- The CRT initializer `0x221ed90` fills the message reflection table beginning at
  `.data+0x4f45e50`. It is registered in the initializer list at `.rdata+0x283ab10`.
- Fragment-store vtable slot `.rdata+0x2655e80` points to `0x10572a0`, a tail jump
  to `0x1048bd0`. That init requests five streaming entries from the fragment
  store `.data+0x3ed6348` (hash buckets `+0x3ed6388`, entries `+0x3ed6380`), retains
  each fragment's physics LOD group (`fragType+0xf0`) in the five 0x18-byte records
  at `.data+0x4469730`, and references their archetypes through `0x10079e0`.
  `0x2115010` maps the joints of LOD 1/2 back to LOD 0 using `.data+0x2948b60/70`.
  The archive contains the five corresponding `x64a.rpf/models/z_z_{fred,wilma,
  fred_large,wilma_large,alien}.yft` resources. Their placement is the fragment
  store's job, shared with vehicle placement; this is not a second format reader.
- `0x1049407` calls `0x21150e0`, which allocates a 0x38-byte wrapper at
  `.data+0x4f45e08`. Its constructor `0x2115110` installs allocation callbacks,
  builds the TLS-allocator adapter, allocates the 0x330-byte engine and calls its
  constructor `0x2115890`. `0x21151f4` writes `.data+0x4f45dd8`. The engine also
  reads `.data+0x4469f18` and `+0x4ef0468`; TLS at `+0x5c8` must hold its allocator
  and `+0x638` must indicate it is initialised.
- `0x104941a..0x1049466` calls `0x2115b60(wrapper, name)` for the five definitions
  below. It appends `.xml`, opens it through the game's XML parser (`0xac5050`),
  and fills five 0x90-byte assets at `engine+0x10`. The actual files are in
  `common.rpf/data/naturalmotion/`. The surrounding `0x4f8a00` calls set the
  platform directory; `0x2115e7a` also names the common directory.

| XML basename | ID | Stored name | Body buoyancy |
|---|---:|---|---:|
| fred | 0 | Fred | 88.5 |
| wilma | 1 | Wilma | 85.0 |
| fred_large | 2 | FrLarge | 86.5 |
| wilma_large | 3 | WiLarge | 86.5 |
| alien | 4 | Alien | 88.5 |

Each definition has 21 body parts, 16 three-DOF joints and four one-DOF joints,
with per-joint muscle settings and body transforms. The asset stores the name
inline at +0, joint counts at +8/+0xc, the transform array at +0x10, joint arrays
at +0x20/+0x28, 21 part buoyancies at +0x30, and body buoyancy / drag / weight belt
at +0x84/+0x88/+0x8c. Extracted XML headers, counts and buoyancies match all 140
corresponding words of the game in `nm_life_msg_dangle/000/pre.bin` (0 mismatches;
`data/scratch/euphoria/nm-assets-check.txt`). This check does not cover the joint
or transform arrays. `behaviours.xml` is also present but is not read by this body
definition loader; it does not replace the binary's message reflection table.

Finally `0x104948b/9f/b3` sets engine +0x2e0/+0x2e4/+0x2e8 to 1/3/6, and
`0x10494e3` tail-calls `0x21168d0` with Fred's LOD-0 physics to build the joint
collision exclusions (`.data+0x4f45de8/df8/e10/e20/e30/e40`). Running a ragdoll in
the standalone engine still needs the placed fragments, GTA-layout physics level,
ped instance and frame order from the boot/physics owners.

## Entry and per-frame calls

- Activation: 0x2114060 (fragInstNM vf32, called from 0x1041030). With no agent yet it takes a free id, builds the
  character (0x217dd40: allocate, construct, name, 0x2131df0, then the behaviours in 0x217de40), seeds both
  incoming-transform buffers from the skeleton's current and previous global matrices times the instance matrix,
  and adds the agent with 0x2116ce0(engine, id).
- Incoming transforms: 0x2112cc0(inst, rdx) from CPed ProcessPhysics (0x1b67e66, also 0x1041f45, 0x1043151,
  0x104321e) writes each part's animated matrix into the current buffer and sets +0x2718, +0x2728 = 0, +0x272c.
- NM fragment types: 0x1048bd0 loads five by hash through 0x2115b60.
- Engine pre-step: 0x2116e00(engine, dt) (through 0x2116df0, called at 0x1048479 in 0x10483f0, which has no direct
  callers). It stores dt at +0x304 and max(dt, 1/60) at +0x308, then calls 0x2130ba0 and 0x2126550.
- Step: GTA's physics update 0x1049720 (called from 0xc50bf0) calls 0x1049b30(..., dt in xmm1). At 0x104aad2 that
  calls 0x2116fd0(engine, dt) (through 0x2116fc0), which, for each active character with +0x279f set:
  - calls 0x1ca2240 on `[[char+0x2590]+0x60]` and 0x1cade40 on `[[char+0x2590]+0x78]` (the RAGE articulated body);
  - calls 0x2125e90(char), the pre-step;
  - then, over all characters, runs the behaviour scheduler 0x217f440(manager, dt). Each agent's active list is
    copied and the behaviours tick in id order, round-robin across agents. A tick vf5(dt) that returns 1 runs
    again in the next round. Each tick is bracketed by `[[beh+0x38]]` vf1 and 0x218bd60.
  - Afterwards, for each character: 0x21275c0(char, dt), the character step (7 KB, the limb and effector update),
    then 0x212b980(char), which writes to the articulated body (0x1cade40, 0x1ca2eb0).
- The switch of ped +0x30 to the ragdoll instance `[ped+0x1430]` is 0x1b44430 (`ragdoll.md`, with the articulated
  body and the muscle fields NM drives).
- Message post: `0x2112c50(inst, name, parameters)` hashes the name and dispatches
  through `0x2169fc0` to the reflected handler; this path is included in the lift
  and whole-life replays below.

## Runtime (`nm_fall_25.5m`, euphoria.spec)

A 25.5 m drop ragdolls; the 12.5 m drop (`nm_fall_12.5m`) lands on its feet and starts no agent.

- The pre-step and the step run every frame, also with no agent: once or twice per frame (the physics substeps).
- Frame 1143: GTA's NM task code (0x1718ed0, called from the task tree via 0x171d580) calls the ragdoll switch
  0x1b44430. The switch goes through 0x107d180, 0x107f8a0, 0x1b435e0 and 0x1041030 into the activation 0x2114060.
  The behaviours smartFall, headLook, pedalLegs and armsWindmillAdaptive start in that frame.
- The agent steps from 1143 to 1204 (91 character steps).
- 1145: catchFall, spineTwist and headLook start. 1166: rollDownStairs and bodyRollUp start.
- smartFall drives its sub-behaviours itself, without messages: 0x220e7f0 (reached from 0x22096a0 inside the
  scheduler) writes catchFall's parameters (+0x40, +0x44, +0x48, +0x58) and calls its vf6 through the block
  (`[[beh+0x28]+0x68]`, slot 12).
- 0x218be70 (seen on the stacks) only appends a trace entry `{id, ...}` to `[[beh+0x38]+0x2640]`.
- GTA's start message for smartFall is not captured yet: nm_behaviour_on needs a stack dump.

## Snapshot

One frame's update replays from: the character (0x2880 B) and what it points to (parts, effectors, limbs), the
agent's behaviour block and its 32 behaviour objects, the engine fields above, the incoming transforms, the RAGE
articulated body of the ragdoll instance, and the messages delivered that frame. The capture is the hook `graph`
dump (all pages reachable from a root) from the character and the instance at the entry and exit of the step
0x2116fd0 (and of the pre-step 0x2116e00).

## Lift scope

`engine/tools/euphoria/lift.sh` translates the step 0x2116fd0, the pre-step 0x2116e00, the message post 0x2112c50
and the activation 0x2114060 into `engine/src/euphoria/2116fd0.inc` (one tree, four entry points, each run at the
caller's rsp with `--rsp-arg`: the step copies stack bytes it never wrote into the heap). The 11 Euphoria functions
the simulator tree calls (`nm_exports.txt`) are exported. timeGetTime (the NM seed on a first activation) is the
program's `liftTimeGetTime`, and strcmp is ucrt's (-1, 0 or 1).
The scheduler's tick call 0x217f5ec dispatches to the 32 behaviour ticks (vf5 from `nm_tables.py behaviours`); the
other virtual calls go to the targets the held calls' traces saw (`engine/tools/euphoria/traces/*.icalls`, one per
capture), and every other indirect target aborts (`--open-sites`). The thread-static allocator paths trap, the
profiler calls are no-ops, and a .rdata constant whose first qword is a function (a vtable the tree stores into
objects) is the game's address (`lift.py --vtables-global`). `tse_nm_replay <capture>` runs the held call the
capture's name starts with (nm_activate, nm_prestep, nm_step, nm_post) against the original;
`engine/tools/gta_nm_session.py` captures them in one drop. The calls out of Euphoria into RAGE (shape tests, the
level, the articulated body) are the simulator tree's (`engine/src/physics/simulator`): the 88 functions of
`rage_externs.txt` are imported (`--extern`), so each function has one copy; both trees build into `tse_simulator`.
Wine's ucrt and ntdll code and the locks the translation replaces leave stack bytes the original reads into w lanes
(the fourth float of vectors built from three); the translation's CRT copies run on the host stack and do not. Those
words are listed per capture in `nm_replay.cpp` (`held::Call.residue`), and `tse_nm_replay --poison` checks that
changing them changes only other w lanes.

## Whole-life verification

`engine/tools/euphoria/verify_lives.py` runs all 19 captured lives, including their
interleaved `sim_step` calls, from one published build. For example:

```sh
tools/heavy.sh python3 -B engine/tools/euphoria/verify_lives.py data/build-head/latest \
  --output data/scratch/euphoria/verify-1003
```

The build symlink is resolved once. `manifest.json` pins the binary hash, runner
hash, call order and capture file sizes/timestamps; the recordings are checked
again at the end. Every call retains its full log. `summary.json` reports each
life's count and failures. Nonzero exits, timeouts, missing comparison reports,
missing serialized memory and carried differences fail the run; it still checks
the remaining calls. `--lives` selects a partial dev run, labeled as such. The
runner keeps only two temporary chain images per life, then deletes them.

The differential comparison still excludes the documented stack residue and
worker handoff words. Writes by other game threads which neither original replay
writes are reported separately as `outside`, as in `held_step.h`; they do not
count as agreement of the translated code. This is replay evidence, not a rendered
ragdoll in the standalone engine.
