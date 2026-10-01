# Trevor's fall speech, landing sounds and near-miss lines (GTA V Enhanced 1.0.1158.13)

What GTA does when the player falls, measured on the running game with the TrevorSwingRE recorder, and how the host
can reproduce it through natives. All RVAs are image offsets of `GTA5_Enhanced.exe`. Heights: the ped's root
position (`ped+0x90`, what `GET_ENTITY_COORDS` returns) stands 1.0 m above the ground; "height above ground" below is
root minus ground.

## Rules for the host

| event | GTA's rule | host call (verified, `speech_native`) |
|---|---|---|
| fall scream starts | fall task, 11 frames (0.18-0.20 s) after vz passes -1 m/s: root > 8.0 m above the ground below | `PLAY_PAIN(ped, 1, 0.0, 0)` |
| which scream | drop from root to ground (probe at the moment the pain is processed) < 3.0 m: none; 3.0-15.0 m: HIGH_FALL; >= 15.0 m or no ground found: SUPER_HIGH_FALL | chosen by GTA inside `PLAY_PAIN` |
| scream repeats | the fall task re-requests every frame while the check holds; only the first plays (one scream per fall) | call once |
| scream stops | landing: the landing grunt request carries an interrupt flag; the pain sound ends 1 frame after it | `STOP_CURRENT_PLAYING_SPEECH(ped)` then `PLAY_PAIN(ped, 31, 0.0, 0)` |
| landing grunt | every landing from >= 2.7 m, 2-9 frames after touchdown: pain type 31 -> MELEE_SMALL_GRUNT | `PLAY_PAIN(ped, 31, 0.0, 0)` |
| get-up line | ragdoll landings only: GET_UP_FROM_FALL 26-49 frames after landing | `PLAY_PED_AMBIENT_SPEECH_NATIVE(ped, "GET_UP_FROM_FALL", "SPEECH_PARAMS_FORCE", 0)` |
| near miss | on foot: none for the player; driving: NEAR_MISS_VEHICLE (below) | `PLAY_PED_AMBIENT_SPEECH_NATIVE(ped, "NEAR_MISS_VEHICLE", "SPEECH_PARAMS_FORCE", 0)` |

Consequences for the swing:
- A web attaching mid-fall is an interruption GTA itself never produces. The closest GTA behavior is the landing
  interrupt, so the host should call `STOP_CURRENT_PLAYING_SPEECH`.
- `PLAY_PAIN(ped, 31)` alone does not cut a playing scream. The native leaves the interrupt flag at 0; GTA's landing
  code sets it to 1.
- `STOP_PED_SPEAKING` does not cut it either.
- Once a scream has started, GTA's speech entity watches the ped (0x9d7960, below). When the ped stops falling
  without a landing, for example when held in place, the watcher plays DEATH_HIGH_SHORT about 1-1.5 s later. In
  `speech_native`, Trevor was frozen in the air after a stopped scream, and the line played 58 and 57 frames later.
  The host should expect this after it stops a scream on web attach, and test it once the handover exists.
- From 18 m and higher, a player starting to fall from rest goes into skydive (parachute free fall) instead of the fall
  task. There is no scream and no landing grunt, and the skydive's own landing starts about 3 m above the ground. The
  switch lies between a 16 m and a 19 m drop: 15 m gave the fall task and 18 m gave skydive. If the handover wants
  the scream above 16 m, the host must trigger it itself.

## Speech request path

- `[ped+0x10e0]` = audSpeechAudioEntity ("speech entity").
- Context names are hashed with atPartialStringHash (joaat without the final mixing, lowercase), 0x11a4b0, e.g.
  HIGH_FALL = 0x15c3d535, SUPER_HIGH_FALL = 0xf753e8fd, GET_UP_FROM_FALL = 0xe4f5a24f, NEAR_MISS_VEHICLE = 0x982bbc62.
