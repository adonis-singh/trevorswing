# from /home/adityas/Projects/trevorswing/data/recordings/dev/gadgets-weap1
hook state_enter 3673ab0
  pre  vt     rcx 0x8
  pre  actor  rcx+0x10 0x8
  pre  data   rdx 0x28
hook hero_update f02130
  pre  actor  rcx+0x10 0x8
  pre  renderMaterialGlobals img+0xc144158 0x88
hook nav_hero f02130
  pre  xf     [[rcx+0x10]] 0x40
hook nav_cam 10665a0
  pre  cam    rcx+0x1c0 0x40
hook wt_upd fde4b0
  pre  c      rcx 0x150
  pre  xf     [[rcx+0x10]] 0x40
hook nav_cam2 999a50
  post cam    [[@rcx+0x10]] 0x80
hook p_WeaponWebShooter_0 1886790
  pre  regs
hook p_WeaponWebShooter_1 18865e0
  pre  regs
hook p_WeaponWebShooter_2 1886700
  pre  regs
hook p_WeaponWebShooter_3 1887170
  pre  regs
hook p_WeaponWebShooter_5 bf9cc0
  pre  regs
hook p_WeaponWebShooter_19 1886830
  pre  regs
hook p_WeaponWebShooter_22 1886870
  pre  regs
hook p_WeaponWebShooter_32 1886b80
  pre  regs
hook p_WeaponWebShooter_42 1886cf0
  pre  regs
hook p_WeaponWebShooter_43 1886dd0
  pre  regs
hook p_WeaponWebShooter_67 1887110
  pre  regs
hook p_WeaponWebShooter_68 1887140
  pre  regs
hook p_WeaponWebShooter_92 1886a60
  pre  regs
hook p_WeaponWebShooter_95 18872a0
  pre  regs
hook p_WeaponWebShooter_107 18871e0
  pre  regs
hook p_WeaponWebSnatch_0 1887c60
  pre  regs
hook p_WeaponWebSnatch_1 1887ab0
  pre  regs
hook p_WeaponWebSnatch_2 1887bd0
  pre  regs
hook p_WeaponWebSnatch_3 1887cf0
  pre  regs
hook p_WeaponWebSnatch_5 18882d0
  pre  regs
hook p_WeaponWebSnatch_19 1887d20
  pre  regs
hook p_WeaponWebSnatch_32 1887e30
  pre  regs
hook p_WeaponWebSnatch_95 18881b0
  pre  regs
hook p_WeaponWebSnatch_130 1888230
  pre  regs
hook p_WeaponSpiderRockets_0 187f000
  pre  regs
hook p_WeaponSpiderRockets_1 187ee50
  pre  regs
hook p_WeaponSpiderRockets_2 187ef70
  pre  regs
hook p_WeaponSpiderRockets_3 187f090
  pre  regs
hook p_WeaponSpiderRockets_5 187f6e0
  pre  regs
hook p_WeaponSpiderRockets_19 187f0c0
  pre  regs
hook p_WeaponSpiderRockets_32 187f230
  pre  regs
hook p_WeaponSpiderRockets_42 187f440
  pre  regs
hook p_WeaponSpiderRockets_67 187f1c0
  pre  regs
hook p_WeaponSpiderRockets_95 187f620
  pre  regs
hook p_WeaponSpiderRockets_130 187f6a0
  pre  regs
hook p_WeaponSonicBurst_0 187b810
  pre  regs
hook p_WeaponSonicBurst_1 187b660
  pre  regs
hook p_WeaponSonicBurst_2 187b780
  pre  regs
hook p_WeaponSonicBurst_3 187b940
  pre  regs
hook p_WeaponSonicBurst_5 187bf70
  pre  regs
hook p_WeaponSonicBurst_19 187b990
  pre  regs
hook p_WeaponSonicBurst_32 187bb00
  pre  regs
hook p_WeaponSonicBurst_67 187ba90
  pre  regs
hook p_WeaponSonicBurst_95 187be50
  pre  regs
hook p_WeaponSonicBurst_130 187bf30
  pre  regs
hook p_WeaponRicochetWeb_0 1878e70
  pre  regs
hook p_WeaponRicochetWeb_1 1878cb0
  pre  regs
hook p_WeaponRicochetWeb_2 1878de0
  pre  regs
hook p_WeaponRicochetWeb_5 1879100
  pre  regs
hook p_WeaponRicochetWeb_32 1878f00
  pre  regs
hook p_WeaponRicochetWeb_43 1879000
  pre  regs
hook p_WeaponRicochetWeb_95 1878f90
  pre  regs
hook p_ShotWebShooter_0 1691aa0
  pre  regs
hook p_ShotWebShooter_1 1691930
  pre  regs
hook p_ShotWebShooter_2 1691a20
  pre  regs
hook p_ShotWebShooter_3 1691d00
  pre  regs
hook p_ShotWebShooter_5 1682800
  pre  regs
hook p_ShotWebShooter_10 1691be0
  pre  regs
hook p_ShotWebShooter_26 1691c40
  pre  regs
hook p_ShotWebShooter_27 1691d40
  pre  regs
hook p_ShotWebShooter_29 16921c0
  pre  regs
hook p_ShotWebShooter_30 1692540
  pre  regs
hook p_ShotWebShooter_48 1692700
  pre  regs
hook p_ShotWebSnatch_0 16933d0
  pre  regs
hook p_ShotWebSnatch_1 1693260
  pre  regs
hook p_ShotWebSnatch_2 1693350
  pre  regs
hook p_ShotWebSnatch_5 16935e0
  pre  regs
hook p_ShotWebSnatch_49 1693500
  pre  regs
hook p_ShotSpiderRockets_0 168dc20
  pre  regs
hook p_ShotSpiderRockets_1 168dab0
  pre  regs
hook p_ShotSpiderRockets_2 168dba0
  pre  regs
hook p_ShotSpiderRockets_5 168dec0
  pre  regs
hook p_ShotSpiderRockets_10 168dcf0
  pre  regs
hook p_ShotSpiderRockets_49 168ddb0
  pre  regs
hook p_ShotSonicBurst_0 168a7f0
  pre  regs
hook p_ShotSonicBurst_1 168a680
  pre  regs
hook p_ShotSonicBurst_2 168a770
  pre  regs
hook p_ShotSonicBurst_5 168aa10
  pre  regs
hook p_ShotSonicBurst_49 168a930
  pre  regs
hook p_ShotRicochetWeb_0 1688510
  pre  regs
hook p_ShotRicochetWeb_1 16883a0
  pre  regs
hook p_ShotRicochetWeb_2 1688490
  pre  regs
hook p_ShotRicochetWeb_5 16888a0
  pre  regs
hook p_ShotRicochetWeb_27 16885c0
  pre  regs
hook p_ShotRicochetWeb_48 1688800
  pre  regs
hook p_ShotWebBlast_0 168f140
  pre  regs
hook p_ShotWebBlast_1 168efd0
  pre  regs
hook p_ShotWebBlast_2 168f0c0
  pre  regs
hook p_ShotWebBlast_5 168f440
  pre  regs
hook p_ShotWebBlast_27 168f1f0
  pre  regs
hook p_TentacleYankAbility_1 ffc860
  pre  regs
hook p_TentacleYankAbility_2 ffc8a0
  pre  regs
hook p_TentacleYankAbility_5 ffc900
  pre  regs
hook p_AntiVenomBombAbility_0 fed740
  pre  regs
hook p_AntiVenomBombAbility_1 fed6c0
  pre  regs
hook p_AntiVenomBombAbility_2 fed700
  pre  regs
hook p_AntiVenomBombAbility_5 fed780
  pre  regs
hook p_SymbioteStrikeAbility_0 ffa6c0
  pre  regs
hook p_SymbioteStrikeAbility_1 ffa640
  pre  regs
hook p_SymbioteStrikeAbility_2 ffa680
  pre  regs
hook p_SymbioteStrikeAbility_3 ffa6f0
  pre  regs
hook p_SymbioteStrikeAbility_5 ffa7a0
  pre  regs
hook p_SymbioteStrikeAbility_18 ffa730
  pre  regs
hook p_SpikeBallAbility_0 ff9d40
  pre  regs
hook p_SpikeBallAbility_1 ff9bd0
  pre  regs
hook p_SpikeBallAbility_2 ff9cc0
  pre  regs
hook p_SpikeBallAbility_3 ff9d80
  pre  regs
