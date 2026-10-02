# msm2::wwise against vgmstream-cli, wwiser and Spider-Man2.exe's libopus (needs the game files and the sets from
# vgmstream_refs.py and wwiser_refs.py).
add_executable(wwise_wem_test wwise_wem_test.cpp)
target_link_libraries(wwise_wem_test PRIVATE swingoracle)
add_test(NAME wwise_wem_test COMMAND wwise_wem_test ${CMAKE_SOURCE_DIR}/data/audio/vgmstream)

add_executable(wwise_ranseq_oracle wwise_ranseq_oracle.cpp)
target_link_libraries(wwise_ranseq_oracle PRIVATE swingoracle)
add_test(NAME wwise_ranseq_oracle COMMAND wwise_ranseq_oracle)

add_executable(wwise_player_test wwise_player_test.cpp)
target_link_libraries(wwise_player_test PRIVATE msm2port)
add_test(NAME wwise_player_test COMMAND wwise_player_test ${CMAKE_SOURCE_DIR}/data/audio/wwiser)

add_executable(wwise_bank_test wwise_bank_test.cpp)
target_link_libraries(wwise_bank_test PRIVATE msm2port)
add_test(NAME wwise_bank_test COMMAND wwise_bank_test ${CMAKE_SOURCE_DIR}/data/msm2/asset_list.txt
  ${CMAKE_SOURCE_DIR}/data/audio/wwiser)
