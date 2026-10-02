# GTA V Enhanced player locomotion: per-frame update (located; stick input, stick → desired MBR, current MBR, MBR setter and move-network parameters ported and verified; on-foot move network decoded)

RVAs are in `GTA5_Enhanced.exe` 1.0.1158.13; structure offsets are in `structures.md`.

## How the functions were located

- **Watchpoints.** Writers were found with hardware write watchpoints on the player ped's fields while Trevor walked
  or ran under injected pad input (TrevorSwingRE `watchw`, 500 ms windows). Each hit gives the instruction after the
  write, a count, the thread, and four caller return addresses unwound from the exception context. Some watches
  were repeated in two sessions and gave the same RIPs.
- **Thread.** Every hit is on thread 0x180, which also polls XInput pad 0 once per frame (0x6d9844), so this is the
  game update thread.
- **Reading the code.** The code around each hit was read with `gta-re/disasm.py` (full disassembly in
  `data/gta-re/dis/`).

## Watchpoint hits (500 ms windows, running or turning at 60 fps)

| field | hits | writer (RIP after write) | callers (innermost first) |
|---|---|---|---|
| ped+0x90 position | 48 | 0xc43c64 in 0xc435e0 | 0x1b42d2e (0x1b42d00) < 0x104aa0a (0x1049b30) < 0x10498c8 (0x1049720) < 0xc50f6b (0xc50bf0) |
| ped+0x300 velocity | 32 | 0x1b6235d in 0x1b62070 | 0x1b67906 (0x1b67620) < 0xc7f824 (0xc7f7e0) < 0xfed7b1 (0xfed6e0) < 0x1047feb (0x1047ef0) |
| ped+0x560 heading | 48 | 0x1b42e98 in 0x1b42d00 | 0x104aa0a < 0x10498c8 < 0xc50f6b < 0xc4fe49 (0xc4fde0) |
| ped+0x590 desired MBR | 31 | 0xd69335 in 0xd692d0 | 0x18c24d1 (0x18c1b90) < 0x18bf8ad (0x18bf6e0) < 0xcd5333 (0xcd5240) < 0xcd51c4 (0xcd5130) |
| animated velocity `[ped+0x50]+0` | 31 + 31 | 0xc15de6 in 0xc15d50; 0x15c7429 in 0x15c7340 | 0xfed7b1 < 0xc50d4d (0xc50bf0); 0x15c6eab < 0xfed7b1 < 0xc50e96 (0xc50bf0) |

The position and heading writers hit about 1.5 times per frame (48 per 30 frames); the others hit once per frame.
This is physics timeslicing (step 4 below): the physics update runs one or two slices per frame, and the
post-physics write-back runs once per slice.

## Per-frame structure (confidence: high for the order inside 0xc50bf0, medium for the names)

`0xc4fde0` (game update) calls `0xc50bf0` (world and entity update, once per frame; reads frame dt 0x2e97274). In
order, 0xc50bf0 runs:

