# GTA V Enhanced 1.0.1158.13 structures (as used by the oracle and the locomotion work)

RVAs relative to the image base; offsets in bytes.

Sources:
- **[L]** GTAV-Classes legacy (ShinyWasabi fork, `data/gta-re/community/GTAV-Classes-legacy`), for legacy build 3258.
- **[Y]** YimMenuV2 `enhanced` branch (`data/gta-re/community/YimMenuV2`).
- **[F]** FiveM (`data/gta-re/community/fivem`, gta-core-five and extra-natives-five).
- **[D]** our disassembly of the runtime dump (`gta-re/disasm.py`, `gta-re/trace.py`).
- **[W]** our hardware watchpoint hits (TrevorSwingRE `watchw`).
- **[R]** live values and recordings (`peek`, `data/recordings/gta/loco_basic_002`).
- **[T]** bit-exact differential tests of a port against recorded calls (`tests/gta/`).

Where [L] and our findings agree, the legacy PC layout of CPed carried over unchanged into Enhanced.

## Globals

| RVA | type | meaning | source |
|---|---|---|---|
| 0x434a958 | CPedFactory* | `[+8]` = local player CPed | [Y] pattern, [R] |
| 0x2e97274 | f32 | frame time step (GET_FRAME_TIME handler 0x1d5f970 reads it) | [D] |
| 0x2e97234 | f32 | frame time used by the physics slicing decision (one slice below 1/60 s, else two) | [D] [R] |
| 0x2e97420 | f32 | physics slice dt | [D] |
| 0x28d4b5c / 0x28d4b60 | s32 / s32 | current physics slice index / default slice count (2) | [D] |
| 0x44696c0 | phSimulator* | vf +8 = per-slice simulator update; its +8 = phLevel (inst table at +0x70) | [D] |
| 0x2e9726c | u32 | frame count, incremented once per frame at 0x15917b | [D] [W] |
| 0x2e97268 | u32 | probably the game timer in ms (0x18f030d subtracts a task timestamp from it and divides by 100); not checked against GET_GAME_TIMER | [D] |
| 0x3ed4c20 | 256 buckets | native registration table (nodes XOR-obfuscated) | [D] |

## Functions

| RVA | meaning | source |
|---|---|---|
| 0x91bf20 | `InitNativeTables(scrProgram*)`: native count at +0x2c, entrypoints at +0x40 | [Y] pattern, [D] |
| 0x50cb60 | default handler for unknown native hashes | [D] |
| 0x1494b0 | script handle to entity pointer (fwScriptGuid lookup) | [D] |
| 0x6d9844 | return address of the per-frame XInputGetState(0) poll | hook caller stats |

Native handlers (all 6,595 hashes in `data/gta-re/natives.tsv`, names from NativeDB and YimMenu):

| native | RVA |
|---|---|
| GET_FRAME_TIME | 0x1d5f970 |
| GET_FRAME_COUNT | 0x1d5f9a0 |
| GET_GAME_TIMER | 0x1d5f960 |
| PLAYER_PED_ID | 0x1d201f0 |
| GET_ENTITY_COORDS | 0x1bf4390 |
| GET_ENTITY_VELOCITY | 0x1bf53f0 |
| GET_ENTITY_HEADING | 0x1bf45b0 |
| GET_ENTITY_SPEED | 0x1bf51e0 |
| IS_PED_WALKING | 0x2262870 |
| IS_PED_RUNNING | 0x2262930 |
| IS_PED_SPRINTING | 0x22629f0 |
| IS_PED_JUMPING | 0x1d0dcd0 |
| GET_PED_DESIRED_MOVE_BLEND_RATIO | 0x225f2c0 |

## CEntity / CPhysical / CPed (player ped)

CPed vtable: 0x2703400 [D][R].