- 0x9df090 core Say(entity, u32 context, params*, u32 voice). Callers:
  - 0x9d8400 Say(entity, context, params name, voice) (ret 0x9d859d);
  - 0x97f090 Say(entity, const char* context, ...) (natives);
  - 0x9defc0 Say wrapper (ret 0x9df068);
  - 0x9e10b0 variation picker (ret 0x9e12ee);
  - 0x1b7baf0 SayWithProbability(ped, char* context, float p): says only if rand/32767 < p.
- Pain (all fall screams and grunts are pain, not ambient speech):
  - 0x97a210(entity, info*) queues a request: info+0x10 = pain type, +8 = f32, +0x1b = interrupt flag.
  - The speech entity update 0x9bca10 processes it one frame later (ret 0x9bd3dd).
  - 0x971930 maps the pain type to a reason. For type 1 (FALLING) at 0x971e10:
    - probe the ground below `ped+0x90`;
    - `drop < [0x289c7f8] (3.0)`: no line;
    - otherwise reason `2 - (drop < [0x289c7fc] (15.0))`;
    - when the probe finds nothing: reason 2 while vz >= -40 m/s, else no line.
  - 0x971930 also sets entity+0x1a4 = 1 ("fall scream started") and entity+0x514 = time.
  - 0x9e37e0(entity, reason, info, xmm3) maps the reason to a line index: 1 -> 0x23, 2 -> 0x24, 3 -> 0x0f,
    0x1b -> 0x1a (table 0x2615174 for reasons 0x16..0x1c).
  - It returns without a line while a pain sound plays (entity+0x240 / +0x270 non-null), unless the interrupt
    rules at 0x9e3907 apply.
  - Indexes >= 0x1e go to 0x9e4780, which says `table[index]` through 0x9d8400 with SPEECH_PARAMS_FORCE. The
    table is img+0x3f7c8c0 for players, +0x3f7c730 for others; there 0x24 is HIGH_FALL too, so SUPER_HIGH_FALL is
    player-only.
  - The voice is the character's pain bank from `ped+0x1098`: character 3 = Trevor -> WAVELOAD_PAIN_TREVOR
    (0x0cf83e9f), 1 -> 0x33f65fc3, 0 -> 0x6531a692. Other peds use `WAVELOAD_%s` of their voice.
  - Indexes < 0x1e (MELEE_SMALL_GRUNT, DEATH_HIGH_SHORT, ...) play through the pain-sound path, not through Say.
  - WAVELOAD_PAIN_TREVOR holds 5 HIGH_FALL and 3 SUPER_HIGH_FALL variations (community speech list).
- Pain sound slots: entity+0x240/+0x248/+0x250/+0x258/+0x270 are non-null while a pain sound plays. The speech
  slots +0x200/+0x230/+0x238 are what IsAmbientSpeechPlaying 0x97a590 reads; they stay empty during screams.
- PLAY_PAIN native (0x1bd4590):
  - fills only info+0x10 (type) and +8 (float), so the interrupt flag is 0;
  - calls 0x9738c0 first for types 1 and 2, then 0x97a210.

Line indexes seen (player table): 0x0f DEATH_HIGH_SHORT, 0x1a MELEE_SMALL_GRUNT, 0x1f DEATH_HIGH_MEDIUM,
0x20 DEATH_HIGH_LONG, 0x23 HIGH_FALL, 0x24 SUPER_HIGH_FALL. The full dump is in `gta-re/speech_rec.py`.

## Fall scream trigger (CTaskFall)

- Fall task: type 0x1a7, vtable 0x26de170. Update 0x1943e90(task, ped).
- Its high-fall check 0x1944d80 returns al. It probes the ground below the ped and compares the height with a
  threshold:
  - for the player, 0xd7e240(ped): the CPlayerInfo+0xff8 override when >= 0, else a stat-driven per-character value.
    It measured **8.0** for Trevor in every run;
  - for other peds, the tunable at 0x47d5cf0 (6.0).