1. **Task / AI update and player input.**
   - 0xcd5130 → 0xcd5240, the task FSM update through task vf +0x98.
   - 0x18bf6e0 → 0x18c1b90 turns the stick into a move-blend ratio: stick magnitude via sqrtss (0x18c24b5), then
     `0xd692d0`, which clamps it to limits at `this+0x64/+0x68` and stores {x, y} into ped+0x58c/+0x590.
   - Measured (loco_basic_002):
     - Stick magnitude 16000/32767 gives MBR 0.
     - Full stick gives MBR 1.0 (walk, 1.82 m/s).
     - Full stick with A held gives MBR 2.0 (run, 4.65 m/s).
     - Tapping A gives MBR 3.0 (sprint, 6.39 m/s).
   - **Stick → desired MBR, read from 0x18c1b90** (r14 = task, rdi = ped, rbx = CPlayerInfo at ped+0x10a8):
     1. 0x1b806f0(ped) returns the CControl. The move axes are its input values INPUT_MOVE_LR (control+0xa850) and
        INPUT_MOVE_UD (control+0xa898, negated). The input values are an array of 0x48-byte ioValues starting at
        control+0x9fe0, indexed by the input id (30 and 31; INPUT_JUMP 22 is control+0xa610).
     2. Each axis is read with **0x6d7ee0 `ioValue::GetNorm(opts)`** with opts {deadzone 0.33, flags 0}: the raw
        value times its scale; a deadzone remap `(|x| - 0.33) / (1 - 0.33)` with sign, 0 inside; then clamped to
        [-1, 1]. Ported as `gta::IoValue_GetNorm` (`port-gta/src/input.cpp`).
     3. Auto-move: when 0x1b5f3d0(ped, 0, 0, 0, 1, 1) is true, pi+0x1060 bit 0 is clear and 0xd694a0(ped+0x530,
        ped+0x623) is true, the stick becomes {0, 1} (full forward) unless byte [[0x2e97778]+0x8eb] is set and the
        stick is non-zero.
     4. Magnitude = sqrt(x² + y²), or 0 when `[[ped+0x50]+0x48]+0x5c` has a bit of 0xe set and its low nibble is
        not 0xd. When 0x1b6bff0(ped) and ped+0x14d0 bit 0, the magnitude is 0xd82b60(playerinfo, 3, 1) instead.
        Above 1 it counts as 1; below 0.45 it sets task+0xa0 (walk-only flag).
     5. The heading part (0x18c1da7-0x18c2196) keeps or clears pi+0x1060 bit 0, a forward hold with timer pi+0xecc
        and limit pi+0xec8. With a non-zero magnitude the hold ends unless pi+0x1054 bit 3 is set and
        ecc ≤ ec8. With zero magnitude it continues while ec8 < 0 or ec8 ≥ ecc, and the stick becomes {0, 1}.
        While the hold is on, the MBR is pi+0xec0 and steps 6 and 7 are skipped.
     6. r = 0xd82b60(playerinfo, 0, 1), the run/sprint value. If r ≥ 1 and pi+0x1057 bit 0 is set, r is taken as
        1. If r > 0 after that, task+0xa0 is cleared and only r decides:
        - r > 1 gives sprint (3.0, .data 0x29387d0; at r ≥ 1.25 also 0x1b48740/0x1b48780 side effects);
        - 0 < r ≤ 1 gives run (2.0, 0x29387cc).

        With r ≤ 0:
        - run, when byte 0x47cf780 is set and task+0xa0 is clear;
        - otherwise 2.0 when 0x1b83300(ped) is true and the magnitude is at least 0.9 (the magnitude stays as is
          below 0.9);
        - otherwise walk, min(magnitude × 1.0, 1.0) (0x29387c8).

        Run, sprint and the 0.9 test give 0 for a zero magnitude.
     7. A value strictly between 0 and 2.0 becomes 2.0 when ped+0x622 is set, except with keyboard input
        (CControl+0x285a8 == −4).
     8. Clamp to [0, task+0xb4]. A result below 0.35 (0x29387d8) becomes 0 when all of these hold: the current MBR
        (ped+0x584/+0x588) is 0, 0x1b83300(ped) is false, and (ped+0x1098 & 0x1fc000) != 0x70000. So from
        standstill a stick deflection whose remapped magnitude is under 0.35 does not start moving. Remapped 0.35
        is a raw deflection of 0.33 + 0.35 × 0.67 = 0.565, which is why 16000/32767 = 0.49 gave MBR 0.
     9. Without auto-move, when 0x54eae0 is true and both the previous desired MBR and the result are non-zero,
        the result becomes min(|previous desired|, 2.0). ped+0x14cb bit 1 or ped+0x147c bit 2 forces 0.
     10. With 0xd878c0 (vector MBR) the result is |stick × result| clamped to [0, task+0xb4]. It is passed to **0xd692d0
        SetDesiredMoveBlendRatio**(this = ped+0x530, out = ped+0x58c, xmm2 = forward, xmm3 = lateral 0, stack arg 5
        keep-forward flag = 0) and stored at task+0x98. With `this+0xb0` bit 6 clear 0xd692d0 stores
        {0, clamp(forward, min +0x68, max +0x64)}; with the bit set it clamps the 2D vector length into
        [min, max]. Ported as `gta::SetMoveBlendRatio`.
     Steps 3-10 are ported as `gta::StickToDesiredMbr` (`port-gta/src/stick_mbr.cpp`). The ped+0x623 flag update
     (0xd86dd0, 0xd87300) and the 0x1b88fc0/0x1b88940 calls after the setter are not ported.
   - **Current MBR** (ped+0x584/+0x588) is written through the same 0xd692d0 from 0x19087f0 (call return 0x1908c95;
     the motion task's per-frame update, rcx = task, ped = task+0x10) and 0x19063f0 (return 0x19064a2: move-network
     flag 0x47d4fac raises it to at least 2.0, flag 0x47d4fa8 caps it at 1.0). The 0x19087f0 steps, after its calls
     to 0x190e310 and 0x190e470:
     1. It returns at once when ped+0x5e0 bit 6 (vector MBR) is set.
     2. The rate per second {up, down} is .data 0x47d4bb0 (2, 2) when ped+0x5e0 bit 1 is clear and
        ped+0x1090 & 3 != 3, else 0x47d4ba8 (4, 4). The player has ped+0x5e0 = 6 in the test set, so 4.0. The rate
        is multiplied by 0.5 (0x47d4bb8) when task+0x36 == 8, and is 1000 when 0x1b5f3d0(ped, 0, 0, 0, 1, 1) is
        true (auto-move).
     3. The target is the desired MBR, per component min(ped+0x5a4, |d|) × sign(d). When the rate is the 4.0 one and
        byte 0x29cb211 is set, 0x190f570 may rewrite it (byte 0x29cb211 was 0 in the test set).
     4. The target's forward value is capped at 2.0 (no sprint) when any of these holds:
        - ped+0x5e0 bit 5 (this also copies playerinfo+0x1e4 to task+0x258);
        - ped+0x1456 bit 4, or task+0x248 > 0, or the ped+0x10b8 object's flag [o+0x901] bit 3, where
          o = 0x18623e0([ped+0x10b8]) → [o+0x40], or else [[ped+0x10b8]+0x68 / +0x70];
        - ped+0x18a bit 6 with ped+0x230 ≠ 0 and ped+0x248 > 0.2 (this also stores the game time in ms, .data
          0x2e97268, to task+0x2c0);
        - less than 250 ms since task+0x2c0;
        - ped+0x14aa bit 3;
        - auto-move with ped+0xc0 bit 7, ped+0x1479 bit 3 clear and not 0xc6b6f0([ped+0x108]+0x30).
     5. The forward value moves linearly toward the target: up at rate × dt (dt = .data 0x42f3950), never past
        min(target, 3.0); down at rate × dt, never below max(target, 0).
     6. It calls 0xd692d0(ped+0x530, ped+0x584, max(0, y), 0, keep), where keep means word
        [[[ped+0x10a0]+0x380]+0x28]+0x34 == 0x22. It then sets ped+0x5ac = [[ped+0x50]+0x60] and
        ped+0x5e4 += 2·dt·(ped+0x5e8 − ped+0x5e4).

     Ported as `gta::UpdateCurrentMbr`
     (`port-gta/src/cur_mbr.cpp`); the task+0x254 blend and the task+0x258 copy are not ported.
   - Stick sweep (ts_stick_sweep, forward deflection held 90 frames from standstill): 0.3, 0.4 and 0.5 never
     start moving (0.5 remaps to 0.254 < 0.35). 0.6 gives desired MBR 0.401, 0.7 gives 0.553, 0.8 gives 0.706,
     0.9 gives 0.859 and 1.0 gives 1.0. The current MBR still rises to 1.0 in every moving case, and the speed is
     the walk speed (1.8-1.9 m/s). A partial stick therefore walks at full walk speed; the motion task raises
     the current MBR to at least walk. The animated speed lags
     further behind because the anim network blends clips: walking reaches 1.85 m/s about 150 frames after the
     stick goes to full.
