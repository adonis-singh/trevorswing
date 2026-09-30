# MSM2 asset extraction log

Owner: asset extraction workstream. Code in `assets/`, outputs in `data/msm2/` (gitignored).
Python venv: `data/venv` (lz4, numpy, matplotlib, pygltflib). Community tools cloned to `data/tools/`
(ALERT, ALERT wiki, Overstrike, InsomniacToolbox); used as format references only.

## 2026-09-30

### Archive access (toc, DSAR, dag)
- `assets/msm2lib/core.py`: toc reader (magic 0x34E89035, uncompressed DAT1: 1,423,247 entries in 256
  spans, 225 archives), DSAR reader (block table + LZ4 blocks, type 3; no other block type seen so far),
  dag/dagstr reader (420,966 named assets). Asset id = CRC64 of the normalized path (lowercase, `/`),
  value `(crc >> 2) | 1<<63`, verified against the toc. The dag section 0x933C0D32 is not the asset id.
- An extracted asset = toc asset header (`u32 type magic, u8, u8 pairs, u16 extra, pairs*8 bytes`) +
  body read from the archive; for most types the body is a DAT1.
- Evidence: `python assets/list_assets.py` -> `dag names: 420966; not in toc: 0; toc entries: 1423247;
  unique toc ids without a dag name: 672323`. The unnamed ones are audio (`wem*`, `screenreaderwem*`),
  `userinterface`, `movie`, `animstrm`/`astrm_*` streams, some impostors; nothing traversal-related.
- Output: `data/msm2/asset_list.txt` (420,967 lines: path, type, asset id, archive@offset+size).

### Configs
- `assets/msm2lib/config.py`: i30 config (type magic 0x35F7AFA5) serialized-object parser (port of
  Overstrike `SerializedSection_I30`), sections type 0x4A128222, content 0xE501186F, refs 0x58B8558A.
- `python assets/dump_configs.py` -> `dumped 4544 configs` (all configs in the game parse, no unknown node
  types). Typed JSON keeps exact float32 bits.
- Found the root: `configs/heroconfigshared/heroconfigshared.config` (SharedHeroConfig) references every
  traversal config: SwingConfig, SwingAnimConfig, SwingCornerConfig, TraversalConfig
  (`HeroTraversalConfigSunsetOverdrive`, holds PointLaunchConfig, WebZip*, jump configs), camera configs.
- `python assets/core_configs.py` -> flattened per-system files in `data/msm2/configs/core/`
  (swing 2219 lines, traversal 2618, webzip 220, pointlaunch 65, camera 569, wallrun_wings 241).

### Skeleton
- `assets/msm2lib/model.py` (model magic 0x1B069A8A): joints 0x15DF9D3B (16-byte records, inline names,
  CRC32 name hash verified for every joint), local bind 0xDCC88A19 (scale, quat xyzw, translation),
  inverse bind 0x2C2CA205.
- `python assets/extract_skeleton.py` -> `peter_spiderman: 233 joints, bind*invbind max error 9.28e-07`,
  `miles_spiderman: 235 joints, 1.39e-06`, `spiderman_base_rig: 234 joints, 1.01e-06`.
- Renders: `data/msm2/renders/skeleton_{peter_spiderman,miles_spiderman,spiderman_base_rig}_bind.png`
  (A-pose, 1.79 m, Y up).

### Attach data (2026-09-30)
- `assets/msm2lib/zone.py`: zone inner assets (section 0x4D7BC1C7) and the baked `SwingVolumes` asset
  (kind 0xBDC5D54A, DAT1 type 0x08BEED8C): u32 count + 116-byte records (world 4x4, half extents, center,
  radius, u32 u0, 4 x u32 zero, u32 flags). Format in `assets/ATTACH_DATA.md`.
- `python assets/scan_swing_volumes.py` (4 s) -> `tiles_scanned 1797, tiles_with_volumes 1385,
  total_volumes 100280`, Midtown 13,913. Checks over all records: center == transform row 3 (max diff 0),
  radius == |half_extents| (max diff 3e-5), transform column 3 == (0,0,0,1), u1 always 0,
  99.84% orthonormal (158 skewed/degenerate prop records).
