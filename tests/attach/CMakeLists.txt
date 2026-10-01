# Recorded check: harness/hook/specs/testset/attach.spec calls replayed through port/attach.
difftest(attach_rec attach_rec.cpp)

# Oracle test: original GatherVolumes, GenerateCandidates, UpdateInputState, SlopeBounds, CommitHistory and
# SwingCollider run in-process against the port on recorded and mutated inputs. Needs the game files.
difftest(attach_oracle attach_oracle.cpp ../math/pe.cpp)

# GTA host adapter (gta/plugin/src/msm2host/hunter.cpp) on Linux against a recorded World, checked against the
# port called directly.
set(TS_HOST ${PROJECT_SOURCE_DIR}/gta/plugin/src/msm2host)
difftest(attach_host host_hunter.cpp ${TS_HOST}/hunter.cpp ${TS_HOST}/attach_world.cpp ${TS_HOST}/dropoff.cpp)
target_include_directories(attach_host PRIVATE ${TS_HOST} ${PROJECT_SOURCE_DIR}/volumes/runtime)

# Oracle test: original attach point read 0xf475b0 against port/attach/point.cpp on recorded and mutated hunter
# states. Needs the game files.
difftest(attach_point_oracle point_oracle.cpp ../math/pe.cpp)