2. **Animation update (call at 0xc50d48, return address 0xc50d4d).** Through 0xfed6e0 it reaches 0xc15d50, which
   writes the **animated velocity** vec3 at `[ped+0x50]+0`. This is the local-space velocity extracted from the
   blended locomotion clips (mover track). A second pass writes it again (0xc50e91 → 0xfed6e0 → 0x15c6e90 →
   0x15c7340).

   **Mover extraction (0x15c7340).** 0xc15d50 first zeroes the animated velocity, then runs the entity's anim
   director (`[ped+0x50]+0x40`, owner entity at director+8) through 0x15c6d30. 0x15c6e90(director, dt) calls
   0x15c70d0, which picks the director component whose type byte matches global 0x47a2ac8 (component pointers at
   director+0x48 + 8·index, index bytes at director+0xe4) and tail-jumps to 0x15c7340(component, dt, out =
   `[owner+0x50]`). 0x15c7340:
   - takes the component's current output frame: `[[component+0x20]][thread buffer index]`, then +0x48 is the
     frame data (+0 value buffer, +0x1c layout signature, +8 DOF table for the slow path);
   - returns zero velocity when there is no frame or |dt| < 1e-6;
   - computes 1/dt with `rcpps` and one Newton step (`r = rcp(dt); r = r + r·(1 - dt·r)`). `rcpps` is only an
     approximation and differs between CPU vendors, so a bit-exact port has to reproduce this machine's (AMD Zen 5)
     `rcpps` table;
   - **mover translation** DOF, cached descriptor at component+0x38 {u32 layout signature, u16 byte offset, u16
     DOF id, u8 track}: when the signature matches the frame's, reads the vec4 at buffer+offset, zeroes lanes that
     are the invalid pattern (all ones), multiplies by 1/dt and stores it at out+0 (the **animated velocity**,
     entity-local);
   - **mover rotation** DOF, descriptor at component+0x44: reads the packed quaternion (x, y, z scaled by √2 on
     read; an invalid DOF becomes identity), extracts the yaw with an atan2 polynomial, multiplies by 1/dt and
     stores it at out+0x60 (**animated angular velocity** about z);
   - when a signature does not match, searches the frame's DOF table for the DOF id and track (0x15c7675).

   So the animated velocity is the per-frame delta of the blended mover DOFs divided by dt. The blend itself (the
   locomotion clips' mover tracks weighted by the move network) happens before this, in the director's network
   update. **What a port needs:**
   - the locomotion clips (`.ycd` clip dictionaries, e.g. `move_m@generic` / Trevor's move clip set), exported
     with CodeWalker, including their mover translation and rotation tracks (rage crClip track 5 = mover
     translation, 6 = mover rotation, bone id 0);
   - per frame, each active clip's phase before and after the update and its blend weight from the move network
     (MBR → walk/run/sprint weights and start/stop/turn clips); the mover delta is the weighted blend of each
     clip's mover(phase after) − mover(phase before);
   - the division by dt with the `rcpps`-based reciprocal above.
   The recorder captures the extraction input and output per call with `gta-re/hook/specs/mover.spec`. In
   ts_run_stop (17,344 calls, all peds) every call's descriptors are **translation = track 5, DOF id 0** and
   **rotation = track 6, DOF id 0** (the rage mover tracks), and dt is the frame time.
3. **Physics pre-step, per ped.** The path is 0x1047ef0 → 0xfed6e0 → 0xc7f7e0 → CPed vf +0x3b8 (0x1b67620) →
   0x1b62070, which:
   - builds the updated ped matrix from heading +0x560 and pitch +0x56c;
   - gets the motion task (0x1b38e00, CTaskMotionPed for the on-foot player);
   - calls task vf +0x2c0 CalcDesiredAngularVelocity (0x18f2590); adds the ground angular velocity +0x4f0 when on
     a moving platform (+0x1578); integrates heading and pitch by dt, wrapped to [-pi, pi]; stores the result at
     ped+0x310;
   - calls task vf +0x248 CalcDesiredVelocity (0x18eff30) and stores it at ped+0x300.

   CalcDesiredVelocity (0x18eff30):
   - starts from the animated velocity `[ped+0x50]` (or a task override at task+0xd0 when task+0x11d bit 4 is
     set);
   - rotates it to world space with the updated matrix, keeping z only when ped+0x5e0 bit 0 is set;
   - corrects for the desired angular velocity (a sin/cos polynomial on ped+0x310);
   - then applies ground, slope and heading handling (ped+0x1090, +0x14a2, +0x5e1, and the task at intelligence
     +0x370 type 6). That part has not been read yet.
4. **Physics update, timesliced (0x1049720, called from 0xc50bf0).**
   - The slice count is global 0x28d4b60 (2 by default). Each slice gets half the frame dt (stored at
     0x2e97420).
   - It drops to one slice with dt = min(frame dt, 1/30) when the frame time (0x2e97234) is below 1/30 (path
     with flag 0x44696b7) or below 1/60 (other path, gated by `[0x4b9000(0x29c8818)]+0x184 == 0`). The frame dt
     hovers around 1/60, so frames alternate between one and two slices, which is the ~1.5 position and heading
     writes per frame.
   - Measured with `phys.spec` (ts_walk_stop, ts_terrain): a frame runs **one slice when its frame time is below
     1/60 s and two slices of half the frame time otherwise** (1-slice frame times 0.0045..0.01667, 2-slice
     0.01667..0.034). The slice dts sum to the frame time in 1922 of 1924 frames. walk_stop had 372 one-slice and
     380 two-slice frames (1.5 per frame on average).
   - The current slice index is global 0x28d4b5c.
   - Per slice, in order:
     1. **0x1047ef0(xmm0 = slice dt, edx = slice)**: ProcessPhysics for every entity. It iterates the process
        list through 0xfed6e0 (list 0x444b238, stride 0x18, mask 0x800, callback 0xc7f7e0; the context holds dt at
        +0x34c and the slice at +0x350). For peds this is CPed vf +0x3b8 = **0x1b67620 CPed::ProcessPhysics(dt,
        canPostpone, slice)**, which computes the desired velocity (step 3 above, 0x1b62070). It then gets the
        collider (0xc1c3b0) and calls 0x1b610b0(ped, dt, collider). That function has not been read yet; it is
        the likely place where the desired velocity reaches the physics body.
     2. **0x1049a80(slice)**: the simulator step. It calls `[0x44696c0]` vf +8 (rage phSimulator::Update; xmm1 =
        slice dt, r8b = last slice or flags; the same object's +8 is the phLevel that SetMatrix uses to look up
        physics insts), then 0x104acd0, 0x1003f60(`[0x4454660]`, dt) and 0x1079b90(`[0x44696c0]`, dt).
     3. **0x1049b30(ecx = slice, xmm1 = slice dt)**: the post-simulation write-back (step 5).
   - `gta-re/hook/specs/phys.spec` records all three per call plus the frame time and slice globals.
5. **Post-physics (call at 0xc50f66).** The path is 0x1049720 → 0x1049b30 → CPed vf +0x370 (0x1b42d00), which
   writes heading +0x560 and calls **0xc435e0 SetMatrix**:
   - validates the matrix (finite; rows orthonormal within 0.02; |pos|² < 1e12), otherwise rejects it;
   - copies the rows into ped+0x60..+0x90 and the position into `[ped+0x50]+0x10`;
   - calls entity vf +0x118 (update world transform).

## What the recordings show

`data/recordings/gta/loco_basic_002`:
- **Setup:** 1,228 frames; Trevor at Legion Square after `session.py reset`; pad script `gta-re/pads/loco_basic.pad`;
  specs `frame.spec` and `loco.spec`.
- **Frames:** GTA's frame count advances by exactly 1 per recorded frame, and mean dt is 1/60 s.
- **Velocity comes from the animation.** While walking and running, the planar speed of ped+0x300 equals |animated
  velocity| every frame. Example: frame 21880 anim (0, 4.764) against velocity (-2.302, -4.171), whose magnitude is
  4.764. The velocity is the animated velocity rotated by heading. Ground contact then adds a small z component
  (-0.26 to -0.35 m/s while walking downhill).
- **Top speeds.**
  - Walk: 1.85 m/s (anim clip speed).
  - Run: 4.65 m/s.
  - Sprint (A tapped 4 frames on, 4 off): MBR switches to 3.0 on the first tap. Speed climbs 4.65 → 5.13 → 5.62 →
    6.17 → 6.385 m/s, reaching 6.39 m/s after about 16 frames and holding there.
  - Releasing the stick drops MBR to 0 at once. The animated velocity falls from 6.4 m/s to 0 over about 70 frames.
    The decay rate is not constant (6.2 → 3.1 m/s in 15 frames, then a plateau near 2.8), so this is a stop clip,
    not a fixed deceleration.
- **CTaskMotionPed state** (task+0x36 current, +0x37 previous, +0x38 f32 time in state), from the test set:
  - 1 idle → 3 start moving (2 frames after the stick) → 4 moving (77 frames later from standstill, 37 frames
    when restarting from state 6) → 6 stopping (3 frames after release) → 1 idle (~140 frames later), then 2
    briefly.
  - Walk, run and sprint are all state 4. They differ only in the MBR the anim network receives (current MBR 1, 2
    or 3), so there is no separate walk/run/sprint state; the gait is the network's MBR → clip blend.
- **Jump / vault.**
  - X while standing in the open did nothing, in two recordings and in a live test.
  - **Why (read from 0x18bb7d0 and confirmed live):**
    - The jump input is INPUT_JUMP, the ioValue at control+0xa610, mapped to X. It is read by 0x18be520 (hook
      `jump.spec`), which returned 1 on the X frame both standing and walking.
    - Its caller 0x18bb7d0 then runs the climb/vault probe 0x19dbdd0. A climbable obstacle gives a vault or climb
      (the `jump_probe_001` case).
    - With no obstacle it starts a jump only if the forward MBR exceeds a threshold. The MBR is the current one
      (ped+0x588), or the desired one (+0x590) when 0x1b5f3d0(ped, 0, 0, 0, 1, 1) is true. The threshold is 0,
      lowered to -1.5 only when 0x1b5f3d0 and 0x1b4f570 both hold and the player has no task of type 3 or 0x110.
    - With MBR 0 (standing still), 0 > 0 fails, bit 1 of ped+0x1450 is cleared and there is no jump. So in this
      build a jump from standstill is refused. This is a GTA rule, not the control mapping.
  - Live check (height rise within 90 frames of a 2-frame X tap): standing 0.000 m; X on the same frame as full
    stick 0.002 m (current MBR still 0); X after 6 frames of stick (current MBR 0.4) 0.248 m; walking 0.251 m;
    running 0.190 m (`ts_jump`).
  - X while walking gave a short animation-driven hop. The motion task stayed CTaskMotionPed; the animated velocity
    carried z (+1.99 down to -1.0 m/s); z rose 0.19 m.
  - X held 30 frames next to an obstacle (`jump_probe_001`) gave a climb. The primary-motion-task cache switched from
    CTaskMotionPed to its parent, the motion-tree root (type 0x108, vtable 0x26da780), and z rose 0.73 m, again
    driven by the animated velocity's z.
- **Turning.** With lx = 32767 and ly = 0, heading went from 2.638 to 0.603 rad over 90 frames while walking. That
  is the camera-relative move direction being approached through the desired angular velocity.

## Consequences for porting

- **Anim data is required.** GTA on-foot locomotion is root-motion driven. The ped's velocity each frame is the
  mover-track velocity of the blended locomotion clips, not a speed constant. A port needs:
  - the clip set's mover velocities (anim retargeting workstream);
  - the MBR → clip blend logic (onfoothuman.mrf, see Move network);
  - the desired-velocity post-processing in 0x18eff30.
- **Recording is enough for comparison.** The oracle can already compare a port against GTA per frame using the
  `loco.spec` fields: position, velocity, heading, MBR, animated velocity, and the motion task's first 0x180 bytes.

## Move network: MBR → clips (static; confidence high for the network, medium for the code-side names)

**Parameter interface.** The on-foot motion task (functions 0x1906000–0x1910000) talks to its network through the
move-network helper at task+0x130. Each call appends to a double-buffered parameter list on the network at
`[helper+0x10]`:

| Function | Signature | Use |
|---|---|---|
| 0x162d380 | `SetFloat(helper, &id, xmm2)` | float parameter |
| 0x162d430 | `SetFlag(helper, dl, &id)` | flag bit |
| 0x1615400 | `SendTrigger(helper, &id)` | trigger (one-shot request) |
| 0x16156b0 | `GetFlag(helper, &id)` | reads output flags (0x19063f0) |
| 0x16154b0 | `ForceStateChange(helper, &state, &stateMachine)` | enter a state directly (jump landing, leaving aim) |

The ids are joaat hashes stored in .data 0x47d4xxx–0x47d8xxx by the static initializer 0x19f5d90 (1,019 ids,
`data/gta-re/mv_ids.txt`). Names come from joaat over word combinations (`gta-re/mrf_names.txt`). For example:

| .data id | Name | Value |
|---|---|---|
| 0x47d4f1c | `Speed` | ped+0x588 / 3 (0x190c530) |
| 0x47d4f08 | `Direction` | from task+0x220 |
| 0x47d4f04 | `DesiredDirection` | from vf+0x330 |
| 0x47d4fac | `Running` | flag |
| 0x47d4fa8 | `Walking` | flag |
| 0x47d5008 | `start_moving` | trigger |
| 0x47d5014 | `stop_moving` | trigger |
| 0x47d5004 | `idleturn` | trigger |

Both directions are `0.5 − 0.5·clamp(angle/π, −1, 1)`. 0x190c530 also sets task+0x2b0 bit 1 when |MBR| ≥ 1.5.

**The network** is `x64c.rpf/anim/networkdefs.rpf/onfoothuman.mrf`: 1,956 nodes, the only .mrf containing all five
ids above. Tools:
- `gta-re/mrftool` (CodeWalker MrfFile; build with `CODEWALKER_DIR=~/Games/tools/CodeWalker`): `list`, `grep` by
  id hash, `dump` to XML and DOT, `clipnames`, `clipinfo`, `findclip` (every .ycd holding given clip hashes);
- `gta-re/mrf_summary.py`: an outline with names. Output in `data/gta-re/mrf/onfoothuman.txt`.

The root state machine `locomotion` has these states: `start`, `moving`, `idle`, `stop`, `idleturn`,
`repositionmove`, `fromstrafe` and three unnamed ones. Triggers from code move it between them: trig0
`start_moving` → start, trig1 → moving, trig2 `stop_moving` → stop, trig3 → idle, trig5 → idleturn.

Inside `moving`:
- **Walk state** (entry flag `Walking`). A 5-way BlendN over `direction` with triangle weights centred at 0,
  Child 0 has weight 1 up to direction 0.25, children 1–3 peak at 0.4, 0.5 and 0.6, and child 4 has weight 1
  from 0.75. The children are the walk turn clips plus the straight walk.
  It leaves for the run state when `speed >= 0.5` (MBR ≥ 1.5) and state time > 0.125 s. The blend is a 0.25 s
  SlowInSlowOut crossfade synchronised on the LeftFootHeel/RightFootHeel tags. Flag-gated variants use 0.4,
  0.5 or 1 s.
- **Run state** (entry flag `Running`). The run/sprint BlendN by speed: run weight = 1 for speed ≤ 2/3, else 3 − 3·speed;
  sprint weight = 3·speed − 2. So MBR 2 is pure run and MBR 3 is pure sprint. The direction blend uses
  breakpoints 0.15/0.39/0.5/0.61/0.85 and 0.35/0.5/0.65.
- Clip rate and phase are code parameters: rate id 0x47d4ef4, phase id 0x47d4f5c. All clips come from the ped's variable clip set `default` (for Trevor `move_p_m_two`:
  idle, idle_intro, walk, run, sprint; the turn and start/stop clips come from the clip set's fallbacks).

Operator programs: `PushParameter p; Remap[min,max]{ranges}; Finish` writes node parameter (index, id, extra = child).
Remap is piecewise linear in the input normalized to [Min, Max] (t): for the first range with t ≤ Percent, output =
Min + Length·t, with t absolute rather than relative to the range. Evidence from the data: under this reading all
239 remaps of onfoothuman keep weights in [0, 1], and each node's weights sum to 1 at every t. With t relative to
the range, 206 of the 239 leave [0, 1]. The interpreter code in the exe has not been found (no MoVE strings
survive, and the operator switch was not identified).

**Per-frame parameters (recorded, `mvparams.spec`; `gta-re/mv_rec.py <session> sites|frames`).**
- 0x190ca90 runs every frame. It sends:
  - the clip rate (ids 0x47d4ef0 and 0x47d4ef4);
  - `Running` (0x47d504c), which is task+0x2b0 bit 1, i.e. |MBR| ≥ 1.5 from 0x190c530;
  - about ten flags that stay constant on foot.
- 0x190afe0, the `moving` update, sends `Speed`, `desiredspeed`, `Direction`, `DesiredDirection` and
  id 0x47d4f60 each frame.
- The triggers `start_moving`, `moving` and `stop_moving` and the start and stop directions are sent once per
  state change.

The parameter computations are ported in `port-gta/src/mv_params.cpp`:

- **`gta::MovingParams`** (0x190afe0, the part before its state logic):
  - `Speed` = k · ped+0x588 with k = 0x3eaaaaab. It is not sent when task+0x2b2 bit 1 is set.
  - `desiredspeed` = min(ped+0x5a4, |ped+0x590|) · sign(ped+0x590) · k.
  - `DesiredDirection` = f(vf+0x330 = 0x18f1720) and `Direction` = f(task+0x220), with
    f(a) = 0.5 − 0.5·clamp(a/π, −1, 1).
  - id 0x47d4f60 = task+0x278, which approaches 1 at 4/s once |task+0x220| has stayed below 0.1 for 0.2 s
    (task+0x228 counts that time), and approaches 0 at 4/s otherwise. The value is held while task+0x2b2 bit 6
    is set.
  - When ped+0x1128 bit 6 is set and |heading| > 0.1, task+0x228 uses the timestep at .data 0x2e97274 instead of
    the one at 0x42f3950, and the function sets ped+0x1143 bit 6.
- **`gta::ClipRate`** (0x190ca90) = ped+0x5e4 · 0xd7de60(ped+0x10a8) · task+0x24c · task+0x254 · task+0x258 ·
  *[task+0x298]. The 0xd7de60 factor applies only when ped+0x10a8 is set, and the last one only when task+0x298
  is set. Multiplied by task+0x250, the same value is sent as id 0x47d4ef4.
  - The lean factor after it (task+0x240, task+0x2b0 bits 30, 31 and 6) is gated by 0x1bb0. That is an
    obfuscated thunk chain ending in `xor eax, eax` and a return, so it is always 0 and the factor never applies.
  - In the test set ped+0x5e4 is always 1, so the rate variation (0.81–1.19) comes from 0xd7de60.

**Evaluator (`port-gta/src/mv_network.cpp`, ported, not verified).** `gta-re/mrf_export.py` turns the CodeWalker
XML into `data/gta-re/mrf/onfoothuman.mvn`, a line format with one record per node, child, state, transition,
condition, input, output, event and operation. Node parameters are addressed by (owning State, NodeIndex). Each
State numbers the nodes of its InitialNode subtree, including the FallbackNodes of nested machines but not their
states; Tail nodes are not numbered. All 596 States satisfy this: the indices are unique, and every input,
operation, event and output target resolves to a node of a type that has that parameter. A Tail is the fallback of
the nearest inlined state machine above it that is entered through one of its states. One transition
(76d78558 → 1836c818) targets a state of a sibling tree, as CodeWalker notes. The evaluator stops if it fires (it
needs trigger 6, which the motion task did not send in the test set).

`gta::mv::Instance` gets the motion task's SetFloat/SetFlag/SendTrigger calls, then `update(dt)` once per frame.
`getFlag`/`getFloat` return the outputs and `pose()` returns a stack program (Clip, Empty, Blend, Add, Merge,
Filter, Expression, SubNetwork) for the engine. These semantics are assumptions that `tests/gta/gta_mv_network`
checks against GTA's outputs:
- Floats and bools last one update. Flags (the 32 MoveNetworkFlags bits) persist, and triggers last one update.
- A state machine adds dt to the active state's time, then fires the first transition of the active state whose
  conditions all hold. The entered state gets a new subtree instance with clips at their literal phase, and the old
  subtrees blend out as layers over the transition duration (`DurationParameterName` overrides it when sent).
- A missing float parameter makes a comparison false. EventOccurred reads the outputs of the current update.
- A clip advances by dt·rate (player update 0x1c687a0; the clip node is crmt type 0xf with the player at node+0x40:
  +0x28 time, +0x34 tag start, +0x38 delta, +0x44 rate, +0x48 duration). A looped clip wrapping raises event 0 and
  a non-looped clip reaching its end raises event 1. These set the State's event parameters. Entering a state sets
  its EntryParameter. A state sets its ExitParameter when its layer is removed (its successor's transition ends,
  or a forced change), not when the transition out of it starts: sync_stick_sweep sets start's exit (7e637248) at
  3210, when moving's 0.4 s transition from 3187 ends, and moving's (d02749c6) at 3216, when stop's 0.25 s
  transition from 3201 ends.
- A state machine inside a state being left starts no transitions and takes no forced state. GTA's mv_state has
  none of the 13 changes a5d0de6f -> f4d7ce02 (and its nested machines) that a still-running moving layer would
  make after moving -> stop (sync_terrain 6733, sync_turns 7917, sync_jump 893, sync_sprint_stop 2240), and
  stopping them adds no change that GTA has and we lack in any sync session. This holds into sub-networks:
  onfootaiming, inserted in pedmotion's 09a5b381, starts no e292ccf1 -> 9b3c998d while 09a5b381 is left for
  2be3daad (sync_strafe_armed 5332: no new synchronizer in GTA).
- Clip tags (MoveEvent, heels) are reported for the phase range from the tag start (+0x34) to the new time, only if
  the phase went forward or a looped clip wrapped this update. The tag messages (0xf000b, 0xf000d) are handled
  by 0x1fc6e40, which branches on the tag type: a31d8f23 and b80c6ae8 tags are gated only when they carry the
  float attribute 368d9c33 (mode 1). Every other tag goes through the weight gate 0x1fc8080 at 0x1fc749a with
  threshold 0.01 (or 368d9c33; no Trevor clip has one) and mode 0, and only then branches: MoveEvent (7ea9dfc4)
  outputs its 7ea9dfc4 hash attribute as a bool; Foot (b82e430b) with Heel (2bc03824, bool) set outputs the heel
  picked by Right (b8ccc339) from the table at .rdata 0x2722dd4. The gate walks from the clip up the crmt parents
  ([+0x20]) multiplying only at type 5 (Blend: 1 − w for child 0, w for child 1, read at +0x60; skipped when the
  node has a filter at +0x50) and type 13 (BlendN: the child record weight at +0x40 + 16·index); every other type
  passes the weight through (Merge 0x18, AddSubtract). Types 30 and 31 end the walk in mode 0 and type 32 in mode 1;
  these are MoVE's own crmt nodes, registered with their factories in 0x1fd0ea0 (30: 0x1fc0690/0x1fce440, 31:
  0x1fcc7b0, whose Update 0x1fce410 picks one of two children, 32: 0x1fc0b50, 33: 0x1fcb7f0). So a tag's gate weight
  is the product of blend weights below the nearest type 30/31 node, not the pose weight. Measured on the test sets:
  the weight restarts at 1 below each StateMachine and passes through InlinedStateMachines, which fits type 31
  being the state machine node. This reports walk_turn_l3's heel at pose weight 0.0015 (sync_terrain 5830), as GTA
  does. The gate_* recordings (13:55, `mvgate.spec`, `gta-re/mvgate_rec.py`) show the walk: a transition is a type 5
  below the type 31 node (run: `13(0,1,0) 5(w=0.0666) 31` gives 0.0666; `5(w=0.0029) 31` reports nothing), and a
  clip's chain never passes two BlendNs above its state machine, so the transition weight of the newest layer
  counts and the machine's own weight does not. The Blend and BlendN weights the gate reads are those of the
  node's previous update, and 0 before its first: with current weights the evaluator reported MoveEvent 70abe2b4
  where GTA does not, at run_down's 0.021 (previous 0.003) at sync_terrain 6482 and sync_turns 7453, and from a
  new walk state's walk_down at phase 0 (ts_stick_sweep 3597, ts_terrain 6524, sync_terrain 6498). The update then sets the tag start to the time. A synchronizer move made after the update therefore falls
  into the next update's tag range. The range test is the tag iterator 0x1c68f90 (range p0 at iterator +0x20, p1
  at +0x24; tag start/end at record +0x40/+0x44): a tag is hit when its start or end is in [p0, p1) or it spans
  p0 or p1; a wrapping tag (start > end) gets +1 on its end, and on the range when needed; p1 == 1 with p0 == 0
  takes every tag.
