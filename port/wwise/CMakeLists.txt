set(TP ${CMAKE_CURRENT_SOURCE_DIR}/../third_party)
file(GLOB OPUS_SOURCES CONFIGURE_DEPENDS ${TP}/opus/celt/*.c ${TP}/opus/silk/*.c ${TP}/opus/src/*.c)
target_sources(msm2port PRIVATE attenuation.cpp bank.cpp command.cpp curve.cpp event_lookup.cpp hdr.cpp matrix.cpp mix.cpp opus.cpp pan2d.cpp panner.cpp parameter.cpp player.cpp position.cpp random.cpp skin_audio.cpp sound_event.cpp sound_source.cpp source_lifecycle.cpp source_pool.cpp speaker.cpp speaker_cache.cpp spread.cpp vorbis.cpp wem.cpp ${TP}/stb_vorbis.c ${OPUS_SOURCES})
set_source_files_properties(${TP}/stb_vorbis.c TARGET_DIRECTORY msm2port PROPERTIES
  COMPILE_DEFINITIONS "STB_VORBIS_NO_STDIO;STB_VORBIS_NO_PUSHDATA_API" COMPILE_OPTIONS "-w")
set_source_files_properties(${OPUS_SOURCES} TARGET_DIRECTORY msm2port PROPERTIES
  COMPILE_DEFINITIONS "OPUS_BUILD;USE_ALLOCA;HAVE_LRINTF;HAVE_LRINT;ENABLE_UPDATE_DRAFT" COMPILE_OPTIONS "-w"
  INCLUDE_DIRECTORIES "${TP}/opus/include;${TP}/opus/celt;${TP}/opus/silk")
