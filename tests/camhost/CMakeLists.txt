add_executable(camera_survey camera_survey.cpp)
target_link_libraries(camera_survey msm2port tsrec)
target_include_directories(camera_survey PRIVATE ${CMAKE_SOURCE_DIR}/tests/camera)
# HostCamera (gta/plugin/src/msm2host/camera.cpp) closed loop over a recorded CameraWorld and over the GTA host's
# CameraWorld (camera_world.cpp) with the camera tuning written by camera_tuning.
set(TS_HOST ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host)
add_executable(camera_host camera_host.cpp ${TS_HOST}/camera.cpp ${TS_HOST}/camera_world.cpp)
target_link_libraries(camera_host PRIVATE msm2port tsrec)
target_include_directories(camera_host PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/port ${PROJECT_SOURCE_DIR}/volumes/runtime
                                                  ${CMAKE_SOURCE_DIR}/tests/camera)
add_test(NAME camera_host COMMAND camera_host ${TS_RECORDINGS_DIR} ${TS_TESTSET}
         ${CMAKE_SOURCE_DIR}/data/gta/tuning/camera.tct4)
add_executable(camera_tuning camera_tuning.cpp ${TS_HOST}/camera.cpp ${TS_HOST}/camera_world.cpp)
target_link_libraries(camera_tuning PRIVATE msm2port tsrec)
target_include_directories(camera_tuning PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/port ${PROJECT_SOURCE_DIR}/volumes/runtime
                                                    ${CMAKE_SOURCE_DIR}/tests/camera)
add_executable(camera_inputs_probe camera_inputs_probe.cpp)
target_link_libraries(camera_inputs_probe msm2port tsrec)
target_include_directories(camera_inputs_probe PRIVATE ${CMAKE_SOURCE_DIR}/tests/camera)