- BlendN normalises its child weights. A transition blend's weight rises linearly at 1/duration (0x1fcda90 ->
  0x22df990); the transition's modifier (flags bits 24-26) only eases it in the pose, through the object
  0x1fce350 makes, evaluated by 0x1d3dab0 (t clamped to [0, 1]): 0 SlowInSlowOut (1 − cos πt) / 2, 1 SlowOut
  sin(πt/2), 2 SlowIn 1 − cos(πt/2), 3 None no object (linear). Synchronizers and tag weights take the linear
  weight: GTA's synchronizer weights of a 0.4 s SlowInSlowOut walk start go 0.999 → 0.002 in equal steps over 24
  frames, and those of onfootaiming's 0.25 s SlowOut 9b3c998d -> f7191549 at sync_strafe_armed 5145 are t
  (0.069, 0.138).
- Timing (synchronizer calls, `mvsync.spec`): the network update that consumes the parameters sent in frame f runs
  in frame f+1 and advances by the dt of FRAME record f+2 (a FRAME record's dt is read at the pad poll, before that
  frame's timer step).
- The state a transition is leaving gets no parameter inputs: its clip rate stays at the value it had while the
  rate parameter keeps changing.
- First updates (measured over every first update of a transitioned layer in both test sets, d3afe3a):
  - A layer entered by a transition with a duration reports no tags on its first update, but only down to the
    next state machine below it: that machine gives each of its own layers tag weight 1 whatever its own weight
    (sync_terrain 5842: the new layer of a92d8deb is silent; 5863: the new layer a5d0de6f of df719c6c reports
    run_turn_r2's phase-0 heel from the state machines inside it).
  - A clip below a new Blend or BlendN is silent on its first update, because the gate reads that node's weights
    from before its first update (0). This covers walktorun_right in 404a4f59 (sync_terrain 5812, 5942), the
    stop_walk_* and start_walk_* BlendN clips and the Merge-synced clips of e1844fb5 / 3b38cc14 / d8a6e5be, which a
    separate "non-looping clip under a tag synchronizer" rule used to cover; removing that rule changes no count.
- Doubled layers: in a transition synchronizer, a layer's state counts once plus once per inlined state machine
  from its root down the fallbacks. Pedmotion's 09a5b381 (root inlined 12f70601, fallback inlined 93c04fb5, fallback
  plain 972f3f2a) counts three times as the old side, 3(1 − w), at sync_strafe_armed 5326-5336 (onfootaiming's
  walk_trans 0.391 against 0.130 in the immutable synchronizer). One inlined root over a BlendN counts twice: walk a9696a25 (root InlinedStateMachine 8b9141b9) as the old side, 2(1 − w), at sync_terrain 5812-5826,
  sync_sprint_stop 1995 and sync_turns 7555, and as the new side, 2w, at sync_terrain 5934 (f4d7ce02->a9696a25);
  both sides of 279eb820->2ff5e9c0 (both roots inlined; old + new = 2) at sync_sprint_stop 2094. States rooted in a
  plain state machine (run 404a4f59, f4d7ce02) count once. Only a direct child of the transition blend counts
  twice: transition k's child 1 is layer k's state and child 0 is layer 0's state when k = 1, but the blend of
  layers 0..k-1 when k > 1, and there the inlined-root layers count once (sync_terrain 5944, the 404a4f59
  transition in df719c6c with layers f4d7ce02, a9696a25, 404a4f59: GTA's walk_turn_r3 0.259 + walk 0.061 =
  (1 − c2)·c1). Not the Merge's second path: the walk state's Merge
  d4b70207 has Child0InfluenceOverride Zero, and crmt Merge's child weight 0x22e6260 (byte [node+0x5c+i] & 0xfd ?
  0 : 1, set from MRF flag bits 2-3/4-5 by 0x1fc9990) gives that child 0 in GTA too. The crmt mechanism is not
  located.
