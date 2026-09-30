# gta/: GTA V Enhanced harness and ScriptHookV plugin

GTA V Enhanced 1.0.1158.13, story mode offline only, ScriptHookV 3889.0, headless gamescope under GE-Proton
(tmux session `gta5`). Findings and routes: `NOTES.md`. Dated evidence: `docs/log/gta.md`.

## Commands

```sh
# Build: mingw, committed tree (HEAD, incl. msm2port) + the working copy of gta/plugin, snapshot in
# data/gta/buildsrc, build dir data/gta/buildsnap; copies TrevorSwing.asi + TrevorSwingCore.dll to gta/plugin/build/
gta/plugin/tools/build.sh
gta/plugin/tools/airtest.sh             # native check of the Jump/Fall -> Swing handover (msm2host/air.cpp + port)
gta/plugin/tools/selftest.sh            # Linux side of the in-game `portcheck` (same msm2port bits expected)
gta/plugin/tools/wintests.sh [list]     # port difftests built with mingw, run under Wine, compared with native

# Lock: only one GTA instance on the machine; every workstream that runs GTA takes data/locks/gta5 first
gta/harness/gtalock.py lock <workstream>   # fails (exit 1) if held; removes a stale lock (>45 min, no game)
export GTA_OWNER=<workstream>              # gta.sh start / boot.py refuse to start without it
gta/harness/gtalock.py status | unlock

# One-shot session: lock, boot, run script(s), collect logs + screenshots, stop, unlock
gta/harness/session.py --owner <workstream> [--name N] [--location legion|mazebank] script.py [args] [:: script2.py ...]
#   -> data/gta/sessions/<name>-<time>/ (session.json, script.log, ctl_out.txt, console.log, ScriptHookV.log,
#      CSVs, boot.png, final.png, script screenshots via $TS_SESSION_DIR); scripts may also be .txt command lists

python3 gta/harness/boot.py             # installs save + asi + RageOpenV clip pack, starts GTA (gta/harness/run-gta5.sh,
                                        # no Proton log), story mode, Trevor downtown (~73 s)
gta/harness/gta.sh status|pid|display|socket
gta/harness/gta.sh shot data/screenshots/gta/x.png
gta/harness/gta.sh key Return | keydown alt | keyup alt
gta/harness/gta.sh reload               # build.sh, then hot-reload the core DLL (2 frames, game keeps running)
python3 gta/harness/gtactl.py state     # any control-channel command, see below
python3 gta/harness/demo_raycast.py     # buildings, spawned car, live traffic
python3 gta/harness/demo_swing.py --shots --timescale 0.35 [--ik]
python3 gta/harness/demo_vehicles.py    # impulses, rope/attach to helicopter, rope to car
python3 gta/harness/demo_peds.py        # ped reactions
python3 gta/harness/demo_host.py        # host adapter: portcheck, pad, attachdb, Jump/Fall -> swing handover + clips, traffic rays
python3 gta/harness/fall_swing.py       # free fall into swing: Legion drops, roof jump, heli bail, GTA-only and traversal drops; video, audio, CSV
python3 gta/harness/fall_voice.py <session>    # per-run voice/pain/ragdoll/state timeline of a fall_swing session, speech_clips/
data/gta/bin/psoxml/psoxml <file.ymt>  # GTA PSO metadata to XML (build: CODEWALKER_DIR=~/Games/tools/CodeWalker dotnet build gta/harness/psoxml -c Release -o data/gta/bin/psoxml)
python3 gta/harness/pain_skydive.py     # PLAY_PAIN scream length in GTA's skydive state (plain, after task clears) vs a fall task
python3 gta/harness/fall_compare.py <session>  # side-by-side against MSM2 high_swings: fall_<run>.mp4, fall_speed.png
python3 gta/harness/speech_probe.py     # Trevor's speech renders, native falls, near misses; GTA audio recorded
python3 gta/harness/speech_analyze.py <session>  # audio lag fit, fingerprints, speech_clips/
python3 gta/harness/impulse_cal.py [--native N] [--shapes g:b:d:l,...] # vehicle jolt vs GTA ragdoll reference, traces, score
python3 gta/harness/oracle_shots.py [--cameras ..] [--times 0800,..] [--weathers EXTRASUNNY,..]  # -> data/gta/oracle_shots/
python3 gta/harness/padsweep.py         # injected stick/trigger value vs what GTA reports (dead zone)
python3 gta/harness/demo_crossgame.py [car ped truck heli shock wanted]   # docs/cross-game.md evidence
python3 gta/harness/ipl_state.py        # IS_IPL_ACTIVE for the volumes IPL groups -> data/gta/ipl_state.json
python3 gta/harness/swing_sim.py        # offline swing path search on data/gta/heights_legion.json
gta/harness/gta.sh stop                 # kills our gamescope by PID, then wineserver -k for the gta5 prefix
```

