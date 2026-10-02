set(STB_VORBIS ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/stb_vorbis.c)
target_sources(msm2port PRIVATE bank.cpp vorbis.cpp ${STB_VORBIS})
set_source_files_properties(${STB_VORBIS} TARGET_DIRECTORY msm2port PROPERTIES
  COMPILE_DEFINITIONS "STB_VORBIS_NO_STDIO;STB_VORBIS_NO_PUSHDATA_API" COMPILE_OPTIONS "-w")