- The motion task replaces the whole network player on jump landings (sync_jump 487, 649, 856) and on aiming
  (sync_strafe_armed 5362); seen as a new network player address in the mv_float dumps. The new tree starts in
  the forced state, with the phase parameter 2350eda7 (0.79003 at jump 649). On a landing the network that fades
  out is not the old onfoothuman but CTaskJump's own network taskjump.mrf (`mrftool grep` on its states; tree 8 in
  gate_jump's mv_state, land state d4d6e7a9 entered at 4613 playing move_jump/jump_land_r, 1.1 s, heels 0.193,
  0.498, 0.780). It fades out linearly over ~0.35 s (weight down by dt/0.35 per frame) and the new onfoothuman's
  clips are tag-synced to the land clip (GTA synchronizer d5cf308 at gate_jump 4652, d5e0988 at sync_jump 649).
  The slot is in the ped's root network ped.mrf (CMovePed, `move_ped.cpp`): inlined state machine b9fcbe75 (its
  trigger) over the motion side holds state 5ccc204d (no task, Tail), e3cd118e (AddSubtract of a Blend of Tail and
  SubNetwork af53ded1, entered on flag 3c8d4f86) and 2a6f6cbf (the same shape, entered on fcfb175a); transitions
  take duration parameter 1cd2c3fb and are Tag-synced when 5dda6169 is set. 0x1171d60(move, network player,
  duration, flags, &filter id) sends 5dda6169 / 75e32e59 / 7c41cb1d / 69eff817 = flags bits 1-4, 1cd2c3fb =
  duration, filter 0c0a4a24 (unless the id is [img+0x47a06a4]), trigger b9fcbe75, then for a null player 6e217726,
  else 3c8d4f86 = not bit 0, fcfb175a = bit 0 and af53ded1 = the player's network ([np+0x1f8]); move+0x480 keeps
  the player. CTaskJump sets it at 0x19dd634 and clears it through 0x1172c40 (calls it with null when the helper's
  player is move+0x480). A second slot above it, inlined state machine c9b4499c (states 9e051da9 no task, e3321578
  Blend b312fb67 of Tail and SubNetwork d6b53085 by weight 4ec37db1 with filter 21e7299e, c37595a1 Merge 4a94ea51),
  is set the same way by 0x1172cc0 (ba9ad64c = bit 1, bccc20b8 = duration, 4ec37db1 = 1, de513dcb / dcd89684 /
  c37595a1, move+0x488); the scripted animation task uses it, CTaskJump does not (0 calls in gate_jump with the
  traversal host disarmed). The motion side is ped.mrf's state machine 48aba729, two states
  each playing SubNetwork motiontasks; 0x11707d0(move, network player, duration, flags) sends 0ef37865 = flags bit
  0 (Tag sync), 03ff540d = duration, trigger MOTION (cf5665ac) and motiontasks = [np+0x1f8]; CTaskMotionPed calls
  it at 0x191270b. In the frame of every insert GTA
  updates the tree once more on a worker after the task, with dt 0 (gate_jump and sync_jump: 4 of 4 inserts); the
  new tree's clips get their start phases there (gate_jump 4652: 0.30696, then the synchronizers). Its outputs are
  still read after the next update (gate_jump 663 and 876: onfoothuman's state-entry flag 68ab84b5, set when the
  dt-0 update enters the state). The port's `Instance::settle` is this update.
