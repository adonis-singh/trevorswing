# Oracle test: original WallContourProbe functions against port/wallprobe on random component states. Needs the
# game files.
difftest(wallprobe_oracle wallprobe_oracle.cpp ../math/pe.cpp)
