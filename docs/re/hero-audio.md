# MSM2 hero audio data (PENDING Phase 2 row 11)

From `data/msm2/asset_list.txt`. Audio is Wwise: `.soundbank` assets (3019, in `d/soundbank`, with
per-language copies in `d/soundbank.<lang>`) and streamed media in `d/wem_a`, `d/wem_b`, `d/wem_c`
and `d/wem.us` (English voice). The exe-free bank readers, packed Vorbis/Opus decoders and
diagnostic Player are ported (`docs/re/wwise.md`). Native positioned mixing and gameplay
event/suit/voice lifecycle are still being connected; a decoded event is not runtime acceptance.

## Banks per hero (Peter = `spip`/`spiderpete`/`spid`, Miles = `spim`/`spidermiles`)

- Traversal: `chr_playable_traversal_spiderpete`, `_spidermiles`, `_shared`, `_wingsuit*`, `_symbiotevenom`.
- Foley: `chr_playable_foley_spidermiles`, `_shared` (Peter's foley is in `_shared` or the traversal bank;
 to confirm).
- Footsteps per suit: `chr_playable_vanity_foot_<suit>` (e.g. `spip_advanced`, `spip_tuxedo`,
 `spim_classic`); cloth per suit: `chr_playable_vanity_cloth_<suit>`. The suit picks them through its
 vanitytor1 config's `SwitchGroupList` (`SpiderHero_Vanity` = suit value) and `ConduitOverrideList`
 (docs/re/suits.md).
- Voice (efforts and lines): `spid_{2d,nv,scripted,cine,emergent}_vo` (Peter), `spim_*_vo` (Miles).
 Lip sync: `localization/spid/*.animclip` (7446) and `localization/spim/*` (6488), grouped by prefix
 (`spid_gp`, `_gen`, `_ow`, `_crime`, `_nv`, `_hero`, ...).

## Still to locate (exe)

Who posts the events: animation clip events (footsteps, efforts on jumps and landings), traversal code
(HeroTraversalTracker UpdateAudio 0xf33910 sets tracker audio fields), and the emergent-VO system that
chooses lines. The Wwise event IDs come from those call sites and from the clips' event tracks.