hook p_SpikeBallAbility_5 ffa210
  pre  regs
hook p_SpikeBallAbility_18 ff9fd0
  pre  regs
hook p_SlottedAbilityBase_0 ff9130
  pre  regs
hook p_SlottedAbilityBase_1 ff8fc0
  pre  regs
hook p_SlottedAbilityBase_2 ff90d0
  pre  regs
hook p_SlottedAbilityBase_5 fed670
  pre  regs
hook p_HeroWebShooterManager_0 115f340
  pre  regs
hook p_HeroWebShooterManager_3 115f3f0
  pre  regs
hook p_HeroWebShooterManager_5 115f450
  pre  regs
hook p_HeroSlottedAbilityManager_0 10ec0b0
  pre  regs
hook p_HeroSlottedAbilityManager_3 10ec2f0
  pre  regs
hook p_HeroSlottedAbilityManager_5 10ec340
  pre  regs
hook p_HeroSlottedAbilityManager_7 10ec270
  pre  regs
hook p_HeroSpiderAssaultManager_0 10f1690
  pre  regs
hook p_HeroSpiderAssaultManager_3 10f19a0
  pre  regs
hook p_HeroSpiderAssaultManager_5 10f1a10
  pre  regs
hook p_HeroSpiderAssaultManager_7 10f1900
  pre  regs
hook p_HeroSpiderAssaultManager_8 10f1950
  pre  regs
hook p_StatusEffectTrackerWebbed_0 16e5890
  pre  regs
hook p_StatusEffectTrackerWebbed_1 16e5620
  pre  regs
hook p_StatusEffectTrackerWebbed_2 16e5710
  pre  regs
hook p_StatusEffectTrackerWebbed_3 16e5d20
  pre  regs
hook p_StatusEffectTrackerWebbed_5 7d91d0
  pre  regs
hook p_StatusEffectTrackerWebbed_7 16e5c50
  pre  regs
hook p_StatusEffectTrackerWebbed_11 16e5d60
  pre  regs
hook p_StatusEffectTrackerWebbed_15 16e5790
  pre  regs
hook p_StatusEffectTrackerWebbed_16 16e6510
  pre  regs
hook p_StatusEffectTrackerWebbed_18 16e6a80
  pre  regs
hook p_StatusEffectTrackerWebbed_23 16e63a0
  pre  regs
hook p_StatusEffectWebbed_0 16c62c0
  pre  regs
hook p_StatusEffectWebbed_3 16c6660
  pre  regs
hook p_StatusEffectWebbed_5 16c67d0
  pre  regs
hook p_WebSnatch_0 bad210
  pre  regs
hook p_WebSnatch_1 bad0a0
  pre  regs
hook p_WebSnatch_2 bad190
  pre  regs
hook p_WebSnatch_3 bad610
  pre  regs
hook p_WebSnatch_5 bad6f0
  pre  regs
hook p_WebSnatch_7 bad490
  pre  regs
hook p_SpiderRocket_0 b59430
  pre  regs
hook p_SpiderRocket_1 b592c0
  pre  regs
hook p_SpiderRocket_2 b593b0
  pre  regs
hook p_SpiderRocket_3 b59700
  pre  regs
hook p_SpiderRocket_5 b59740
  pre  regs
hook p_SpiderRocket_7 b595e0
  pre  regs
hook p_SonicBurst_0 b52c10
  pre  regs
hook p_SonicBurst_1 b52aa0
  pre  regs
hook p_SonicBurst_2 b52b90
  pre  regs
hook p_SonicBurst_3 b52d90
  pre  regs
hook p_SonicBurst_5 b52dd0
  pre  regs
hook p_HeroStateWebLineFireLocal_5 128b0c0
  pre  regs
hook p_HeroStateWebLineFireLocal_10 1289f50
  pre  regs
hook p_HeroStateWebLineFireLocal_11 1289fe0
  pre  regs
hook p_HeroStateWebLineFireLocal_12 128a460
  pre  regs
hook p_HeroStateWebRushToMeleeLocal_5 1295580
  pre  regs
hook p_HeroStateWebRushToMeleeLocal_11 1294780
  pre  regs
hook p_HeroStateWebRushToMeleeLocal_12 1294950
  pre  regs
hook p_HeroStateWebRushToMeleeLocal_13 1294810
  pre  regs
hook p_HeroStateWebRushToMeleeLocal_19 1295220
  pre  regs
hook p_HeroStateWebRushToMeleeLocal_20 1295390
  pre  regs
hook p_HeroStateWebRushToMeleeLocal_21 1295420
  pre  regs
hook p_tm_req_weblinefire 1109e20
  pre  regs
hook p_tm_req_webrush 110a0c0
  pre  regs
hook p_tm_yank 110d4b0
  pre  regs
hook p_tm_4f8 11227d0
  pre  regs
hook p_yankdir 1460790
  pre  regs
hook p_abil_a 10f0310
  pre  regs
hook p_abil_b 10f0510
  pre  regs
hook p_heal 10f3a60
  pre  regs
hook p_dmg_pkt 10b87a0
  pre  regs
hook p_dmg_7ff0 10b7ff0
  pre  regs
hook p_tm_melee 1108c30
  pre  regs
hook p_yanktype 1460ac0
  pre  regs
hook p_tm_weblinefire 110c8a0
  pre  regs
  post regs
hook p_wlf_check 128a460
  pre  regs
  post regs
hook b_BotStateWebYank_0 3ee100
  pre  regs
hook b_BotStateWebYank_1 8a46a0
  pre  regs
hook b_BotStateWebYank_2 8a34f0
  pre  regs
hook b_BotStateWebYank_10 8a6580
  pre  regs
hook b_BotStateWebYank_12 8a6830
  pre  regs
hook b_BotStateWebStrike_0 492fd0
  pre  regs
hook b_BotStateWebStrike_2 89c180
  pre  regs
hook b_BotStateWebStrike_4 89d9c0
  pre  regs
hook b_BotStateWebStrike_29 89bd50
  pre  regs
hook b_BotStateWebStrike_30 89bd80
  pre  regs
hook b_BotStateWebYankAndThrow_0 4940b0
  pre  regs
hook b_BotStateWebYankAndThrow_1 8a9800
  pre  regs
hook b_BotStateWebYankAndThrow_2 8a89b0
  pre  regs
hook b_BotStateWebYankAndThrow_4 8a9740
  pre  regs
hook b_BotStateWebYankAndThrow_10 8aa3d0
  pre  regs
hook b_BotStateWebYankMarker_0 8a1e10
  pre  regs
hook b_BotStateWebYankMarker_5 8a2060
  pre  regs
hook b_StatusEffectTrackerWebbedFace_0 16e85e0
  pre  regs
hook b_StatusEffectTrackerWebbedFace_1 16e8420
  pre  regs
hook b_StatusEffectTrackerWebbedFace_2 16e8540
  pre  regs
hook b_StatusEffectTrackerWebbedFace_3 16e8700
  pre  regs
hook b_StatusEffectTrackerWebbedFace_5 16e8c20
  pre  regs
hook b_StatusEffectTrackerWebbedFace_7 16e86a0
  pre  regs
hook b_StatusEffectTrackerWebbedFace_11 16e8730
  pre  regs
hook b_StatusEffectTrackerWebbedFace_16 16e89d0
  pre  regs
hook b_StatusEffectTrackerWebbedFace_18 16e8be0
  pre  regs
hook b_StatusEffectWebbedFace_0 16c71a0
  pre  regs
hook b_StatusEffectWebbedFace_3 16c73c0
  pre  regs
hook b_StatusEffectWebbedFace_5 16c74c0
  pre  regs
hook b_BehaviorWebStrikeHeroPull_0 493850
  pre  regs
hook b_BehaviorWebStrikeHeroPull_1 5c6570
  pre  regs
hook b_BehaviorWebYankAttached_0 4ae6d0
  pre  regs
hook b_BehaviorWebYankAttached_1 5c6770
  pre  regs
hook b_BehaviorWebYankAttached_4 5c6930
  pre  regs
hook b_BehaviorYankedByGadget_0 4ae710
  pre  regs
hook b_BehaviorYankedByGadget_1 5ca9b0
  pre  regs
hook b_BehaviorYankedByGadget_4 5cab70
  pre  regs
hook w_tm_112d0b0 112d0b0
  pre  regs
hook w_tm_112d2d0 112d2d0
  pre  regs
