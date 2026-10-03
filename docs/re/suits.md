# MSM2 suit catalogue (PENDING Phase 2 row 13)

All from MSM2's configs as decoded by `assets/dump_configs.py` into `data/msm2/configs/<path>.values.json`.

## The menu

`configs/system/system_progression.config`, `SuitList.Suits`: the pause-menu suit list, 90 entries,
45 Peter (`kSpiderManPeter`) and 45 Miles (`kSpiderManMiles`). Per entry:

- `Name`, `DisplayName` (localization key, e.g. `SUIT_MILES_ANNIVERSARY_TITLE`), `Icon` (ui texture).
- `Item`: a `VanityLoadoutItemConfig` in `configs/inventory/inv_reward_loadout_*.config`.
- `VariantGroup` (58 entries): `Item` (`VanityVariantGroupItemConfig`), `Icon`, `Variants[]` with `Item` +
 `Icon`. 174 variants: 72 Peter, 102 Miles.
- Unlock data (`Costs`, `RequiredLevelIndex`, `MissionUnlocked`, `Hidden`, `Obscured`, ...): not needed,
 the engine offers every suit.

`ITSVSuits` is not a second menu: its 5 suit items are all in `SuitList`, and owning them unlocks its `RewardItem`
(`perk_Animate_on_twos`). 18 `SuitList` entries are `Hidden` until unlocked in the story; the catalogue keeps them.

Engine side: `msm2::LoadSuitCatalogue` (port/include/msm2/suits.h) reads `SuitList` from the install, and
`msm2::ResolveSuit(suit, variant)` gives the parts (PartType + model), the material overrides by slot and the parts'
traversal flags: `ForceBlackWebs` (3 suits, e.g. SUIT_BLACK), `ForceTentacleTraversal`, `WingsuitLook`.
`msm2::Localization` (msm2/localization.h) gives a `DisplayName`'s English text from
`localization/localization_all.localization` (first span; SUIT_ADVANCED_2_TITLE = "ADVANCED SUIT 2.0"); variants
have no name text, the menu shows their `Icon`. Icons are named as the source `.png` or as the `.texture`; the
built asset is always the `.texture` (`Suit::icon` holds that); tse::SuitMenu decodes mip 0 (BC7, BC1 or RGBA8) with
bcdec.h for SDL. All 264 decode in suit_menu_test. `msm2::SuitChoice` is the active hero and each hero's suit and variant;
`LoadSuitChoice`/`SaveSuitChoice` keep it in a text file between runs. Scripted `tse_game --suit-choice FILE` reads the same file without changing the live menu preference. Its selected hero must agree with an explicit `--hero`; the native catalogue validates suit and variant names. Game owns each selected suit's per-step current/prior part poses and cloth, and resets them on hero/suit changes. `native_parts.csv` records the actual part assets and matrix hashes; native default gravity frame hosting is checked;axis/wind actor message hosting remains pending.
Game now runs `HeroGravityInit` and `HeroGravityUpdate` with the traversal's actual
HeroTransitionManager+801 byte. The native default emits root-space joint `0x0b11bab9`
gravity `{-0,-9.8,-0}`; the bit1 world-mode transition and subsequent no-write edge are
preserved. The frame CSV records the actual optional command. Axis and wind actor
messages still require their native producers, so complete cloth controls remain unavailable.
`tse_play` uses a separate simulation frame counter while the suit menu pauses Game,
so closing it resumes the native timer at one1/60-second step. New hero entity/prior poses
initialize after the first native state frame has requested its own animation class;
the first presented frame of the new hero has its actual evaluated pose.
tests/assets/msm2_suits_test checks the counts above, resolves all 264 suit/variant looks, finds every suit's name
text and round-trips a choice.

Loadouts hold 2-4 parts: body actor (all 90), torso and arms (90), head actor (46), legs (43); 8 loadouts also carry
a VanityVariantItemConfig (their default material overrides). Unused here: `WindDragOverride` (cloth, row 14),
`RTPCList`, `WingsuitActor`.

## A suit

`VanityLoadoutItemConfig`: `ValidCharacters` (the hero), `DefaultLoadoutConfig`, `MasklessLoadoutConfig`,
`DamagedLoadoutConfig`, `DamagedMasklessLoadoutConfig` (most empty), `DefaultMaskModel`,
`DamagedMaskModel`, `DefaultIronArmsModel`/`DamagedIronArmsModel` (9 suits).

The loadout (`ItemLoadoutConfig` in `configs/masteritemloadoutlist/`) lists three parts:

- body `configs/VanityBodyType/VanityBody_SpiderMan.config` (Peter) or `VanityBody_MilesMorales.config`
 (Miles): `PartType kTypeBodyActor`, the hero's body actor (Peter `actors/HRM_BDY_firstHero/Hero_SpiderMan.actor`),
 `ShaderUpdater SkinShaderUpdaterPrius`.
- head `configs/VanityHED/*`: `kTypeHeadActor`, e.g. `actors/HMA_HED_base/HMA_HED_base.actor`.
- suit `configs/vanitytor1/*` (`VanityItemConfig`): `ModelList[].Model` (the suit mesh, e.g.
 `characters/hero/hero_spiderman_ffh_stealth/hero_spiderman_ffh_stealth.model`, optional
 `ModelInnerLayer`), `PartType` (`kTypeBareTorsoAndArms`), `ShaderUpdater`, `ConduitOverrideList`
 (suit audio conduit), `SwitchGroupList` (Wwise switch `SpiderHero_Vanity` = suit value).

## A colour variant

Variant group: an `ItemLoadoutConfig` listing `configs/equipment/equip_*_var<N>.config`. Each is a
`VanityVariantItemConfig` with `MaterialOverrides[]`: `MaterialMappingName` (the suit model's material
slot) -> `Material` (a `.material` asset). A variant is the base suit model with those slots swapped.

## For the engine

The menu reads `SuitList` from the install at run time, groups by `ValidCharacters`, shows the `DisplayName` text
and the icons, and persists `(hero, suit Name, variant Name)` per hero. Loading a suit = body actor + head actor + suit model
(+ mask model), then the variant's material overrides by slot name. The assets themselves come through
`msm2::assets` (row 8).
