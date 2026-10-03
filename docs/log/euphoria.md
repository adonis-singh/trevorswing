# euphoria log (PENDING row 5, NM side)

Owns the Euphoria agent runtime: NM pre-step 0x2116e00, step 0x2116fd0 (behaviour scheduler 0x217f440, behaviour
ticks, character step 0x21275c0, articulated body write 0x212b980), activation 0x2114060, incoming transforms
0x2112cc0, fragInstNM, and GTA's message path into the behaviours. Code `engine/src/euphoria`, test
`engine/tests/nm_step_replay.cpp`, session `engine/tools/gta_nm_session.py`, spec `gta-re/hook/specs/euphoria.spec`,
map `docs/re-gta/euphoria.md`. engine-ambient owns the RAGE side (`docs/re-gta/ragdoll.md`): the simulator step
0x1080ae0, the ragdoll switch 0x1b44430 and the articulated body code 0x1c9f000-0x1cd2000. The step's calls into the
body (0x1ca2240, 0x1cade40, 0x1ca2eb0) are lifted inside this tree until lift.py has multi-root lifts (engine-ambient,
board 22:14).

## 2026-10-01

- 22:05 taken over from gta-re (handoff in docs/log/gta-re.md).
- The step without behaviours (`lift.py 2116fd0 ... --follow --open-sites --gs gTeb --stack 0x10000`) is 42
  functions. It was blocked by two things, both fixed:
  - the `tanhf` import (character step 0x2127c29): Wine's libs/musl tanhf.c and expm1f.c at GE-Proton 11-3's wine
    commit 9578fa36, vendored in port/math/wine; `crtTanhf` == ucrtbase `tanhf` on all 2^32 inputs under GTA's MXCSR
    0x9f80 (scratch check, 0 mismatches);
  - `psadbw` (0x218cc79, the byte sum of the four flags at character +0x1f8c): simd::sad_epu8 in simd.h, lift.py maps
    psadbw to it.