hook w_tm_112d360 112d360
  pre  regs
hook w_fn_1134e30 1134e30
  pre  regs
hook w_fn_11377b0 11377b0
  pre  regs
hook w_fn_1137960 1137960
  pre  regs
hook w_fn_1137a10 1137a10
  pre  regs
hook w_fn_1138880 1138880
  pre  regs
hook w_fn_1138d30 1138d30
  pre  regs
hook w_fn_1153c50 1153c50
  pre  regs
hook w_fn_1156bc0 1156bc0
  pre  regs
hook w_HeroWeaponManager_0 115a030
  pre  regs
hook w_HeroWeaponManager_7 115a500
  pre  regs
hook w_HeroWeaponManager_3 115a580
  pre  regs
hook w_HeroWeaponManager_52 115a620
  pre  regs
hook w_HeroWeaponManager_46 115a650
  pre  regs
hook w_HeroWeaponManager_23 115a6f0
  pre  regs
hook w_HeroWeaponManager_24 115a760
  pre  regs
hook w_HeroWeaponManager_26 115a7e0
  pre  regs
hook w_HeroWeaponManager_25 115a910
  pre  regs
hook w_HeroWeaponManager_53 115a9a0
  pre  regs
hook w_HeroWeaponManager_28 115aa30
  pre  regs
hook w_HeroWeaponManager_33 115ab10
  pre  regs
hook w_HeroWeaponManager_35 115ab80
  pre  regs
hook w_HeroWeaponManager_54 115abd0
  pre  regs
hook w_HeroWeaponManager_37 115ac50
  pre  regs
hook w_HeroWeaponManager_42 115aca0
  pre  regs
hook w_HeroWeaponManager_39 115ad60
  pre  regs
hook w_HeroWeaponManager_40 115ae50
  pre  regs
hook w_HeroWeaponManager_5 115aea0
  pre  regs
hook w_fn_115bae0 115bae0
  pre  regs
hook w_fn_115bfe0 115bfe0
  pre  regs
hook w_fn_115c2d0 115c2d0
  pre  regs
hook w_fn_115c6e0 115c6e0
  pre  regs
hook w_fn_115c7c0 115c7c0
  pre  regs
hook w_fn_115cac0 115cac0
  pre  regs
hook w_fn_115cb20 115cb20
  pre  regs
hook w_fn_115cbe0 115cbe0
  pre  regs
hook w_fn_115d080 115d080
  pre  regs
hook w_HeroWeaponManagerLocal_0 115d1c0
  pre  regs
hook w_HeroWeaponManagerLocal_3 115d290
  pre  regs
hook w_HeroWeaponManagerLocal_42 115d2e0
  pre  regs
hook w_HeroWeaponManagerLocal_43 115d370
  pre  regs
hook w_HeroWeaponManagerLocal_52 115d3e0
  pre  regs
hook w_HeroWeaponManagerLocal_58 115d440
  pre  regs
hook w_HeroWeaponManagerLocal_59 115d4c0
  pre  regs
hook w_HeroWeaponManagerLocal_5 115d610
  pre  regs
hook w_fn_115db00 115db00
  pre  regs
hook w_fn_115dd50 115dd50
  pre  regs
hook w_fn_115dd90 115dd90
  pre  regs
hook w_fn_115de80 115de80
  pre  regs
hook w_fn_115df30 115df30
  pre  regs
hook w_fn_115dfb0 115dfb0
  pre  regs
hook w_fn_115e000 115e000
  pre  regs
hook w_fn_115e0a0 115e0a0
  pre  regs
hook w_fn_115e100 115e100
  pre  regs
hook w_fn_115e300 115e300
  pre  regs
hook w_HeroWeaponManagerRemote_0 115f180
  pre  regs
hook w_HeroWeaponManagerRemote_5 115f1b0
  pre  regs
hook w_HeroWebShooterManager_0 115f340
  pre  regs
hook w_HeroWebShooterManager_3 115f3f0
  pre  regs
hook w_HeroWebShooterManager_5 115f450
  pre  regs
hook w_fn_1162da0 1162da0
  pre  regs
hook w_fn_1162e40 1162e40
  pre  regs
hook w_HeroStateStationaryFire_10 119deb0
  pre  regs
hook w_HeroStateAirFire_19 119df40
  pre  regs
hook w_fn_119dfd0 119dfd0
  pre  regs
hook w_fn_119e0f0 119e0f0
  pre  regs
hook w_fn_119e950 119e950
  pre  regs
hook w_fn_119ed90 119ed90
  pre  regs
hook w_fn_119f2a0 119f2a0
  pre  regs
hook w_fn_11a0420 11a0420
  pre  regs
hook w_fn_11a1330 11a1330
  pre  regs
hook w_fn_11a1380 11a1380
  pre  regs
hook w_HeroStateAirFire_11 1221130
  pre  regs
hook w_HeroStateAirFire_13 12211e0
  pre  regs
hook w_HeroStateAirFire_5 1221280
  pre  regs
hook w_fn_12213b0 12213b0
  pre  regs
hook w_fn_12213e0 12213e0
  pre  regs
hook w_HeroStateAirFireLocal_10 1221660
  pre  regs
hook w_HeroStateAirFireLocal_11 1221690
  pre  regs
hook w_HeroStateAirFireLocal_13 1221800
  pre  regs
hook w_HeroStateAirFireLocal_12 1221990
  pre  regs
hook w_HeroStateAirFireLocal_56 1221a10
  pre  regs
hook w_HeroStateAirFireLocal_60 1221a60
  pre  regs
hook w_HeroStateAirFireLocal_57 1221c40
  pre  regs
hook w_HeroStateAirFireLocal_25 1221c70
  pre  regs
hook w_HeroStateAirFireLocal_27 1221cc0
  pre  regs
hook w_HeroStateAirFireLocal_26 1221d10
  pre  regs
hook w_HeroStateAirFireLocal_29 1221d50
  pre  regs
hook w_HeroStateAirFireLocal_5 1221d80
  pre  regs
hook w_fn_1222630 1222630
  pre  regs
hook w_HeroStateAirFireRemote_5 1222840
  pre  regs
hook w_fn_124bba0 124bba0
  pre  regs
hook w_fn_12d4a10 12d4a10
  pre  regs
hook w_fn_12db620 12db620
  pre  regs
hook w_HeroStateAirFire_15 12dc5e0
  pre  regs
hook w_fn_12dc930 12dc930
  pre  regs
hook w_HeroStateAirFire_26 12dcdd0
  pre  regs
hook w_HeroStateAirFire_29 12dce40
  pre  regs
hook w_HeroStateAirFire_33 12dda00
  pre  regs
hook w_HeroStateAirFire_34 12ddc80
  pre  regs
hook w_HeroStateAirFire_35 12dddb0
  pre  regs
hook w_HeroStateAirFire_36 12ddf90
  pre  regs
hook w_HeroStateAirFire_37 12de090
  pre  regs
hook w_HeroStateAirFire_42 12de550
  pre  regs
hook w_HeroStateAirFire_43 12de710
  pre  regs
hook w_HeroStateAirFire_47 12de780
  pre  regs
hook w_HeroStateAirFire_48 12de7f0
  pre  regs
hook w_fn_12dec80 12dec80
  pre  regs
hook w_fn_12ded50 12ded50
  pre  regs
hook w_fn_12deef0 12deef0
  pre  regs
hook w_fn_12dfb20 12dfb20
  pre  regs
hook w_HeroStateAirFire_21 12dfbc0
  pre  regs
hook w_fn_12e5f60 12e5f60
  pre  regs
hook w_fn_12e7c20 12e7c20
  pre  regs
hook w_fn_12e8050 12e8050
  pre  regs
hook w_fn_12e82d0 12e82d0
  pre  regs
hook w_fn_12e8950 12e8950
  pre  regs
hook w_HeroStateAirFireLocal_19 12e9910
  pre  regs
hook w_HeroStateAirFireLocal_20 12e99e0
  pre  regs
hook w_HeroStateAirFireLocal_21 12e9a80
  pre  regs
hook w_HeroStateAirFireLocal_22 12e9b10
  pre  regs
hook w_HeroStateAirFireLocal_24 12e9c30
  pre  regs
hook w_fn_12e9dc0 12e9dc0
  pre  regs
hook w_HeroStateAirFireLocal_28 12ea100
  pre  regs
hook w_fn_12ea620 12ea620
  pre  regs
