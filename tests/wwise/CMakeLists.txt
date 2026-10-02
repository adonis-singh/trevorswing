# msm2::wwise against vgmstream-cli and the MSM2 install (needs the game files and the set from vgmstream_refs.py).
add_executable(wwise_vorbis_test wwise_vorbis_test.cpp)
target_link_libraries(wwise_vorbis_test PRIVATE msm2port)
add_test(NAME wwise_vorbis_test COMMAND wwise_vorbis_test ${CMAKE_SOURCE_DIR}/data/audio/vgmstream)

add_executable(wwise_bank_test wwise_bank_test.cpp)
target_link_libraries(wwise_bank_test PRIVATE msm2port)
add_test(NAME wwise_bank_test COMMAND wwise_bank_test ${CMAKE_SOURCE_DIR}/data/msm2/asset_list.txt
  ${CMAKE_SOURCE_DIR}/data/audio/wwiser)