- Flags: SwingHintVolumePrius bool table in the exe (.rdata 0x86a80a0: AttachToBottom, AttachToInterior,
  ZFaceAttachOnly, DynamicMotion, CustomLineAttach). Values seen {0,1,2,3,16,17}; bit order inferred from
  the table, matches geometry (flags 1 on bridges/viaducts, 2 on 0.4 m facade panels with outward +Z, 16/17
  on tree markup). Needs confirmation in code by RE.
- `python assets/render_swing_volumes.py tile_i22 1` and `tile_l24 4` -> `data/msm2/renders/attach_tile_i22_{top,3d}.png`
  (2343 volumes), `attach_tile_l24_{top,3d}.png` (11,093 volumes, Midtown h20..p28), JSON samples in
  `data/msm2/attach/sample_*.json`. Visual check: city blocks, facade rings, Park Ave viaduct (flags 1), park trees.
- Placed markup actors located via dag dependencies (SwingCornerMarkup 310 zones, SwingUnderVolume 74,
  HeroSwingSetupVolume 18, dynamic SwingHintVolume 386); their instance transforms are not decoded yet.

### Animation clips (2026-09-30)
- `assets/msm2lib/animclip.py`: animclip (type magic 0x41DFFB44) decoder for the fixed-rate bit-packed codec,
  ported from the exe (init 0x28b6a50, base pose 0x28c5e70, frame decode 0x28c4100/0x28c4550/0x28c5340,
  time->frame 0x28b8c60). Decompiles from a private Ghidra project (`assets/decomp.sh`, data/msm2/ghidra).
- `python assets/survey_animclips.py peter` -> 1787 ok / 1 empty (2-joint web-wings clip, no body joints)
  of 1788 clips in `spiderman_traversal.animset`; `miles` -> 1771 ok / 1 empty of 1772. Check: decoded bone
  lengths vs model bind, median error per clip <= 0.00015 m on non-additive clips (tsv
  `data/msm2/anim/survey_<hero>.tsv`).
- `python assets/extract_anims.py` (16 s) -> Peter 727 swing-related clips, Miles 902, as .glb (skeleton +
  skin + animation at native 30 fps) and .npz under `data/msm2/anim/<hero>/<category>/`, index.tsv per
  hero, per-bone JSON for key clips in `data/msm2/anim/<hero>/key/`. Categories: swing, swing_release,
  swing_jump, swing_kick, swing_intro, reswing, corner_swing, web_zip, point_launch, sling, landing.
  Additive (flag 0x40) clips: Peter 147, Miles 150, marked `extras.additive`.
- `python assets/verify_glb.py peter <7 key .glb>` -> headless Blender 5.2.2 import, 233/233 bones, frame
  ranges equal clip frames (e.g. web_swing_rh_a 0..180 = 181 frames), max bone head difference vs numpy FK
  4.4e-05 m over 5 frames per clip; `miles` 3 clips, 235/235 bones, max 8.8e-06 m.
- Renders: `data/msm2/renders/anim_<hero>_<clip>.png` (6 frames, front and side views): web_swing_fwd,
  web_swing_rh_a, web_swing_release_mid, web_swing_jump_mid, web_swing_kick_rh, web_zip_fwd,
  webzip_tohandplant_fwd_short, handplant_kong_tocrouch_fwd_1m_land, air_toland (Peter); web_swing_rh_a,
  web_swing_release_mid, web_zip_fwd (Miles). Poses read correctly (arms up the web line in zip, body along
  the arc in swing).
