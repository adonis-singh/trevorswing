# claude-wingslook: why Trevor's web wings did not look like Peter's (2026-10-06)

User (verbatim, with a side-by-side frame of ground/glide_pose_after_rebake_DIAGNOSTIC.mp4): "they clearly do not look
the same". Peter: see-through web lattice. Trevor: solid white sheets.

## 1. What drew on Trevor in that render

Not the wings model. claude-ground's session (data/scratch/claude-ground/glide, gta5) ran its branch's plugin, built
before the wings model merge: its CSV has the old columns wings_tris / wings_x..z, and wings_tris = 2700 on all 340
wings rows, i.e. WingsDrawer's DRAW_POLY triangles (flat, unlit, one colour per piece), deleted on main by
a6f85132d. claude-ground's own note says so ("This build has no web wings mesh on Trevor"). The solid white sheets are
those triangles.

The game dirs had the model: the task_000_u.ydd in ~/Games/GTAV and ~/Games/GTAVb (ycdtool toxml from
newmods/.../trevorswing_peds.rpf) is the ped_alpha drawable webwings.py writes; both dlc.rpf were identical.

## 2. The model next to Peter at the game's camera

Same side-by-side (sbs wings_climb_d150_perch, rows 340-688, camera 4.4-5.3 m) on main 6a4eca492 (session
data/scratch/claude-wingslook/before): the model shows MSM2's lattice, but the cells read as a light frosted veil
where Peter's show the facade through them.

Checked and ruled out, each with GTA test drawables (component 8 of player_two_trevorswing, a scratch-only pack in
my sessions; shots at the real glide camera and from above at 3 m):
- Format / sRGB: the same pixels as A8R8G8B8 render like the BC7 (GTA treats both the same; GTA's own ped diffuse are
  BC1_UNORM, ours BC7_UNORM). Pre-linearised RGB renders far too dark.
- Mips: MSM2's chain is copied; SD-only chains (512, 256, 128 top) and strand-preserving mips do not change the
  cell openness.
- Specular (specularIntensityMult 0 / 0.1), one-sided vs both windings: little difference at these distances.
- Vertex colour alpha: ped_alpha ignores it.
- UVs: a labelled UV test texture on the wings shows each quarter of the texture once, the right way round (no
  tiling, no flip); the lattice region of _c covers the sheet as in MSM2.
- Geometry: GTA linear-blend skinning of the glide clip (offline, from the class4 round-trip tracks) and top-down GTA
  shots put the sheet from the upper arm / forearm to the hip, as MSM2's mesh on Peter.
- MSM2's material: hero_spiderman_webwings_advanced (flags 0x82892: blended, alpha reference 0.5/255, opacity
  value 1.0) on basic_normal_gloss; the forward PS (program 10) outputs alpha = clamp(tex.a x TEXCOORD.w x fog term),
  TEXCOORD.w = the scene object's opacity x the material's 1.0.

What differs: opacity. The texture's alpha is 255 on the strands and 166-250 in the cells, so straight blending
(GTA) leaves the cells 65-98 % opaque. In the MSM2 reference (dev/wings_climb_d150 video) the cells show the facade
and Peter's strands are not opaque: the same strands over a light band (video 12.2 s, background ~155) and a dark band
(10.0 s, ~50) read ~185 and ~165, which solves (linear light, straight alpha) to an effective strand opacity of 0.6
(0.62; the h264 reference limits this to about +-0.1). So MSM2 draws the wings at about 0.6 opacity (the object
opacity term TEXCOORD.w; not traced to the code that sets it).

## 3. Fix (merged 22e6d2085)

gta/plugin/tools/webwings.py: task_diff_000_a_uni is MSM2's own _c mips from 1024^2 down (decoded with ImageMagick),
alpha times OPACITY = 0.6, written as A8R8G8B8 (8 mips, ytd 0.74 MB). The drawable, normal and spec maps are
unchanged (byte-identical ydd). data/gta/webwings regenerated from main HEAD 22e6d2085 at 21:05; boots install it
(GTAV 21:10, GTAVb 21:09).

## 4. Checks

Session data/scratch/claude-wingslook/after (gta5b, main 22e6d2085): sbs wings_climb_d150_perch, wings drawable 8
on rows 946-1284, render --diagnostic rows 340-688 (contact sheet looked at: perch, jump, swing, deploy, glide, pull-up;
diagnostic channels fail as on main). 1920x1080 gameplay-camera shots g_00..g_09 during the glide.
- crops at the render's scale (t = 2.5 / 3.5 / 4.0 s): DRAW_POLY solid white; model alpha 1.0 frosted lattice; after:
  lattice with the background visible through the cells.
- Still different: Peter's strands read whiter and thicker at this distance than Trevor's (MSM2's TAA / lighting).

Mac: ~/Desktop/trevorswing-videos/wings-4/ (wings_before_after_sbs.mp4, crops_sbs_scale.png, closeups_1920.png,
sbs_wings_climb_d150_perch_AFTER_DIAGNOSTIC.mp4, sbs_AFTER_contact_sheet.png, README.txt).