hook w_HeroStateAirFireLocal_32 12ea7a0
  pre  regs
hook w_HeroStateAirFireLocal_33 12ea880
  pre  regs
hook w_HeroStateAirFireLocal_34 12ea910
  pre  regs
hook w_HeroStateAirFireLocal_35 12ea990
  pre  regs
hook w_HeroStateAirFireLocal_36 12eab40
  pre  regs
hook w_HeroStateAirFireLocal_37 12eabc0
  pre  regs
hook w_HeroStateAirFireLocal_39 12eac20
  pre  regs
hook w_HeroStateAirFireLocal_40 12eb0e0
  pre  regs
hook w_HeroStateAirFireLocal_41 12eb300
  pre  regs
hook w_HeroStateAirFireLocal_42 12ec610
  pre  regs
hook w_HeroStateAirFireLocal_43 12ec730
  pre  regs
hook w_HeroStateAirFireLocal_44 12ec760
  pre  regs
hook w_HeroStateAirFireLocal_45 12ed170
  pre  regs
hook w_HeroStateAirFireLocal_46 12ed210
  pre  regs
hook w_HeroStateAirFireLocal_48 12ed250
  pre  regs
hook w_HeroStateAirFireLocal_49 12ed340
  pre  regs
hook w_HeroStateAirFireLocal_50 12ed3b0
  pre  regs
hook w_HeroStateAirFireLocal_51 12ed460
  pre  regs
hook w_HeroStateAirFireLocal_53 12ed550
  pre  regs
hook w_fn_12ed990 12ed990
  pre  regs
hook w_fn_12ee4e0 12ee4e0
  pre  regs
hook w_HeroStateAirFireLocal_58 12ee9f0
  pre  regs
hook w_fn_12eea60 12eea60
  pre  regs
hook w_HeroStateAirFireLocal_61 12eee70
  pre  regs
hook w_HeroStateAirFireLocal_62 12ef300
  pre  regs
hook w_HeroStateAirFireLocal_69 12ef770
  pre  regs
hook w_fn_12efda0 12efda0
  pre  regs
hook w_HeroStateAirFireRemote_10 12f5030
  pre  regs
hook w_HeroStateAirFireRemote_11 12f5070
  pre  regs
hook w_HeroStateAirFireRemote_15 12f5140
  pre  regs
hook w_HeroStateAirFireRemote_20 12f52b0
  pre  regs
hook w_HeroStateAirFireRemote_16 12f53c0
  pre  regs
hook w_HeroStateAirFireRemote_17 12f56d0
  pre  regs
hook w_fn_1301d00 1301d00
  pre  regs
hook w_fn_1361be0 1361be0
  pre  regs
hook w_fn_1365e90 1365e90
  pre  regs
hook w_HeroStateStationaryFire_11 13710e0
  pre  regs
hook w_HeroStateStationaryFire_13 13715a0
  pre  regs
hook w_HeroStateStationaryFire_15 1371660
  pre  regs
hook w_HeroStateStationaryFire_5 1371770
  pre  regs
hook w_fn_1371950 1371950
  pre  regs
hook w_fn_1371980 1371980
  pre  regs
hook w_HeroStateStationaryFireLocal_10 1371ed0
  pre  regs
hook w_HeroStateStationaryFireLocal_13 1371f30
  pre  regs
hook w_HeroStateStationaryFireLocal_11 1371fb0
  pre  regs
hook w_HeroStateStationaryFireLocal_12 13720e0
  pre  regs
hook w_HeroStateStationaryFireLocal_5 13723c0
  pre  regs
hook w_HeroStateStationaryFireRemote_10 1372e60
  pre  regs
hook w_HeroStateStationaryFireRemote_11 1372ea0
  pre  regs
hook w_HeroStateStationaryFireRemote_5 1372f00
  pre  regs
hook w_fn_144c000 144c000
  pre  regs
hook w_fn_144d370 144d370
  pre  regs
hook w_fn_144d500 144d500
  pre  regs
hook w_fn_144da50 144da50
  pre  regs
hook w_fn_144e060 144e060
  pre  regs
hook w_fn_1451dc0 1451dc0
  pre  regs
hook w_fn_1451e00 1451e00
  pre  regs
hook w_fn_1453e20 1453e20
  pre  regs
hook w_fn_14544d0 14544d0
  pre  regs
hook w_fn_1454640 1454640
  pre  regs
hook w_fn_1456130 1456130
  pre  regs
hook w_fn_14563e0 14563e0
  pre  regs
hook w_fn_1456490 1456490
  pre  regs
hook w_fn_14568e0 14568e0
  pre  regs
hook w_fn_1457950 1457950
  pre  regs
hook w_fn_145a610 145a610
  pre  regs
hook w_fn_145d350 145d350
  pre  regs
hook w_fn_145d7f0 145d7f0
  pre  regs
hook w_fn_145dcf0 145dcf0
  pre  regs
hook w_fn_145e2e0 145e2e0
  pre  regs
hook w_fn_145e9d0 145e9d0
  pre  regs
hook w_HeroWeaponStateProcessor_5 146d3d0
  pre  regs
hook w_HeroWeaponStateCinematic_5 146d460
  pre  regs
hook w_HeroWeaponStateDriverLocal_5 146d4e0
  pre  regs
hook w_HeroWeaponStateCinematicLocal_12 146d560
  pre  regs
hook w_HeroWeaponStateCinematicLocal_5 146d5d0
  pre  regs
hook w_HeroWeaponStateDriverRemote_5 146d700
  pre  regs
hook w_HeroWeaponStateCinematicRemote_15 146d770
  pre  regs
hook w_HeroWeaponStateCinematicRemote_5 146d7a0
  pre  regs
hook w_HeroWeaponStateDriverLocal_10 146d8c0
  pre  regs
hook w_HeroWeaponStateDriverLocal_11 146d940
  pre  regs
hook w_fn_146da50 146da50
  pre  regs
hook w_fn_146daf0 146daf0
  pre  regs
hook w_fn_146dd50 146dd50
  pre  regs
hook w_fn_146e150 146e150
  pre  regs
hook w_fn_146e350 146e350
  pre  regs
hook w_HeroWeaponStateDriverRemote_10 146e630
  pre  regs
hook w_HeroWeaponStateDriverRemote_11 146e6b0
  pre  regs
hook w_HeroWeaponStateFiring_10 146e870
  pre  regs
hook w_HeroWeaponStateFiring_13 146ea70
  pre  regs
hook w_HeroWeaponStateFiring_11 146ec80
  pre  regs
hook w_HeroWeaponStateFiring_5 146efb0
  pre  regs
hook w_fn_146f0a0 146f0a0
  pre  regs
hook w_fn_146f0e0 146f0e0
  pre  regs
hook w_fn_146f1c0 146f1c0
  pre  regs
hook w_fn_146f2c0 146f2c0
  pre  regs
hook w_fn_146f300 146f300
  pre  regs
hook w_fn_146f340 146f340
  pre  regs
hook w_fn_146f3d0 146f3d0
  pre  regs
hook w_fn_146f590 146f590
  pre  regs
hook w_fn_146f8c0 146f8c0
  pre  regs
hook w_fn_146f900 146f900
  pre  regs
hook w_fn_14702a0 14702a0
  pre  regs
hook w_fn_1470990 1470990
  pre  regs
hook w_fn_1470e70 1470e70
  pre  regs
hook w_fn_14711f0 14711f0
  pre  regs
hook w_HeroWeaponStateFiringLocal_10 1471280
  pre  regs
hook w_HeroWeaponStateFiringLocal_13 14712b0
  pre  regs
hook w_HeroWeaponStateFiringLocal_11 14713b0
  pre  regs
hook w_HeroWeaponStateFiringLocal_12 1471710
  pre  regs
hook w_HeroWeaponStateFiringLocal_5 14719a0
  pre  regs
hook w_HeroWeaponStateIdleReady_11 1471cd0
  pre  regs
hook w_HeroWeaponStateIdleReady_13 1471e30
  pre  regs
hook w_HeroWeaponStateIdleReady_5 1471ed0
  pre  regs
hook w_fn_1471f10 1471f10
  pre  regs
hook w_HeroWeaponStateIdleReadyLocal_12 1472050
  pre  regs
hook w_HeroWeaponStateIdleReadyLocal_5 1472080
  pre  regs
hook w_HeroWeaponStateProcessor_10 1472140
  pre  regs
