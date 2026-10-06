# claude-wingsmodel: MSM2's web wings as a real GTA model on Trevor (2026-10-06)

User (verbatim): "can we get the exact same web wing model as msm?" (screenshot: Peter's wings are a see-through web
lattice, lit by the scene, forearm to armpit to waist; Trevor's were flat white solid triangles: DRAW_POLY is unlit and
showed no texture).

## 1. What MSM2 draws

- Mesh: characters/hero/hero_spiderman_webwings/hero_spiderman_webwings.model, Peter's look = the mesh with material
  hero_spiderman_webwings_advanced: 338 vertices, 528 triangles, 52 skin joints (pelvis, spine chain, the arm twist chains
  RT/LF_uparm_bind_1..5 and loarm_bind_1..5, RT/LF_wingsuit, latissimus, pelvis and buttock helpers), up to 12
  influences per vertex. In MSM2's bind the sheet runs from the forearm (x +-0.51) to the armpit (y 1.36) and the waist
  (y 0.91), 1-10 cm behind the spine line, below the arm bone (it hangs from the underside of the arm).
- UVs: the old webwings.py read the uv word as half floats; it is i16 x 2^k / 16384 (k = mesh record word 12 bits
  0-3 = 0; docs/re/webline-render.md vertex decode). With half floats the triangles sampled the wrong part of the
  texture (one reason the DRAW_POLY wings showed no lattice). Checked by drawing the mesh's UVs over the texture: the
  triangles now cover the web fan exactly.
- Material: an instance of required\materials\basic_normal_gloss.materialgraph with four textures (2048 x 2048, 9 mips,
  3 in the HD span, 6 in the SD part): _c colour (BC7 sRGB; rgb light grey with a web of strands; alpha: strands 255,
  the cells 166 in the middle to ~235-250 near the strands), _n normal (BC5), _g (BC1: r roughness, g specular), _m mask.
  Header flags +8 = 0x82892 (cc_dark_metal, an opaque basic_normal_gloss instance: 0x2810).
- How alpha is used (engine/tools/shaders/msm2_decompile.py on the graph): the G-buffer PS (program 20) never reads the
  colour alpha; the forward-lit PS (program 10) writes SV_Target.w = clamp(alpha_tex x TEXCOORD.w) and discards below
  |TEXCOORD.z| (the material's alpha reference, 0.5/255 when the header's 0x1c0 bits are set and +0x34 is 0,
  msm2_hero.cpp). So the wings are alpha blended with the colour texture's alpha, lit forward. In the reference frames
  (dev/wings_climb_d150 video, 13 s) the strands read white and the buildings show through the cells.
- The HD span's archives hold GDeflate blocks, which assets/msm2lib does not decode; new engine/tools/msm2_extract.cpp
  (tse_msm2_extract, msm2::assets::Archives::Extract) writes an asset span to a file.

## 2. The GTA model

gta/plugin/tools/webwings.py <gta_dir> data/gta/webwings writes, through ycdtool (new commands `toxml`, `fromxml`;
fromxml saves in Enhanced's gen9 layout, shaders by CodeWalker's ShadersGen9Conversion.xml):