`gta.sh start` identifies our gamescope as the `gamescope --backend headless` child of the tmux pane and reads its
Wayland socket and Xwayland display from `ss -xlpn` for that PID (Xwayland is reparented to init). Other gamescope
instances on the machine are never addressed.

## Plugin layout

`TrevorSwing.asi` is loaded by the Enhanced ASI loader and registers one ScriptHookV script. Each frame it calls
`core_tick()` of `TrevorSwingCore.dll`, which it loads from a temp copy of `$TREVORSWING_CORE`; the `reload`
command makes it unload and load a fresh copy. Natives come from `build/natives.h`, generated from NativeDB
(`gen_natives.py`); ScriptHookV translates the original hashes for this build, and calling a hash it does not know
ends the game with "FATAL: Can't find native", so every native used without that error is valid for 1158.13.

## Host adapter (`src/msm2host/`)

GOAL.md's mode switch. `host.cpp`: on foot, not aiming, a fresh RT (INPUT_ATTACK) press hands the ped to a
`Traversal`, which starts in MSM2's HeroStateJump (ground) or HeroStateFall (airborne); `air.cpp` runs the ported
airborne CheckTransitions and TransitionSwing on a host JumpLocal/TransitionManager (NOTES.md "Mode switch entry").
The `Traversal` (seeded with position, velocity, facing, gameplay camera); each frame the traversal gets
`GET_FRAME_TIME`, the pad (`input.cpp`, CONTROL natives) and the ped position after GTA's collision, and returns
position/velocity/facing/camera, applied as `SET_ENTITY_VELOCITY` (GTA still collides), `SET_ENTITY_HEADING` and a
scripted camera. Grounded or cancelled hands back with the velocity carried over. `world.cpp`: generated volumes
(`$TREVORSWING_VOLUMES`, .tsvol), vehicle model boxes as volumes, shape tests plus analytic ray/box tests (dummy
traffic has no collision). `coords.h`: GTA (x, y, z) -> MSM2 (x, z, -y). `mxcsr.h`: FTZ|DAZ around port calls.
`traversal.h` is the port/host interface; `standin.cpp` is the stand-in motion (not MSM2 code) until the ported
hero-state motion exists. `anim.cpp` plays the retargeted clips from the traversal state (NOTES.md "Custom clips"). `input.cpp` undoes GTA's 0.25 stick/trigger dead zone (GTA reports
(|raw| - 0.25) / 0.75, measured with `padsweep.py`), so the port gets raw values; raw values under 0.25 read 0.
`crossgame.cpp`: the one cross-game rule that needs host code, the vehicle impulse on traversal contact
(`docs/cross-game.md`).

## Control channel

Directory `$TREVORSWING_CTL` (`data/gta/ctl/`), passed through umu/pressure-vessel as a Linux path and opened as
`Z:<path>`.

- Requests: the harness appends `"<id> <command> <args...>\n"` to `in.txt`. The plugin reads new complete lines
  once per frame, starting from the end of the file at load time.
- Replies: the plugin appends `"<id> <ok|err> <payload>\n"` to `out.txt` and flushes. Deferred commands (tp, arc,
  wait_*, spawn_*, anim, force) reply on a later frame. Events use id 0: `0 evt started frame=.. version=..`,
  `0 evt landed pos=x,y,z frame=.. contacts=..`.
- Payloads are `key=value` pairs separated by spaces; vectors are `x,y,z`. `gtactl.send(cmd)` returns the payload
  and raises on `err`; `gtactl.parse()` turns it into a dict.
- Per-frame log: `log <name>` writes `data/gta/ctl/<name>.csv` with
  `frame,game_ms,dt,x,y,z,vx,vy,vz,heading,rx,ry,rz,in_air,ragdoll,can_ragdoll,height,mode,host,rt,lx,ly,buttons,
  line,swing_time,anim_clip,anim_playing,anim_time` until `log off`.