- pedmotion.mrf is played by CTaskMotionPed (functions 0x1910000-0x1920000, helper task+0x160, ped task+0x10;
  `mvparams.spec` records its setters and `mv_subnet`). On foot it is in root 1997df3c state 2be3daad, inlined
  machine 88b50914 (its Tail reads the fallback machine b0fdf753), state f5a638b9, whose root is a SubNetwork
  reading parameter e40b89c2; the sibling states 2e74c622 and 74a0bcb7 play 1ff191e0 and 00b6177a. Transitions
  among the three: trigger 21 (3def0221, re-entry, 0.25 s, duration parameter bf7be3d9) and the others, each in a
  Tag-synced version and a 0.25 s unsynced one taken when 8ff7e5a7 < 0.5. Every on-foot frame it sends Speed and
  8ff7e5a7 = |ped velocity| (0x1915094, 0x19150ef). When the on-foot task makes a new network player (the reset in
  ts_* recordings, jump landings at ts_jump 486 and 647), CTaskMotionPed forces 1997df3c to 2be3daad and b0fdf753
  to f5a638b9 (0x1912a89, 0x1913191), sends trigger f5a638b9 (0x191354e) and calls 0x16311f0(child player, helper,
  &d850b358, &e40b89c2, blend 0): it stores the request in the child and, as d850b358 is set, 0x1615560 records
  the on-foot state's entry parameter d850b358 as the state to wait for (np+0x218); the insert runs later from
  0x1631220: 0x15d7d70(child, blend), then SetSubNetwork 0x1630990 in the same frame. gate_turns 1719: trigger
  2e74c622 (0x1914d3f) and a new on-foot task's network inserted into 1ff191e0. A new CTaskMotionPed replaces the
  old one at ts_jump 855. Another motion task of the ped in the same function range (gate_stick_sweep 3159, helper
  0x551ad90) inserts networks that no on-foot task drives.