- player_two_trevorswing/task_000_u.ydd: one drawable, shader ped_alpha (alpha blended, lit; render bucket 1).
  - Skeleton: the bone set of Trevor's uppr_001_u from mpheist's trevor_heist pack (pelvis, spine 0-3, clavicles, upper
    arms, forearms, hands, RB_*_ArmRoll, RB_*_ForeArmRoll, MH_*_Elbow, RB_*_ThighRoll; 22 bones), copied with its
    signature words; the vertices index it directly.
  - Positions: each vertex carried from MSM2's bind skeleton to Trevor's bind (inv_bind of player_two.yft, the ped
    drawables' vertex space: checked against uppr_001_u and hand_000_r, whose vertices sit on these bones) through bone
    segment frames (origin -> end, toward a reference joint), blended by the vertex's skin weights. Both skeletons have
    right = -x and the same handedness (asserted), so the frames do not mirror.
  - Skin: each MSM2 joint to one Trevor bone (spine by height fraction, uparm_bind_1/2 -> RB_*_ArmRoll, uparm and
    uparm_bind_3..5 -> UpperArm, loarm and loarm_bind_1/2 -> Forearm, loarm_bind_3..5 -> RB_*_ForeArmRoll,
    clavicle/scapula -> Clavicle, latissimus/wingsuit -> Spine2, upleg/buttocks -> RB_*_ThighRoll, pelvis helpers ->
    Pelvis), weights merged per bone, the 4 largest kept, bytes summing to 255. Used: 17 of the 22 bones.
  - Both sides: every triangle twice (both windings), each copy with its own normals (area-weighted, GTA front = +cross,
    checked on uppr_001_u: 2697 of 2698 triangles) and tangents. 676 vertices, 1056 triangles.
  - Textures: BumpSampler = MSM2's _n blocks unchanged (BC5, all 9 mips; GTA's ped normal maps are ATI2 = BC5 too);
    SpecSampler = from _g: rgb = g (MSM2's sqrt-encoded specular), alpha = 1 - sqrt(r) (gloss), 512^2 A8R8G8B8.
- player_two_trevorswing/task_diff_000_a_uni.ytd: MSM2's _c blocks unchanged (BC7, 2048^2, 9 mips, alpha included).
- player_two_trevorswing.ymt: CPedVariationInfo "trevorswing", one task (component 9) drawable, propMask 9 (as
  Trevor's alpha hair), one texture.
- player_two_trevorswing_shop.meta: ShopPedApparel pedName player_two, dlcName trevorswing, SCR_CHAR_TREVOR.

anim/pack.py puts them in the trevorswing DLC pack as mpheist does for trevor_heist: x64/models/cdimages/
trevorswing_peds.rpf (RPF_FILE) and common/data/player_two_trevorswing_shop.meta (SHOP_PED_APPAREL_META_FILE), both
enabled by the TREVORSWING_STARTUP change set.

Component: task (9). Trevor's outfit (data/engine/outfit_save.json) wears task 0, an empty drawable (one degenerate
quad); base task drawables are task_000..007, so the wings are drawable 8.

## 3. Plugin

- msm2host/wingsmodel.{h,cpp} WingsModel replaces WingsDrawer (wingsdraw.{h,cpp}, webwings.tww, the DRAW_POLY pieces):
  on the first tick it sees Trevor's ped it checks GTA lists 9 task drawables (else fatal) and calls
  SET_PED_PRELOAD_VARIATION_DATA(ped, 9, 8, 0) (never released); when the traversal's Output::wings turns on it saves the
  worn task drawable and wears 8, when it turns off (or the host exits) it puts the saved one back. Michael and Franklin
  have no wings drawable. Output::wings is the tracker's ported show/hide (0.3 s after the deploy; MSM2's exit delays).
- WebDrawer::draw lost its budget argument (the wings no longer share the DRAW_POLY budget).
- Session CSV: wings_tris, wings_x..z replaced by wings_drawable (Trevor's task drawable that frame).

## 4. GTA runs

Sessions (branch claude-wingsmodel, plugin fd5760bab; scripts in data/scratch/claude-wingsmodel: wings_check.py,
mb_glide.py = claude-wings2's Maze Bank script rebuilt from its log (in the air north of the Maze Bank roof at
(-75, -782, 327.5), RT enters, Y deploys, stick forward 180 frames, full back 6 s, play perks; `exit` adds a swing_exit)):

