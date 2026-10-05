# claude-slingwebs log

Owner: claude-slingwebs (Claude), worktree data/worktrees/claude-slingwebs, scratch data/scratch/claude-slingwebs.
Bug (user, live play 10-05, Legion Square): during the ground slingshot wind-up (stand_pivot_tosling_2h..) the web
lines flickered in and out of existence.

## 10-05 22:40 Cause: GTA drops DRAW_POLY triangles past a shared buffer

- Repro: data/scratch/claude-slingwebs/sling.py (LT, A + LT held 2 s, release) at the boot spot in Legion Square.
  Session slingwebs-20261005-215628 (s60). The per-line log has both strands (rope 0 slot 0, rope 1 slot 1) on every
  frame from the fire (3542) to the release (3675), none missing (cont.py): the host does not recreate the ropes, and
  the drawer runs on every GTA frame (one capture per game frame, g2v.py).
- Video (vis.py: bright thin line along each strand's projected near->far segment, 40 samples): from 3590 to 3641
  rope 0 is 34-40/40 on every frame; rope 1 alternates 14-21/40 (frame dt ~45 ms) and 1-4/40 (dt ~26 ms). Video
  frames 202 / 203 (game 3608 / 3609): both strands, then the right strand gone. Submitted 105k triangles a frame
  (tube 3.8k + cone 31k + knots 69k for rope 0, 11.6k + 31k + 64k for rope 1, about half facing the camera).
- Probe (a temporary `polyprobe N` command: N triangles a frame in 64 screen columns in submission order, not kept):
  polyprobe-20261005-223245. 10k-50k: every frame full. 80k: alternate frames full and ~31 of 64 columns (~39k);
  100k: full and 13 of 64 (~20k). GTA holds ~120k script triangles across the frames in flight and drops what does
  not fit; the slingshot's 105k + 105k lost the tail (rope 1) on every other frame. At 65k+ the probe frame took
  120-180 ms (session ended there).
- Same in other states: webs3-20261005-165532 jump_zips_perch 89 of 201 web frames over 60k (max 94k), slingshot_perch
  105 of 224, air_tricks 11 of 142.
- Not the cause: rope lifetime (continuous), tick vs frame (tick and DRAW_POLY every GTA frame), frustum (both strands
  in view; knot and cone culling unchanged).

## Fix (gta/plugin/src/msm2host/webmesh.{h,cpp}, webdraw.{h,cpp})

- WebMesh::build reports each line's parts (tube, cone, each knot) with their distance from the eye; SelectWebTris
  submits the facing triangles of every tube first, then whole cones and knots nearest the camera first, up to
  kWebTriBudget = 40000 a frame (a third of GTA's buffer: drawn with three frames in flight). A part that does not fit
  and everything farther is left out, so the far knots and the anchor cones go first; the lines themselves always draw.
- <name>_webs.csv has drawn_tris per line (triangles submitted this frame).
- tests/host/webdraw_host: the submitted set is within the budget, every tube whole, parts nearest first, nothing past
  the first left-out part, at the drawer's budget and at tubes + 3000 (PASS).
