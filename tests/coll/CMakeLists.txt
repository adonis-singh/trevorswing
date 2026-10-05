# Recorded check: the collision query service's records (port/include/msm2/coll.h) on every recorded call of the
# exe's query API. The standalone's GTA answers (engine/src/msm2/world_queries.cpp) are checked by
# engine/tests/world_queries_host_test.cpp and world_queries_oracle.cpp.
difftest(coll_rec coll_rec.cpp)
