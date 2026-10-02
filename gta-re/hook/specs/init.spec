# GTA's registered system init functions (engine/tools/gta_skeleton.py --spec; .data 0x29c7b10 +0x18):
# which run, in which order and with which init type (ecx), after the hook loads.

hook init_CPortalTracker_1f90 1f90
  pre regs

hook init_04ab9c4f_de10 de10
  pre regs

hook init_9a63cd5e_de30 de30
  pre regs

hook init_100b3155_de70 de70
  pre regs

hook init_96629ccb_df60 df60
  pre regs

hook init_InstanceStore_e720 e720
  pre regs

hook init_ab221220_e730 e730
  pre regs

hook init_CFocusEntityMgr_e760 e760
  pre regs

hook init_43198286_e770 e770
  pre regs

hook init_Cnetwork_3ded0 3ded0
  pre regs

hook init_CNetworkTelemetry_b5d90 b5d90
  pre regs

hook init_280679d4_1573b0 1573b0
  pre regs

hook init_camManager_271070 271070
  pre regs

hook init_MeshBlendManager_29b8b0 29b8b0
  pre regs

hook init_91ed20d7_2aa2a0 2aa2a0
  pre regs

hook init_33a23607_2b5d70 2b5d70
  pre regs

hook init_PostFx_2cf060 2cf060
  pre regs

hook init_CPostScan_30ffa0 30ffa0
  pre regs

hook init_CRenderer_31c320 31c320
  pre regs

hook init_ea9c8516_31c750 31c750
  pre regs

hook init_Water_354500 354500
  pre regs

hook init_CCullZones_374e90 374e90
  pre regs

hook init_8fece306_3780f0 3780f0
  pre regs

hook init_5d795831_401ad0 401ad0
  pre regs

hook init_0bb31917_4040a0 4040a0
  pre regs

hook init_17304d82_406e70 406e70
  pre regs

hook init_7ef069c3_46f680 46f680
  pre regs

hook init_5d4bc852_4d5170 4d5170
  pre regs

hook init_49fcbc12_4d62e0 4d62e0
  pre regs

hook init_CPrioritizedClipSetRequestManager_4d6a20 4d6a20
  pre regs

hook init_83698af8_4d8fb0 4d8fb0
  pre regs

hook init_CStreaming_4d9480 4d9480
  pre regs

hook init_e9b96fae_4de0d0 4de0d0
  pre regs

hook init_CControlMgr_4f03f0 4f03f0
  pre regs

hook init_4d167300_4f47a0 4f47a0
  pre regs

hook init_602ee6e2_50afb0 50afb0
  pre regs

hook init_f0e7fef9_51ee60 51ee60
  pre regs

hook init_CText_5252e0 5252e0
  pre regs

hook init_165b8eed_534680 534680
  pre regs

hook init_7b6a9afe_5468d0 5468d0
  pre regs

hook init_CPhoneMgr_551190 551190
  pre regs

hook init_a3200712_555630 555630
  pre regs

hook init_CMiniMap_564310 564310
  pre regs

hook init_4bfbfa2c_586d80 586d80
  pre regs

hook init_CPauseMenu_5c1520 5c1520
  pre regs

hook init_faab3737_60d6e0 60d6e0
  pre regs

hook init_WarningScreen_610040 610040
  pre regs

hook init_d9d0e49d_62cb90 62cb90
  pre regs

hook init_a05ca7da_638160 638160
  pre regs

hook init_d81097fd_687080 687080
  pre regs

hook init_d3fb2763_68c700 68c700
  pre regs

hook init_CFrontendStatsMgr_6b6740 6b6740
  pre regs

hook init_cbe4ae9c_6c9ba0 6c9ba0
  pre regs

hook init_CReplayMgr_7832d0 7832d0
  pre regs

hook init_audNorthAudioEngine_958800 958800
  pre regs

hook init_01b8b001_95ece0 95ece0
  pre regs

hook init_CVisualEffects_b0d490 b0d490
  pre regs

hook init_62a4aedc_b12970 b12970
  pre regs

hook init_CLODLightManager_b62580 b62580
  pre regs

