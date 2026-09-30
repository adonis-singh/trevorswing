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
