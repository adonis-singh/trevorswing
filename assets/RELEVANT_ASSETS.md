# MSM2 assets relevant to traversal

Game: Marvel's Spider-Man 2 PC v1.131.0.0 at `~/Games/MSM2`. All paths below are dag asset paths
(`python assets/list_assets.py` writes the full list, 420,966 named assets, to `data/msm2/asset_list.txt`).
Every output is in `data/msm2/` (gitignored). Python: `data/venv/bin/python`.

## Reproduce

```sh
P=data/venv/bin/python
$P assets/list_assets.py                 # asset_list.txt
$P assets/dump_configs.py                # data/msm2/configs/<path>.json, all 4544 configs
$P assets/core_configs.py                # data/msm2/configs/core/{swing,traversal,webzip,pointlaunch,camera,wallrun_wings}.txt
$P assets/extract_skeleton.py            # data/msm2/skeleton/*.json + renders/skeleton_*_bind.png
$P assets/survey_animclips.py peter      # decode check for every traversal clip (also: miles)
$P assets/extract_anims.py               # data/msm2/anim/<hero>/<category>/*.glb|npz, key JSON, renders/anim_*.png
$P assets/verify_glb.py peter data/msm2/anim/peter/swing/web_swing_rh_a_spiderman.glb   # Blender round trip
$P assets/dump_animsets.py               # animset classes -> clips, config alias resolution
$P assets/scan_swing_volumes.py          # data/msm2/attach/* (all SwingVolumes in the city)
$P assets/render_swing_volumes.py tile_l24 4   # renders/attach_tile_l24_{top,3d}.png
```

## Configs (traversal tuning)

Root: `configs/heroconfigshared/heroconfigshared.config` (SharedHeroConfig) references every traversal
config. Flattened dumps (`path = value  type  float bits`) are in `data/msm2/configs/core/`; the full typed
JSON of each config is in `data/msm2/configs/<path>.json`. Fields that are absent use the C++ default.

**Core swing tuning:** `configs/hero/hero_swingconfig.config` (HeroSwingConfig) and the swing setups it
selects: `hero_swingsetup_standard` (outdoor default), `_indoor`, `_openarena`, `_lowceiling`,
`_largeinterior`. Volumes select a setup through a HeroSwingSetupVolume.

| System | Configs |
|---|---|
| Swing | `configs/hero/hero_swingconfig`, `hero_swingsetup_{standard,indoor,openarena,lowceiling,largeinterior}`, `hero_swingcornerconfig`, `hero_swinganimconfig`, `configs/other/webline_rope_config`, perks `skill_perk_swing{loop,jumpboost,momentumboost_1,momentumboost_2}` |
| Traversal | `configs/herotraversalconfigsunsetoverdrive/herotraversalconfigsunsetoverdrive` (PointLaunchConfig, WebZip, jumps), `heromoverconfig_firsthero`, `hero_freerunconfig(_basemiles)`, `hero_uniqueheroconfig_*`, `hero_trickconfig_*`, `hero_slingshotconfig_standard` |
| Web zip | `hero_webzipsetup_{outdoor,indoor,ground,combat,swingfail}`, `hero_ziptoperchconfig`, `hero_ziptoperchsetup_standard`, `configs/other/ziptargethunter` |
| Point launch | PointLaunchConfig.StandardSetup in the traversal config; overrides `hero_pointlaunch_setup_indoor`, `hero_pointlaunchsetup_openwater` |
| Camera | `hero_swingcameraconfig(_indoor)`, `camera_swing_aimcontext`, `camera_swingfollowuser_follow`, `camera_heroswing_stick`, `camera_traversalairborne_follow`, `herofollowcamconfig`, `traversalcamerastickconfig` |
| Wall run, wings | `hero_wallrunconfig`, `hero_wallrunengage_swing`, `hero_wingsuitconfig`, `hero_wingsuitsetupstandard` |

Key values in `hero_swingsetup_standard` (units are m, m/s, m/s² and degrees):

- **Attach-point search:**
  - BroadSearchRadius 75, NarrowSearchRadius 62.
  - IdealLineLengthForward 29, IdealLineLengthTurn 26.
  - IdealAngleForward 32, IdealAngleTurn 32, IdealAngleFall 14, IdealAngleDive 20.
  - NearGroundDistance 14..24.
  - For comparison, HeroSwingConfig SearchParamsStandard uses radii 62/55 and line lengths 27/24.
- **Gravity during a swing:**
  - GravityFallInit −40, GravityFallHold −15, GravityFallTurn −38.
  - Rise gravity −2 to −8, depending on speed (RiseLowSpeed 20..50, RiseHighSpeed 18..44) and line length (28..55, scale 0.5).
- **Speed:**
  - TerminalVelocityHorz 24/27.25/40 (min/mid/max), TerminalVelocityPureMax 80.
  - InSpeedCarryover 0.83.
  - SpeedBoostTarget 10, SpeedBoostAccel 20.
  - FallSpeedThreshold 6/16/42.
- **Drag:**
  - DragBase: MaxSpeed 35, FallGravity −30, coefficients Full 8 / Zero 12 / Back 15.
  - Four momentum stages (momentum values 1, 5, 8, 9.5): MaxSpeed rises 37→65, FallGravity −30→−35, CoefFull falls 6→3.75.
- **Turning:** TurnSpeed 38..95, TurnGain −0.5..−0.58, TurnDamp −20.
- **Release:**
  - JumpBoost Low 8, Middle 20, High 24.
  - VertFloorJump 12/22/30.
  - Release gravity: jump 20/38/45, release 13/26.
  - JumpBoostXZ 1.5.
