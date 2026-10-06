# claude-wingsfeel: "web wings feel differently than in Spider-Man 2" (2026-10-06)

User: wings feel off; "I couldn't go up even when I had plenty speed". Live log data/gta/ctl/play3.csv (52 glides,
glide dt median 0.0098 s = ~100 fps, GTA's own frame time; MSM2 references and tests mostly ~60 fps).

## 1. Frame rate: not a cause (no fix)

- Offline, HostWings (ported 0x143fbe0, four sub-steps of dt/4) with a fixed stick at dt 1/60, 0.0098 and 1/144
  (data/scratch/claude-wingsfeel/wingsdt.cpp, entry 30 m/s, vy -5): after 6 s the positions agree within 0.5 m
  (1.2 m for a 45 m/s left/right reversal) and the speeds within 0.1 m/s, for a pull-up (stick back from 0.2 s:
  climb from 1.6 s, peak +18 m at 4 s, hs 32 -> 14 m/s), a held right turn (~95 deg/s) and half stick right.
  Entry 60 m/s, stick back: +60 m by 4 s at every dt. No climb before ~1.6 s in state at any dt: the pitch authority
  ramps from 0 at 0.66 s to full at 1.5 s after the deploy (S +0x148/+0x14c), as MSM2's.
- MSM2 feeds the same dt: its frame clock 0x315af50 is the mean of the last 6 frame intervals (frameclock.h, fitted on
  test-set frames of 18-52 ms), floor 1/240 s; the host's FrameClock is that model over GET_FRAME_TIME. In play3
  GET_FRAME_TIME summed 1555.3 s over 1584.8 s of QPC (long frames clamped by GTA), per frame within 0.8 ms.
- MSM2 at a high frame rate: gamescope -r 144 with VSync off runs at 108.6 fps in gameplay (msm2.py fps), 77.8 fps
  median while recording (hooks). The take dev/web_wings_hfr_1006 (below) is the high-rate reference.
- Side note: MSM2 itself is not frame-rate independent everywhere: the high-rate take left the first wall run over
  a ledge (JumpOverLedge at 7.41 s) where the 59 fps take jumped (8.12 s); same pad, same save.

## 2. Camera stand-ins in the glide (fixed: 072ac26af)

Each was a no-op on the host; all are MSM2 calls on systems the host already has (HostShakes, the ported
HeroCameraManager target, SwingCam, CameraTargetBlender):
- Heading 0x143f4b0: each update writes the smoothed heading (+0x808: horizontal direction moved toward the velocity
  at 2.356 x rate rad/s, rate 0.1 with the stick centred up to 1.0 at full side stick, vertical taken from the
  velocity, length |v|) to cm +0x14c / +0x158 (the camera target's velocity override) and SwingCam +0x220 / +0x22c
  (0xf74520). OnExit zeroes both (0xf73920). Before: the camera read the target's own position delta. In straight
  pull-ups and held turns the two agree within 0.5 deg (wingsdt: 45 m/s pull-up pitch 31.9 vs 31.7 at 2 s); they
  part where the velocity turns without side stick (camera alignment with the stick released, impacts, look-ahead
  avoidance, the deploy from a swing).
- Deploy shake 0x143dec0(driver, leveling): HeroCameraConfig ShakeWingsuitDeploy (camerashake_wingsuitdeploy: X 3
  deg at 0.6 Hz, Y 4 deg at 0.8 Hz, Z 4.75 deg at 0.6 Hz plus small second curves), amplitude 1 - Sat((vy - lo) /
  (hi - lo)) of the carried vertical speed +0x51c: OnEnter (lo -40, hi -20, x0.8; none above -20 m/s) and with the
  fast entry's leveling 0.2 s in (lo -30, hi -10). Ported as `WingsDeployShake` (port/abilities/web_wings.cpp).
- Glide shake: ShakeWingsuitGlide (looping, X 0.7 deg at 0.12 Hz, Y 0.6 deg at 0.1 Hz, Z 1 deg at 0.35 Hz), spawned on
  the first update, amplitude and time rate Sat((t - 0.3) / 0.7), stopped at OnExit with a 0.5 s fade (0x1062330).
- Fast entry (vertical speed below -40, -15 after a swing in mode 2): CameraTargetBlender hold 0x33341a0(0.35); when
  +0x81c runs out, 0x143f3b0 releases it (0x33336a0) and catches up over 0.25 s (0x3333fe0(0, 0.25)).
- abilities_wings_host after the change: 35 sessions, 0 mismatches (web_wings 81,446 checks, peter_zip_wings 24,182).

## 3. Stick input: GTA's per-axis dead zone (fixed: ac409e03e)

- MSM2 (docs/re/input.md): raw XInput shorts -> one radial dead zone 7849/32767 (0.24) with a per-axis rescale ->
  square clamp -> Input_Axis window average. The glide reads Input_Axis(move x / y, 0.1).
- GTA: ioPad 0x6d9858 keeps the high byte of each XInput short (8-bit axes, `xor 0x80/0x7f`), the player's CControl
  ioValue holds it as n/127; GET_*_CONTROL_NORMAL is ioValue::GetNorm with a 0.25 dead zone on each axis. The host
  read that and undid the rescale (0.25 + 0.75 |v|), so every axis under a quarter deflection read 0.
- play3 (149,840 frames): |lx| and |ly| are 0 or >= 0.252 (96 distinct values, steps of 1/127); 4,276 frames have lx
  without ly and 43,123 ly without lx. In MSM2 a stick at (0.2, -1) steers with x = 0.20 after its dead zone; the
  host read x = 0. A stick resting at (0.2, 0.2) (magnitude 0.28, past MSM2's 0.24) read as centred, so the glide's
  stick-released camera alignment (w = Sat((t_idle - 0.33) * 0.854)) took over where MSM2 keeps the steer and pitch.
  The right stick (camera) and RT (GTA 0.25 vs MSM2's raw > 30/255 press) had the same loss.
- The user's glides in play3 (14,218 frames): lx read 0 on 51.7 % (45.3 % with ly non-zero), partial (0 < |lx| < 0.99)
  on 43.9 %, full on 4.3 %; ly partial on 32.5 %, full on 58.3 %. He steers with partial deflections most of the
  time, so the part under a quarter was lost on many frames (how many is not recoverable from the log: GTA zeroed it).
- Fix: readPad reads value * scale of the ioValues (.data 0x3d7ec30 + 0x9fe0 + id * 0x48) before any dead zone, for
  the pad and for injected values alike; MSM2's own dead zones then apply to it as in MSM2. Resolution stays 8-bit
  (GTA's ioPad): within one step of 1/127 of MSM2's 16-bit value.
- A DualSense is 8-bit per axis anyway (SDL scales its bytes to shorts for Proton's XInput), so on the user's pad the
  host now gets what MSM2 PC gets through XInput. MSM2 on the PS5 reads the DualSense natively; its dead zone there
  is not known here.
- In GTA (session wf-before-20261006-024910, which loaded the 7259f08e8 core; padinput.py, injected pad, host
  readPad vs GET_DISABLED_CONTROL_UNBOUND_NORMAL): lx, rx and rt read back as injected to 3 decimals from -1 to 1,
  0.05 to 0.25 included, and the diagonals (0.2, 1), (0.15, -1), (-0.1, 0.5) keep their small axis; the natives read
  0 for |v| <= 0.25 and (|v| - 0.25) / 0.75 above. With 0 injected the ioValue holds the connected pad's own rest
  value (lx 0.016, ly -0.024, ry -0.008: a controller on the machine), inside MSM2's 0.24 radial dead zone.
- The same test on the before core (wf-before-20261006-030243): every |v| <= 0.25 read 0 on lx, rx and rt, (0.2, 1) read
  (0, 1), (0.15, -1) read (0, -1), (-0.1, 0.5) read (0, 0.5), (0.24, 0.24) read (0, 0); 0.3 read 0.300.

## 4. Not ported, reported (feel-relevant)

- Audio: the glide's AudioParams (0x2d38870 on the audio component 0xc0db720: 0x652cd104 / 0xd28c9b42 from the pose
  springs) and its events (deploy, intensity start/stop 0x9c5ea59f / 0xed583225, 0xfe23525a, 0x894ed693,
  0x1a0bbbd2) are no-ops: no wind or flap sound on the host while gliding, a dive or a pull-up. In MSM2 the wind
  rises with speed and dive; on the host the only speed cue is the picture.
- Render parameters: IntensityParams (swoop, dive, alpha, lines: MSM2's speed lines and screen effects in a dive)
  are no-ops.
- Updrafts: Los Santos has no WingsuitUpdraftVolume, so UpdraftVolumeAt is false. In MSM2 an updraft pushes the hero
  up at UpdraftData.LiftAccel 125 m/s^2 to LiftSpeedMax 40 m/s (gravity bump 27 over 0.35-1.25 s, 0.8 s apply).
  In the recordings: 1 of 10 recorded glides (testset peter_zip_wings, frames 6042-6045) resolved an updraft handle
  (+0x5d0) for 4 frames at its start, with no time inside (+0x5f0 = 0) and no push (+0x684 = 0); its vertical speed
  went -45 -> -24 m/s by the deploy drag alone. No recorded glide climbed on an updraft. The climbs the user knows
  come from the pull-up (section 1 numbers), not from updrafts, unless he flew through authored updrafts on purpose.
- Push volumes, view volumes, wind and slipstreams: Los Santos has none; MSM2 answers the same outside them.
- Dodge in the glide (DodgeStart/DodgeContinue), rewards and the glide meter: not hosted.

## Merge and checks

- Merged to main: 072ac26af camera effects, ac409e03e input, 7fa9d0669 RE doc, 7fcc38d3d MSM2 refresh option (branch
  commits 0c81e9f8a / 7259f08e8 before the rebase); headcheck passed in the merge loop. abilities_wings_host 35 sessions 0 mismatches; abilities_web_wings
  34 sessions, 407,919 checks, 0 mismatches (WingsDeployShake is new code beside them; no recording hooks the shake
  amplitude it writes, so it is checked against the asm of 0x143dec0 only). tse_traversal builds.
- The plugin core used for the "after" runs is 7259f08e8 (sha1 3bb696bfa0d4); "before" is main d594b220a (0c59ce1b20cf).

## Side-by-sides (diagnostic, MSM2 left, GTA right)

- New reference dev/web_wings_hfr_1006 (present_reference.py record ... --seconds 17 with MSM2_ENV=TS_REFRESH=144 and
  the msm2 prefix's VSync set to 0 for the take only, restored after): 1434 script rows, 77.8 fps median, glide 11.18 s
  to the end with the stick forward-right, released, a camera turn and the stick held back. Its present map is not
  written (9 script rows without their own image: the 144 Hz compositor dropped them); video_map.csv holds 1389 rows.
  Config gta/harness/sbs/web_wings_perch_hfr.json (spot heading 126.92 from this take's perch tangent).
- GTA sessions: before = wf-before-20261006-030942 (plugin built from d594b220a in a detached worktree; boot.py builds
  the core from the tree's HEAD, so swapping the DLL before a boot does not work; the first try,
  wf-beforecrash-20261006-030243, lost the game at frame 4011 in GTA's own state, before the perch, with "terminate
  called without an active exception"; the retry ran clean); after = wf-after-20261006-024910
  (core 7259f08e8: web_wings_perch, peter_zip_wings_perch) and wf-after2-20261006-025808 (main 7fcc38d3d, all three).
- Both sides deploy on the same script row in every config (web_wings_perch 627, peter_zip_wings_perch 389, hfr
  914/915). The host glides are short: Los Santos is lower than the NYC blocks (web_wings 2.2 s to a landing, zip_wings
  2.8 s, hfr 2.1 s); MSM2's zip_wings glide is one frame (wall run) and its hfr glide runs 7 s. None of the three
  pads deploys faster than -20 m/s vertical (entries -5 to -12 m/s), so the deploy shake does not fire in them; the
  pads' stick values (0.37 and full) pass GTA's dead zone, so the input fix does not change them either. What differs
  before/after in these videos is the glide camera: the sway and the heading-driven follow.
- Camera distance in the glide (render camera_m): web_wings MSM2 4.6-5.0 m, host 5.4-6.2 m; the same ~1 m gap is there
  in the swing before the glide (MSM2's camera pulled in by the NYC buildings, as claude-camera found for cam_dist),
  so it is not a glide setting. Host glide FOV 61-69 deg (cam_fov).

## Answer to "couldn't go up even with plenty of speed"

- The climb itself is MSM2's: the ported driver is exact on the recordings and dt-independent; at 30 m/s a full
  pull-up from the deploy gives nothing for ~1.6 s (control ramp 0.66-1.5 s, deploy drag), then +18 m over ~2.5 s
  while the speed falls to 14 m/s; at 45 m/s +40 m; at 60 m/s +60 m. play3's glides match this (the climbs to vz +38..+47 m/s
  start from 53-67 m/s entries or a dive; at 25-30 m/s the pull-up slows the sink or gives a few metres).
- What the host did differently, and is fixed now: a stick axis under 25 % read as 0 (GTA's per-axis dead zone), so a
  partial pull-back or steer was lost and a stick resting off-centre counted as released (the glide then turns toward
  the camera); the glide camera had no heading hint and no deploy/glide shakes.
- Not fixed: no wind/flap audio and no speed lines (audio and render parameters are stand-ins), no updrafts in Los
  Santos (none of the recorded MSM2 glides got lift from one).

- Before vs after on the GTA side: same states, rows and landing in all three configs (web_wings_perch glide 627-744,
  zip_wings 389-528/530, hfr 914-1066/1068); the camera roll gains the sway (web_wings_perch roll -6.43..0.00 before,
  -6.94..0.26 after). Renders: <session>/sbs_<cfg>_diagnostic.mp4 (HFR with --to 1348: the GTA capture lacks rows
  1349-1379). Copies with notes: Mac ~/Desktop/trevorswing-videos/wings-feel/.
