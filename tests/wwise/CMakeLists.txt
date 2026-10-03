# msm2::wwise against vgmstream-cli, wwiser and Spider-Man2.exe's libopus (needs the game files and the sets from
# vgmstream_refs.py and wwiser_refs.py).
add_executable(wwise_wem_test wwise_wem_test.cpp)
target_link_libraries(wwise_wem_test PRIVATE swingoracle)
add_test(NAME wwise_wem_test COMMAND wwise_wem_test ${CMAKE_SOURCE_DIR}/data/audio/vgmstream)

add_executable(wwise_random_oracle wwise_random_oracle.cpp)
target_link_libraries(wwise_random_oracle PRIVATE swingoracle)
add_test(NAME wwise_random_oracle COMMAND wwise_random_oracle)

add_executable(wwise_curve_oracle wwise_curve_oracle.cpp)
target_link_libraries(wwise_curve_oracle PRIVATE swingoracle)
add_test(NAME wwise_curve_oracle COMMAND wwise_curve_oracle)

add_executable(wwise_parameter_oracle wwise_parameter_oracle.cpp)
target_link_libraries(wwise_parameter_oracle PRIVATE swingoracle)
add_test(NAME wwise_parameter_oracle COMMAND wwise_parameter_oracle)

add_executable(wwise_attenuation_oracle wwise_attenuation_oracle.cpp)
target_link_libraries(wwise_attenuation_oracle PRIVATE swingoracle)
add_test(NAME wwise_attenuation_oracle COMMAND wwise_attenuation_oracle)

add_executable(wwise_attenuation_init_oracle wwise_attenuation_init_oracle.cpp)
target_link_libraries(wwise_attenuation_init_oracle PRIVATE swingoracle)
add_test(NAME wwise_attenuation_init_oracle COMMAND wwise_attenuation_init_oracle
  ${CMAKE_SOURCE_DIR}/data/msm2/asset_list.txt)

add_executable(wwise_attenuation_replay wwise_attenuation_replay.cpp)
target_link_libraries(wwise_attenuation_replay PRIVATE tsrec msm2port)

add_executable(wwise_analysis_oracle wwise_analysis_oracle.cpp)
target_link_libraries(wwise_analysis_oracle PRIVATE swingoracle)
add_test(NAME wwise_analysis_oracle COMMAND wwise_analysis_oracle ${CMAKE_SOURCE_DIR}/data/audio/vgmstream)

add_executable(wwise_hdr_oracle wwise_hdr_oracle.cpp)
target_link_libraries(wwise_hdr_oracle PRIVATE swingoracle)
add_test(NAME wwise_hdr_oracle COMMAND wwise_hdr_oracle)

add_executable(wwise_player_test wwise_player_test.cpp)
target_link_libraries(wwise_player_test PRIVATE msm2port)
add_test(NAME wwise_player_test COMMAND wwise_player_test ${CMAKE_SOURCE_DIR}/data/audio/wwiser)

add_executable(wwise_take_render wwise_take_render.cpp)
target_link_libraries(wwise_take_render PRIVATE msm2port)

add_executable(wwise_bank_test wwise_bank_test.cpp)
target_link_libraries(wwise_bank_test PRIVATE msm2port)
add_test(NAME wwise_bank_test COMMAND wwise_bank_test ${CMAKE_SOURCE_DIR}/data/msm2/asset_list.txt
  ${CMAKE_SOURCE_DIR}/data/audio/wwiser)

add_executable(wwise_position_oracle wwise_position_oracle.cpp)
target_link_libraries(wwise_position_oracle PRIVATE swingoracle)
add_test(NAME wwise_position_oracle COMMAND wwise_position_oracle)

add_executable(wwise_position_replay wwise_position_replay.cpp)
target_link_libraries(wwise_position_replay PRIVATE tsrec msm2port)

add_executable(sound_source_oracle sound_source_oracle.cpp)
target_link_libraries(sound_source_oracle PRIVATE swingoracle)
add_test(NAME sound_source_oracle COMMAND sound_source_oracle)

add_executable(wwise_matrix_oracle wwise_matrix_oracle.cpp)
target_link_libraries(wwise_matrix_oracle PRIVATE swingoracle)
add_test(NAME wwise_matrix_oracle COMMAND wwise_matrix_oracle)

add_executable(wwise_panner_oracle wwise_panner_oracle.cpp)
target_link_libraries(wwise_panner_oracle PRIVATE swingoracle)
add_test(NAME wwise_panner_oracle COMMAND wwise_panner_oracle)

add_executable(skin_audio_oracle skin_audio_oracle.cpp)
target_link_libraries(skin_audio_oracle PRIVATE swingoracle)
add_test(NAME skin_audio_oracle COMMAND skin_audio_oracle)

add_executable(skin_audio_asset_test skin_audio_asset_test.cpp)
target_link_libraries(skin_audio_asset_test PRIVATE msm2port)
add_test(NAME skin_audio_asset_test COMMAND skin_audio_asset_test)

add_executable(wwise_speaker_oracle wwise_speaker_oracle.cpp)
target_link_libraries(wwise_speaker_oracle PRIVATE swingoracle)
add_test(NAME wwise_speaker_oracle COMMAND wwise_speaker_oracle)

add_executable(wwise_spread_oracle wwise_spread_oracle.cpp)
target_link_libraries(wwise_spread_oracle PRIVATE swingoracle)
add_test(NAME wwise_spread_oracle COMMAND wwise_spread_oracle)