- Not decoded: frame remap codec (flag 0x10000, not used by any traversal clip).
- Root motion: `AnimClip.root_motion()` ports 0x28b9150 (reader of clip section 0xE08AA35F, pointer at
  clip+0x68 set in 0x28b6a50; caller 0x28b7920). 0x7c-byte header (u8 packing, u8 track flags, u16 count,
  end transforms), then per frame 16 bytes: i16 quat xyzw * 2^-15, i16 translation * 2^-byte14, i8 scalar.
  All traversal clips use the 16-byte single-track variant; record count is 0 (in place), frame_count,
  or frame_count+1 for loop clips (asserted equal to the pose stream length in the export; no failures).
  Peter: 254 of 727 exported clips move. Authored travel (+Z forward, Y up): web_swing_rh_a 60 m forward
  in 6 s along an exact 30 m radius semicircle (web length 30 m, 180 deg), web_swing_fwd 60 m with an
  asymmetric arc, web_zip_fwd 34.7 m forward / 17.1 m down, web_swing_release_mid 27 m down in 2.67 s,
  web_swing_kick_rh 20.5 m in 0.57 s, webzip_tohandplant_fwd_short 10 m in 0.33 s, air_toland 2.77 m down.
  (Correction to the earlier note: clip joint order is not skeleton order; `a_body` carries the in-place
  body offset, 1.1-1.9 m high, and moves.)
- Exports now include root motion: .glb node `root_motion` (parent of the skeleton roots), npz
  `root_rot`/`root_trans`, JSON `root_motion`, index.tsv end displacement. `verify_glb.py` compares
  world-space heads: Peter 7 clips max 4.4e-05 m (root travel up to 60 m), Miles 3 clips max 9.2e-06 m.
  Renders gained a root path panel (e.g. `anim_peter_web_swing_rh_a_spiderman.png` shows the semicircle).

### Animsets: driver classes -> clips (2026-09-30)
- `assets/msm2lib/animset.py`: animset sections. Clip lookup 0xB79CF1D7 (24-byte entries: key, kind 0/0x8000
  = animclip by CRC64 asset id, kind 1 = class/group by CRC32 name), driver classes 0x66CA6C6F (80-byte
  records: CRC32(name), node count, blob size) + 0xA40B51D2 (blob offset, name offset) + blobs in
  0x73CEE17F (clip nodes are 104-byte records with the lookup key at +44; other node types not decoded).
  Checks: all 895 Peter class tags equal CRC32 of their name; blob sizes tile 0x73CEE17F exactly for Peter
  (Miles: one 208-byte gap).
- `python assets/dump_animsets.py` -> `peter: 895 classes, 2424 clip refs, 154 sub-class refs`, `miles: 865
  classes, 2664 clip refs, 222 sub-class refs`; `data/msm2/anim/<hero>/animset_classes.json`.
- Swing config aliases resolved (`data/msm2/anim/config_anim_names.tsv`): for Peter every MainAnim (44
  field/hero pairs total), KickAnim, IntroAnim and FlopAnim alias is a class. Example: `Web_Swing_RH_A`
  (127 nodes) = `web_swing_rh_a` + 2RH pose clips over angle 000/045/090/135/180 x twist l/0/r and bend
  l/r, plus lean and wiggle layers (37 clip refs); `Web_Swing_Kick_RH_A` = kick_rh + kick twist l/r +
  lean/pitch layers. LH classes reference the RH clips (mirrored). Unresolved: `AnimName` values (list
  labels such as A_1H, not classes) and 10 kick aliases missing from Miles' animset.

### Asset reference (2026-09-30)
- `assets/RELEVANT_ASSETS.md`: reproduce commands, traversal configs by system with the core swing tuning
  values, hero skeleton models, animsets and exported clip categories with counts, config alias ->
  driver class -> clip mapping, root motion, level markup summary (details in `assets/ATTACH_DATA.md`).

### Zone actor placement search (2026-09-30)
- Not solved. Findings, now in `assets/ATTACH_DATA.md`:
  - Zone loader `FUN_142e2cc10` (decompiled with `assets/decomp.sh 2e2cc10`).
  - `0x78684035` is the actor type table (size/12 entries: u64 ids then u32 name offsets; tile_i22 has
    96 types, `vol_swingcornermarkup` is index 52).
  - `0x06ABCAB2` walks exactly as 9,654 render records (models, lights, decals, and class 2/5 records).
  - The inner asset kind enum names were resolved from the exe (kSwingVolumes, kLedgePaths,
    kWallCrawlBlockerVolumes, ...).
  - No section of the ground zone holds actor world transforms in plain float form.