- wingsmodel1-20261006-161056 (gta5b): the game never reached the menus (RageOpenV log stops before the landing page,
  before the trevorswing pack's content is read at story load). Same pack booted on the next try.
- wingsmodel2-20261006-161656 (gta5b): GET_NUMBER_OF_PED_DRAWABLE_VARIATIONS(Trevor, 9) = 9: the pack's drawable is
  registered as task 8. wings_check: worn 0 -> 8, rendered (shots wings_*.png: the sheet between his arms and waist,
  the lattice with see-through cells). mb_glide: wings shown 15 frames (0.287 s) after the glide's first frame; the game
  then stopped answering 8.3 s into the glide (log ends at frame 4554 mid-glide, no hang dump, capture truncated).
  Not seen again in the three runs below (same build, same pad).
- wingsmodel3-20261006-162338 (gta5): mb_glide model_d180 (shown 17 frames = 0.284 s after the deploy, no crash) and
  sbs_host.py run wings_climb_d150_perch (shown 17 frames = 0.284 s after the deploy). Renders: <session>/
  sbs_wings_climb_d150_perch_diagnostic.mp4 (--to 688) and sbs_dive_pullup.mp4 (--from 340 --to 688).
- wingsmodel4-20261006-163231: RT held after the glide (meant as a swing out of it) did nothing at 250 m (no anchor):
  no hide tested there.
- wingsmodel5-20261006-163732: mb_glide hide_d180 exit: shown 18 frames after the deploy; swing_exit at frame 3801:
  task drawable back to 0 the same frame.

What the frames show (contact sheets looked at; zooms of GTA capture frames at 16.7-17.7 s of sbs_wings_climb_d150_perch.mkv):
- Trevor wears MSM2's mesh: the sheet from the upper arm/forearm to his side, MSM2's web texture with its alpha: the
  strands opaque, the cells see-through (sky and buildings show through), lit by GTA.
- Peter's strands read white because the camera sees the lit top of his wings (he is belly-down, back to the camera).
  Trevor is pitched head-down with his feet toward the camera through most of this glide (graph wingsuit_intro_fromair
  / wingsuit_fly / wingsuit_stall), so the camera sees the underside of his wings, which GTA shades: the strands read
  dark grey there. Lit side (wings_check, sun on the sheet): light grey.
- That glide pose is the class bake in data/anim/ycd (trevorswing@class0-4 rebuilt 15:58 today), not the wings; the
  wings-2 pose fix (580e7ffc5, Bend/Yaw_Bend 0) was described as level, belly-down; in these runs he is not.

- wingsmodel6-20261006-164417 (gta5, main a6f85132d = this branch merged): the delivered renders. mb_glide model_d180:
  shown 18 frames (0.299 s) after the deploy; pull at 3.05 s (z 269.4), low 242.2 at 3.98 s, peak 294.1 at 6.71 s: +51.9 m
  over the low, +24.7 m over the pull height (wings-2: +51.9 / +24.7). sbs wings_climb_d150_perch: shown 17 frames (0.258 s)
  after the deploy.

Videos and notes: Mac ~/Desktop/trevorswing-videos/wings-3/ (wings_climb_d150_perch, sbs_dive_pullup,
mazebank_DRAWPOLY_vs_MODEL (left wings2-after2 mb_after2_d180, right wingsmodel6 mb_model_d180), mazebank_MODEL_fullres,
wings_MSM2_vs_GTA_stills.png).

## Handoff / not done

- Trevor's glide pose in the current class bake: head-down, feet toward the camera, where Peter is level and belly-down
  (sbs_dive_pullup 6-11 s). It hides the wings' lit side in the side-by-side. Owner: whoever rebaked the classes at 15:58.
- The gta5b run that stopped answering mid-glide (wingsmodel2) did not repeat in 3 runs; if it does, the first suspect
  is the new drawable (gen9 ydd written by CodeWalker) and the next run should keep the game's crash output.
- Not done: MSM2's _m mask texture (no GTA ped shader slot), MSM2's wing joints RT/LF_wingsuit (Trevor has none: their
  vertices follow Spine2), the forward pass's TEXCOORD.w vertex opacity term (1 in the frames looked at, not checked).
- data/gta/tuning/webwings.tww (the DRAW_POLY file) deleted after the merge.