- While the check returns 1, the task requests pain type 1 every frame (0x97a210 from 0x1944003, ret 0x1944008). It
  also calls 0x1713c20(ped, 4, 0, 0.0) and 0xcd4070(task, 2).
- Timing: the check first returns 1 exactly 11 frames after vz passes -1 m/s (vz -2.86 to -3.02, task+0x184 =
  0.20 s). It returns 0 again once the root is 8.02-8.10 m above the ground.

Measured at Legion Square (ground z 29.69), Trevor invincible, falling from rest after a teleport:

| session | root drop | check -> 1 (root above ground) | line | first line | pain sound slots |
|---|---|---|---|---|---|
| fall_6m, fall_6.5m | 6.76, 7.32 | never (root < 8 m up at the check) | none | - | landing grunt only |
| fall_7m | 7.83 | t+11 (8.53 m) | HIGH_FALL | t+12 | t+13 .. landing+8 |
| fall_7.5m | 8.25 | t+11 (9.02 m) | HIGH_FALL | t+12 | t+13 .. landing+9 |
| fall_8m (first game session) | 8.92 | t+11 | HIGH_FALL | t+12 | ragdoll landing |
| fall_10m, fall_10m_mortal | 10.7 | t+11 | HIGH_FALL | t+12 | t+13 .. landing+10 |
| fall_12m | 12.90 | t+11 (13.5 m) | HIGH_FALL | t+12 | t+13 .. landing+3 |
| fall_15m | 15.86 | t+11 (16.5 m) | SUPER_HIGH_FALL (reason 2 until the root was < 15 m up, then 1) | t+12 | t+13 .. landing+29 (grunt played on) |
| fall_20m | 20.84 | skydive, the fall task never ran | none | - | skydive landing grunt |
| fall_25m, fall_50m (first game session) | 25.8, 51.0 | skydive, then ragdoll at about 6.4 m | HIGH_FALL from the ragdoll code (0x173e57d) at landing-17/-16 | - | - |

"t" counts frames from the first frame with vz < -1 m/s.

The fall_2m/3m/4m/5m sessions (2.7-5.7 m) had no scream and a landing grunt 2-4 frames after touchdown. fall_1m
(1.8 m) had neither.

## Landing and interruption

- **Landing grunt:**
  - The landing code 0x981ff0 requests pain type 31 with info+0x1b = 1 (ret 0x9823d9), 2-9 frames after
    touchdown.
  - Condition: player ped, `!(ped+0x188 & 1)`, `(edi & ~1) == 0xe`, `ped+0x85c > [0x289c39c]`.
  - Type 31 becomes reason 27, which plays line 0x1a MELEE_SMALL_GRUNT.
  - With the flag set, it ends the playing scream within one frame:
    - fall_7m: grunt at t+75, the scream's pain sound ended at t+76;
    - fall_7.5m: grunt t+78, end t+79;
    - fall_12m: grunt t+91, end t+92;
    - fall_10m_mortal: grunt t+90, end t+91.
  - The grunt's own sound played in fall_6.5m (25 frames) and fall_15m (t+104 to t+129). It did not play in the
    7-12 m runs, which fits the random rolls in 0x971930.