hook w_HeroWeaponStateProcessor_11 14721c0
  pre  regs
hook w_fn_14721f0 14721f0
  pre  regs
hook w_fn_14777b0 14777b0
  pre  regs
hook w_fn_14ad170 14ad170
  pre  regs
hook w_fn_14ada00 14ada00
  pre  regs
hook w_fn_14aded0 14aded0
  pre  regs
hook w_fn_14aeda0 14aeda0
  pre  regs
hook w_fn_14af200 14af200
  pre  regs
hook w_fn_14b1560 14b1560
  pre  regs
hook w_fn_14b1750 14b1750
  pre  regs
hook w_fn_14b1a00 14b1a00
  pre  regs
hook w_fn_14b1b00 14b1b00
  pre  regs
hook w_fn_14b1b50 14b1b50
  pre  regs
hook w_fn_14b4290 14b4290
  pre  regs
hook w_fn_14bd470 14bd470
  pre  regs
hook w_fn_14bd560 14bd560
  pre  regs
hook w_fn_14bd640 14bd640
  pre  regs
hook w_fn_14c31b0 14c31b0
  pre  regs
hook w_fn_158cf40 158cf40
  pre  regs
hook w_fn_15939b0 15939b0
  pre  regs
hook w_fn_159f8a0 159f8a0
  pre  regs
hook w_fn_15a00d0 15a00d0
  pre  regs
hook w_fn_15df600 15df600
  pre  regs
hook w_ShotModifierRicochet_1 163d720
  pre  regs
hook w_ShotModifierRicochet_2 163d760
  pre  regs
hook w_ShotModifierRicochet_0 163d7a0
  pre  regs
hook w_ShotModifierRicochet_7 163d830
  pre  regs
hook w_ShotModifierRicochet_5 163da10
  pre  regs
hook w_fn_1643ba0 1643ba0
  pre  regs
hook w_fn_1659680 1659680
  pre  regs
hook w_ShotMotionSonicBurst_18 1659700
  pre  regs
hook w_ShotMotionSonicBurst_53 1659850
  pre  regs
hook w_ShotMotionSonicBurst_65 165a190
  pre  regs
hook w_ShotMotionSonicBurst_35 165a3b0
  pre  regs
hook w_ShotMotionSonicBurst_1 1661a00
  pre  regs
hook w_ShotMotionSonicBurst_2 1661af0
  pre  regs
hook w_ShotMotionSonicBurst_0 1661b70
  pre  regs
hook w_ShotMotionSonicBurst_34 1661b90
  pre  regs
hook w_ShotMotionSonicBurst_5 1661ce0
  pre  regs
hook w_ShotMotionSpiderRocket_1 1662520
  pre  regs
hook w_ShotMotionSpiderRocket_2 1662610
  pre  regs
hook w_ShotMotionSpiderRocket_0 1662690
  pre  regs
hook w_ShotMotionSpiderRocket_18 16626f0
  pre  regs
hook w_ShotMotionSpiderRocket_53 1662790
  pre  regs
hook w_ShotMotionSpiderRocket_5 1662ac0
  pre  regs
hook w_ShotMotionSpiderRockets_1 1662b30
  pre  regs
hook w_ShotMotionSpiderRockets_2 1662c20
  pre  regs
hook w_ShotMotionSpiderRockets_0 1662ca0
  pre  regs
hook w_ShotMotionSpiderRockets_43 1662cc0
  pre  regs
hook w_ShotMotionSpiderRockets_5 1662de0
  pre  regs
hook w_ShotMotionWebShooter_1 16666d0
  pre  regs
hook w_ShotMotionWebShooter_2 16667c0
  pre  regs
hook w_ShotMotionWebShooter_0 1666840
  pre  regs
hook w_ShotMotionWebShooter_18 16668c0
  pre  regs
hook w_ShotMotionWebShooter_60 1666be0
  pre  regs
hook w_ShotMotionWebShooter_31 1666ea0
  pre  regs
hook w_ShotMotionWebShooter_27 16671e0
  pre  regs
hook w_ShotMotionWebShooter_51 16672f0
  pre  regs
hook w_ShotMotionWebSnatch_1 16677b0
  pre  regs
hook w_ShotMotionWebSnatch_2 16678a0
  pre  regs
hook w_ShotMotionWebSnatch_0 1667920
  pre  regs
hook w_ShotMotionWebSnatch_43 1667940
  pre  regs
hook w_ShotMotionWebSnatch_5 1667a60
  pre  regs
hook w_ShotWebShooter_5 1682800
  pre  regs
hook w_ShotRicochetWeb_1 16883a0
  pre  regs
hook w_ShotRicochetWeb_2 1688490
  pre  regs
hook w_ShotRicochetWeb_0 1688510
  pre  regs
hook w_ShotRicochetWeb_27 16885c0
  pre  regs
hook w_ShotRicochetWeb_48 1688800
  pre  regs
hook w_ShotRicochetWeb_5 16888a0
  pre  regs
hook w_ShotSonicBurst_1 168a680
  pre  regs
hook w_ShotSonicBurst_2 168a770
  pre  regs
hook w_ShotSonicBurst_0 168a7f0
  pre  regs
hook w_ShotSonicBurst_49 168a930
  pre  regs
hook w_ShotSonicBurst_5 168aa10
  pre  regs
hook w_fn_168aed0 168aed0
  pre  regs
hook w_ShotSonicBurst_27 168af10
  pre  regs
hook w_ShotSonicBurst_10 168b020
  pre  regs
hook w_ShotSonicBurst_48 168b070
  pre  regs
hook w_fn_168b5d0 168b5d0
  pre  regs
hook w_fn_168b6e0 168b6e0
  pre  regs
hook w_ShotSpiderRocket_1 168d740
  pre  regs
hook w_ShotSpiderRocket_2 168d830
  pre  regs
hook w_ShotSpiderRocket_0 168d8b0
  pre  regs
hook w_ShotSpiderRocket_7 168d8d0
  pre  regs
hook w_ShotSpiderRocket_48 168d9b0
  pre  regs
hook w_ShotSpiderRocket_5 168da50
  pre  regs
hook w_ShotSpiderRockets_1 168dab0
  pre  regs
hook w_ShotSpiderRockets_2 168dba0
  pre  regs
hook w_ShotSpiderRockets_0 168dc20
  pre  regs
hook w_ShotSpiderRockets_10 168dcf0
  pre  regs
hook w_ShotSpiderRockets_49 168ddb0
  pre  regs
hook w_ShotSpiderRockets_5 168dec0
  pre  regs
hook w_ShotWebShooter_1 1691930
  pre  regs
hook w_ShotWebShooter_2 1691a20
  pre  regs
hook w_ShotWebShooter_0 1691aa0
  pre  regs
hook w_ShotWebShooter_10 1691be0
  pre  regs
hook w_ShotWebShooter_26 1691c40
  pre  regs
hook w_ShotWebShooter_3 1691d00
  pre  regs
hook w_ShotWebShooter_27 1691d40
  pre  regs
hook w_ShotWebShooter_29 16921c0
  pre  regs
hook w_ShotWebShooter_30 1692540
  pre  regs
hook w_ShotWebShooter_48 1692700
  pre  regs
hook w_fn_1693060 1693060
  pre  regs
hook w_fn_1693150 1693150
  pre  regs
hook w_ShotWebSnatch_1 1693260
  pre  regs
hook w_ShotWebSnatch_2 1693350
  pre  regs
hook w_ShotWebSnatch_0 16933d0
  pre  regs
hook w_ShotWebSnatch_49 1693500
  pre  regs
hook w_ShotWebSnatch_5 16935e0
  pre  regs
hook w_fn_16aeca0 16aeca0
  pre  regs
hook w_fn_18571d0 18571d0
  pre  regs
hook w_WeaponRicochetWeb_3 18574b0
  pre  regs
hook w_WeaponWebShooter_10 1857570
  pre  regs
hook w_WeaponWebShooter_106 1857780
  pre  regs
hook w_WeaponRicochetWeb_67 1857940
  pre  regs
hook w_WeaponRicochetWeb_68 1857a00
  pre  regs
hook w_WeaponWebShooter_87 1857a80
  pre  regs
hook w_WeaponWebShooter_12 1857af0
  pre  regs
hook w_WeaponRicochetWeb_19 1857b50
  pre  regs
hook w_WeaponRicochetWeb_74 1857be0
  pre  regs
hook w_WeaponWebShooter_50 1857c40
  pre  regs
