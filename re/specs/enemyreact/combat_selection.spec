# The hero camera manager's selection between the follow camera and the combat camera (docs/re/combat-camera.md section 7), for
# tests/host/combat_selection_replay.cpp: what cm_select (combat_camera.spec) and cam_cm (finisher_feel.spec) do not have. Not loaded in a game yet.
# Record with the usual set of a camera take (combat_camera.spec, hit_effects.spec, finisher_feel.spec, hit_pause.spec, health.spec,
# data/scratch/claude/fight_min.spec) and kill.spec's wt_upd alone for the enemies' places (cut it out of kill.spec into a scratch spec: never the
# whole kill.spec with these). Plan: fight:25,goto:-689.1/33.5/-2444.0,wait:35 (dev/camera-5's: the combat camera switched off for good).
# Every hook here fires once a frame, about 2 KB a frame together; none is on a hot engine function.

# 0x105ba80(cm): the manager's batch update weighs the enemies of its list (+0x1320, count +0x1420) into the wanted byte +0x142c, the count +0x1424 and
# the last handle +0x1428. The owner has the manager's camera (+0x20) and player index (+0x25); cfg is the CombatCameraConfig's Activation (+0x98);
# speedvt is the vtable of the object asked for the hero's speed and direction (slot 27, +0xd8: the function is not identified yet), speedob its words.
hook cm_weigh 105ba80
  pre  regs
  pre  cm      rcx+0x12c0 0x180
  post cm      @rcx+0x12c0 0x180
  pre  owner   [rcx+0x48] 0x28
  pre  hero    [[rcx+0x10]] 0x40
  pre  speedvt [[[rcx+0x78]+0xf0]] 0xe0
  pre  speedob [[rcx+0x78]+0xf0] 0x200

# 0x1065590(cm, dt): what the selection reads outside the manager's +0x12c0 .. +0x1440 (cm_select has those; the same hook, other labels): the hero's
# macro flags ([cache+0xa8] +0x4c), the hero's bytes +0x76f / +0x770 ([cache+0x250]), the script word ([cache+0x120] +0x68), the CombatCameraManager's
# +0xc0 and its pivot blend handle +0x60 ([cache+0x110]), the mode table's object ([cache+0x78]), the owner (the owned camera +0x20), the cameras'
# handles and the chosen one (+0x1a8 .. +0x1bc), the bytes +0x1270 (a request's blend time 0) and the game clock.
hook cm_select 1065590
  pre  macro   [[rcx+0x78]+0xa8]+0x48 8
  pre  herob   [[rcx+0x78]+0x250]+0x768 0x10
  pre  script  [[rcx+0x78]+0x120]+0x60 0x10
  pre  manager [[rcx+0x78]+0x110] 0xc8
  pre  mode    [[rcx+0x78]+0x78]+0x90 0x10
  pre  owner   [rcx+0x48] 0x28
  pre  cams    rcx+0x1a8 0x18
  post cams    @rcx+0x1a8 0x18
  pre  snap    rcx+0x1270 8
  pre  clock   img+0xc10e6e0 0x18
  pre  debug   img+0x99e7658 4

# The requests the selection makes: 0x105eb60(cm, blend time) for the combat camera, 0x105f0e0(cm, blend time, mode) for the follow camera. Only at a
# camera change (and from the manager's other callers of them).
hook cm_ask_combat 105eb60
  pre  regs
  pre  cams    rcx+0x1a8 0x18
hook cm_ask_follow 105f0e0
  pre  regs
  pre  cams    rcx+0x1a8 0x18
