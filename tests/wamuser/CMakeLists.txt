# HeroWAMUser and the other user-side WAM context inputs (port/wamuser, docs/re/wam-user.md).
# Oracle: the originals from Spider-Man2.exe on random states vs the port (needs the game files).
difftest(wamuser_oracle user_oracle.cpp)
target_link_libraries(wamuser_oracle PRIVATE swingoracle)

# Replay of the recorded HeroWAMUser producers on dev/wamuser-3 (data/scratch/claude-wam-user/take/wu3.spec): the
# update passes, the user update with the lock-on update, parkour, set / clear and macro calls pre -> post bit for bit,
# and the flags chained through every +0xec writer over the session (dev/wamuser-2 adds the user contexts of 0xfc9460).
add_executable(wamuser_replay user_replay.cpp)
target_link_libraries(wamuser_replay PRIVATE msm2port tsrec)
add_test(NAME wamuser_replay COMMAND wamuser_replay ${TS_RECORDINGS_DIR} dev/wamuser-3)

# Oracle: the move start 0xfba4f0, the user update 0xfbade0 with the lock-on update 0xfbbe70, 0xfbbe70 and 0xfba430
# from Spider-Man2.exe on random states, side effects logged (needs the game files).
difftest(wamuser_combo_oracle combo_oracle.cpp)
target_link_libraries(wamuser_combo_oracle PRIVATE swingoracle)

# Oracle: the attack's graph tags 0xfbb590 and the stance 0xfbb0a0 (port/wamuser/attack.cpp).
difftest(wamuser_attack_oracle attack_oracle.cpp)
target_link_libraries(wamuser_attack_oracle PRIVATE swingoracle)