| offset | type | meaning | source |
|---|---|---|---|
| +0x20 | CPedModelInfo* | model info (vtable 0x26723b0 at runtime) | [L] [R] |
| +0x28 | u8 | entity type, 3 = vehicle, 4 = ped, 5 = object | [D] (SetMatrix 0xc435e0 branches on it) |
| +0x50 | fwDynamicEntityComponent* | 0x70-byte component allocated in 0xc435e0. +0x00 vec3 = **animated velocity** (local space, m/s; mover translation delta / dt, 0x15c7340). +0x10 = position copy. +0x30 = crCreature (+0x20 crSkeleton: +8 the entity matrix, +0x10 locals, +0x18 objects = locals + 0x40 * bones, u32 +0x20 bones; 0x40-byte row-vector affine matrices, object = local * parent object, fourth lanes undefined; docs/anim.md 7.3). +0x40 = fwAnimDirector (its +8 = owner entity). +0x60 f32 = **animated angular velocity** about z (mover rotation yaw / dt) | [D] [W] [R] |
| +0x60 | Mat34 (4 x vec4) | rows right +0x60, forward +0x70, up +0x80, position +0x90 | [D] [R] |
| +0x6c | u32 | written 0x30003 by SetMatrix | [D] |
| +0x280 | f32 | health (Trevor: 200.0); +0x284 = max health | [L] [R] |
| +0x300 | vec3 (+pad) | ped velocity used by GET_ENTITY_VELOCITY; written each physics step as the motion task's **desired velocity** (0x1b62355) | [L] (m_velocity) [D] [W] |
| +0x310 | vec3 | desired angular velocity (0x1b62328) | [D] [W] |
| +0x4d0 | vec3 | alternative velocity returned by GetVelocity in special cases | [D] |
| +0x4f0 | vec3 | angular velocity of the ground/attachment, added when +0x1578 is set | [D] |
| +0x560 | f32 | current heading, radians, wrapped to [-pi, pi] (matches GET_ENTITY_HEADING in degrees) | [D] [W] [R] |
| +0x564 | f32 | desired heading, radians | [D] [R] |
| +0x530 | MBR setter object | `this` of 0xd692d0 SetDesiredMoveBlendRatio (out = +0x58c). this+0x64 = max, this+0x68 = min (the +0x594/+0x598 values), this+0xb0 bit 6 = 2D (vector) mode | [D] [T] |
| +0x584..+0x59f | f32[7] | move-blend-ratio block. +0x584/+0x588 = current x / forward MBR (follows desired at 4.0 per second); +0x58c/+0x590 = desired x / forward MBR (GET_PED_DESIRED_MOVE_BLEND_RATIO; 0 still, 1 walk, 2 run, 3 sprint); +0x594 = 3.0 (maximum MBR); +0x598 = -1.0 (minimum) | [D] [W] [R] [T] |
| +0x5e0 | u8 flags | bit 0: desired velocity keeps its z component | [D] |
| +0x1090 | flags | +0x1092 bit 2 means the motion-task cache at +0x1898 is stale | [D] |
| +0x10a8 | CPlayerInfo* | player info (null for NPCs); +0x270 u32 flags read by the jump and sprint checks | [D] |
| +0x10a0 | CPedIntelligence* | ped intelligence; +0x368 = task manager, +0x388 = motion task tree root (its +0x20 chain = subtasks) | [L] [D] [R] |
| +0x1128 | u32 flags | bit 2 selects +0x300 in CPed::GetVelocity | [D] |
| +0x144b | u8 | legacy `m_ped_task_flag`; bit 0x40 means in a vehicle | [L] [D] |
| +0x1530 | ptr | legacy `m_seat_info`; our IS_PED_IN_ANY_VEHICLE trace reads the vehicle through it | [L] [D] |
| +0x1578 | ptr | ground or attachment physical (moving platform) | [D] |
| +0x1898 | CTask* | cached primary motion task (see 0x1b38e00) | [D] [R] |

CPed virtuals used by locomotion:

| vtable slot | RVA | role | source |
|---|---|---|---|
| +0x370 | 0x1b42d00 | post-physics update: writes heading +0x560 (0x1b42e98), then calls SetMatrix 0xc435e0 | [D] [W] |
| +0x388 | 0x1b826c0 | GetVelocity: +0x300 if `[+0x1128]&4`; +0x4d0 in special cases; else CPhysical::GetVelocity 0xc420c0 | [D] |
| +0x3b8 | 0x1b67620 | per-physics-step ped update; calls 0x1b62070 (desired velocities into +0x300 and +0x310) | [D] [W] |

## Tasks

Common task layout (rage aiTask, confirmed on the live CTaskMotionPed):

| offset | meaning |
|---|---|
| +0x00 | vtable |
| +0x10 | owning ped |
| +0x18 | parent task (confirmed live) |
| +0x20 | subtask (confirmed live; CTaskMotionPed has none while walking, running or sprinting) |
| +0x34 | task type (u16) |
| +0x36 / +0x37 | u8 FSM state, current / previous. CTaskMotionPed: 1 idle, 2 (briefly after idle), 3 start moving, 4 moving (walk, run and sprint), 6 stopping | 
| +0x38 | f32 time in the current state |

vtable slots:

| slot | meaning |
|---|---|
| vf7 (+0x38) | GetTaskType (`mov eax, imm; ret`) |
| +0x98 | FSM update (called from 0xcd5240) |
| +0x248 | CalcDesiredVelocity(this, out, updated matrix, dt) |
| +0x2c0 | CalcDesiredAngularVelocity |

Known tasks:

| task | type | vtable | source |
|---|---|---|---|
| CTaskMotionPed | 0x10c (268) | 0x26da400 | [D][R]; the player's on-foot primary motion task |
| motion-tree root task (parent of CTaskMotionPed; class not named yet) | 0x108 | 0x26da780 | [R]; its +0x20 is CTaskMotionPed, whose +0x18 points back to it. During an X-button climb the primary-motion-task cache at ped+0x1898 pointed to this root |
| motion task tree root | | runtime vtable 0x26a9ce0 | [R] |

The default motion-task implementations at +0x248 (0x18eff30) and +0x2c0 (0x18f2590) are shared by many motion
task classes (types 3, 0xaa, 0xab, 0xac, 0xad, 0x10c, 0x10d, ...).

Getting the motion task: 0x1b38e00 `CPed::GetPrimaryMotionTask(ped, bool)` [D].
- If the cache at +0x1898 is valid, it returns that.
- Otherwise it walks intelligence (+0x10a0) → motion tree (+0x388) → subtask chain (+0x20) until task vf +0x2b8
  returns true, and caches the result at +0x1898.

## Not yet mapped

The following are not needed for on-foot locomotion so far:
- CVehicle, CHandlingData;
- fragInst / phInst internals, including CPhysical::GetVelocity's `[[+0x50]+0x50]+0x80` path, which appears to be a
  different +0x50 than the ped component above, so it needs checking;
- CPedIntelligence beyond +0x368 and +0x388.

The legacy [L] headers are the starting point for these.
