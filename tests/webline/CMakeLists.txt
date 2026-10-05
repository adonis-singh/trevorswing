# Oracle: the original web-line rope update 0xaafef0 (hand curve 0x10e9af0, strands 0x10ea3f0) vs port/webline on
# random ropes (needs the game files).
difftest(webline_oracle webline_oracle.cpp)
target_link_libraries(webline_oracle PRIVATE swingoracle)
difftest(webline_cone_oracle cone_oracle.cpp)
target_link_libraries(webline_cone_oracle PRIVATE swingoracle)
difftest(webline_far_end_oracle far_end_oracle.cpp)
target_link_libraries(webline_far_end_oracle PRIVATE swingoracle)
