# Host-side checks for the GTA plugin's msm2host traversal (swing-host).

# Survey: what MSM2's engine answers inside the air motion vf41 on the test set (not a pass/fail test).
add_executable(air_survey air_survey.cpp)
target_link_libraries(air_survey PRIVATE msm2port tsrec)
