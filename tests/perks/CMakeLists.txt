# Host perk set (gta/plugin/src/msm2host/perks.cpp): recorded hero component tables and perk data getters.
set(TS_HOST ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host)
difftest(perks perks_test.cpp ${TS_HOST}/perks.cpp)
target_include_directories(perks PRIVATE ${TS_HOST})