| command | effect / reply |
|---|---|
| `ping` | `pong frame= version=` |
| `state` | `pos vel heading model char health in_vehicle in_air ragdoll mode wanted clock weather switching control frame` |
| `tp x y z [h]` | freeze, teleport, load scene (r=200), unfreeze; replies when loaded |
| `time h m [s] [freeze]`, `weather NAME\|clear` | clock and weather override |
| `freeze 0/1` | static world for oracle shots: no ambient peds/vehicles (cleared 3 km around player and camera), clock paused, no wind, player hidden and frozen |
| `oracle_cam look ex ey ez tx ty tz vfov`, `oracle_cam rot x y z pitch roll yaw vfov`, `oracle_cam off` | exact scripted camera (rot order 2), streaming focus + load scene at the camera; replies `loaded frames coord rot fov near far` of the rendered camera |
| `jolt gain back delay lever` | vehicle impulse shape of the cross-game rule (defaults: crossgame.h, gain 9, back 0, lever 0.5) |
| `trace e n` | per frame for n frames: `frame:dpos:vel:rotvel:rot;...` of entity e |
| `god 0/1`, `wanted n`, `maxwanted n`, `hud 0/1`, `ragdoll 0/1` | player flags |
| `log name\|off` | per-frame CSV |
| `launch vx vy vz` | ragdoll off, physical flight (plugin integrates gravity, GTA collides) until landing |
| `arc x y z apex seconds` | kinematic parabola to the target; replies `arc_done`, then physical flight |
| `rope px py pz [len]` | physical rope to a world point (len defaults to the current distance) |
| `rope_entity e ox oy oz [len]` | rope to an offset in an entity's frame, pivot re-read every frame |
| `release` | rope to free flight with the current velocity |
| `wait_apex`, `wait_landed` | reply when vertical velocity <= 0 / after landing (ragdoll re-enabled) |
| `drive_off` | stop driving, ragdoll on |
| `ray x1 y1 z1 x2 y2 z2 [flags [opts]]` | LOS probe: `hit pos normal dist material entity type kind model name` |
| `ray_to_entity e [dx dy dz [flags opts]]`, `ray_cam dist [flags]` | probes toward an entity / along the camera |
| `clear_lines` | debug lines (red hit + blue normal, green miss) are drawn for 600 frames |
| `vehicles r` | `handle:NAME:x,y,z;...` within r metres |
| `spawn_vehicle model x y z h`, `spawn_ped model x y z h`, `spawn_ped_in_vehicle model veh seat` | handle |
| `delete e`, `entity e` | delete / describe with pos and vel |
| `force e fx fy fz [type [mass_relative]]` | APPLY_FORCE_TO_ENTITY; velocity before and one frame after |
| `cam x y z player fov`, `cam x y z tx ty tz fov`, `cam rel dx dy dz fov`, `cam off` | scripted camera |
| `anim dict clip [flags [ped]]`, `anim_playing dict clip [ped]` | TASK_PLAY_ANIM / IS_ENTITY_PLAYING_ANIM |
| `anim_hold dict clip phase\|off` | re-apply the clip phase every frame (pose from a playing clip) |
| `ik part x y z`, `ik 0` | SET_IK_TARGET every frame (1 head, 3 left arm, 4 right arm) |
| `native NAME ret args...` | any native by NativeDB name; ret `v i x b f s v3`; args `i: u: f: b: s: o:N l:` |
| `reload` | hot-reload the core DLL; `0 evt started` follows |
| `swing [0\|1]` | arm/disarm the RT mode switch; host status (`active traversal state line anchor rt ... volumes vehicles`) |
| `swing_enter [vx vy vz]`, `swing_drop e ox oy oz` | enter traversal now (optionally with a seed velocity / at an offset of entity e with its velocity) |
| `pad off`, `pad rt= lt= lx= ly= rx= ry= buttons=A,B,..` | inject pad values through `SET_CONTROL_VALUE_NEXT_FRAME` every frame |
| `padread` | the pad as the host reads it, plus unbound readings of lx, rx, rt |
| `hostray x1 y1 z1 x2 y2 z2`, `gather x y z r` | the host World's ray (shape test + vehicle boxes) and volume gather |
| `portcheck` | msm2port self-test with game MXCSR and GTA's; compare with `gta/plugin/tools/selftest.sh` |
| `relpos e`, `road x y z`, `peds r` | player in e's frame + velocities; closest road node; peds within r |
