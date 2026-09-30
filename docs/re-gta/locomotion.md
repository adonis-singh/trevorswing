# GTA V Enhanced player locomotion: per-frame update (located, not yet ported)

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
The ped therefore seems to get more than one physics or post-physics pass in some frames. Not explained yet.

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
2. **Animation update (call at 0xc50d48, return address 0xc50d4d).** Through 0xfed6e0 it reaches 0xc15d50, which
   writes the **animated velocity** vec3 at `[ped+0x50]+0`. This is the local-space velocity extracted from the
   blended locomotion clips (mover track). A second pass writes it again (0xc50e91 → 0xfed6e0 → 0x15c6e90 →
   0x15c7340).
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
4. **Physics simulation.** Not located yet: the rage physics step that turns ped+0x300 into the physics inst's
   motion.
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
- **Jump / vault.**
  - X while standing in the open did nothing, in two recordings and in a live test.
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
  - the MBR → clip blend logic (CTaskHumanLocomotion / CTaskMotionPed substates, not yet located);
  - the desired-velocity post-processing in 0x18eff30.
- **Recording is enough for comparison.** The oracle can already compare a port against GTA per frame using the
  `loco.spec` fields: position, velocity, heading, MBR, animated velocity, and the motion task's first 0x180 bytes.

## Open

- The locomotion substate machine. CTaskMotionPed has no subtask (+0x20 is null) at idle, walking, running and
  sprinting. Walk, run and sprint must therefore be internal FSM states of CTaskMotionPed or of its anim (MoVE)
  network. Next: record CTaskMotionPed's state field (in the recorded 0x180 bytes) and find the network parameter
  writes (MBR → clip weights).
- Where the anim system produces the animated velocity (0xc15d50 and 0x15c7340 internals).
- The physics step between the pre-step and the post-physics pass.
- Why X never triggers a standing jump (control mapping or a GTA rule).
- The player-move task that owns 0x18bf6e0 (not a vtable entry; reached through a vf +0x98 FSM dispatcher).