hook init_1caa3843_bf8f60 bf8f60
  pre regs

hook init_CShaderLib_c01120 c01120
  pre regs

hook init_5fc7af0d_c22ce0 c22ce0
  pre regs

hook init_c2471be7_c254e0 c254e0
  pre regs

hook init_CTexLod_c2e090 c2e090
  pre regs

hook init_781255c1_c316c0 c316c0
  pre regs

hook init_c5d4866b_c4ee20 c4ee20
  pre regs

hook init_CPORTAL_c4efc0 c4efc0
  pre regs

hook init_CGameWorld_c4f210 c4f210
  pre regs

hook init_CWorldPoints_c53e40 c53e40
  pre regs

hook init_CIplCullBox_c77ed0 c77ed0
  pre regs

hook init_CGameWorldHeightMap_c85cc0 c85cc0
  pre regs

hook init_f813e523_c878c0 c878c0
  pre regs

hook init_aec90076_d0c4a0 d0c4a0
  pre regs

hook init_CPedPopulation_d6a6d0 d6a6d0
  pre regs

hook init_CPopCycle_d8c8c0 d8c8c0
  pre regs

hook init_CPopZones_d90a30 d90a30
  pre regs

hook init_CPedAILodManager_d939c0 d939c0
  pre regs

hook init_CHandlingDataMgr_e1f230 e1f230
  pre regs

hook init_CTrain_e64e90 e64e90
  pre regs

hook init_CVehiclePopulation_f02370 f02370
  pre regs

hook init_CVehicleMetadataMgr_f2f4a0 f2f4a0
  pre regs

hook init_CJunctions_f4b480 f4b480
  pre regs

hook init_CPathFind_f64070 f64070
  pre regs

hook init_8ec3a09d_f64670 f64670
  pre regs

hook init_CVehicleAILodManager_f64ce0 f64ce0
  pre regs

hook init_b3966886_fefe40 fefe40
  pre regs

hook init_52ae9cff_1019810 1019810
  pre regs

hook init_a69ecc96_10270e0 10270e0
  pre regs

hook init_6ec4812b_10326e0 10326e0
  pre regs

hook init_782937ba_10478d0 10478d0
  pre regs

hook init_CVehicleCombatAvoidanceArea_10af5f0 10af5f0
  pre regs

hook init_CObjectPopulationNY_1126910 1126910
  pre regs

hook init_30ebb91d_1127650 1127650
  pre regs

hook init_CProcObjectMan_112a0c0 112a0c0
  pre regs

hook init_bc292625_1131a40 1131a40
  pre regs

hook init_c262f7a1_1131a50 1131a50
  pre regs

hook init_AnimBlackboard_1163a70 1163a70
  pre regs

hook init_387c2f52_1167cd0 1167cd0
  pre regs

hook init_CAmbientModelSetManager_116a420 116a420
  pre regs

hook init_140aada5_116c340 116c340
  pre regs

hook init_CGtaAnimManager_116cb30 116cb30
  pre regs

hook init_CClipDictionaryStoreInterface_116cc70 116cc70
  pre regs

hook init_CAnimSceneManager_117f6d0 117f6d0
  pre regs

hook init_7d688dc0_122b350 122b350
  pre regs

hook init_a0f39fb6_122c500 122c500
  pre regs

hook init_67fbdaac_12a3610 12a3610
  pre regs

hook init_CCheat_12b61e0 12b61e0
  pre regs

hook init_Cclock_12b8a50 12b8a50
  pre regs

hook init_b29ed180_12be740 12be740
  pre regs

hook init_72377418_12be810 12be810
  pre regs

hook init_Cperformance_12c3750 12c3750
  pre regs

hook init_CThePopMultiplierAreas_12c4520 12c4520
  pre regs

hook init_CRiots_12c4b10 12c4b10
  pre regs

hook init_53ba7867_12c5c70 12c5c70
  pre regs

hook init_a37fd148_12d4980 12d4980
  pre regs

hook init_CMapAreas_12d4aa0 12d4aa0
  pre regs

hook init_ebfeb4c2_12d5660 12d5660
  pre regs

