# Landing predictor 0x1455380: replay of the recorded batch A calls (harness/hook/specs/testset/landing.spec).
difftest(predict_landing landing_test.cpp)

# Oracle: original PredictTrajectory 0x1455380 (+ IssueTrajectory 0x1454d00) and reset 0x1456130 vs
# port/predict/landing.cpp on random states (needs the game files).
add_executable(predict_landing_oracle landing_oracle.cpp ${PROJECT_SOURCE_DIR}/tests/math/pe.cpp)
target_link_libraries(predict_landing_oracle PRIVATE msm2port)
add_test(NAME predict_landing_oracle COMMAND predict_landing_oracle)
