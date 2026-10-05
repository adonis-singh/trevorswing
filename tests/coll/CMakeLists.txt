# Recorded check: the collision query service's records (port/include/msm2/coll.h) on every recorded call of the
# exe's query API. The standalone's GTA answers (engine/src/msm2/world_queries.cpp) are checked by
# engine/tests/world_queries_host_test.cpp and world_queries_oracle.cpp.
difftest(coll_rec coll_rec.cpp)

# Oracle: hknpCylinderShape's construction 0x4a6def0 -> 0x4a6d320 (the wall crawl body's cast shape) and hkMath sin /
# cos 0x4784e90 / 0x4784c20 vs port/coll/cylinder.cpp (needs the game files).
add_executable(cylinder_oracle cylinder_oracle.cpp)
target_link_libraries(cylinder_oracle PRIVATE msm2port tsrec swingoracle)
add_test(NAME cylinder_oracle COMMAND cylinder_oracle 200000)
