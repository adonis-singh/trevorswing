# Oracle test: original DropoffHunter issue, collect and queries against port/dropoff on recorded and random
# component states. Needs the game files.
difftest(dropoff_oracle dropoff_oracle.cpp ../math/pe.cpp)

# Recorded check: harness/hook/specs/testset/dropoff.spec calls replayed through port/dropoff, plus a chain on the
# port's own state.
difftest(dropoff_rec dropoff_rec.cpp)