hook w_WeaponWebShooter_53 1857cd0
  pre  regs
hook w_WeaponWebShooter_49 1857d10
  pre  regs
hook w_WeaponWebShooter_51 1857db0
  pre  regs
hook w_WeaponWebShooter_52 1857e30
  pre  regs
hook w_WeaponRicochetWeb_112 1857e60
  pre  regs
hook w_WeaponWebShooter_118 1857fb0
  pre  regs
hook w_WeaponWebShooter_119 1857fe0
  pre  regs
hook w_WeaponWebShooter_65 1858010
  pre  regs
hook w_WeaponWebShooter_21 1858060
  pre  regs
hook w_WeaponWebShooter_33 1858460
  pre  regs
hook w_WeaponRicochetWeb_42 1858740
  pre  regs
hook w_WeaponRicochetWeb_130 1858890
  pre  regs
hook w_WeaponWebShooter_131 1858a20
  pre  regs
hook w_WeaponWebShooter_102 1858f20
  pre  regs
hook w_WeaponWebShooter_103 1858fb0
  pre  regs
hook w_WeaponWebShooter_104 18591c0
  pre  regs
hook w_WeaponWebShooter_100 18593a0
  pre  regs
hook w_WeaponSonicBurst_43 1859500
  pre  regs
hook w_WeaponWebShooter_89 1859800
  pre  regs
hook w_WeaponRicochetWeb_92 1859a30
  pre  regs
hook w_WeaponWebShooter_138 1859c80
  pre  regs
hook w_WeaponWebShooter_139 1859ce0
  pre  regs
hook w_WeaponWebShooter_140 1859d40
  pre  regs
hook w_WeaponWebShooter_141 1859da0
  pre  regs
hook w_WeaponWebShooter_142 1859e30
  pre  regs
hook w_WeaponWebShooter_85 1859ed0
  pre  regs
hook w_WeaponWebShooter_101 1859f30
  pre  regs
hook w_fn_185a460 185a460
  pre  regs
hook w_fn_185a720 185a720
  pre  regs
hook w_fn_185a8c0 185a8c0
  pre  regs
hook w_fn_185a9b0 185a9b0
  pre  regs
hook w_fn_185aa00 185aa00
  pre  regs
hook w_fn_185abd0 185abd0
  pre  regs
hook w_fn_185acc0 185acc0
  pre  regs
hook w_fn_185b050 185b050
  pre  regs
hook w_fn_185b550 185b550
  pre  regs
hook w_fn_185b670 185b670
  pre  regs
hook w_fn_185ba10 185ba10
  pre  regs
hook w_fn_185c2a0 185c2a0
  pre  regs
hook w_fn_1860810 1860810
  pre  regs
hook w_fn_1862dd0 1862dd0
  pre  regs
hook w_GadgetItemAmmoManager_1 1865320
  pre  regs
hook w_GadgetItemAmmoManager_2 1865430
  pre  regs
hook w_GadgetItemAmmoManager_0 1865490
  pre  regs
hook w_GadgetItemAmmoManager_7 1865750
  pre  regs
hook w_GadgetItemAmmoManager_3 18659e0
  pre  regs
hook w_GadgetItemAmmoManager_5 1865ab0
  pre  regs
hook w_GadgetItemAmmoManagerPrius_13 1866040
  pre  regs
hook w_fn_1866150 1866150
  pre  regs
hook w_fn_1866450 1866450
  pre  regs
hook w_fn_1866720 1866720
  pre  regs
hook w_fn_1866940 1866940
  pre  regs
hook w_fn_1866cd0 1866cd0
  pre  regs
hook w_fn_18672b0 18672b0
  pre  regs
hook w_GadgetItemComponentAmmo_1 1867860
  pre  regs
hook w_GadgetItemComponentAmmo_2 1867950
  pre  regs
hook w_GadgetItemComponentAmmo_7 18679d0
  pre  regs
hook w_GadgetItemComponentAmmo_15 1867a80
  pre  regs
hook w_GadgetItemComponentAmmo_10 1867ab0
  pre  regs
hook w_GadgetItemComponentAmmo_11 1867ba0
  pre  regs
hook w_GadgetItemComponentAmmo_5 1867c80
  pre  regs
hook w_fn_18680b0 18680b0
  pre  regs
hook w_GadgetItemComponentAmmo_20 1868460
  pre  regs
hook w_WeaponRicochetWeb_1 1878cb0
  pre  regs
hook w_WeaponRicochetWeb_2 1878de0
  pre  regs
hook w_WeaponRicochetWeb_0 1878e70
  pre  regs
hook w_WeaponRicochetWeb_32 1878f00
  pre  regs
hook w_WeaponRicochetWeb_95 1878f90
  pre  regs
hook w_WeaponRicochetWeb_43 1879000
  pre  regs
hook w_WeaponRicochetWeb_5 1879100
  pre  regs
hook w_WeaponRicochetWebPrius_13 1879480
  pre  regs
hook w_WeaponSonicBurst_1 187b660
  pre  regs
hook w_WeaponSonicBurst_2 187b780
  pre  regs
hook w_WeaponSonicBurst_0 187b810
  pre  regs
hook w_WeaponSonicBurst_3 187b940
  pre  regs
hook w_WeaponSonicBurst_19 187b990
  pre  regs
hook w_WeaponSonicBurst_67 187ba90
  pre  regs
hook w_WeaponSonicBurst_32 187bb00
  pre  regs
hook w_WeaponSonicBurst_95 187be50
  pre  regs
hook w_WeaponSonicBurst_130 187bf30
  pre  regs
hook w_WeaponSonicBurst_5 187bf70
  pre  regs
hook w_WeaponSpiderRockets_1 187ee50
  pre  regs
hook w_WeaponSpiderRockets_2 187ef70
  pre  regs
hook w_WeaponSpiderRockets_0 187f000
  pre  regs
hook w_WeaponSpiderRockets_3 187f090
  pre  regs
hook w_WeaponSpiderRockets_19 187f0c0
  pre  regs
hook w_WeaponSpiderRockets_67 187f1c0
  pre  regs
hook w_WeaponSpiderRockets_32 187f230
  pre  regs
hook w_WeaponSpiderRockets_42 187f440
  pre  regs
hook w_WeaponSpiderRockets_95 187f620
  pre  regs
hook w_WeaponSpiderRockets_130 187f6a0
  pre  regs
hook w_WeaponSpiderRockets_5 187f6e0
  pre  regs
hook w_WeaponSpiderRocketsPrius_13 187fa40
  pre  regs
hook w_WeaponWebShooter_1 18865e0
  pre  regs
hook w_WeaponWebShooter_2 1886700
  pre  regs
hook w_WeaponWebShooter_0 1886790
  pre  regs
hook w_WeaponWebShooter_19 1886830
  pre  regs
hook w_WeaponWebShooter_22 1886870
  pre  regs
hook w_WeaponWebShooter_92 1886a60
  pre  regs
hook w_WeaponWebShooter_32 1886b80
  pre  regs
hook w_WeaponWebShooter_42 1886cf0
  pre  regs
hook w_WeaponWebShooter_43 1886dd0
  pre  regs
hook w_WeaponWebShooter_67 1887110
  pre  regs
hook w_WeaponWebShooter_68 1887140
  pre  regs
hook w_WeaponWebShooter_3 1887170
  pre  regs
hook w_WeaponWebShooter_107 18871e0
  pre  regs
hook w_WeaponWebShooter_95 18872a0
  pre  regs
hook w_fn_18878f0 18878f0
  pre  regs
hook w_WeaponWebSnatch_1 1887ab0
  pre  regs
hook w_WeaponWebSnatch_2 1887bd0
  pre  regs
hook w_WeaponWebSnatch_0 1887c60
  pre  regs
hook w_WeaponWebSnatch_3 1887cf0
  pre  regs
hook w_WeaponWebSnatch_19 1887d20
  pre  regs
hook w_WeaponWebSnatch_32 1887e30
  pre  regs
hook w_WeaponWebSnatch_95 18881b0
  pre  regs
hook w_WeaponWebSnatch_130 1888230
  pre  regs
hook w_WeaponWebSnatch_5 18882d0
  pre  regs
hook w_fn_18965e0 18965e0
  pre  regs
hook w_HeroWeaponManager_36 1896740
  pre  regs
hook w_HeroWeaponManager_48 1896c60
  pre  regs