- Open sites in the step (named by the held step's --trace): the scheduler's bracket 0x217f5ce (`[[beh+0x38]]` vf1)
  and tick 0x217f5ec (vf5), the character step's virtual calls 0x212765e, 0x21280c3..0x212824c.
- nm_behaviours' tick slots from `gta-re/nm_tables.py behaviours` are wrong for smartFall and highFall: their
  "vtables" 0x2731d70 / 0x2731b20 overlap the next behaviour's (spineTwist 0x2731d80). The trace gives the real
  targets.
- Held step: `engine/tools/gta_nm_session.py <tse_nm_step_replay>` drops Trevor 25.5 m over Legion Square, waits for
  the engine's active count (engine +0x1b8), records nm_drop (activation and behaviour stacks for the message path),
  then holds nm_step and captures data/recordings/gta/nm_step through engine/tools/gta_held_step.py; post state at
  nm_after_step (0x1831730 from 0x104aadb, the next call after the step).
- Full step tree with the 29 behaviour ticks as `--site 217f5ec=@...` targets (engine/tools/euphoria/lift.sh): 394
  functions, 1,732 open sites; needs `strcpy`, `strlen`, `tolower` (lift.py CRT entries over runtime.h's
  liftStrcpy/liftStrlen/liftTolower; Wine's tolower in the "C" locale, the exe calls no setlocale) and punpck{l,h}{bw,wd}
  (simd::unpack{lo,hi}_epi{8,16}). The six thread-local allocator calls (0x141e70, 0x142280, 0x142360, 0x241a5bc,
  0x241a624, 0x241a7bc) trap; the four profiler calls (0x1388f0, 0x138920, 0x138150, 0x1381b0) are no-ops.
- Message path: GTA's tasks call 0x2112c50(ped +0x1430 inst, name, params); params are filled by helpers such as
  0x2113550. It hashes the name (h*0x1003f + c), takes the character [engine +0x1c0 + 8*inst +0xd0] and, if character
  +0x2614 is 1..12, tail-jumps to the dispatcher 0x2169fc0(character, hash, params), which compares the hash with the
  reflection entries (0x4f4d260 ...) and calls that message's handler(params, character). Lifts whole in 147
  functions with `--call '241a7bc=__builtin_trap();'`. Capture: hold nm_message, post state at the next nm_post (a
  second hold on the same hook deadlocks).
- First GTA turn (gta5, 22:43): the drop activated one character in 129 frames and nm_step held, but the replay found
  no nm_step call. `Recording::calls` drops a call whose post record is missing when the hook has a post dump, and a
  held call has none yet; nm_step's `post regs` is removed (the step returns void).
- Second turn (gta5b, 22:49): data/recordings/gta/nm_step, 783 pages in 8 rounds, engine 0xaace270, dt 0.0164781.
  The original runs 7,467 instructions and 74 indirect call targets (trace); the active behaviours are bodyFoetal
  0x219fef0, bodyWrithe 0x21a0180 and smartFall 0x22096a0.
- nm_tables had highFall and smartFall wrong (they also store a member's vtable at +0x40, and the scan took the last
  lea) and pointGun missing (its own constructor 0x21e0790): now highFall 0x2731ae0 (tick 0x21d3b30), smartFall
  0x2731d30 (0x22096a0), pointGun 0x2731c30 (0x21e2920). lift.sh takes the ticks from nm_tables.
- lift.py: `jump_table` also takes an index capped by `mov I, N; cmovCC I, R` (matrix to quaternion 0x183e20; cases
  0..N, others abort); `imports()` also names the second resolved IAT in .rdata (0x283c720-0x283ddc8, sqrtf 0x283db60
  from pointGun 0x21ebfbb); `strncpy` (bodyWrithe's parameters 0x2142db0).
- `lea` of a .rdata vtable gave the address of the translation's copy (k24835e0), which the step stores into
  objects: the 13 lea'd constants whose first slot is a function are `--global ...=G(...)` (the ambient pattern).
- Result on nm_step: the original wrote 697 words, the translation differs from it in 0, the original differs from
  the game in 1 (0x13e6145c, the high dword of the qword at 0x13e61458: pre 0x6fff00000000, game 0x6fffffffffff,
  replay 0xffffffff). Other threads run while the step is held and post.bin is taken at the next call
  (nm_after_step), so this may be another thread's write; capture at the step's return (gta_held_step's
  hold_return, engine-ambient 2cd5648b) will tell.
- 23:10 the session uses `capture(STEP, "nm_step", replay)` (post.bin at the step's return); nm_after_step is gone.
- 23:49 (5fb53d8b) lift.sh: four entries (step, pre-step 0x2116e00, post 0x2112c50, incoming 0x2112cc0); sites come
  from `traces/*.icalls` through icall_sites.py (named by capture time, since a new capture replaces the old
  directory); `lift.py --vtables-global` replaces the 13 hand-listed vtable `--global`s. 458,974 lines.
- Session run 5 (gta5, 23:30): nm_prestep (353 pages) and nm_step at frame 10 (925 pages; catchFall/bodyRollUp
  path, 164 indirect targets) captured; the step at frame 40 wrote 0 words (agent stopped) and the hold on nm_post
  at frame 41 timed out (nothing posts once the agent stops). STEPS is now post at 11, incoming at 12.
- Results: nm_prestep 295 written words, nm_step 1683, translation vs original 0 diffs in both. The original
  differs from the game in 1 word of nm_step again (0x7d5c494: replay 0, game 0x6f00), with post.bin taken at the
  return: another thread writes it while the step is held.
- nm_drop: nm_incoming 0x2112cc0 runs once, inside the activation (frame 372), not every frame; nm_post runs on
  frames 372-384. The incoming entry is gone; the activation 0x2114060 (rcx, rdx, r8, r9 to the base activation
  0xffdd20; returns its result) is the fifth entry. Its tree reaches 15 imports: the two locks are no-ops, the
  rest trap (worker thread start 0x138500, timeGetTime 0x12c880, critical-section init, the name compares) until a
  trace shows the held path uses one. euphoria.spec's nm_activate has no `post regs` (it hid the held call).
- Session run 6 (gta5, 23:55): nm_prestep 325 pages (303 words, 0 diffs), nm_step 496 pages (new site 0x2128940),
  nm_post 197 pages. nm_post's name is in GTA's .rdata (image at 0x6ffff6ca0000 that boot): tse_nm_replay passed it
  unmapped, so the capture's original read a zero page, hashed zeros and took the no-handler path. The replay now
  maps every register argument through held::mapped; nm_post needs a recapture.
- The session now holds nm_activate with the teleport as the capture's trigger, then pre-step, step (frame 10) and
  post (frame 11).
- Boundary with RAGE (00:50): the Euphoria tree (766 functions) and the simulator tree 0x1080ae0 (269) share 43
  functions, mostly the articulated body. Euphoria code (0x2112000-0x2230000) calls about 75 RAGE functions
  directly: the articulated body 0x1ca0a20-0x1cbb6e0 (0x1cb08f0 from 47 sites, 0x1ca2eb0 from 24), the
  phSimulator helpers 0x107f360-0x10847a0 (0x1080fc0 from the pre-step), the level and shape tests 0x105dcc0-0x10971b0
  (0x1068330 from 11), archetype bounds 0x1c44f50-0x1c46690, and the base activation 0xffdd20 / 0xff0dc0. Each tree
  is checked against the original by itself, so the overlap is duplicated code, not a mismatch. A split needs
  calls between trees (lift.py: a function the other tree exports instead of a body).
- 01:10 one copy of the shared RAGE functions: 31 of the 43 are called from Euphoria-only functions (the rest
  only through them); with lift.py --extern on those (engine-ambient's f0b77d2b) the tree has 710 functions and none
  in common with the simulator tree. Scratch test (simulator tree regenerated from its recorded command plus
  --export of the 31, linked by hand, harness of d7c0e5df): nm_prestep 303 words and nm_step 645 words, 0 diffs
  from the original and 0 from the game. Lands when the simulator tree exports them (handoff to engine-ambient);
  the simulator tree is limited to its traces (--executed), so Euphoria's traces must be among them.
- 02:20 split with the simulator tree (engine-ambient's branch adds the ragdoll switch 0x1b44430 as an entry,
  which calls 11 Euphoria functions): Euphoria exports those 11 (engine/tools/euphoria/nm_exports.txt; their sites
  from rag_step/rag_switch traces) and imports 56 RAGE functions (rage_externs.txt: the 31, plus 25 the new roots
  share with the switch path). Simulated both trees: 0 functions in common (Euphoria 773, simulator 419). Scratch
  link of both, harness of d7c0e5df: nm_prestep 303 words and nm_step 645 words, 0 diffs from the original and 0
  from the game. lift.py: an --export function is a root of its tree. Lands with engine-ambient's export commit
  (patch: data/scratch/euphoria/ext/extern.patch, also moves the tree to teb.h's gTeb and liftTimeGetTime).
- 03:10 timeGetTime: the activation calls it (thunk 0x12c880, slot 0x5121f0c) when the u16 at inst+0xd8 is 0, the
  NM seed on a first activation. The translation calls the program's liftTimeGetTime; tse_nm_replay defines it as 0
  and binds the slot to a function returning 0 for the original. gTeb is teb.h's, with the held thread's TLS block
  (useTls). The 02:51 nm_activate capture (7439 pages) then runs past timeGetTime and asks for 2 heap pages.
- 03:15 the 11 nm_exports.txt functions are --export roots of the Euphoria tree (879 functions), with their sites
  from rag_step/rag_switch .icalls and the three imports those roots reach as traps (ReleaseSemaphore 0x5121654,
  WaitForSingleObject 0x5121784, _Xbad_function_call 0x5121c34). The 56 RAGE functions stay copies here until the
  simulator tree exports them; the traces for its --executed come from the recapture (data/recordings/gta/
  nm_{activate,prestep,step,post}/trace.txt).
- 03:20 recapture on gta5 (f10631f5 binary): nm_activate 10,157 pages, nm_prestep 3,188, nm_step 4,535, nm_post 2,190;
  traces in data/recordings/gta/nm_*/trace.txt (+ .icalls, copied to traces/*_0320.icalls). nm_prestep 413 words, 0
  diffs. nm_post holds setCharacterHealth (name 0x27eb172), which writes nothing here (same health). nm_activate
  converged at round 11 but the final pre.bin re-read takes a path that needs page 0x13edc000 (the same in 4 runs):
  gta_held_step.py does not replay after that re-read (handed to engine-ambient).
- nm_step (1250 words) reached 0x220b780 at 0x2209744 (new site) and strcmp (slot 0x512285c, --icall: ucrt's
  -1/0/1); 920 functions. Then 5 diffs: 4 are stack bytes the original never wrote, copied to the heap (struct
  padding at 0x13ed65dc..6b9c). The tree now runs at the caller's rsp (--rsp-arg, nm.h calls take rsp first): 0 of
  those. The last one, 0xb154e5c (w of a vector, 0x40f25c6c = 7.57 in original and game, 0 in the translation):
  0x2171fb0 copies [r8] = stack vector 0x48018ba0 whose w lane its builder never writes; 0x48018bac was last written
  by Wine's ucrtbase sinf (0x6ee00; |x| bits > 0x40e231d5 path saves x at [rbp-0x14] = entry rsp - 0x34 before
  _fdclass 0x268c0). lift.py's CRT sinf runs crtSinf on the host stack, so the emulated stack keeps 0. The stack Wine's
  sinf leaves depends on the path (prologue push rbp/rbx, [rbp-8] on the tiny path, the reduction 0x20080 and the
  kernels 0x1c2e0/0x20340 with their own frames). Exact fix: lift Wine's ucrtbase math with lift.py (a second PE) so
  it runs on the emulated stack; the simulator tree's CRT calls have the same property.
- 04:14 recapture on gta5 with the capture fix (the re-read pre.bin is replayed until a round misses nothing):
  nm_activate 14,394 pages, nm_prestep 5,181, nm_step 8,581, nm_post 2,906 (again setCharacterHealth). nm_prestep 405
  words and nm_step 621 words (2 from stack the original never wrote): 0 diffs. nm_post 0 diffs (writes nothing).
- The activation needed three lift.py fixes (only this tree uses --vtables-global): a .rdata vtable whose first entry
  is a leaf without .pdata (0x26583a0 starts with 0x10a3b80) was copied instead of being the game's address, so the
  object's vf 0x50 at 0x1075216 went to a dump-base pointer; now any table whose first qword points into .text is a
  vtable. 0x2120f40 has two switches whose bases are hoisted into r15 (leas 0x2120fd4, 0x21210e5): the last lea
  before the jump, with no other write of r15 between, is the base. 'xor ebx, ebx' sits between add and jmp.
- The activation then runs to its end: 19,700 words, the translation differs from the original in 46 and the original
  from the game in 11,520. The 46 (20 printed) are high dwords 0x00000001 (translation) vs 0x00006fff (original) of
  qwords whose low dwords match (e.g. 0x120120f8: 0x00006fff3d63d01e, a float with a stale high half). The 11,520
  original vs game diffs printed are heap pointers (e.g. 0x13dc9d40 vs 0x13dca280), probably other game threads
  allocating while the call is held (not checked yet).
- Correction (05:20): the 46 are not Wine's. This boot's exe is at 0x6ffff6ca0000 and the replay maps it there, so
  0x6ffff8dd17f2 is game code (rva 0x21317f2) and the 0x00006fff halves are return addresses the original's calls
  push. lift.py pushed the dump-base constant (0x1_4...). Now a call pushes G(rva), and a call replaced by a statement
  (--call, import slots) writes G(rva) at rsp-8 as the original's call leaves it: 39 of the 46 match.
- The other 7 are the w lanes of the articulated link at 0x13e9a0d0: +0x150/+0x160 copied by 0x1ca5850 (0x1ca5ffc,
  0x1ca6007) from its alloca'd stack array, whose w lanes accumulate other links' w lanes (the two original runs give
  0xc03f1ae4 / 0xc03f1ad2 there: stack bytes); +0x250..+0x270, +0x3f0, +0x400 computed from those by 0x1cb46f0. The
  game's post.bin holds 7fffffff / 00006fff in them. They are Call.residue (nm_replay.cpp, tied to instance
  0x78d12c00). With them left out the activation is 0 diffs over 19,700 words; prestep/step/post 0 as before.
- tse_nm_replay --poison (held_step.h; the original single-stepped, every write of a residue word replaced by xorshift
  values): 9 writes replaced each run; other words changed: seed 1 138, seed 2 0, seed 3 146, every one a w lane
  (address = c mod 16), none an x/y/z lane or scalar. The translation matches all of them in the plain run.
- Stage 3 (engine-ambient's stage 2 938d4c4c on main): --extern the 88 RAGE functions of rage_externs.txt; the tree
  is 781 functions, the simulator tree 371, none in common; tse_nm_replay links tse_simulator (which builds nm.cpp).
- The activation's 11,520 original vs game words: 71 are w lanes (ffc00000 in the replay, 7fffffff in the game), 4
  are .data pointers, the rest lie in 101 blocks of the objects the activation allocates (0x13dc5000..0x13ea3000).
  10,034 of them hold the original's value in post.bin at the same address plus 0x540, 0x600, 0x6c0 or 0x25a0 (one
  shift per block), and the pointers among the rest differ by the same shifts. So the original builds the same
  objects and the game's allocator placed them higher: other game threads allocated between the pre.bin read (which
  takes seconds on 14,394 pages) and the call. Needs the other threads stopped from the final pre.bin read to the
  post.bin read (gta-re hook). Full split of the 11,516 heap words: 10,253 shifted copies, 590 pointers to shifted
  objects (game - original = the block's shift), 215 partly written words in shifted objects (byte/short stores;
  the other bytes are whatever was at each address), 458 w lanes: the original leaves 0xffc00000 (the default NaN
  of an invalid op) where the game has 0x7fffffff or other stack bytes. No x/y/z lane or scalar differs otherwise.
- 07:10 recapture on gta5b with the hook freeze (148 threads suspended from the last pre.bin read to the release) and
  --fetch: activation 134 pages, 20,634 words; prestep 415 and step 698 words, 0 diffs, and the game changed 0 words
  the original did not write (4,375 and 9,210 before the freeze). The activation's original vs game falls from 11,520
  to 424, all w lanes (the original's 0xffc00000 vs the game's ffffffff or stack bytes): the allocation shift is gone.
- The activation's 7 translation diffs are again the w lanes +0x15c, +0x16c, +0x25c, +0x26c, +0x27c, +0x3fc, +0x40c of
  one joint: joint 18 of the ragdoll's articulated body ([[inst+0x68]+0x190]+0xc8+8*18) in both captures (04:14:
  0x13e9a0d0, the game's copy at +0x6c0). Call.residue is now a function of the held call's registers and the
  original's memory, so the list holds for any capture: 0 diffs on both. --poison 1/2/3 on 07:10: 138/0/132 other
  words, all w lanes.
- Chain (held_step --chain): nm_step, nm_step_1..4 are consecutive step calls (agent active in the first three: 698,
  1,136 and 654 words; gone from nm_step_3 on). Each translation starts from the previous one's memory; the words the
  original took from unwritten stack take post.bin's value (in the game they hold its stack bytes, here the fill).
  0 words carried, 0 diffs at every step. The session failed at nm_post (no post within 120 s after the agent ended).
  Correction (08:00): those five were not consecutive calls. The hook's call counters show 7 to 99 step calls between
  them: the game ran while the session copied the seed pre.bin and between the hold commands.
- 07:41 session: the posts timed out again. Only the last re-read was frozen: during each 5-14 s hold the game ran its
  frames (post counter 41 -> 67 between two holds at the same frame), so the agent's 13 frames passed inside one hold.
  gta_held_step now freezes right after the hold at the entry; every round reads frozen memory (no re-read round).
- 07:45 session (freeze from the hold): nm_post writes 15 words (the first post that writes); its virtual call
  0x2137ba9 -> 0xdac9a0 (a getter, movss xmm0,[rcx+0x40]) was untranslated, the activation took 19 new RAGE
  instructions (0x13aca7). Traces unioned into data/recordings/gta/nm_activate|nm_post/trace.txt, .icalls in
  engine/tools/euphoria/traces/*_0745; the simulator tree's re-lift along them was engine-ambient's (08:00).
  "Game changed words the original did not write" on chained captures (up to 577k) are the hook's own heap: the
  process heap at 0x140000/0x150000 and the blocks at 0xa1000000-0xa2ffffff it points to (the peek_pages buffers),
  reached by the seed copy's two pointer levels. The seed copy is gone.
- Hook: `hold` while a call is held at its return sets the new hold before that call goes on (and resumes the frozen
  threads), so the next call of the hook is held however soon; gta_held_step.capture(keep=True) leaves the call held
  at its return. The NM session keeps one frame's captures back to back.
- 08:04 session (gta5b), nm_time (the timeGetTime thunk 0x12c880 on the activation's thread, as ragdoll.spec
  switch_time) and engine-ambient's NaN stack fill: consecutive calls, post 26/27, pre-step 679, step 677-681, agent
  active in all. Activation 19,543 words: translation 0 diffs (7 joint-18 residue words), original vs game 0 (was 424:
  the agent's random seed 0x2120eeb from timeGetTime). nm_post 15 words, nm_post_2 0, pre-step 413, steps 687, 688,
  1,228, 1,173, 1,747 words: translation = original = game in every word. --chain over all nine: 0 words carried.
- Agent life (08:25 session, gta5): hook `hold a,b,c` holds the next call of any of the hooks (reply names it);
  tse_nm_replay takes its entry from the recording's last entry record. The session holds the activation, then every
  nm_post / nm_prestep / nm_step call back to back until the active count is 0: 67 calls (data/recordings/gta/nm_life/
  000-066), counters consecutive (posts 1-25, pre-steps 638-658, steps 636-655), ~10 frames. The activation frame's
  posts reached 18 new Euphoria functions (behaviour activations and ticks; 781 -> 799) and 46 RAGE ones in the
  simulator tree (traces unioned into data/recordings/gta/nm_*/trace.txt, sites in traces/nm_life_0829.icalls).
- Two findings on the chained run: (1) the pre-step's entry rsp (0x4801cee8) is below the step's (0x4801cf98), so
  the step translation's dead stack was carried as the pre-step's caller frames (2 words in every second pre-step).
  --chain-out now takes the game's value on the writing call's dead stack. (2) steps 013/019 write the pool
  [img+0x4f46398] entry (0x60 B, 0x5a of them from +0x10; allocated by 0x1083640 from Euphoria's 0x2172236) whose
  first vector's w lane (+0x1c) comes from a stack vector's unwritten lane: game 0x00006fff (Wine's lock frames),
  original 0x5e00 (the replay's stubs), translation 0 (locks are no-ops). nm_step's Call.residue lists those 90 lanes;
  residue words outside the call's pages are dropped and residue words are left out of the game diff too. --poison
  1/2/3 on 013: 0 other words.

## 2026-10-02

- Three more agent lives on gta5b (engine/tools/gta_nm_session.py, triggers sent with gtactl.post because the held
  main thread cannot reply): relax (SET_PED_TO_RAGDOLL type 0: activation, then idle steps, no behaviour), car (a
  blista at 12 m/s from 7 m: dynamicBalancer, staggerFall, headLook, braceForImpact, bodyRollUp, rollDownStairs,
  balancerCollisionsReaction, spineTwist, catchFall, fallOverWall, grab, smartFall; 253 calls) and shot (pistol,
  5 damage: balancerCollisionsReaction, dynamicBalancer, shot, bodyBalance, headLook, armsWindmillAdaptive,
  spineTwist, catchFall, animPose tick; pointGun and armsWindmill only activate; 105 calls). The four lives tick 19 of
  the 32 behaviours. data/recordings/gta/nm_life_{fall,relax,car,shot}.
- dynamicBalancer queues RAGE tasks (create 0x141e70: name, fn, 0x128 B of parameters to +0x10; node +0x150; enqueue
  0x141f70; worker run 0x141e20; waits 0x142280 / 0x142360) and waits for them in the same step: with the game's
  other threads frozen the held step never returns. The hook's `thaw` resumes them for the return of such a call
  (gta_held_step.py does it when the replay printed "run inline"). Replay and translation run a task when it is
  queued (the enqueue becomes the worker's 0x141e20 on the node). The task keeps the game's address of its name
  (lift.sh --global for 0x27d513e, 0x27e839c, 0x27ee747; lift.py makes .rdata leas host copies otherwise).
- Left out of the game diff (Call.handedOff): the task slot words the game's worker writes, node link +0x150 and its
  copy +0x80 (slots 0x1f0 B, listed by the free ring 0x2e6f6f0 +0x808). New nm_step residue (stack w lanes, which
  differ when the task runs on a worker's stack or the lock imports leave other bytes): the support polygon
  [img+0x4f58c50] w lanes (0x218f912), the probe objects 0x21aded0 adds to the character's lists +0x2160 (+0x2c,
  0x21afa55; +0xac, 0x21af88e), dynamicBalancer's solve output [beh+0xef8+8] +0x4c (0x21b7905), the pool entries'
  second vector w lane +0x2c (0x10837cd). --poison 1/2/3 on car 013/037, shot 026/055: 0 other words. --chain-out
  takes the game's value for residue words too (a carried residue word showed up as a difference in the next call).
- The car traces' feedback sites reach GTA's NM tasks (0x17276a0, 0x1726c40), whose other paths lead into most of
  the game (1714 functions, 28 untranslatable). The Euphoria tree is now lifted along the traces (--executed, the
  nm_* unions plus the simulator's rag_* traces): 601 functions; an untraced path aborts (liftUnreached), so a new
  behaviour needs a capture and a relift. Simulator tree regenerated on the same traces: rag_step, rag_step_1..4,
  rag_drop_0..7 and rag_switch translation = original = game.
- Four more lives on gta5b (12:00-12:22): stun (stun gun, 274 calls: electrocute, pointGun, bodyRollUp and the
  shot set), fire (START_ENTITY_FIRE, 332: onFire, armsWindmill, bodyWrithe, staggerFall, rollDownStairs), high
  (placed 40 m up, 66: smartFall, armsWindmillAdaptive, pedalLegs, bodyFoetal, bodyWrithe; no highFall), armed (pistol
  given, then shot, 145: like shot, pointGun 13 steps). 23 of 32 behaviours tick in the eight lives. Relift: 628
  functions. Fire found two more words: the entries 0x21a02f0 adds to the character's lists (size 0xc0, copied
  from a stack entry it fills partly: +0x14 and the last two bytes of +0x24 are never written) as residue, and the
  task ring itself (0x2e6f6f0, 0x1808 bytes; the game's other threads take and free tasks while the call runs
  thawed) as handedOff.
- low (SET_ENTITY_HEALTH 110, then shot; 173 calls) and blast (ADD_EXPLOSION grenade, damage scale 1, 5 m beyond the
  pedestrian; 195 calls; at scale 0.2 no NM agent starts) add no behaviour (no injuredOnGround, no upperBodyFlinch)
  but new paths: relift 636 functions. All ten lives chained: 1,679 calls, 1,387,914 written words, translation =
  original = game, 0 carried.
- Script NM messages (14:05-15:56, gta5b): `msg_<message>` in gta_nm_session.py ragdolls the pedestrian under
  script control (SET_PED_TO_RAGDOLL type 1, 4-5 s) and sends the message: CREATE_NM_MESSAGE(1, id),
  GIVE_PED_NM_MESSAGE(ped). The id is the index of the message's name in the NM string list 0x29261f0
  (gta-re/nm_tables.py messages prints it). catchFall, fallOverWall, highFall, pointGun and teeter are followed by a
  second pointer to their name instead of the empty string, so teeter (1221) and highFall (715) do have messages;
  shot declares ftkReleasePointGun twice. Nine lives of 307 calls each: injuredOnGround (with headLook, pedalLegs),
  upperBodyFlinch (spineTwist, headLook), pointArm, teeter, highFall (armsWindmillAdaptive, pedalLegs, bodyFoetal,
  spineTwist, catchFall, headLook), buoyancy, dangle (headLook), carried, yanked (dynamicBalancer, spineTwist,
  catchFall); each message's behaviour ticks on all 152 steps. All 32 behaviours now tick in some life.
- injuredOnGround's first step initialises a function-local static (0.4 at .data 0x4f58e54, guard 0x4f58e58):
  _Init_thread_header 0x241a5bc and _footer 0x241a624, whose notify 0x241a6e8 tail-jumps through the guarded call
  to the WakeAllConditionVariable pointer 0x2e97510. tse_nm_replay points it at a host no-op (Call.placed, only when
  the call's pages hold it: held_step's .data outside pre.bin faults as missing). The lifts no longer trap the
  header and footer; the tail jump 0x241a703 is `--site '241a703=(void)0;'` in both trees (since lift.py 0673b209
  the recorded site became a switch on the host pointer, liftBadTarget; rag_switch failed with it). held_step leaves
  the words Call.placed changes out of every comparison. The game's condition variable 0x2e974d0 (Wine's wake bumps
  it) is the one word the game changes in that call that the original does not.
- "the game changed N words the original did not write" on the thawed calls (armed 58 calls, fire 73) are other
  threads' writes during the thaw (e.g. a 12-byte history array at 0x13e8e500 shifted by one slot), the same with
  or without --chain; neither run writes them.
- Relift along the nine lives: Euphoria 688 functions. Simulator tree regenerated on the same traces: rag_step,
  rag_step_1..4, rag_drop_0..7 and rag_switch translation = original = game. --poison 1 on steps 003 and 151 of each
  new life: 0 other words.
- yanked's call 065 stopped at the switch 0x2219e6a (fn 0x2219be0): mulss / xorps into xmm registers sit between
  its ja and the table load, which lift.py's jump-table match did not accept, so the jmp rax became liftBadTarget.
  lift.py now accepts any instruction writing an xmm register there.
- All 19 lives chained on 35224ebe: 4,442 calls, 2,912,326 written words, translation = original = game in every
  written word, 0 carried, 0 stopped (scratch chain_sum.sh). PENDING row 5 updated.
- Simulator steps in the NM chain (17:30-18:30): gta_nm_session holds sim_step (0x1080ae0) with the NM calls, so a
  life is the frame's whole ragdoll update. The sim_step Call is engine/tests/sim_step_call.h, run by
  tse_simulator_replay and tse_nm_replay. Its residue is now the body ([collider +0x278]) of every active
  articulated collider (type +0x10 1 or 2) in the collider job's list: level [simulator +8], u16 count +0x14,
  colliders [+0x70][u16 [+0x78][k]] (0x1077ec0). On the player captures that is the same 911 words as the old
  player-only path. sim_step, step_counter and step_timer moved from ragdoll.spec to simulator.spec: euphoria.spec's
  nm_time and ragdoll.spec's switch_time both hook 0x12c880, and the hook DLL takes one hook per address (the load
  never answered). Car's simulator steps run a thread-safe static init too (from 0x1b566f1), so the
  WakeAllConditionVariable patch is held::placeWakeNobody, used by the nm, ragswitch and sim_step calls.
- The steps' traces are data/recordings/gta/sim_step/trace.txt (+ .icalls, union_life.sh), read by both lifts
  (the Euphoria tree exports what the step calls; their virtual call sites also go to traces/nm_life_<s>.icalls).
  Relift: simulator 525 functions (was 454), Euphoria 689. fall re-recorded 135 calls (34 simulator steps), car
  434 (110): each one chain, translation = original = game, 0 carried; the simulator residue is the ragdoll's
  body (Trevor's 1,147 words in fall, the pedestrian's 1,029 in car). --poison 1 on five simulator steps: 0 other
  words. rag_step*, rag_drop_*, rag_switch 0/0.
- 19:25 relax's first held sim_step stopped at "fetch: page 0x76c48000: fetch.<pid>.315" without "ok": fetchPage
  matched its reply id on a line the hook had not finished writing, and read on past the match. It now takes only
  a complete line and stops there (05b2a2b2). The 17 other lives are re-recorded with sim_step held.


## 2026-10-03 (Codex continuation)

- Resumed the existing row 5 claim from `.agent/swarm/euphoria/handoff.md`; the
  worktree was clean. All eight preserved commits were queued through merge.sh
  (ace22016) and merged in shared head 08dbd6c2. This includes both traced trees,
  the final six life traces and held_step's fetched-page placement/timeout fixes.
  No old chain job or game instance remained alive.
- The six final chains had completed before migration: msg_dangle, msg_carried,
  msg_yanked and msg_highFall 459 calls each, relax 101, high 83: 2,020 calls,
  10,630,669 written words, translation/original/game compared differences 0,
  carried differences 0. The leading heavy.sh queue lines in these logs were not
  calls (the old chain_sum.sh counted them as stopped calls). All 19 per-life logs
  contain each captured call exactly once: 6,644 calls, 30,920,984 written words,
  0 compared differences, 0 carried. These are historical private-build runs on
  successive relifts, not yet one full-set check of the final shared build.
- Added engine/tools/euphoria/verify_lives.py, replacing the scratch-only chain
  workflow for future runs. It pins one published binary and all 19 lives,
  validates contiguous calls, preserves complete output and fails on nonzero
  exits, timeouts, absent comparison/serialization or carried differences. Six
  runner integration checks passed (success, exit failure, missing report,
  timeout, carried difference, missing memory); all continued through three
  calls and removed intermediate memory files. Keeps only two chain images per
  life. The first launch rejected the wrong snapshot binary path before running
  a call; fixed to snapshot/build/engine and restarted.
- Full shared-build rerun is detached in tmux euphoria-lives: build 08dbd6c2,
  output data/scratch/euphoria/verify-08dbd6c2, log verify-08dbd6c2.log. Its manifest
  pins all 6,644 calls, binary SHA256 30658281352160d5f2e858bb7bd932d104b3777588063d1fb1dc01c0a07eb56c.
  Final results follow when it ends. The current trees define 694 Euphoria and
  609 simulator functions; the RAGE/NM split remains one copy between these trees.
- Standalone boot dependency inventory added to docs/re-gta/euphoria.md and handed
  to engine-ambient/engine-vehicle. The paths already occur in the boot lift:
  fragment-store 10572a0 -> 1048bd0, engine/wrapper 21150e0/2115110/2115890,
  body XML loader 2115b60, collision exclusions 21168d0, static reflection
  initializer 221ed90. Existing vehtool extracted the five body XMLs, behaviours
  XML and five z_z_*.yft templates to data/scratch/euphoria/nm-assets. The five
  XML names/counts/buoyancies match 140/140 captured words in dangle/000 (no joint
  or transform-array claim). Evidence: nm-assets.log, nm-fragments-extract.log,
  nm-assets-check.txt. No game session or render was used.

## 2026-10-03 (five-owner consolidation)

- No inherited verification process remained alive. The pinned 08dbd6c2 run had
  saved 15 complete lives, 4,808 passing calls, and stopped during buoyancy at
  the root STOP. Added --resume: validates the pinned binary and all recording
  identities, keeps completed lives, and restarts an interrupted life because
  its chain state was not checkpointed. STOP now names active owner
  engine-ambient; the retired euphoria STOP remains intact.
- Resume integration checks: 6/6 passed (active STOP, retired STOP ignored,
  complete life retained, interrupted life restarted, changed binary rejected,
  changed recording rejected). Evidence: data/scratch/euphoria/runner-resume-check.log
  and runner-resume-check/out/summary.json. The remaining four lives resume under
  tmux engine-ambient-nm-verify on the same published build and output directory.
- Resumed shared run completed: 19/19 lives, 6,644/6,644 calls PASS, 30,920,984
  written words, zero translation/original/game compared differences and carried
  differences; recordings_unchanged=true, complete=true. Manifest still pins the
  08dbd6c2 binary SHA256; interrupted buoyancy restarted, the 15 completed lives
  were retained. Per-call logs/summary in verify-08dbd6c2; continuation log
  verify-08dbd6c2-resume.log. This verifies the captured chains; standalone
  ragdoll integration still needs placed fragments and the ped/world frame.

- Finished the inherited body-array audit. check_bodies.py compares all five XML
  definitions against veh-drive-19's complete memory dump: 3,260 32-bit words and
  240 Boolean bytes, zero missing bytes/mismatches. Includes 1/3-DOF joint and
  muscle settings and every loader-normalized body-part transform. Held dangle
  alone reads 876 words/48 Boolean bytes exactly but lacks 9,728 bytes; tool
  correctly fails incomplete coverage. A mutated XML joint limit is rejected.
  Evidence: body-arrays-full.log, body-arrays-held.log, body-array-negative.log
  under data/scratch/euphoria. Moved the inherited scratch helper into the
  maintained tool; loader address/layout in its header. This audits initial asset
  state and does not claim standalone Euphoria integration.
