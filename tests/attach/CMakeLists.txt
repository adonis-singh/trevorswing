# Recorded check: harness/hook/specs/testset/attach.spec calls replayed through port/attach.
difftest(attach_rec attach_rec.cpp)

# Oracle test: original GatherVolumes, GenerateCandidates, UpdateInputState, SlopeBounds, CommitHistory and
# SwingCollider run in-process against the port on recorded and mutated inputs. Needs the game files.
difftest(attach_oracle attach_oracle.cpp ../math/pe.cpp)

# Oracle test: original attach point read 0xf475b0 against port/attach/point.cpp on recorded and mutated hunter
# states. Needs the game files.
difftest(attach_point_oracle point_oracle.cpp ../math/pe.cpp)