hook w_fn_1896da0 1896da0
  pre  regs
hook w_fn_1896e70 1896e70
  pre  regs
hook w_fn_1898280 1898280
  pre  regs
hook w_fn_18989e0 18989e0
  pre  regs
hook w_fn_18992d0 18992d0
  pre  regs
hook w_fn_18eb820 18eb820
  pre  regs
hook w_fn_3603cd0 3603cd0
  pre  regs
hook w_fn_3607080 3607080
  pre  regs
hook w_ShotSonicBurst_3 36070f0
  pre  regs
hook w_ShotSpiderRocket_10 3607130
  pre  regs
hook w_ShotWebShooter_47 3607480
  pre  regs
hook w_ShotWebShooter_13 36074f0
  pre  regs
hook w_ShotSpiderRocket_27 36076c0
  pre  regs
hook w_ShotBase_1 360dd00
  pre  regs
hook w_ShotBase_2 360ddf0
  pre  regs
hook w_ShotBase_0 360de70
  pre  regs
hook w_ShotBase_3 360e2c0
  pre  regs
hook w_ShotBase_8 360e350
  pre  regs
hook w_ShotBase_10 360e470
  pre  regs
hook w_ShotBase_11 360e940
  pre  regs
hook w_ShotBase_12 360e9c0
  pre  regs
hook w_ShotBase_13 360ea70
  pre  regs
hook w_ShotBase_26 360eaf0
  pre  regs
hook w_ShotBase_27 360ec60
  pre  regs
hook w_ShotBase_29 360ed40
  pre  regs
hook w_ShotBase_28 360ee00
  pre  regs
hook w_ShotBase_30 360f540
  pre  regs
hook w_ShotBase_32 360f860
  pre  regs
hook w_ShotBase_38 360fa20
  pre  regs
hook w_fn_360ff80 360ff80
  pre  regs
hook w_fn_3610050 3610050
  pre  regs
hook w_fn_3610b00 3610b00
  pre  regs
hook w_fn_3610e50 3610e50
  pre  regs
hook w_fn_3611010 3611010
  pre  regs
hook w_fn_3611180 3611180
  pre  regs
hook w_fn_3615150 3615150
  pre  regs
hook w_ShotWebShooter_7 3615190
  pre  regs
hook w_ShotWebShooter_8 36151b0
  pre  regs
hook w_fn_36151d0 36151d0
  pre  regs
hook w_fn_36152c0 36152c0
  pre  regs
hook w_ShotWebShooter_15 3615380
  pre  regs
hook w_ShotWebShooter_46 36153e0
  pre  regs
hook w_fn_3616030 3616030
  pre  regs
hook w_fn_36193f0 36193f0
  pre  regs
hook w_fn_3619610 3619610
  pre  regs
hook w_ShotMotionWebShooter_40 3619650
  pre  regs
hook w_ShotMotionWebShooter_41 36199d0
  pre  regs
hook w_ShotMotionWebShooter_42 3619b20
  pre  regs
hook w_ShotMotionWebShooter_43 3619e90
  pre  regs
hook w_fn_3619fd0 3619fd0
  pre  regs
hook w_ShotMotionWebShooter_46 361a0a0
  pre  regs
hook w_ShotMotionWebShooter_47 361a5f0
  pre  regs
hook w_ShotMotionWebShooter_48 361a970
  pre  regs
hook w_ShotMotionWebShooter_49 361aa00
  pre  regs
hook w_fn_361ab50 361ab50
  pre  regs
hook w_ShotMotionWebShooter_21 361b110
  pre  regs
hook w_ShotMotionWebShooter_25 361b2f0
  pre  regs
hook w_ShotMotionWebShooter_26 361b390
  pre  regs
hook w_ShotMotionWebShooter_50 361b490
  pre  regs
hook w_fn_361b510 361b510
  pre  regs
hook w_ShotMotionWebShooter_52 361b690
  pre  regs
hook w_ShotMotionWebShooter_30 361b880
  pre  regs
hook w_ShotMotionWebShooter_24 361ba60
  pre  regs
hook w_fn_361c470 361c470
  pre  regs
hook w_fn_361c5a0 361c5a0
  pre  regs
hook w_fn_361cad0 361cad0
  pre  regs
hook w_fn_361f000 361f000
  pre  regs
hook w_ShotMotionSonicBurst_3 361f190
  pre  regs
hook w_ShotMotionSonicBurst_24 361f210
  pre  regs
hook w_ShotMotionSonicBurst_51 361f400
  pre  regs
hook w_ShotMotionSonicBurst_52 361fae0
  pre  regs
hook w_ShotMotionSonicBurst_41 361fe30
  pre  regs
hook w_ShotMotionSonicBurst_42 361fe70
  pre  regs
hook w_ShotMotionSonicBurst_47 3620080
  pre  regs
hook w_fn_3620180 3620180
  pre  regs
hook w_ShotMotionSonicBurst_59 3620610
  pre  regs
hook w_ShotMotionSonicBurst_40 3620960
  pre  regs
hook w_ShotMotionSonicBurst_64 3620c50
  pre  regs
hook w_fn_3621820 3621820
  pre  regs
hook w_fn_3621af0 3621af0
  pre  regs
hook w_fn_3623610 3623610
  pre  regs
hook w_ShotMotionWebShooter_7 36238a0
  pre  regs
hook w_ShotMotionWebShooter_20 3623ad0
  pre  regs
hook w_ShotMotionSpiderRocket_60 3623c80
  pre  regs
hook w_ShotMotionWebShooter_61 36240a0
  pre  regs
hook w_fn_36242c0 36242c0
  pre  regs
hook w_ShotMotionSpiderRocket_51 36248b0
  pre  regs
hook w_ShotMotionWebShooter_53 3624b50
  pre  regs
hook w_ShotMotionWebShooter_35 3625420
  pre  regs
hook w_ShotMotionBase_0 36281d0
  pre  regs
hook w_ShotMotionBase_7 36284d0
  pre  regs
hook w_ShotMotionBase_6 3628510
  pre  regs
hook w_ShotMotionBase_18 3628550
  pre  regs
hook w_ShotMotionBase_20 3628680
  pre  regs
hook w_ShotMotionBase_23 3628740
  pre  regs
hook w_ShotMotionBase_26 3628810
  pre  regs
hook w_ShotMotionBase_28 3628920
  pre  regs
hook w_ShotMotionBase_29 3628a00
  pre  regs
hook w_ShotMotionBase_30 3628f60
  pre  regs
hook w_ShotMotionBase_32 3629420
  pre  regs
hook w_ShotMotionBase_34 3629490
  pre  regs
hook w_ShotMotionBase_33 3629e60
  pre  regs
hook w_ShotMotionBase_35 362a4b0
  pre  regs
hook w_fn_362a770 362a770
  pre  regs
hook w_fn_362abe0 362abe0
  pre  regs
hook w_fn_362ac20 362ac20
  pre  regs
hook w_fn_362ad10 362ad10
  pre  regs
hook w_fn_362c780 362c780
  pre  regs
hook w_ShotMotionWebShooter_3 362c7e0
  pre  regs
hook w_fn_362c820 362c820
  pre  regs
hook w_ShotMotionWebShooter_58 362cbe0
  pre  regs
hook w_fn_362d4f0 362d4f0
  pre  regs
hook w_fn_362d610 362d610
  pre  regs
hook w_fn_364af00 364af00
  pre  regs
hook w_fn_364b0c0 364b0c0
  pre  regs
hook w_fn_364b230 364b230
  pre  regs
hook w_fn_364b440 364b440
  pre  regs
hook w_fn_364b750 364b750
  pre  regs
hook w_fn_3672fe0 3672fe0
  pre  regs
hook w_fn_36735f0 36735f0
  pre  regs
hook w_HeroStateAirFire_0 3673a50
  pre  regs
hook w_fn_3673d20 3673d20
  pre  regs
hook w_fn_3673d70 3673d70
  pre  regs
hook w_fn_3673dc0 3673dc0
  pre  regs
hook w_fn_3674210 3674210
  pre  regs
hook w_fn_36742d0 36742d0
  pre  regs
hook w_fn_3674340 3674340
  pre  regs
hook w_fn_3674460 3674460
  pre  regs
hook w_fn_36744c0 36744c0
  pre  regs
hook w_fn_36745c0 36745c0
  pre  regs
hook w_fn_3674ba0 3674ba0
  pre  regs
