# MSM2's combat camera: Camera2::CombatCameraMover (vtable 0x5380020, 0x1130 bytes) and the camera manager's choice of it (docs/re/combat-camera.md 4b),
# for tests/host/combat_camera_replay.cpp. Recorded before with 0x800-byte dumps of the mover as dev/hitfx-3 .. 7 (the hooks were in hit_effects.spec then).
# Record with: hit_effects.spec (the hfx_* hooks and att_phase_b), finisher_feel.spec (cam_cm, cam_lens), hit_pause.spec, health.spec and
# data/scratch/claude/fight_min.spec (nav_cam2, state_enter, hero_update: the cut of fight.spec that keeps the frame rate; never the whole fight.spec).
# cm_select is here now: data/scratch/claude/cm_select.spec is not needed with this file (the same lines; passing both merges).
# The blender's own update is in combat_camera_blend.spec (73 KB a frame): leave it out, or give it a short take of its own.
# Plan (fight.py): fight:40,walk:25,wait:25 (a fight left on foot: the deactivation by Activation.DeactivationDelaySecs with the hero on the ground).
# Calls a frame while the combat camera is the hero's: ccm_solve 2 (FrameA's returns at once; 3 on an enter's frame), ccm_vf13 1, ccm_frame 1, ccm_planes 1,
# ccm_collide 1, ccm_dir 2, ccm_ctx 1, cm_select 1; ccm_enter / ccm_reset only at a camera change. About 26 KB a frame for the three 0x1130 hooks.
# If the frame rate does not hold, drop in this order: ccm_dir (0x3128ae0 is a math helper other cameras call too; its `callers` range still costs a
# detour on each call; what it gives, the pitch less the +0xff0 component's offset, can be searched), then ccm_vf13 (the solve's dumps of the frame
# before and after bracket it), then ccm_planes (ccm_frame's two vectors are the check that matters).
# Since round eleven vf13's three callees are hooked too (ccm_track, ccm_zoom, ccm_pitch: once a frame each, 26 KB a frame together); if the frame rate
# does not hold they go first of all (ccm_vf13's dumps bracket them).
# No hook's first instructions are a branch or rip-relative except ccm_solve's (`test rdx, rdx` / `je rel32`: it hooked in dev/hitfx-3 .. 7) and ccm_ctx
# (an eight-byte leaf `lea rax, [rcx+0x228]` / `ret`: it hooked too). ccm_planes begins `mov rax, rsp`.

# vf23 0x990870(mover, target rdx, dt xmm2, snap r9b, collide [rsp+0x28]): the solve. The mover whole before and after, the fifth argument.
hook ccm_solve 990870
  pre  regs
  pre  self   rcx 0x1130
  pre  stk    rsp+0x28 8
  post regs
  post self   @rcx 0x1130
# vf12 0x990180 (the enter) and vf10 0x9906a0 (the reset): at a camera change.
hook ccm_enter 990180
  pre  regs
  pre  self   rcx 0x1130
  post self   @rcx 0x1130
hook ccm_reset 9906a0
  pre  regs
  pre  self   rcx 0x1130
  post self   @rcx 0x1130
# vf13 0x9907f0(mover, dt xmm1): FrameA. FollowCameraMover's 0x9999c0, then the zoom entry pick 0x996910, the framing targets 0x9975b0, the pivot 0x997ea0, the collision source 0x996b40.
hook ccm_vf13 9907f0
  pre  regs
  pre  self   rcx 0x1130
  post self   @rcx 0x1130
# vf13's callees after the zoom entry pick, each with the mover whole before and after: 0x9975b0(mover) (the framing targets +0x580 .. +0xcb8 from
# the source list +0xa04), 0x997ea0(mover, dt xmm1, the camera's node r8, snap r9b: the pivot +0xfb0; not the zoom rules, which are the job 0x9912d0's
# 0x998350) and 0x996b40(mover, the camera's node rdx, 0).
hook ccm_track 9975b0
  pre  regs
  pre  self   rcx 0x1130
  post self   @rcx 0x1130