- ForceStateChange (0x16154b0, recorded as `mv_pair`) sets the named state machine's state at the next update,
  without a blend. The motion task uses it on state machine b65cba9d for idle after a jump landing and for walking
  after a jump or when aim is released. The state machine update 0x1fccd60 adds dt, runs the current state's
  transitions (0x1fccf00, which starts at most one through 0x1fcda90) and reads the forced state (parameter type
  16 under the machine's id, in the network's current parameter buffer: node +0x48 holds two 0x60-byte buffers
  picked by +0x10, each with a non-empty flag at +0x56 and an id filter at +0x58) only when no transition started
  and the forced state is not the current one; then 0x1fccba0 builds it and 0x22de760 swaps it in.
  Transition synchronizers are only made in 0x1fcda90, for durations > 0, always with split set.
- sync_strafe_armed 5361 (aim release): GTA has a third, new synchronizer whose first 10 targets are the whole of
  df719c6c's Merge d4b70207 subtree, all new and set-start with weight 0, i.e. the destination of a Tag-synced
  transition into df719c6c at its first update; the evaluator is in 71c21326 there and takes the forced change,
  which has no transition into df719c6c. The source side is past the 10 dumped targets.
- Clip set variables: Default e4df46d5 = move_p_m_two, then move_m@generic; GenericMovement 7bbe09ee =
  move_m@generic; fa599a03 and d90143da = the equipped weapon's set (weapons@pistol@ idle 1.667 s and walk 1.1 s
  in sync_strafe_armed; d90143da holds aim_2_idle_left/right). Read off the durations and heel phases of GTA's
  synchronizer targets (`gta-re/mvsync_rec.py`).
- The bindings change at run time: in sync_terrain the player plays move_action@generic@core (d4b513fe, the
  action-mode movement set: run 1.267 s, run_down 0.6 s, walk_turn_l3 2.233 s, rstart_r_180 1.233 s) from the
  first start to the end, where the other sessions play move_p_m_two/move_m@generic. The setter is
  0x15d7850(network player = helper+0x10, &clip set, &variable), obfuscated entry; the default variable id lives
  at .data 0x47a06a0.
- The bindings live in a hash map on the network player np = [helper+0x10]: bucket array at np+0x1e0, u16 bucket
  count at np+0x1e8 (11), node {u32 variable, u32 clip set, next at +8}; getter 0x15c95c0 (obfuscated), an
  unbound variable gives the invalid id at .data 0x47a0698. `mvparams.spec` dumps the first two nodes of every
  bucket in `mv_float`. A just-created network player has an empty map for one frame (jump landings,
  action-mode toggles, strafe entry).
- Clip sets resolve through the clip set manager (sorted {u32 id, ..., fwClipSet* at +8} array at .data
  0x47a24d0, u16 count at 0x47a24d8); fwClipSet +0x14 is the dictionary, +0x10 the fallback set. Seen live:
  caa4074f (move_p_m_two) -> 070afdba (move_m@generic, no fallback); 2a8972ae -> d4b513fe
  (move_action@generic@core) -> 070afdba. Action mode binds Default to 134e66b7
  (move_action@p_m_two@unarmed@core) and GenericMovement to d4b513fe. A drunk player (a story script binds it, e.g.
  mid-session in sync_run_stop from frame 1496) binds both to 8d428ca5 (move_m@drunk@moderatedrunk -> 3432f0d5 move_m@drunk@slightlydrunk
  -> 070afdba). A clip resolves through the bound set's chain: each set's dictionary, then its fallback set, until
  a set has none. `mrftool clipsets <gta>` lists every set as {dictionary, fallback} from clip_sets.ymt and the DLC
  clip_sets.xml files in RPF load order (later ones win). A chain can lack a clip the network names: the weapon
  set 92ec5666 (move_ped_strafing -> move_strafe@generic, no fallback) has no idle_intro (3bcc61f3) in
  sync_strafe_armed; the evaluator then plays nothing in that clip node.
- Param buffer entry types ({id +8, value +0x10, type +0x18}): 1 clip (SetClip 0x162d2c0), 5 (0x1630ef0),
  7 bool, 8 float, 13 network (0x1630990), 16 pair (ForceStateChange), 19 trigger, 20 flag.
- Aiming inserts upperbodyaimpitch.mrf (0x6bec8ca2) into SubNetwork e7d67809: 0x1639720 (from 0x190d827) sends
  trigger 10 c69950e0, the network and float af8b32dc = 0 to onfoothuman and binds the new player's `default`
  (e4df46d5) to the weapon clip set (aim helper +0x24); each frame 0x1639c40 sends `pitch` (3f4bb8cc).