- **Momentum (HeroSwingConfig):**
  - MaxMomentum base 5→8, full 8.5→10.
  - Stages add TerminalVelocityHorzFloor 24/40/62/80 and LineLengthTweak 0/0.5/1/3.
  - SwingReleaseData.JumpList gives a boost for each release angle, from 70° to 165°. The best is 105° (boost 1.1); 165° gives −1.
- **Web zip (outdoor):** SpeedInMax 28, OutSpeedFloor 20, OutHeight 3..5, TimeToPeak 0.6..0.75, ReZipTime 0.66.
- **Point launch (standard, full stick):** ExitSpeed 26..45, InSpeed 24..38, boost window 0.25..0.55 s. Back-stick exits use JumpHeight 10 (+16 bonus) and TimeToPeak 0.7.

## Skeletons

| Hero | Model | Joints | Output |
|---|---|---|---|
| Peter | `characters\hero\hero_spiderman\hero_spiderman_body.model` | 233 | `data/msm2/skeleton/peter_spiderman.json` |
| Miles | `characters\hero\hero_spiderman_milesmorales\hero_spiderman_milesmorales.model` | 235 | `data/msm2/skeleton/miles_spiderman.json` |
| Base rig | `characters\hero\hero_spiderman_base\hero_spiderman_base.model` | 234 | `data/msm2/skeleton/spiderman_base_rig.json` |

Coordinates are Y-up and in meters. Rotations are quaternions in xyzw order. Matrices are row-vector. The
body root is `a_body`. Its children include `pelvis`, `spine`, `camera`, the foot motion joints
(`LF_foot_mJ`, `RT_foot_mJ`) and the web end points (`LF_webEnd`, `RT_webEnd`). The web attach and start
joints (`RT_webAttach`, `RT_webStart`, `RT_webShooter`) sit under each wrist or forearm. Other root-level
nodes are `cameraTarget`, `aimTarget`, the IK targets (`RT_wristIK`, `LF_footIK`, …), `sync`, `sync_2` and
`fx_root`. Joint name hashes are Insomniac CRC32; every joint was verified. The bind pose is an A-pose,
1.79 m tall (`renders/skeleton_*_bind.png`).

## Animation sets and clips

| Hero | Animset | Clips | Driver classes |
|---|---|---|---|
| Peter | `characters\hero\hma_master\spiderman_traversal.animset` | 1788 (1787 decode) | 895 |
| Miles | `characters\hero\hero_spiderman_milesmorales\miles_spiderman_traversal.animset` | 1772 (1771 decode) | 865 |

Clips live under `characters\hero\hero_spiderman\animations\traversal\` (Miles:
`...\hero_spiderman_milesmorales\animations\...`, and he also uses many Peter clips). All clips are 30 fps.
The exporter keeps the swing-related ones:

| Category | Peter | Miles | Examples |
|---|---|---|---|
| swing (main + blend poses) | 191 | 213 | `web_swing_rh_a`, `web_swing_fwd`, `web_swing_2rh_<000..180>_twist_<l/0/r>`, `_bend_<l/r>`, `web_swing_lean_2rh`, `web_swing_pitch_2rh`, `_wiggle` |
| swing_release | 17 | 27 | `web_swing_release_{low,mid,high}*` |
| swing_jump | 60 | 49 | `web_swing_jump_{low,mid,high}*` |
| swing_kick | 24 | 35 | `web_swing_kick_{rh,2rh,lh_spin,...}` |
| swing_intro | 58 | 108 | `web_swing_intro_{low,mid,high}_2rh_twist`, `web_swing_intro_flop_*` |
| reswing | 136 | 137 | `web_reswing_*` |
| corner_swing | 8 | 0 | `corner_swing_*` |
| web_zip | 41 | 119 | `web_zip_fwd`, `stand_webzip*`, `auto_webzip*` |
| point_launch | 80 | 95 | `webzip_tohandplant*`, `webzip_twist_tohandplant*`, `handplant_*`, `webzip_auto_ledge_launch*`, `web_tunnel*` |
| sling | 98 | 105 | `*_sling_*` (post-release sling intros) |
| landing | 14 | 14 | `air_toland`, `fastfall_toland`, `land_tocrouch` |

The config refers to these through animset driver classes. For example, `hero_swinganimconfig` has
MainAnim `Web_Swing_RH_A` and KickAnim `Web_Swing_Kick_RH_A`. `data/msm2/anim/config_anim_names.tsv`
resolves every alias to its class and clips, and `data/msm2/anim/<hero>/animset_classes.json` lists all
classes. `Web_Swing_RH_A` (127 nodes) blends `web_swing_rh_a` with 2RH pose clips over swing angle
000..180 × twist l/0/r and bend l/r, with lean and wiggle layers on top. Formats are described in
`assets/msm2lib/animclip.py` and `assets/msm2lib/animset.py`.

Root motion (clip section 0xE08AA35F) is decoded. `web_swing_rh_a` travels 60 m forward in 6 s along a
30 m radius semicircle (+Z forward). `web_zip_fwd` moves 34.7 m forward and 17.1 m down.
`webzip_tohandplant_fwd_short` moves 10 m in 0.33 s.

## Level markup (attach data)

See `assets/ATTACH_DATA.md`. Baked `SwingVolumes` (inner asset of `tile_*_ground.zone`, 116-byte
records) contains 100,280 volumes in the city, 13,913 of them in Midtown. Placed markup actors:
`vol_swingcornermarkup` (310 zones), `vol_swingundervolume` (74), `vol_heroswingsetupvolume` (18),
`vol_swinghintvolume_dynamic` (386), dynamic-height volumes (4) and `swingjumpboost` (1). LedgePaths
(0x4F904192) are in the ground zones.
