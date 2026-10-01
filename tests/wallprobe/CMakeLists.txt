# Oracle test: original WallContourProbe functions against port/wallprobe on random component states. Needs the
# game files.
difftest(wallprobe_oracle wallprobe_oracle.cpp ../math/pe.cpp)

# Recorded check: harness/hook/specs/testset/wallprobe.spec calls replayed through port/wallprobe, plus a chain over
# the calls in order.
difftest(wallprobe_rec wallprobe_rec.cpp)
