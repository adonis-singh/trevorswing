# claude-webs log

Owner: claude-webs (Claude), worktree data/worktrees/claude-webs. Workstream: the GTA host's web lines (user FEEL
10-02 "exact MSM2 webs"; feedback 2026-10-05 batch-perch G and part 5). Simulation: port/webline (row "Web line
[cache+0x2e8]"); host side: gta/plugin/src/msm2host/{webropes,webmesh,webdraw}.

## 10-05 16:00 Why webs went missing

- MSM2 (testset rope dumps, wl_acquire / wl_rope_update): the slingshot acquires two kind-3 ropes from
  SlingshotLinesFire 0x1310fa0 (ret 0x131109c slot 0, 0x13110fd slot 1), both live until the release; a zip's line
  stays live 2.25 s after its 0.25 s drop (release_time of HeroSwingConfig +0x448), so a second zip shot within that
  time has two live ropes; air_tricks has two swing ropes live together (f4209-4245) and a kind-7 rope (f4542).
- The host ran both strands and both zips (new per-line log: webs1-20261005-161743, jump_zips r0+r1 live 4905-4968,
  slingshot r0 slot 0 + r1 slot 1 live 6638-6814, distinct anchors). The drawer was the cause: WebDrawer capped
  DRAW_POLY at 6000 triangles per frame, filled in rope order. One rope's tube and knots are 30-60k triangles (half
  facing the camera; knot models 0-2 are 3-4k triangles each), so rope 0 used the whole budget: rope 1 (the second
  zip, the slingshot's right strand, air_tricks' second swing line) drew nothing, and rope 0 drew its tube and the
  first one or two knots only, which looks like a plain line.
- Zip hand: MSM2 always shoots Air_Sling_LH's line from slot 0 and Air_Sling's from slot 1 (testset web_zip, zip_fan,
  zip_back, peter_zip_wings, air_tricks: blend-in class vs acquire slot); the host's zip enters agree (the class and the
  slot both come from the target's attach side td +0x83 bits 12/13). sbs-perch-c3's second zip was _LH on the host
  because the host's target was on the left there; not a web bug.

## 10-05 16:15 Every live rope drawn (b44b368c5)

- webmesh.{h,cpp}: 0xaaca50 per live rope: tube on the rope's own radius +0x864 (was the config InnerRadius), tile
  +0x870, linear when +0x840; knots with the rope's own knot block (+0x878 flags, RopeKnotData from its config
  +0x130..+0x150: the zip's interval is 0.2-0.5, the swing's 0.1-0.35; was the swing config's for every rope), culled
  to the GTA camera's frustum as 0x2b4a4c0 does with a view (SplineSphereInFrustum on the knot model's bounds sphere)
  and to the fade distance; release dissolve Sat(+0x84c / release_time) as alpha. webdraw: no cap.
- Log: `log NAME` writes NAME_webs.csv, one row per drawn line per frame (rope, kind, slot, flags, points, ends,
  radius, dissolve, tube / knot / cone triangles, frame polys).
- tests/host/webdraw_host: swing, zip, two zips (first released and falling), slingshot (SlingshotLinesFire): each
  frame the lines built are the live ropes in order with their own ends, the tube reaches both ends, radius = +0x864,
  knots only in view, released lines dissolve.
- GTA webs1-20261005-161743 (jump_zips_perch, slingshot_perch): both zips' lines and both slingshot strands drawn;
  knotted strand visible. Cost: 35k polys/frame median, 58k max; frame time on web frames p50 16.7 / p90 21.8 ms vs
  16.9 ms without.

## 10-05 16:40 End cone hosted (ba44d7864)

- WebRopes::assets(look, world): the manager's loaded render assets as init 0xaaa5a0 has them: knot count
  (render block +0xa0 -> rope +0x8a0) and WebConeEndModel (splat asset loaded). Ropes with config splat_on (all hero
  configs) get a cone instance at the create (bind pose, base joint length -> +0x924) and run UpdateEndCone 0xab39a0:
  sweep r 0.1 for the impact, captured point/normal, four leg rays, the far end +0x8e4 frozen on the cone
  (EndConeFrame), so the polyline now ends on the cone as in MSM2. ConeCalls on the host: model frame/joints of the
  instance (EndConeJointFrame on the cone model's joint order), the host World's sweep/ray (map collision and
  vehicle boxes, answered at once; hits are not followed on moving entities), the traversal's global Xorshift128 for
  the spread draw (Ported rng_), impact effect and sounds not hosted, instance flags +0x5c 0 (only picks Freeze).
- webmesh skins the cone (inverse bind x posed joint x frame, skin batches as compute #770 reads them) from state 3.
  LOD0 is 31k triangles.
- webdraw_host: anchors on a wall World; every rope has its cone, drawn from state 3, settles (state 6) on the wall
  and the polyline ends on it within the cone length.

## Not hosted / limits

- Kind-7 ropes: HeroRopeAttachEvent (message type .data 0xba7f5f8, handler 0xaae010 registered in 0xaaa5a0, Create
  kind 7, update 0xaaea70). air_tricks f4542-4625 has one (slot 0, far end 4-5 m). The host does not send the event.
- Look: script polygons are unlit; the web is white at alpha 0.66 x (1 - dissolve), the web G-buffer program's albedo
  without MSM2's normal/parallax maps, refraction and lighting. Knots and cone at LOD0 (MSM2's model LOD choice is not
  ported). Strands (vf+0x90 children) are off as in every recorded rope.

## 10-05 17:20 GTA check and renders (12a7ddc74, cone culled to the view)

- Session webs3-20261005-165532 (jump_zips_perch, slingshot_perch, air_tricks_perch; air_tricks' run raised the
  0.01 m pre-hand-over travel check at 0.015 m after recording, as webs2 did, unrelated to webs). Per-line log:
  jump_zips r0 slot 1 + r1 slot 0 both drawn while both live, slingshot r0 slot 0 + r1 slot 1 both drawn, each with
  its cone once placed. Triangles per frame p50 48k / 41k, max 94k / 83k; GTA frame on web frames p50 18.1 / 17.7 ms,
  p90 24.4 / 24.7 ms (16.7 / 17.0 without; webs2 without the cone cull: p50 22.6 / 21.4).
- Renders (--diagnostic, root and msm2-harness STOP held aside only while rendering) and close-up pairs in
  data/scratch/claude-webs/out/ (README.txt). Viewed: the slingshot shows two strands to two splats; the second jump
  zip shoots while the first line falls; the host strand is thinner-looking and whiter than MSM2's lit grey-blue one
  (unlit script polygons).