- **Impact watcher:** the speech entity update 0x9bca10 calls 0x9d7960 while entity+0x1a3 is set, counting down
  entity+0x550. It stops the pain sound (0x9d11d0(entity, 0, 1)) and requests pain type 13 when a scream started
  (entity+0x1a4), otherwise type 0x21. Type 13 becomes reason 3, which plays DEATH_HIGH_SHORT.
  - In real falls it fires 1-2 frames before landing: reason 3 at landing-2 in fall_7m/10m/10m_mortal/12m/15m and
    landing-1 in fall_7.5m. The scream's pain sound keeps playing until the grunt.
  - Frozen in the air after a scream, it fired 57-58 frames after the scream ended.
  - **Skydive** (session skydive_pain, `gta-re/skydive_pain.py`, spec `skypain.spec`): PLAY_PAIN(ped, 1) during
    skydive from 60 m up was queued at frame +1. The line started at +2 (0x9e4780 → say_core). The watcher stopped
    it at +3 through 0x9d11d0 (return 0x9d7e90). The watcher was called from 0x1617430 (return 0x16174c9), which
    was called from 0x18a7820.
    - The watcher stops the sound on the first frame its "not free-falling" test passes (0x9d7c99, when entity+0x1a5
      is set). That happens when any of these holds:
      - `bl`: ped+0x144c bit 1, or else ped+0x188 bit 0;
      - `r15b`: ped+0x14ac bit 3 with no task of type 0x18c in the task tree at [[ped+0x10a0]+0xbb8];
      - vz > −1.0 (.data 0x289c700);
      - 0x1b43f30: ped+0x144b bit 4, or ped+0x15bc > −[[ped+0x1298]+0x1c];
      - the downward probe finds ground within the speed-dependent distance from curve 0x3f7bcc8.
    - No follow-up pain request came. The watcher skips it only when `bl` or `r15b` is set, so in skydive one of
      those two holds. Which one is not recorded.
    - Only the pain path arms the watcher. After 0x9e4780 says line 0x23 HIGH_FALL or 0x24 SUPER_HIGH_FALL, it
      calls 0x9e3590 when entity+0x1a3 is clear and sets entity+0x1a5/+0x1a6 = 1 (0x9e48a9-0x9e48c2). The host's
      direct PLAY_PED_AMBIENT_SPEECH_WITH_VOICE_NATIVE does not go through 0x9e4780, so skydive does not cut it.
- **Damage:** mortal runs add a damage pain request at touchdown (type 0, f32 = damage, from 0x1b08646). Health went
  200 -> 150 in fall_10m_mortal with no extra line.
- **Get-up:** GET_UP_FROM_FALL (TREVOR_NORMAL voice, ambient speech from ret 0x9df068) came 26-49 frames after
  landing, only in landings where Trevor went ragdoll: fall_8m, fall_25m, fall_50m. It did not come in feet landings.
  In the second game session (fall_6.5m .. fall_20m), 7-15 m drops landed on the feet. The first session's 8/10 m
  drops ragdolled (0x173da20 requesting pain 1 each frame from landing-3 to landing+2). The cause of the difference
  is not identified.
- **Natural scream length:** HIGH_FALL about 190 frames (3.2 s, one sample); SUPER_HIGH_FALL at least 250 frames.
  Most falls end sooner, so the landing interrupt is what normally ends the scream.

## Near-miss lines

- **Driving:** NEAR_MISS_VEHICLE is said from 0x13bb6c0 (called from 0xfa46d0 and 0xfab0c0) through
  SayWithProbability with p = 0.15. Conditions:
  - the vehicle's driver `[veh+0xca8+seat*8]` is the player (`+0x10a8` = CPlayerInfo);
  - the vehicle's speed^2 >= 400 (>= 20 m/s);
  - within 500 ms of a near-miss timestamp (`+0xdbc`).
- **On foot, other peds:** DODGE / DODGE_NON_VEHICLE / BUMP / GENERIC_SHOCKED_MED come from 0x193ab80, called
  from 0x193bf60 (vtable slot 20 of a task with type 0x89, vtable 0x26dd140, probably CTaskComplexEvasiveStep).
  DODGE is used when task+0xcc bit 0 is set; BUMP or GENERIC_SHOCKED_MED otherwise, depending on ped speed.
  In fall_2m the DODGE + GENERIC_FRIGHTENED_HIGH pair at t+298 came from an ambient ped (speech entity 0x11e83490),
  not from Trevor (0x127f4400).
- **On foot, Trevor:** `traffic_stand` put Trevor, invincible, in the traffic lane at the road node
  (142.25, -924.25) for 30 s. Neither 0x193ab80 nor 0x13bb6c0 was called, and Trevor said nothing. GTA has no
  on-foot near-miss line for the player that we could trigger.
