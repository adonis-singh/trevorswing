# claude-polish: MSM2 rumble on the GTA pad; stairs and slope references for the ground side-by-side

Worktree data/worktrees/claude-polish, scratch data/scratch/claude-polish.

## Handoff

- Rumble: RE done (docs/re/rumble.md); output stage ported with an oracle (port/rumble, tests/rumble); MSM2's Motion
  device output baked per haptic event (harness/rumble_bake.py -> data/rumble/haptics.tsrm); host module
  msm2host/rumble.{h,cpp} with Conduit triggers (actor events from the hosted states, actor_events.h; graph clip events);
  GTA pad output through SET_CONTROL_SHAKE plus the effect's motor floats; settings row "Controller rumble".
  Open: the GTA pad output check (data/scratch/claude-polish/padcheck.sh), the TSAG rebake with SoundEvent /
  HandplantEvent / AirTrickRevolutionEvent (anim/graph_data.py, from main after the merge), a hosted rumble take
  compared with MSM2 (gta/harness/rumble_diff.py).
- Stairs: reference dev/peter_ground_stairs_ref (save peter_govstairs, pad harness/pads/ground/peter_ground_stairs.pad),
  sbs config gta/harness/sbs/peter_ground_stairs.json (GTA steps at -555,-605). Slope: no reference.

## 2026-10-07 Rumble

What MSM2 does (docs/re/rumble.md): its rumble is audio. Haptic Wwise events (HAP_*) play Seismix synth or media
sounds on the Wwise Motion device; NxInputRumbleSink keeps each channel's peak per 512-sample audio frame; the sound
update hands the last published peaks to the pad; GamepadXInput sends trunc(v x 65535). The ported states' "Rumble"
STAND-INs (slingshot, wall run leap, launch, swing OnExit) are not rumble (ability locks, a camera shake, other
components). Recorded with hooks (harness/hook/specs/testset/rumble.spec: XInputSetState wrapper 0x3222230, pad motor
0x31c12f0, sink publish 0x2d2b370; dev spec adds the sink's input 0x4cf47b0, the posts' stacks and Conduit Sound
0x29cc9a0): every XInputSetState value equals the previous audio frame's published peak.

Triggers (takes dev/claude_polish_rum_peter_swing_launch, _zip_wings, _air_tricks, _air_combo, _charge_jump): most
haptic events are Conduit responses to actor events (PlayerSwingStartEvent -> HAP_Hero_Swing_LP, HeroRopeFiredEvent ->
HAP_Hero_Web_Swing_Traversal_Shoot, HeroOnLandEvent -> HAP_Hero_Land_gen, ...; table in docs/re/rumble.md); the
others are clip SoundEvents (type 0x3609711f, name crc32 field 0x9c64655a: HAP_Hero_Jump_gen in 33 of Peter's clips,
HAP_Hero_Land_gen in 51) posted through the anim system (0x28ce50e -> 0x29383a0 -> SoundSource 0x2d37b10).

Output stage port: rumble_sink_oracle 20000 sinks x 12 audio frames + 2,000,000 pad values, 7,040,640 checks, 0
mismatches against 0x4cf47b0 / 0x4cf4990 (+0x2d2b370) / 0x31c12f0 / 0x3222230.

Bake (dev/claude_polish_bake1, data/scratch/claude-polish/bake.py: the hook's new `ak_post` posts each event alone
on the hero's haptic game object while Peter stands): 50 haptic events with motion output. Repeat posts: Jump_gen and
Land_gen gave bit-identical sink input (39 of 40 frames; the 40th differs below 1e-17), offset by one audio frame
(post time against the audio frame); HAP_Hero_Web_Swing_Traversal_Shoot differs per play (peaks 1.042 / 1.045:
a Wwise randomizer). No motion output: HAP_Hero_Swing_Release_Jump_Medium / _Let_Go, HAP_Hero_Jump_Charge_Abort,
HAP_Hero_Traversal_Tricks_Slide_STOP, HAP_Hero_Damage_Death.

The host plays one bake per posted event from the next audio frame, sums the playing events and runs the ported sink
and pad stage: one event alone gives MSM2's own sink input, so its motor speeds are MSM2's. Approximations: overlapping
events (MSM2's Motion bus has a Peak Limiter, a company-64 effect and ducking on the sum), loops longer than the bake
(they wrap to the bake's middle), a loop's stop (the _STOP bake was taken at one phase), randomized events (one play),
and Motion children of non-haptic events (a web shot's WPN_ impact also drives both motors to 1.0).