- Network flags and parameters are messages: SetFlag 0x162d430 and SetBool 0x1630be0 append {index or id, value,
  type 0x14 / 7} to the network player's per-frame buffer (np + [np+8]*0x80 + 0x10), and the network keeps the
  flag values. The motion task sends a flag only when it changes, so a recording cannot show flags set before it
  starts (an equipped weapon sets flag 7 a4c5bc51, which selects the armed walk states c1919d00/e78f8dce of
  state machine 98719edf).
- A state being left reports no tags. Every heel that only a leaving layer would report in the sync set is
  absent in GTA (sync_stick_sweep 3808, sync_terrain 6163/6525/6633, sync_sprint_stop 2115, sync_jump 739,
  sync_strafe_armed 5377/5405); the heels that seemed to come from leaving layers also come from the new one.
- **Tag synchronisation** (ported; 23 Merge, 40 BlendN and 82 transitions use Tag sync, all with
  LeftFootHeel|RightFootHeel). The keys are `Foot` tags with `Heel`, told apart by `Right`. A synchronizer runs
  after its node's children, in the update's post-order (message 0x10004):
  - Collect (0x1fd0610): a depth-first walk adds every clip below with its weight. The weight is the product of the
    crmt child weights (vtable +0x90) on the way down: Blend (1 − w, w), AddSubtract (1, |w|), Merge (1, 1),
    N-nodes their child weight (child 0 is 1 with ZeroDestination); an influence override Zero gives 0 and One
    gives 1. A transition is a Blend with the curve weight. New targets go to the head of the list. Flags per
    child: new (joined after the first synchronize), immutable (pair flags bits 7–8; 23 Merge nodes keep child 1
    fixed), and for transitions child 1 joins as new and restarts its tag range when moved.
  - Rebuild (0x22d0510), when the list of (clip, looped) changed: candidate key sequences (each clip's heel tags,
    plus their shortest repeating period for looped clips and transitions), scored against every clip
    (0x22d2dc0/0x22d2a90). The best candidate gives each clip a map from its phase to a shared tag position;
    non-looped clips are extended to phases 0 and 1 (0x22d2ec0).
  - Per frame (0x22d1e10): the weighted average tag position of the non-new clips with weight (heaviest first; on
    the first synchronize only the heaviest), then every other clip moves to that position (0x22cf020). Its delta
    becomes the phase step it made.
- Phase synchronisation (2 pair nodes), clips and filters set by code-side setters, and expressions are not
  modelled.

`tests/gta/gta_mv_network <recordings> trace <session>` prints per frame the inputs that changed and the active
states. ts_walk_stop gives idle → start_walk_left → walk (on `moving`) → stop_walk_right (on `stop_moving`) → idle
(on id 0x47d5000), and ts_run_stop goes from walk to run 8 frames after `moving`.

## Open

- Move network: the code-side state logic of 0x190afe0 (when it sends stop or turn triggers), the other state
  updates (start 0x190a8c0, stop 0x190bd80, idle), and the Remap/transition semantics in the exe.
- 0x1b610b0 (how the desired velocity ped+0x300 reaches the physics collider) and the simulator internals.
- `SetMoveBlendRatio` vector mode is covered by ts_strafe_armed (823 calls); the keep-forward flag and the
  clamps are ported but not exercised by the test set.
- `StickToDesiredMbr` branches not in the test set: the pi+0x1060 hold, auto-move, 0xd82b60 kind 3, keyboard input,
  vector MBR, ped+0x622. What sets them (the hold looks like a scripted forward walk) is not known.
- The player-move task that owns 0x18bf6e0 (not a vtable entry; reached through a vf +0x98 FSM dispatcher).

## Port and differential tests

- `port-gta/` holds the ported functions; `tests/gta/` the tests (`tests/gta/testset.txt`, 9 sessions,
  `data/recordings/gta/ts_*`, recorded by `gta-re/record_testset.py` from `gta-re/pads/testset/*.pad`, specs frame,
  loco, mbr, phys, mover, stickmbr, curmbr, mvparams, mvcalc; re-recorded 10-01 03:33–03:36).
- `gta_io_norm` (0x6d7ee0 `ioValue::GetNorm` → `gta::IoValue_GetNorm`): 173,520 calls, 0 mismatches, bit for bit.
  Coverage: 10,240 deadzone remaps, 14,746 results at ±1, 31,691 non-zero inputs zeroed by the deadzone, 116,843 zero.
- `gta_mbr_set` (0xd692d0 `SetDesiredMoveBlendRatio` → `gta::SetMoveBlendRatio`): 286,580 checks (x and y),
  0 mismatches. Coverage: 97,474 zero, 3,570 partial walk, 41,423 at or above 1, 119 vector, 704 vector with lateral.
- `gta_stick_mbr` (0x18c1b90 → `gta::StickToDesiredMbr`): 6,467 calls, 25,841 checks, 0 mismatches. Each call checks:
  - task+0x98 and task+0xa0 after the call;
  - xmm2 of its SetDesiredMoveBlendRatio call (27 of those calls fell past mbr_set's per-frame cap);
  - the sequence of hooked sub-calls (0x1b5f3d0, 0xd694a0, 0x1b6bff0, 0xd82b60, 0x1b83300), whose recorded
    results the port replays.

  The stick comes from the CControl at .data 0x3d7ec30 through the ported GetNorm.
  Coverage: 2,747 zero, 891 partial walk, 1,102 walk, 1,495 run, 232 sprint, 3,126 with animation flags, and 180
  start-threshold calls of 0x1b83300. The following never occur in the test set:
  - the pi+0x1060 hold;
  - auto-move (0xd694a0 is never reached);
  - the 0xd82b60 kind 3 call;
  - keyboard input;
  - vector MBR (0xd878c0).
- `gta_cur_mbr` (0x19087f0 → `gta::UpdateCurrentMbr`, player only): 6,809 calls, 47,663 checks, 0 mismatches.
  Each call checks:
  - ped+0x584/+0x588 after the call, through `gta::SetMoveBlendRatio`;
  - ped+0x5ac, ped+0x5e4 and task+0x2c0;
  - the sequence of the replayed sub-calls 0x1b5f3d0 and 0x18623e0.

  Coverage: 523 rising, 512 falling, 5,774 at target; 1,005 calls moved the value. The early return, 0x190f570,
  0xc6b6f0, keep, the 0.5 rate scale and auto-move never occur in the test set.
- `gta_mv_params` (0x190afe0 parameters → `gta::MovingParams`, 0x190ca90 rate → `gta::ClipRate`; specs mvparams +
  mvcalc, re-recorded 10-01 03:33–03:36): 75,731 checks, 0 mismatches on all 9 sessions. Each `moving` call checks the
  five SetFloat values in its bracket, task+0x228/+0x278 and ped+0x1143 bit 6 after the call. Each rate check
  compares both rate SetFloats.

  Coverage: 3,233 `moving` calls (245 rise, 72 fall, 2,916 at the same value; 3,196 desired speed below the limit,
  6 capped, 31 zero) and 6,809 rate calls (all with ped+0x10a8; 679 with lean flags that the 0x1bb0 gate switches
  off). The alternate timestep, a held task+0x278 and a skipped `Speed` never occur.

  Mutations: k = 0.333333f gives 6,435 mismatches; a rise rate of 3.9 instead of 4 gives 474.
- The GTA recorder has the MSM2 `callers` filter and a `when <expr> == <expr>` filter (`gta-re/hook/README.md`),
  so hooks on hot helpers record only one call site and only the player.
