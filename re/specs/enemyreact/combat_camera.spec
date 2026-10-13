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
# vf13 0x9907f0(mover, dt xmm1): FrameA. FollowCameraMover's 0x9999c0, then the zoom entry pick 0x996910, 0x9975b0, the zoom-to-fit 0x997ea0, 0x996b40.
hook ccm_vf13 9907f0
  pre  regs
  pre  self   rcx 0x1130
  post self   @rcx 0x1130
# vf13's callees after the zoom entry pick, each with the mover whole before and after: 0x9975b0(mover), 0x997ea0(mover, rdx, the camera's node r8, 0;
# dt xmm1: the zoom-to-fit rules; the framing targets it reads are the mover's own +0x580 .. +0xcb8, 36 bytes each, their count +0xcb8) and
# 0x996b40(mover, the camera's node rdx, 0).
hook ccm_track 9975b0
  pre  regs
  pre  self   rcx 0x1130
  post self   @rcx 0x1130
hook ccm_zoom 997ea0
  pre  regs
  pre  self   rcx 0x1130
  post self   @rcx 0x1130
hook ccm_pitch 996b40
  pre  regs
  pre  self   rcx 0x1130
  pre  target rdx 0x80
  pre  actor  [rdx+0x10] 0x100
  post self   @rcx 0x1130
# 0x993460(mover, y xmm1) from 0x996b40, once a frame: the collision source's height before the ceiling's limit, and the answer (xmm0). Added in round
# twelve with ccm_pitch's target and actor dumps (the object 0x3346a20 returns and its actor: where the hero's matrix and position may lie): NOT yet
# loaded in a game. 0x993460 begins push rbx / sub rsp, 0x30 / mov rbx, rcx.
hook ccm_limit 993460
  pre  regs
  post regs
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
