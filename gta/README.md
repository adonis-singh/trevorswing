# gta/: GTA V Enhanced harness and ScriptHookV plugin

GTA V Enhanced 1.0.1158.13, story mode offline only, ScriptHookV 3889.0, headless gamescope under GE-Proton
(tmux session `gta5`). Findings and routes: `NOTES.md`. Dated evidence: `docs/log/gta.md`.

## Commands

```sh
make -C gta/plugin                      # build/TrevorSwing.asi (stub) + build/TrevorSwingCore.dll (logic)
python3 gta/harness/boot.py             # installs save + asi, starts GTA, story mode, Trevor downtown (~73 s)
gta/harness/gta.sh status|pid|display|socket
gta/harness/gta.sh shot data/screenshots/gta/x.png
gta/harness/gta.sh key Return | keydown alt | keyup alt
gta/harness/gta.sh reload               # rebuild and hot-reload the core DLL (2 frames, game keeps running)
python3 gta/harness/gtactl.py state     # any control-channel command, see below
python3 gta/harness/demo_raycast.py     # buildings, spawned car, live traffic
python3 gta/harness/demo_swing.py --shots --timescale 0.35 [--ik]
python3 gta/harness/demo_vehicles.py    # impulses, rope/attach to helicopter, rope to car
python3 gta/harness/demo_peds.py        # ped reactions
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
  `frame,game_ms,dt,x,y,z,vx,vy,vz,heading,rx,ry,rz,in_air,ragdoll,can_ragdoll,height,mode` until `log off`.

| command | effect / reply |
|---|---|
| `ping` | `pong frame= version=` |
| `state` | `pos vel heading model char health in_vehicle in_air ragdoll mode wanted clock weather switching control frame` |
| `tp x y z [h]` | freeze, teleport, load scene (r=200), unfreeze; replies when loaded |
| `time h m [freeze]`, `weather NAME\|clear` | clock and weather override |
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