hook ccm_zoom 997ea0
  pre  regs
  pre  self   rcx 0x1130
  pre  node   r8 0xc0
  pre  heroxf [[r8+0x10]] 0x40
  post self   @rcx 0x1130
# Round thirteen's hooks (loaded in dev/camera-7): what 0x9975b0 and 0x997ea0 read outside the mover. `node` and `heroxf` above: the object 0x3346a20
# returns and its actor's matrix. The node's vf11 0x985f70 copies the node's own +0x78 .. +0xb8, so since round fourteen `node` and ccm_pitch's
# `target` are 0xc0 bytes (0x80 in dev/camera-7: the copy's first 8 bytes only). If the frame rate falls drop ccm_pease, then ccm_pstep (math helpers whose
# `callers` range still costs a detour on every call in the game).
# 0x9975b0: the three components that name the main target. 0x9d8ab0(lock, out) is `mov eax, [rcx+0x74]` / `mov [rdx], eax` / `mov rax, rdx` / ret
# (nine bytes; 0x9d8a90 before it is a five-byte leaf: not hooked, the dump has its byte +0x54); 0x9d6e30(framer, out); 0xf271a0(attack component).
hook ccm_tlock 9d8ab0
  callers 9975b0-997d31
  pre  comp   rcx 0xc0
hook ccm_tframer 9d6e30
  callers 9975b0-997d31
  pre  comp   rcx 0x100
  post regs
  post out    rax 4
hook ccm_tattack f271a0
  callers 9975b0-997d31
  pre  comp   rcx 0xa0
  post regs
# 0x9952d0(mover, out, actor r8, &hero r9): the main target's place (TargetPlace; it reads and writes the mover's +0xcd8 .. +0xf83).
# Round seventeen, NOT yet loaded in a game: `actor` (the handle bits +8 / +0xc, the component word +0x88) and `node` (its place +0x30).
hook ccm_tmain 9952d0
  callers 9975b0-997d31
  pre  regs
  pre  self   rcx 0x1130
  pre  hero   r9 12
  pre  actor  r8 0x100
  pre  node   [r8] 0x40
  post self   @rcx 0x1130
  post out    rax 12
# Round seventeen, NOT yet loaded in a game: what 0x9952d0 reads of the target. 0x3675a90(machine rcx, class rdx, layer 0) is the state lookup,
# three calls for a target with a StaticStateMachine (the classes: img+0xad6f470 BotStateFlung, img+0xad6f670 BotStateKnockUp, img+0xad6fa70
# BotStateWebYank); `state` is the machine's state of layer 0 whatever its class (the dump fails without one): Flung's velocity +0xc0 and gravity
# +0xcc, KnockUp's +0x138 .. +0x160, WebYank's place +0x314; the answer is rax. 0x3675a90 begins `mov [rsp+8], rbx` / `push rdi` / `sub rsp, 0x20`.
# It is the state machines' own lookup: if the frame rate falls with it, drop it first (the replay then has the flung case only, from ccm_tm_pred).
hook ccm_tm_state 3675a90
  callers 9952d0-995af6
  pre  regs
  pre  machine rcx 0x80
  pre  state  [rcx+0x78] 0x320
  post regs
# 0x1455380(actor, the predictor's block rdx = mover +0xcd8, &start r8, &velocity r9, accel [rsp+0x20], 1.0, radius [rsp+0x30], null, 0.0, 6): the
# landing predictor as 0x9952d0 calls it for a flung target; r13 is the BotStateFlung and r15 the target's MoverStandard there (`body`: the radius
# +0x78, the up +0x104, the point +0x190; `clamp`: +0x380 .. +0x463, the predictor's own reads). The block before and after is in ccm_tmain's
# images. The predictor's callees (the casts' answers) are in combat_camera_predict.spec.
hook ccm_tm_pred 1455380
  callers 9952d0-995af6
  pre  regs
  pre  stk    rsp+0x20 0x30
  pre  start  r8 12
  pre  vel    r9 12
  pre  body   r15 0x1a0
  pre  clamp  r15+0x380 0xe4
  post regs
