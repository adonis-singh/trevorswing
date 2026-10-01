# Oracle test: original WallCornerHunter functions against port/wallcorner on random component states and chained
# frames. Needs the game files.
difftest(wallcorner_oracle wallcorner_oracle.cpp ../math/pe.cpp)

# Recorded check: harness/hook/specs/testset/wallcorner.spec phases, batch callbacks and record getters replayed
# through port/wallcorner.
difftest(wallcorner_rec wallcorner_rec.cpp)