hook w_fn_3674cd0 3674cd0
  pre  regs
hook w_fn_3674dd0 3674dd0
  pre  regs
hook w_fn_3675a30 3675a30
  pre  regs
hook w_fn_3675a90 3675a90
  pre  regs
hook w_fn_3676910 3676910
  pre  regs
hook w_fn_3677650 3677650
  pre  regs
hook w_fn_36776b0 36776b0
  pre  regs
hook w_fn_3677a70 3677a70
  pre  regs
hook w_fn_36785f0 36785f0
  pre  regs
hook w_fn_3678b40 3678b40
  pre  regs
hook w_fn_3678b70 3678b70
  pre  regs
hook w_fn_3678bf0 3678bf0
  pre  regs
hook w_HeroStateAirFireLocal_0 3678c50
  pre  regs
hook w_fn_3678f10 3678f10
  pre  regs
hook w_fn_3679890 3679890
  pre  regs
hook w_fn_36a5f00 36a5f00
  pre  regs
hook w_fn_36a60a0 36a60a0
  pre  regs
hook w_fn_36a6120 36a6120
  pre  regs
hook w_fn_36a8510 36a8510
  pre  regs
hook w_fn_36a8730 36a8730
  pre  regs
hook w_fn_36a8880 36a8880
  pre  regs
hook w_fn_36b0b70 36b0b70
  pre  regs
hook w_fn_36e6a60 36e6a60
  pre  regs
hook w_fn_36e6ad0 36e6ad0
  pre  regs
hook w_fn_36e6b40 36e6b40
  pre  regs
hook w_fn_36e6bb0 36e6bb0
  pre  regs
hook w_fn_36e6c90 36e6c90
  pre  regs
hook w_fn_36e75e0 36e75e0
  pre  regs
hook w_fn_36e8260 36e8260
  pre  regs
hook w_fn_36e82d0 36e82d0
  pre  regs
hook w_fn_36e89a0 36e89a0
  pre  regs
hook w_fn_36e8c40 36e8c40
  pre  regs
hook w_fn_36e8eb0 36e8eb0
  pre  regs
hook w_fn_36ea510 36ea510
  pre  regs
hook w_fn_36ef1e0 36ef1e0
  pre  regs
hook w_WeaponBase_0 37326f0
  pre  regs
hook w_WeaponBase_10 3732840
  pre  regs
hook w_WeaponBase_11 3732a60
  pre  regs
hook w_WeaponBase_12 3732b10
  pre  regs
hook w_WeaponBase_13 3732cb0
  pre  regs
hook w_WeaponBase_3 3732d60
  pre  regs
hook w_WeaponBase_19 3732dd0
  pre  regs
hook w_WeaponBase_6 3732e70
  pre  regs
hook w_WeaponBase_21 3732ea0
  pre  regs
hook w_WeaponBase_20 3732f30
  pre  regs
hook w_WeaponBase_22 3732fd0
  pre  regs
hook w_WeaponBase_23 3733480
  pre  regs
hook w_WeaponBase_24 3733510
  pre  regs
hook w_WeaponBase_25 37335a0
  pre  regs
hook w_WeaponBase_26 3733600
  pre  regs
hook w_WeaponBase_27 3733660
  pre  regs
hook w_WeaponBase_28 37336c0
  pre  regs
hook w_WeaponBase_29 3733720
  pre  regs
hook w_WeaponBase_30 3733780
  pre  regs
hook w_WeaponBase_31 3733810
  pre  regs
hook w_WeaponBase_33 3733870
  pre  regs
hook w_WeaponBase_34 3733c30
  pre  regs
hook w_WeaponBase_35 3733f60
  pre  regs
hook w_WeaponBase_38 3733f90
  pre  regs
hook w_WeaponBase_40 3733fd0
  pre  regs
hook w_WeaponBase_41 3734070
  pre  regs
hook w_WeaponBase_45 37340b0
  pre  regs
hook w_WeaponBase_44 3734160
  pre  regs
hook w_WeaponBase_46 3734200
  pre  regs
hook w_WeaponBase_47 3734240
  pre  regs
hook w_WeaponBase_48 3734280
  pre  regs
hook w_WeaponBase_56 37343f0
  pre  regs
hook w_WeaponBase_62 3734490
  pre  regs
hook w_WeaponBase_63 37344c0
  pre  regs
hook w_WeaponBase_64 37344f0
  pre  regs
hook w_WeaponBase_68 37345e0
  pre  regs
hook w_WeaponBase_82 3734630
  pre  regs
hook w_WeaponBase_83 37347e0
  pre  regs
hook w_WeaponBase_84 3734950
  pre  regs
hook w_WeaponBase_86 3734a30
  pre  regs
hook w_WeaponBase_87 3734bc0
  pre  regs
hook w_WeaponBase_88 3734c30
  pre  regs
hook w_WeaponBase_89 3734c70
  pre  regs
hook w_WeaponBase_91 3734d40
  pre  regs
hook w_WeaponBase_92 3734fa0
  pre  regs
hook w_WeaponBase_93 3735160
  pre  regs
hook w_WeaponBase_99 3735210
  pre  regs
hook w_WeaponBase_100 3735250
  pre  regs
hook w_WeaponBase_101 3735290
  pre  regs
hook w_WeaponBase_102 37352d0
  pre  regs
hook w_WeaponBase_103 3735400
  pre  regs
hook w_WeaponBase_104 3735590
  pre  regs
hook w_fn_3735bf0 3735bf0
  pre  regs
hook w_fn_37372f0 37372f0
  pre  regs
hook w_fn_37377a0 37377a0
  pre  regs
hook w_fn_3737900 3737900
  pre  regs
hook w_fn_3737c30 3737c30
  pre  regs
hook w_fn_3737c80 3737c80
  pre  regs
hook w_fn_3737cd0 3737cd0
  pre  regs
hook w_fn_3737d90 3737d90
  pre  regs
hook w_fn_3738420 3738420
  pre  regs
hook w_fn_3738460 3738460
  pre  regs
hook w_GadgetItemComponentAmmo_13 373a030
  pre  regs
hook w_fn_373a220 373a220
  pre  regs
hook w_GadgetItemComponentAmmo_0 373a3f0
  pre  regs
hook w_fn_373a430 373a430
  pre  regs
hook w_GadgetItemComponentAmmo_12 373a650
  pre  regs
hook w_GadgetItemComponentAmmo_14 373a6d0
  pre  regs
hook w_GadgetItemComponentAmmo_18 373a840
  pre  regs
hook w_GadgetItemComponentAmmo_19 373a880
  pre  regs
hook w_fn_373dc20 373dc20
  pre  regs
hook w_fn_373f4e0 373f4e0
  pre  regs
hook w_fn_373fde0 373fde0
  pre  regs
hook w_fn_3742c50 3742c50
  pre  regs
hook w_fn_3742db0 3742db0
  pre  regs
hook w_fn_3743370 3743370
  pre  regs
hook w_fn_3743450 3743450
  pre  regs
hook w_fn_3743580 3743580
  pre  regs
hook w_fn_37455a0 37455a0
  pre  regs
hook w_fn_37456b0 37456b0
  pre  regs
hook w_HeroWeaponManager_10 37457b0
  pre  regs
hook w_HeroWeaponManager_11 3745810
  pre  regs
hook w_HeroWeaponManager_12 3745850
  pre  regs
hook w_HeroWeaponManager_13 37458e0
  pre  regs
hook w_HeroWeaponManager_15 3745910
  pre  regs
hook w_HeroWeaponManager_14 3745a00
  pre  regs
hook w_HeroWeaponManager_18 3746660
  pre  regs
hook w_HeroWeaponManager_21 3746730
  pre  regs
hook w_HeroWeaponManager_44 3746860
  pre  regs
hook w_fn_37469e0 37469e0
  pre  regs
hook w_fn_3746c50 3746c50
  pre  regs
hook w_fn_3746d10 3746d10
  pre  regs
hook w_fn_3746d70 3746d70
  pre  regs
hook w_fn_37471e0 37471e0
  pre  regs
hook w_fn_3747230 3747230
  pre  regs
hook w_fn_3747290 3747290
  pre  regs
hook w_fn_37472b0 37472b0
  pre  regs
hook w_fn_3747320 3747320
  pre  regs
hook w_fn_37473e0 37473e0
  pre  regs
hook w_fn_3747860 3747860
  pre  regs
hook w_fn_37482d0 37482d0
  pre  regs
