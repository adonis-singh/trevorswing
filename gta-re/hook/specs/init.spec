# GTA's registered system init functions (engine/tools/gta_skeleton.py --spec; .data 0x29c7b10 +0x18):
# which run, in which order and with which init type (ecx), after the hook loads.
# Systems: CVehiclePopulation CPedPopulation CPopZones CPopCycle CModelInfo CVehicleModelInfo CHandlingDataMgr CVehicleMetadataMgr CPathFind CPED CGameWorld CStreaming CPopulationStreaming CVehicleAILodManager CPedAILodManager CObjectPopulationNY.

hook init_CPopulationStreaming_4d5170 4d5170
  pre regs
  post regs

hook init_CStreaming_4d9480 4d9480
  pre regs
  post regs

hook init_CGameWorld_c4f210 c4f210
  pre regs
  post regs

hook init_CPedPopulation_d6a6d0 d6a6d0
  pre regs
  post regs

hook init_CPopCycle_d8c8c0 d8c8c0
  pre regs
  post regs

hook init_CPopZones_d90a30 d90a30
  pre regs
  post regs

hook init_CPedAILodManager_d939c0 d939c0
  pre regs
  post regs

hook init_CHandlingDataMgr_e1f230 e1f230
  pre regs
  post regs

hook init_CVehiclePopulation_f02370 f02370
  pre regs
  post regs

hook init_CVehicleMetadataMgr_f2f4a0 f2f4a0
  pre regs
  post regs

hook init_CPathFind_f64070 f64070
  pre regs
  post regs

hook init_CVehicleAILodManager_f64ce0 f64ce0
  pre regs
  post regs

hook init_CObjectPopulationNY_1126910 1126910
  pre regs
  post regs

hook init_CModelInfo_1334ad0 1334ad0
  pre regs
  post regs

hook init_CVehicleModelInfo_1349a30 1349a30
  pre regs
  post regs

hook init_CPED_1b3bc30 1b3bc30
  pre regs
  post regs
