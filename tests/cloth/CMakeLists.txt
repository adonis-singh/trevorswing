# Oracle: MSM2's Havok Cloth on suit tagfiles loaded by msm2::havok::Tagfile (needs the game files).
difftest(cloth_oracle cloth_oracle.cpp)
target_link_libraries(cloth_oracle PRIVATE swingoracle)