- **Host:** Trevor's TREVOR_NORMAL voice has NEAR_MISS_VEHICLE, GENERIC_SHOCKED_HIGH/MED and
  GENERIC_FRIGHTENED_HIGH/MED. `speech_native` played all four tested contexts (NEAR_MISS_VEHICLE, DODGE,
  GET_UP_FROM_FALL, GENERIC_SHOCKED_HIGH) through `PLAY_PED_AMBIENT_SPEECH_NATIVE(ped, ctx, "SPEECH_PARAMS_FORCE", 0)`.
  Speech slots were busy 48, 77, 125 and 68 frames.
  - For DODGE, the Say path also issued GENERIC_SHOCKED_HIGH in the same frame.
  - For a swing passing close to fast traffic, the host needs its own rule. GTA's driving rule (20 m/s,
    p = 0.15, NEAR_MISS_VEHICLE) is the nearest reference.

## Native control (speech_native)

`gta-re/speech_native.py`, session `data/recordings/gta/speech_native` (the latest run). Decoded:

- On the ground: `PLAY_PAIN(ped, 1)` queued the request; 0x971930 found drop < 3 m and made no line.
- Frozen 30 m up: `PLAY_PAIN(ped, 1)` played SUPER_HIGH_FALL (reason 2, line 0x24) one frame later.
  `STOP_CURRENT_PLAYING_SPEECH` 29 frames later ended it 3 frames after the call (slots 19933-19964).
- `PLAY_PAIN(ped, 31)` during a playing pain sound: reason 27 processed, the sound was not cut.
- Frozen 10 m up: `PLAY_PAIN(ped, 1)` played HIGH_FALL (reason 1, line 0x23).
  `STOP_CURRENT_PLAYING_SPEECH` then `PLAY_PAIN(ped, 31)` ended the scream (slot 20503-20534) and played the grunt
  (20537-20563).
- `STOP_PED_SPEAKING(ped, 1)` did not end a playing HIGH_FALL (first run).

## Evidence and tools

- Specs:
  - `gta-re/hook/specs/speech.spec`: Say, pain queue, pain reason and pain line hooks, plus a speech entity watch.
  - `gta-re/hook/specs/fall.spec`: fall update, high-fall check, player threshold.
  - `gta-re/hook/specs/nearmiss.spec`: Say wrappers with 0x300 bytes of stack.
- Recorders:
  - `gta-re/fall_rec.py [--mortal] <h>...`: drops at Legion Square;
  - `gta-re/speech_native.py`: the native control test above;
  - `gta-re/nearmiss_rec.py`: car pass (not conclusive; the driverless car braked and hit a parked car).
- Decoder: `gta-re/speech_rec.py <session> [--frames]`: speech and pain events relative to fall start and landing,
  pain reason/line, the high-fall check and threshold, speech/pain slot use.
- Sessions in `data/recordings/gta/`:
  - `fall_{1,2,3,4,5,6,8,25,50}m`: first game session, boot 22:27;
  - `fall_{6.5,7,7.5,12,15,20,10}m`, `fall_10m_mortal`, `speech_native`, `traffic_stand`, `nearmiss_{1.8,3}m`:
    second game session, boot 22:44.
- Community speech list: `data/gta-re/community/speeches.json` (DurtyFree gta-v-data-dumps).
- Disassembly used: `data/gta-re/dis/{9e37e0,9e4780,971930,97a210,981ff0,9d7960,9df090,1bd4590,13bb6c0,193ab80,d7e240}.txt`.

## Open

- The skydive entry threshold (between a 16 m and a 19 m drop) is not read from code.
- Why the same drop ragdolls in one game session and lands on the feet in another.
- 0x9738c0, which PLAY_PAIN calls for types 1 and 2, is not read.
- A clean on-foot near-miss with a driven car at >= 20 m/s. The host plan above does not depend on it.
