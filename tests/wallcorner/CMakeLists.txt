# Oracle test: original WallCornerHunter functions against port/wallcorner on random component states and chained
# frames. Needs the game files.
difftest(wallcorner_oracle wallcorner_oracle.cpp ../math/pe.cpp)
