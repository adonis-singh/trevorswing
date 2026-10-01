add_executable(camera_survey camera_survey.cpp)
target_link_libraries(camera_survey msm2port tsrec)
target_include_directories(camera_survey PRIVATE ${CMAKE_SOURCE_DIR}/tests/camera)