hook init_CDispatchData_12d70c0 12d70c0
  pre regs

hook init_CRoadBlock_12f2e30 12f2e30
  pre regs

hook init_6c7320d3_12f6450 12f6450
  pre regs

hook init_CModelInfo_1334ad0 1334ad0
  pre regs

hook init_74599d94_1342ec0 1342ec0
  pre regs

hook init_CVehicleModelInfo_1349a30 1349a30
  pre regs

hook init_aa19234e_13a9be0 13a9be0
  pre regs

hook init_CGameLogic_13aa9b0 13aa9b0
  pre regs

hook init_Cgarages_13ac970 13ac970
  pre regs

hook init_CGpS_13b6440 13b6440
  pre regs

hook init_CWaypointRecording_13b8260 13b8260
  pre regs

hook init_CVehicleRecordingMgr_13bc0c0 13bc0c0
  pre regs

hook init_CRestart_13c0d90 13c0d90
  pre regs

hook init_7c06ad6d_13c5720 13c5720
  pre regs

hook init_CStuntJumpManager_13c5aa0 13c5aa0
  pre regs

hook init_93ae9b6e_13cc9b0 13cc9b0
  pre regs

hook init_CTheScripts_13d1310 13d1310
  pre regs

hook init_CDLCScript_13d69e0 13d69e0
  pre regs

hook init_a62f89da_13d7090 13d7090
  pre regs

hook init_f94a04df_13d8a50 13d8a50
  pre regs

hook init_a258fab4_13dc940 13dc940
  pre regs

hook init_CScriptPeds_13dca90 13dca90
  pre regs

hook init_CScriptHud_13e17e0 13e17e0
  pre regs

hook init_CCombatInfoMgr_15ba370 15ba370
  pre regs

hook init_63b909c1_15c1500 15c1500
  pre regs

hook init_ca5ed810_15cbc20 15cbc20
  pre regs

hook init_56872c54_15d2260 15d2260
  pre regs

hook init_e2b5b8ff_15d57d0 15d57d0
  pre regs

hook init_edcf3461_15d6050 15d6050
  pre regs

hook init_CSaveMigration_15e9430 15e9430
  pre regs

hook init_CStatsMgr_15ebbb0 15ebbb0
  pre regs

hook init_CTask_15fb320 15fb320
  pre regs

hook init_CTaskClassInfoManager_1614620 1614620
  pre regs

hook init_a8b63f65_16456f0 16456f0
  pre regs

hook init_be3c8dde_170e2e0 170e2e0
  pre regs

hook init_CAgitatedManager_178e200 178e200
  pre regs

hook init_CScenarioManager_17b6390 17b6390
  pre regs

hook init_19157c4e_17c30c0 17c30c0
  pre regs

hook init_855bdf6c_17caec0 17caec0
  pre regs

hook init_CBusySpinner_1818560 1818560
  pre regs

hook init_1715fd90_1830d40 1830d40
  pre regs

hook init_b1c90505_184f5e0 184f5e0
  pre regs

hook init_e108ecd9_1899d80 1899d80
  pre regs

hook init_0746579a_195ab70 195ab70
  pre regs

hook init_CLadderMetadataManager_19d8a20 19d8a20
  pre regs

hook init_7e653152_1a0ddc0 1a0ddc0
  pre regs

hook init_CTacticalAnalysis_1a16d90 1a16d90
  pre regs

hook init_f146972b_1a713e0 1a713e0
  pre regs

hook init_CCoverFinder_1ac4fe0 1ac4fe0
  pre regs

hook init_a53ca289_1aca0c0 1aca0c0
  pre regs

hook init_CVehicleChaseDirector_1aea250 1aea250
  pre regs

hook init_CRandomEventManager_1aeaa00 1aeaa00
  pre regs

hook init_f3bcaf9d_1b28180 1b28180
  pre regs

hook init_CPED_1b3bc30 1b3bc30
  pre regs

hook init_CAssistedMovementRouteStore_1b8a590 1b8a590
  pre regs

hook init_f3b5d7d9_1b95560 1b95560
  pre regs
