# msm2::wwise against vgmstream-cli (needs the game files and the set from vgmstream_refs.py).
add_executable(wwise_vorbis_test wwise_vorbis_test.cpp)
target_link_libraries(wwise_vorbis_test PRIVATE msm2port)
add_test(NAME wwise_vorbis_test COMMAND wwise_vorbis_test ${CMAKE_SOURCE_DIR}/data/audio/vgmstream)
