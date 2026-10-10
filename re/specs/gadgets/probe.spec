# from /home/adityas/Projects/trevorswing/data/recordings/dev/gadgets-1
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
hook p_tm_weblinefire 110c8a0
  pre  regs
hook p_tm_req_weblinefire 1109e20
  pre  regs
hook p_tm_req_webrush 110a0c0
  pre  regs
hook p_tm_req_symbstrike 110a310
  pre  regs
hook p_yankdir 1460790
  pre  regs
hook p_abil_a 10f0310
  pre  regs
hook p_abil_b 10f0510
  pre  regs
hook p_abil_c 10f06b0
  pre  regs
hook p_abil_d 10f10b0
  pre  regs
hook p_heal 10f3a60
  pre  regs
hook p_aimstick 10e3bd0
  pre  regs
hook p_slot_batch 10ec390
  pre  regs
hook p_dmg_pkt 10b87a0
  pre  regs
hook p_dmg_7ff0 10b7ff0
  pre  regs
hook p_tm_meleeattack 1108b50
  pre  regs
hook p_tm_melee 1108c30
  pre  regs
hook p_wam_query fc7740
  pre  regs
# from /home/adityas/Projects/trevorswing/data/recordings/dev/gadgets-2
hook p_tm_yank 110d4b0
  pre  regs
hook p_tm_4f8 11227d0
  pre  regs
hook p_yanktype 1460ac0
  pre  regs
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