# ccm_tpos (0x378800 as 0x9975b0 calls it: the hero's and every source's place, about 29 calls a frame) was here for dev/camera-7, whose replay
# of 0x9975b0 it made whole; dropped in round fourteen (0x378800 is called from everywhere and the take's frame rate dipped). Without it a take's
# 0x9975b0 is replayed with searched places, as dev/camera-4 .. 6.
# 0x997ea0: the camera actor's place 0x3333780(out, actor), the offset component's 0x3333910(comp, out) (`mov eax, [rcx+0x5c]` first: 19 bytes, no
# rip-relative), the pivot blend 0x9d5ea0(comp, out, pivot r8) with its config, ProfileStep 0x31126d0 (current xmm0, the ground's height xmm1) and
# ExpDecay 0x3113120 (start xmm0, goal xmm1) as it calls them. The blended BasePivot is in ccm_blend's image (combat_camera_blend.spec).
hook ccm_pbase 3333780
  callers 997ea0-9982b6
  pre  regs
  post out    rax 12
hook ccm_poff 3333910
  callers 997ea0-9982b6
  pre  comp   rcx 0x60
hook ccm_pblend 9d5ea0
  callers 997ea0-9982b6
  pre  regs
  pre  comp   rcx 0xc0
  pre  cfg    [rcx+0xa8] 0x60
  pre  pivot  r8 12
  post out    rax 12
# `ground` (round fourteen, not yet loaded): the ground component (rsi in 0x997ea0 from 0x997fd3 on): found +0x24c, the height +0x1b8.
hook ccm_pstep 31126d0
  callers 997ea0-9982b6
  pre  regs
  pre  ground rsi 0x250
  post regs
hook ccm_pease 3113120
  callers 997ea0-9982b6
  pre  regs
  post regs
hook ccm_pitch 996b40
  pre  regs
  pre  self   rcx 0x1130
  pre  target rdx 0xc0
  pre  actor  [rdx+0x10] 0x100
  post self   @rcx 0x1130
# 0x993460(mover, y xmm1) from 0x996b40, once a frame: the collision source's height before the ceiling's limit, and the answer (xmm0). Added in round
# twelve with ccm_pitch's target and actor dumps (the object 0x3346a20 returns and its actor: where the hero's matrix and position may lie): NOT yet
# loaded in a game. 0x993460 begins push rbx / sub rsp, 0x30 / mov rbx, rcx.
# Round fourteen, NOT yet loaded in a game: `probe` is the ground component's +0x2bc (rdx at the return when the component exists, else 0 and the dump
# fails): the ceiling +0x1a5 / +0xf4 and the floor +0x1a3 / +0xc4 that 0x993460 reads.
hook ccm_limit 993460
  pre  regs
  post regs
  post probe  rdx 0x1b0
# Round fourteen, NOT yet loaded in a game: the zoom-to-fit rules and the source list's filler, on a worker thread (the batch 0x9912d0) and in
# Camera2::CombatCamera's update. 0x998350(mover): the only writer of the fit distance +0x554. 0x996760(mover, rule rdx, node r8) answers whether
# a rule's conditions hold (al); 0x993500(mover, &fit rdx, rule r8, node r9) is its action (al; the fit distance before and after). The install's
# entry has 1 + 2 + 11 rules: at most 14 ccm_rule_on and a few ccm_rule a frame. 0x9972e0(mover): the filler (nothing while +0x1080 is 0);
# 0x992490(mover, handle edx): one source's entry (al). 0x9914d0 and 0x991370 (movers rcx, count edx): the other two batch functions; both begin
# `test edx, edx` / `jle rel32`, as ccm_solve begins `test rdx, rdx` / `je rel32` (which hooks). The others begin with pushes and moves.
hook ccm_fit 998350
  pre  self   rcx 0x1130
  pre  entry  [rcx+0x540] 0x88
  post self   @rcx 0x1130
hook ccm_rule_on 996760
  callers 998350-99883c
  pre  regs
  post regs
hook ccm_rule 993500
  callers 998350-99883c
  pre  regs
  pre  fit    rdx 4
  pre  rule   r8 0x78
  post regs
  post fit    @rdx 4
