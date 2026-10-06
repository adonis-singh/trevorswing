# Oracle test: original WallContourProbe functions against port/wallprobe on random component states. Needs the
# game files.
difftest(wallprobe_oracle wallprobe_oracle.cpp ../math/pe.cpp)

# Recorded check: harness/hook/specs/testset/wallprobe.spec calls replayed through port/wallprobe, plus a chain over
# the calls in order.
difftest(wallprobe_rec wallprobe_rec.cpp)

# Recorded check of the WallHunter frame (0xf64410, 0xf5d3c0) and attach test (0xf60490) on the same sessions.
difftest(wallhunter_rec wallhunter_rec.cpp)

# GTA host adapter (gta/plugin/src/msm2host/wallprobe.cpp) on Linux over a box world.
set(TS_HOST ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host)
difftest(wallprobe_host host_wall.cpp ${TS_HOST}/wallprobe.cpp)
target_include_directories(wallprobe_host PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/volumes/runtime)
target_link_libraries(wallprobe_host PRIVATE tse_physics)
