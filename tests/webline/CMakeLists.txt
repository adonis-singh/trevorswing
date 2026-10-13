# Oracle: the original web-line rope update 0xaafef0 (hand curve 0x10e9af0, strands 0x10ea3f0) vs port/webline on
# random ropes (needs the game files).
difftest(webline_oracle webline_oracle.cpp)
target_link_libraries(webline_oracle PRIVATE swingoracle)
difftest(webline_cone_oracle cone_oracle.cpp)
target_link_libraries(webline_cone_oracle PRIVATE swingoracle)
difftest(webline_far_end_oracle far_end_oracle.cpp)
target_link_libraries(webline_far_end_oracle PRIVATE swingoracle)
# Oracle: WebLineEventManager / WebShooterLine / WebLineLocation (msm2/web_line_events.h) vs the original on random
# states, every engine callee stubbed (needs the game files).
difftest(webline_events_oracle events_oracle.cpp)
target_link_libraries(webline_events_oracle PRIVATE swingoracle)
# Replay: the swing kick's web line on dev/swingkick-web through the port, rope calls and line states vs the recording.
add_executable(webline_events_replay events_replay.cpp)
target_link_libraries(webline_events_replay PRIVATE msm2port tsrec)
add_test(NAME webline_events_replay COMMAND webline_events_replay ${TS_RECORDINGS_DIR} dev/swingkick-web)
# Oracle: WebBlanket's setup 0x16cdc90 (msm2/web_blanket.h) vs the original on random components (needs the game files).
difftest(webline_blanket_oracle blanket_oracle.cpp)
target_link_libraries(webline_blanket_oracle PRIVATE swingoracle)
# Oracle: WebBlanket's update 0x16ced50 (msm2::blanket::Update) vs the original on random components (needs the game files).
difftest(webline_blanket_update_oracle blanket_update_oracle.cpp)
target_link_libraries(webline_blanket_update_oracle PRIVATE swingoracle)
# Oracle: WebBlanket::AsyncIssueCollision 0x16cb860 (msm2::blanket::IssueCollision) vs the original on random components (needs the game files).
difftest(webline_blanket_issue_oracle blanket_issue_oracle.cpp)
target_link_libraries(webline_blanket_issue_oracle PRIVATE swingoracle)
# Oracle: WebBlanket's collection 0x16ce770, the joints' part (msm2::blanket::CollectResults) vs the original on random components (needs the game files).
difftest(webline_blanket_collect_oracle blanket_collect_oracle.cpp)
target_link_libraries(webline_blanket_collect_oracle PRIVATE swingoracle)
# Oracle: WebBlanket's 0x16cbd70, the frame with the victim and the surface entity and the hints (msm2::blanket::Follow) vs the original on random
# components (needs the game files).
difftest(webline_blanket_follow_oracle blanket_follow_oracle.cpp)
target_link_libraries(webline_blanket_follow_oracle PRIVATE swingoracle)
# Oracle: the web blankets' own limit 0x16cc990 (msm2::blanket::Crowd) vs the original on random lists of blankets (needs the game files).
difftest(webline_blanket_crowd_oracle blanket_crowd_oracle.cpp)
target_link_libraries(webline_blanket_crowd_oracle PRIVATE swingoracle)