# Round fifteen, NOT yet loaded in a game: one condition of a rule, 0x995bf0(mover, condition rdx, node r8, list r9: 32 target indices and their
# count at +0x80), with its answer (al), the condition's bytes and the list before and after (at most 15 a frame with the install's entry: a rule's
# conditions after the first that fails are not asked); and the CloseMode condition 0x9962a0 (the same arguments; only while the base context is
# an air one) with the mover whole: it writes +0x10a8 .. +0x112f. 0x995bf0 begins `mov [rsp+8], rbx`, 0x9962a0 `mov rax, rsp` (as ccm_planes).
hook ccm_cond 995bf0
  max_calls_per_frame 32
  pre  regs
  pre  cond   rdx 0x60
  pre  list   r9 0x84
  post regs
  post list   @r9 0x84
hook ccm_close 9962a0
  pre  regs
  pre  self   rcx 0x1130
  pre  cond   rdx 0x38
  pre  list   r9 0x84
  post regs
  post self   @rcx 0x1130
  post list   @r9 0x84
hook ccm_fill 9972e0
  pre  self   rcx 0x1130
  post self   @rcx 0x1130
hook ccm_add 992490
  callers 9972e0-997470
  max_calls_per_frame 48
  pre  regs
  post regs
hook ccm_batch1 9914d0
  pre  regs
  pre  self   [rcx] 0x1130
  post self   [@rcx] 0x1130
hook ccm_batch0 991370
  pre  regs
  pre  self   [rcx] 0x1130
  post self   [@rcx] 0x1130
# 0x993100(mover, out rdx, pivot r8, dt xmm3): the framing push; its only caller is the solve. Returns out in rax.
hook ccm_frame 993100
  pre  regs
  pre  in     r8 12
  post regs
  post out    rax 12
# 0x9945e0(matrix rcx, near xmm1, far xmm2, left xmm3, -right [rsp+0x28], top [rsp+0x30], -bottom [rsp+0x38], out [rsp+0x40]): the framing frustum's planes
# (its only caller is 0x993100). The stack words give the frustum (the camera's lens and the viewport's +0x41c need no dump then).
hook ccm_planes 9945e0
  pre  regs
  pre  m      rcx 0x40
  pre  stk    rsp+0x28 0x20
  post planes [@rsp+0x40] 0x60
# 0x334ae60(camera actor rcx, snap dl, dt xmm2, offset r9, out [rsp+0x28], scale [rsp+0x30], node [rsp+0x38], from [rsp+0x40], min distance [rsp+0x48]): the
# camera collision as the combat solve calls it (FollowCameraMover's place 0x3343aa0 calls it too: not recorded).
hook ccm_collide 334ae60
  callers 990870-990ee3
  pre  regs
  pre  off    r9 12
  pre  stk    rsp+0x28 0x28
  pre  out0   [rsp+0x28] 12
  pre  scale0 [rsp+0x30] 4
  pre  from   [rsp+0x40] 12
  post out    [@rsp+0x28] 12
  post scale  [@rsp+0x30] 4
# 0x3128ae0(out rcx, yaw xmm1, pitch xmm2, length xmm3) as the solve calls it: the first call's pitch is the mover's less the +0xff0 component's +0x360.
hook ccm_dir 3128ae0
  callers 990870-990ee3
  pre  regs
# 0x9c9760: the getter of the blender's blended FOV part (blender +0x228); the dump runs on over the first context's distance, pitch limits, dynamic pitch
# and zoom name and the second context's first 0x190 bytes (docs/re/combat-camera.md 1d). Callers 0x990964, 0x99728f, 0x122f29e, 0x12300cd.
hook ccm_ctx 9c9760
  max_calls_per_frame 4
  pre  regs
  post ctx    rax 0x320
# 0x1065590: the camera manager's choice between the follow camera and the combat camera (once a frame): the reasons' mask +0x1310, the gates +0x1308 /
# +0x130c, +0x12c8, +0x142c.
hook cm_select 1065590
  pre  regs
  pre  cm     rcx+0x12c0 0x180
  post cm     @rcx+0x12c0 0x180
