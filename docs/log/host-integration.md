# Host integration

## 2026-10-03 20:06 — Resume and camera entry

Current scope is Phase 1 Trevor hosting. Read the migration and complete gta-host handoff;
its referenced consolidated-handoff.md does not exist. The original handoff and docs/log/gta-host.md
preserve the source context. Both worktrees were clean; no inherited game/render/reset job was alive.
Lead retains run.cpp graph queries, ported.cpp Swing motion/camera and standalone Game; harness retains
all capture/hook/spec work. Reset regression from reset_compare-20261003-110203 remains complete.

GTA host entry read GET_FINAL_RENDERED_CAM_ROT(2), then discarded its roll while building Seed::camera.
This loses the final camera basis on reentry during a rolled hand-back. SET_CAM_ROT handler1bde160
forwards to1bdaec0, which converts degrees with247b52c and calls13d45f0(order2). Its case2 at13d4844
writes GTA right/forward/up. cameraFromGta now follows that algebra and converts to the existing MSM2
left/up/forward convention, including translation. It is finite at vertical views without normalizing
world-up cross forward. No shared traversal physics or standalone renderer code changed.

Commit b1ed2dd8b merged into shared105ac59c323de1117103154a8175885a0529331e; Linux/Windows headcheck PASS.
`camera_seed_oracle`:100025 cases,1600400 words,0 bit mismatches. Includes signed cardinal rotations,
vertical views,arbitrary pitch/roll/yaw and translation/homogeneous lanes. Omitting roll is caught in99757
cases. The original executable matrix builder runs in-process; its cosf/sinf IAT is bound to the same
host libm boundary as coords.h. This verifies coordinate algebra, not a port of GTA CRT trigonometry.
Evidence:data/scratch/host-integration/camera/shared-oracle.log and published build LastTest.log.

Live regression is pending with msm2-harness; no camera Feel fix/READY claimed. Requested sequence:
accepted rt140 regression, grounded hand-back plus GTA walk/car-entry/drive, and rolled camera reentry.
Existing full exit source:data/gta/sessions/exit13-20261002-151258/session.json; script and pad remain
under data/scratch/gta-host/exit. Viewed its historical sheet: Trevor walks,swings,lands near a Tailgater,
then enters and drives. It predates current checks and is reference provenance,not a new passing session.
The latest preserved crawl/jump-zips take sbs-20261003-112601 has path/camera failures per harness.

## 2026-10-03 20:28 — Phase 1 charged Idle

Queued6adbedf16 (original67abafb98 through894692163): Trevor's ordinary ground movement stays GTA-owned.
The standing charge borrows HostGround's existing native TransitionIdle/IdleChargeJump, including the
prior-frame Idle charge flag. Tracker/input time stays intact on entry; no new charge physics or clips.
The existing charge intro/loop classes are in the GTA bake. Native Idle/Run exit returns ground ownership
and stops the charge clip instead of calling the generic landing playback. This is separate from the
standalone nativeGround path, which keeps full native locomotion and landing.

Cancel testing caught native charge's release grace causing immediate charge/jump reentry. GTA's B cancel
now inhibits those two requests until native charge clears. Temporary ground hand-back retains held input
history, so holding A while releasing RT does not produce a new jump press. Neither rule changes native
charge timing or the standalone path. Shared894692163eee8ed796a6aa9be0b5633bad597bab Linux/Windows PASS;
ground_host and wallcrawl_host 2/2 PASS. ground_host's GTA ownership scenarios: charge entry42,
38 loop frames, jump180,50.00m arc, landing handback291; B cancel80/no jump or reentry; RT released80 with
A held returns native Idle/GTA85/no jump or reentry. Standalone charge remains42/180/291/Idle308.
Every active frame checks its GTA clip lookup; actor upright and charge stays on the floor.
Logs:data/scratch/host-integration/charge-{build,tests}.log; detailed counters in published Testing/Temporary/LastTest.log.

Harness owns the next real Phase1 capture. Tests here are integration checks, not recorded whole-set
verification or Feel acceptance. No live charge image/READY claim. The old exit13 car entry happened
950ms after handback, so it fails today's two-second on-foot rule; requested120 extra pad idle frames
before walking/Y. data/scratch/host-integration/exit13-audit.json retains this audit. Old schema lacks
hcam_rx, so current feelcheck cannot evaluate it without a fresh capture.

## 2026-10-03 20:32 — Acceptance prerequisites and zip triage

Merged8ed8e61ed published ground_host/wallcrawl_host/camera_seed_oracle3/3PASS after rebasing onto current
native graph readiness changes. Documentation row corruption from0e52f09ed repaired: Slingshot/Charged jump
are separate again, duplicate charge tail removed, original Slingshot wording restored from history.

Read-only comparator audit handed to harness: sbs_diff.HOST_STATE lacks idle_charge_jump and other native
ground names; both GTA sides() and native engine_sides() index it. graph_trace.msm2_graph discovers the
hero graph only from a Swing caller, so charge-only and jump_zips traces have zero class/clip comparisons.
The preserved112601 jump_zips/crawl reports compared0 on both channels. Missing graph coverage is not
acceptance. Harness must read an actual recorded hero graph, not infer a class by label.

Jump_zips112601 failure matches documented214403 geometry issue: second zip frame150 uses right attach
flags8192 vs native4096, different exit class at164; actual attach locations differ. First velocity failure196,
position204, early GTA landing290 versus native333. cam_dist first149. Ported zip mover timing/displacement
was already fixed and exe-tested; do not recreate it. Read-only triage claimed; no new port change yet.

## 2026-10-03 20:43 — Camera extraction and first live charge

Camera output adapter camRotation used world-up projection, which divides by zero for an exact vertical
forward vector. Native GTA order2 extraction13d4e00 ->2264d0 normalizes up and right, rebuilds forward,
and has a singular branch fixing yaw0 while retaining orientation in roll. Implemented that boundary in
coords.h; existing camera_seed_oracle now calls both native builder and extractor. Shared598a2b6e9 Linux/
WindowsPASS,100025 finite cases/1900475 total words0 (vertical,zero,scaled and imperfect bases included).
CRT asin/atan2/sqrt use the same host-libm boundary as existing cos/sin; this is not a CRT port. Camera
patch queued1a4176b3f, no claim against the earlier pinned live take. Native disassembly and logs:
data/scratch/host-integration/camera/extract-{native.txt,build.log,oracle.log}.

Harness charge_lifecycle-20261003-203350 at74f15deea: actual charged Idle42,jump180,handback291,49.995m;
244/249 traversal anim_playing,root step25.7deg,no landing fall/ragdoll and real2s onfoot hold PASS. Basic
checks still FAIL because camera limits lack idle_charge_jump; no MSM2 reference/READY. Viewed its9-frame
charge_charge_sheet.png: Trevor crouches,lands upright,walks to the Sultan and enters; the car stays parked.
Drive210rows moved~0.017m and Y exit failed, so cancel/unwind were not run in that take. Harness now captures
those independently, then owns a vehicle diagnostic with actual driver seat,engine and action71 readback.

Readback defect found: injection already uses vehicle59/60/71/72/76/75, but readPad always read foot30/31/
24/25. Therefore CSV rt0 while driving does not prove missing throttle. input.cpp now reads active vehicle
controls (a25fccb26 queued); injection policy is unchanged. Prior drive091037 and held-pad probes091934/
092639 showed the same RT-only/Y-exit symptom before this task; exit13's successful driving used one
continuous pad. No driving fix claimed pending actual controls/seat/engine and restart comparison.

## 2026-10-03 20:50 — Camera check correction

The first state-mapped audit139/61/121 included a metric error: constant logged pitch/yaw(-1.151,148.491)
produces8.54e-7deg from acos(dot(f,f)), although the vectors are identical. I initially misread the rounded
position0.1 as a view change; corrected on board. Read-only atan2(norm(cross),dot), no tolerance change,
leaves charge1/cancel61/unwind61 failures. Charge's sole failure is entry cut0.06m vsnative0.016m.
Cancel/unwind have real GTA handback view changes. The checker is harness-owned; no production edit by me.
Reports scratch/host-integration/charge-{mapped,stable-angle}-checks.json. Feel still pending.

## 2026-10-03 22:08 — Native exit input and initial camera-system node

Resumed Sol/xhigh from a clean worktree; no owned jobs or game locks survived the stop.
Harness drive_input-20261003-210939, shared31fd48727, resolves the earlier driving
uncertainty: continuous and restarted scripts both put Trevor in the native driver seat,
read throttle71=1, enable the engine and reach21.6/21.0m/s over34.0/30.1m. Viewed both
9-frame drive_*_sheet.png sheets: Trevor enters, drives into the plaza arch and stays seated.
Y exit fails both; TASK_LEAVE_VEHICLE recovery occurred after capture and is excluded.
Restart exit sample6639 has normal75=1 but disabled75=0. This is diagnostic evidence,
without an MSM2 reference or Feel acceptance. The short210-row drive failure was not
a general restart/throttle defect.

Native player exit decision164fa10 reads io75 at player CControl+0xb4f8, threshold0.5.
It calls current/previous edge6d74d0 and timed history6d6340/6d7a20, whose64x20-byte
ring is io+40 with index+39. Task+9d/+ac track input availability/time, and the initial
window is capped400ms. SET_CONTROL_VALUE_NEXT_FRAME1cfa800 forwards to4e92d0 and
6d7ec0, writing pending scale+0c and source+28..30. Native io update6d58b0 consumes
those pending fields but initially appends zero to history; physical input accumulation
comes later in6d3f60. Controlled original-code probe with12held/4released frames has
current1, one press edge and history0/held100ms=false throughout. This isolates why
normal75 alone does not prove the native exit history was injected. Actual history
capture/device-path injection belongs to harness; no task fallback or memory patch added.
Source/disassembly/probe: data/scratch/host-integration/exit/{decision,io-history-update,
button-consumer,button-time}.txt and input_native.{cpp,log}.

Camera placement had a separate stale node: GtaCameraWorld::place seeded matrix_/lens_
but view() and the first queued push still read node_.m/fov from the captured tuning
pose. Lead transferred the narrow camera.h helper22:01. a14a91c58 adds placeView to
seed the base node together with the mover matrix/lens, and uses it only at placement.
Native activation/blend formulas are unchanged. Existing camera_seed_oracle now checks
64 initial views and zero-weight first pushes:1152 words/0. Original GTA builder/extractor
remain100025 cases/1900475 words0 at the common host-libm boundary. Publisheda14a91c58
Linux/Windows PASS; camera_seed_oracle/ground_host/wallcrawl_host3/3 PASS.
Logs data/scratch/host-integration/camera/node-{build,tests}.log and published LastTest.log.
No live camera/Feel claim. The standing-charge0.0575m entry movement remains: the
first mode change and mover pass reproduce it approximately in a read-only published
901b73db9 probe (entry.cpp/log), while the rolled-basis effect alone was0.0122m. It is
not fixed by the base-node correction. Lead retains air.cpp/native vf26 landing repair
and standalone Swing history; those files were not edited here.

## 2026-10-03 22:20 — Actual vehicle-exit history isolates the input boundary

Harness take `data/recordings/gta/exit-history-1003` has639frames/22hooks,all
pre/post pairs complete,4.393GB held memory/0 skipped. Original exit decision
164fa10 receives the correct player on421calls; io75 current=1 onframes582..593
and6d74d0 returns a pressed edge at582. All5609 readable64-entry history
snapshots remain zero;842held and421timed-edge queries return false. The native
leave-task callbacks never run. SETNEXT inputs have native source{-1,-1,-5};
this agrees with the earlier controlled native probe and does not establish a
manual-controller gameplay defect. No task constructor/runtime port was changed.

Viewed `sheet.png` (9frames): Trevor approaches/enters the Sultan and remains
seated through the second Y press/release. Capture has no forced tasks. Harness
claimed the existing gta-re/hook XInput device path for the same12Y/release
comparison with plugin injection disabled; actual native input must populate the
history, without writing it ourselves or substituting TASK_LEAVE_VEHICLE.

Camera-node bundle published asfebdeb6a3; merged camera_seed_oracle,ground_host
andwallcrawl_host3/3PASS. Standing charge entry/handback cuts remain unresolved.
Native GTA relative-pitch setter1be0350 writes pending radians+68c/scale+690/
flag+6c9; consumer1bb6b0 forwards to current camera+494/+49c. The plugin handback
passes absolute host pitch, whereas main.cpp records GTA's rest-pitch offset in
its script camera setup. A general rest-pitch boundary is not established yet;
no guessed pitch constant or new smoothing rule was added.

## 2026-10-03 22:28 — Actual device input succeeds without leave-task recovery

Contrast `exit-device-history-1003` has637frames/22hooks,allpre/post pairs
complete,24 XInput Y frames270..281/582..593 and600neutral script frames. No
SETNEXT calls appear;659history snapshots are positive(max12). Native timed
edge6d7a20 returns true once; leave-task pre/post/signals run141/140/140calls.
The final ped is onfoot,not inair/falling/ragdoll; forced_tasks=false. Viewed its
9-frame sheet: Trevor enters the Sultan,then exits and stands alongside it.

This proves ordinary GTA device input reaches the native entry/exit lifecycle;
the earlier failure belongs to software `padscript` injection. Existing XInput
hook is harness-owned and already works. Requested native input route for a
mixed Phase1 regression and offered a plugin script-clock interface if needed;
no production input/memory/task override was added. Constructor/callback replay
remains vehicle-runtime-owned and receives both takes.

Camera source isolation now includes original203414..20343d: ThirdPerson camera
baseyaw/pitch+440/+444 is recomputed from metadata+29c/+2a0(or alternate+488/+48c);
20fc8c initializes the same pitch. Runtime relative-pitch request is+494 and
blendscale+49c,forwarded by1bb6b0 fromthe public setter. Requested actual
pre/post handback camera image and getter values from harness before deciding a
conversion. No inferred -3degree constant or altered blend policy.

## 10-03 22:58 External previous-camera activation

Lead transferred the narrow camera.cpp/header activation boundary at22:34. `HostCamera::activateFrom`
consumes an explicit previous camera-system CameraNode and own component blend value, with no previous
MSM2 LookCameraMover. Native reset105f0e0 supplies the negative-time default0.75s, type0/world source,
flags81 (83 below1e-4), and default ease1/1. The adapter uses existing original-tested
FollowCameraMover_Activate and CameraBlend_Update. Self-cut and recorded Swing-history APIs stay intact.
The own component query29838f0 is a camera-system weight lookup2985020/29850a0, not a tuning asset default;
a new camera absent from a kind1 node has weight0 by native handle comparison.

Codefd4d17ae4, queuedc04e6322a, merged7c0f3d703. Shared Linux/WindowsPASS; camera_seed_oracle,
camera_activate_oracle, camera_blend_oracle, ground_host, wallcrawl_host5/5PASS. Extended existing seed
oracle compares64 external lifecycles/2944 frames/50048 view+FOV words against the actual MSM2 blend
function,0 mismatches; original coordinate1900475 words0 and placed-node1152 words0 retained.
Logs data/scratch/host-integration/camera/activation-{build,tests,native}. No live entry/Feel claim;
Seed/ported wiring requested from lead, no shared edit until ACK.

## 10-03 23:00 Handback source and current WIP

Harness charge-camera-1003 captures both saved B-cancel and RT-unwind with existing frame/camera watches:
578/575 activecam snapshots0 unreadable,78 native rotation/pitch queries. Viewed both9-frame sheets:
Trevor crouches during charge and stands after control returns. Each still fails61 handback camera steps.
The suspected+444 is pi (pitch limit), not rest pitch. Both actual FollowPed cameras have flags678=40,
zoom254=0, blended bias56c=-3deg, alternate584=-8deg;494 loses exactly3deg at handback.

Native211ec0 blends metadata into56c. FollowPed vf52/2144d0 chooses its current bias including zoom;
ThirdPerson vf51/1cbe50 includes position and active camera overrides;1c5d44..53 adds that returned
radian bias to the current relative input. Setter1be0350 takes degrees and writes the requested relative
radians to director68c, rather than taking an absolute world pitch. Code80c1966d2+bb0bbc377 calls the
actual vf51 when its binding is exactly1cbe50, subtracts the returned bias from the traversal pitch, then
uses the native setter. Other camera classes retain their native pitch until their own query is bound.
Original query+setter tests include live zoom values, wrong/missing bindings and the old absolute-input
negative. Final shared bb0bbc377 Linux/WindowsPASS. Native query/set20005 checks0 (10k cases,zoom interpolation and5 missing/wrong binding guards); old absolute input fails9920 cases. Camera_seed/activate/blend/ground/crawl5/5PASS. Logs camera/handback-{build,tests,native}. Earlier80c queued build was stopped before acquiring the shared flock; one final bb0bbc build ran. HarnessACK23:02 matching live recapture after publication; no live fix claim yet.

## 10-03 23:29 — Native frame clock for device replay

Code4841b63bf queuedcaeff6660, mergedfe94513b6. `padscript_device PATH N` arms
plugin timing at a future native GET_FRAME_COUNT N. The harness recorder owns
XInput and arms expanded rows at its device-return frame N. Plugin frame-N
selects timing/events; actual input consumption is audited separately below. The plugin retains existing forced
entry/camera events, clears software injection and performs no device-mode
SETNEXT/frontend writes or held-A jump shim. The existing software path still
injects one frame ahead and completes on the last read frame. Past starts,
overflowing ends and duplicate/skipped plugin read frames reject explicitly.

Shared Linux/WindowsPASS; padscript_host uses all2031 expanded peter_ground
rows for14237 scheduling/input/dt checks0. Camera seed, ground and crawl
regressions give4/4PASS. Logs device-clock-{build,tests}. Actual PAD/watch
alignment and walking/driving/exit after a hosted landing remain harness-owned
and pending; the earlier actual device exit succeeds but had no traversal clock.

## 10-03 23:29 — Actual handback regression and remaining camera source

Handback code mergeddb9620a6a; actual frozen baseline and changed capture are
charge-camera-1003 and charge-camera-fixed-1003. The latter has576/575 readable
cancel/unwind native camera snapshots,0 missing. Both9-frame sheets viewed:
Trevor crouches and returns to standing. Native+494 loses its former three-degree
step: cancel changes+0.001071712rad, unwind-0.000000067rad. Playing37/38 and42/43,
no fall line/ragdoll; camera still fails117/2 rows under unchanged limits. No READY.

Read-only raw CSV audit fixed-remaining.json separates116 cancel view changes
(max0.011177273deg/frame) and one unwind0.001deg change at4548; the other failures
are position/cut checks. The last hosted and first GTA rendered poses match.
Raw camera-frame direction is at frame+20 (right/up at+10/+30; frame+0 is a
header, not a matrix row), position at+40. For the FollowPed base frame+20 and
its copy+100, cancel settles at pitch-1.232858687/yaw149.625388503. Director input
frame+20 agrees, but director output+1e0 oscillates in both pitch and yaw.

The saved cancel director has a non-null shake object+2d0=0x7d8f9a8; unwind has
zero. Both interpolator+2d8 are zero and blend state+2e0=1. Native vf12/1bc780
copies input+20 then applies+2d0 via1ae9a0 at1bc806. STOP_GAMEPLAY_CAM_SHAKING
1be06b0 calls1b00c0; true clears that actual shake reference. Handed the harness
a changed diagnostic with explicit shake query/stop before identical pads;
retained current failures and requested no threshold change. No production
shake suppression or new capture hook was added. Source disassemblies and
fixed-native-basis.json are under scratch/host-integration/camera.

External previous-camera activation API is published7c0f3d703; narrow
Seed/ported initial-entry wiring still awaits lead ownership ACK. The API
native blend oracle is50048 view/FOV words0; it is not yet a live entry fix.


## 10-03 23:41 — Actual recorder/plugin device clock proof

Harness exit-device-clock-1003 completed with original device proof pads and
published recorder3975abf22/plugin clock code. Native3401..4024 covers all624
rows:0 PAD/watch mismatches,0 missing native/plugin rows,identical start/end;
all24 Y rows exact. SETNEXT75 calls0;659 positive history snapshots and a true
native timed edge. Native enter/exit1204 pairs,0 incomplete; memory4.394GB,
0 skipped. Final onfoot/upright,no fall/ragdoll. Viewed9-frame sheet: Trevor
gets into the Sultan,gets out,and stands beside it. No forced leave task.
Authored dt consumer is the unit oracle; traversal was inactive in this take.
Actual clock-audit.json/session.json/spec/PAD and original bytes are retained.

The concrete next diagnostic contract is scratch/host-integration/
device-phase1-contract.json: frozen prior charge lifecycle pads,420charge,
90walk,192enter,210drive,252exit; native clock N per phase, actual>=2seconds
upright after landing, Sultan spawned relative to actual after-walk pose as in
the prior lifecycle. Natural traversal seed, no forced transition/task recovery.
Harness alone writes/runs capture. External camera entry wiring remains its
required published dependency; no matching standing MSM2 reference/READY yet.

Prepared scratch/camera/external-entry.patch (69lines, shared source unchanged)
for lead review/ownership ACK: defaultfalse Seed flag, natural GTA true,
recorded Swing/Wall false; previous native node queued on placeCamera and
consumed once after World bind before first CameraEnter/cameraFrame. The
existing actual-native blend API is50048 words0. Do not apply before ACK.


## 10-04 00:01 — Fresh GTA camera entry and device consumption phase

Lead transferred narrow Seed/placeCamera/first-bind ownership at23:41. Code
aa27ef21c +2dd83c8b9 sets externalCamera only for fresh GTA camera seeds;
recorded Swing/Wall and default standalone seeds retain false. The placed native
CameraNode is held until the first bound CameraWorld, then consumed once by the
checked native activateFrom API before CameraEnter/cameraFrame. The node getter
returns actual placed state/lens; no metadata reconstruction. Lead's distinct
Output TM801 gravity field remains outside this change.

Shared2dd83c8b962b20ffb727aadbe5448b3999c2a1cc Linux/WindowsPASS;
ground_host,wallcrawl_host,camera_seed_oracle,padscript_host and native
camera_activate_oracle/camera_blend_oracle6/6PASS. Captured rolled-GTA view on a
flat-floor fixture: charge/cancel/unwind each first visible position step
0.001740658m versus raw Follow0.629837155m. Charge42/jump180/handback291,
cancel80 and unwind85 unchanged; full charge reaches50m. This is an integration
fixture, not the live0.0575m diagnostic or a Feel claim. Logs camera/
entry-node-{build,tests}.log and entry-native-tests.log. Earlier missing-node
accessor build failure retained in entry-build.log.

Corrected a read-only audit error immediately: plugin CSV buttons is decimal,
so32768 is Y; interpreting it as hex falsely reported no frontend input. Actual
exit-device-clock-1003 plugin readPad has Y on native3402..3413 and3714..3725,
relative rows1..12/313..324. These match native vehicle consumer frames exactly;
raw device returns are0..11/312..323. Harness all128 decision live timers are
last PAD watch+1. Thus the624-row clock identity proves raw device return timing,
not authored dt/input consumption alignment. No raw XInput bypass or alias patch
is needed. Evidence scratch/host-integration/device-plugin-phase.json plus
recording control-clock-observation.json.

Proposed harness contract: raw recorder startsN, plugin padscript_device starts
at the observed consumer frameN+1, retaining the command's existing semantics.
Harness must validate actual A/B/RT/stick and authored dt before mixed motion;
no guessed universal offset or unchanged capture retry. Prior camera and replay
failures stay retained; no READY.


## 10-04 00:07 — Observable pad consumption timing

Plugin codee80b12b02 merged9cb877262. CSV appends input_dt from actual last_.dt
and pad_rx/pad_ry from last_.pad on active and inactive rows; prior columns,
active-only host_dt and raw hcam source are unchanged. Host::tick retains these
reads every frame before its inactive return. Device command N explicitly names
the consumption clock, separate from recorder device returns. No input source
change, hook, or injected control was added.

Shared9cb877262 Linux/WindowsPASS; published padscript_host+ground_host2/2PASS,
including the retained2031/14237 clock checks. Logs device-telemetry-tests.log.
Harness00:05 ACKed measured rawN/pluginN+1 and withdrew old frontend-Y claim;
00:07 received published telemetry+entry handoff. Next sole-capture task is
short actual A/B/RT/stick with varying authored dt, then frozen mixed contract
only after that input/dt check passes. Live traversal/camera/Feel still pending.

## 10-04 00:28 — Actual consumed-input calibration and mixed lifecycle

Harness input-consumption-1004 uses published9cb877262;core SHA1
e3e07f0b533341f937cde012584348b307d01c6d. Actual raw306/306 and consumed
all seven controls/input_dt306/306 exact,hosted dt34/34 exact,0missing.
Authored0.015625/0.03125;raw3805/consumer3806 proven,software control75=0.
Viewed9-sheet:Trevor steps,jumps/cancels and stands. B airborne cancellation
retains37 fall-flag rows and feelcheck landing-fall3920→3921;this is input
proof only. RawFollow cut3887=0.555592m>0.24;actual next-row rendered entry
triples3886/3887=-0.337556/-0.030045m within. Sources remain separately
labeled in scratch/camera/input-calibration-edges.json.

Harness phase1-device-1004 completes the frozen420charge/90walk/192enter/
210drive/252exit contract,all1164 raw/consumed controls+input_dt exact,
active host_dt exact,0missing. Natural charge42→Jump180→Fall234→GTA291
reaches50m;walk1.060567m,native Sultan entry,drive33.087779m at max15.1065m/s,
native Yexit without forced leave task. Charge/exit native observations
2211/2137ms upright,0ragdoll,playing244/249,rootmax24.3deg,no fall lines
outside Fall or after landing. Viewed9-sheet:Trevor crouches/stands,walks,
drives and exits beside the Sultan. Frozen capture data/spec/PAD/events are
harness-owned;lifecycle-audit.json is authoritative. NoREADY.

Actual shown next-row GET_FINAL_RENDERED_CAM_COORD entry3353/3354 has cut
0.001389244/0.003331666m<0.016;native previous-camera activation now works
live. Handback3602/3603 has0.006433/-0.004030m within. Jump3491 entry
-1.256074m is within but3492 next cut0.795802m>0.24 remains. RawFollow
three failures remain under unchanged source/gates. At3491 hero ascends
1.9415m with58.2468m/s and authored dt0.0333333;camera height grows
0.6844m then1.5186m,an accelerating spring rather than an entry teleport.

Read-only director audit:2468 readable snapshots,0unreadable;511 non-null
shake+2d0=0x77eab00 including charge/Jump/handback,interpolator+2d8=0.
Session query before/after requested STOP_GAMEPLAY_CAM_SHAKING(true) stays1.
This is shake-present evidence;do not describe the diagnostic as shake-free.
No production suppression or source change. mixed-shake-audit.json retains
actual watch fields.

Read-only native counterexample:immutable1002-1507 abilities_ground is Miles
(SHA1 prefix5c0fce3459),not a Peter acceptance reference. Cached actual camera
pre-effects end rows with following hero rows,using current three-frame cut
formula:50m IdleCharge→Jump5028/5561 has next-frame cut0.504647/0.429370m
above broad Jump p99 limit0.24 at dt0.025936/0.023781. Detailed neighboring
rows/source CSV paths in camera/native-charge-entries.json. This diagnoses
reference/gate specificity;no threshold relaxation or runtime fix is claimed.
Harness owns reuse of actualdev/peter_charge_jump reference before any new
reference capture or comparator changes. Camera ports/body interfaces remain
unchanged while checking high-displacement native callback coverage.

## 10-04 00:34 — Native charged camera callback coverage

Lead00:29 transferred narrow tests/state/jump_camera_oracle.cpp ownership.
Shared afb47bcbcff742a5e3e96e2bf0122a923cdeda00 Linux/WindowsPASS. Existing
1M randomized callback cases remain unchanged; added24 controlled64-frame
chains (1536 frames) retain actual driver/carry and feed native target output
into the next callback. Launch58.2468m/s,authored1/30,0.015625,0.03125 and
measured0.025936/0.023781 plus0.05s boundary;zero/7.5m/s planar motion and
first-frame direct flag both branches. Max vertical mover step2.91233993m.
Unmodified native12ec730/12ec760 versus port:6,953,244 whole driver,point,
flags/call count and carry checks,0mismatches. This controlled input coverage
is not an actual captured host chain or a Feel/runtime-camera fix. Logs
camera/charged-callback-{build,oracle}.log;single detached job finished.

Harness actual Peter dev/peter_charge_jump source now confirms native charged
entry at script223(actual4389),next224cut1.793437531m>0.24,entryoffset1.59227m.
Exact session SHA256ecd9c9e2da2385f5739b46ece71222609bc62858e276912a41d2fa674f459432;
native-peter-charge-camera.json has reader/provenance and neighboring triples.
Its A90 pad differs from frozen mixed A140;diagnostic only,not a matching
acceptance reference. Both hero native examples reject broad state-wide p99
at charged startup. Runtime and limits unchanged;actual driver/Follow inputs
remain sole-harness source handoff before further integration decisions.

## 10-04 00:40 — Saved Peter boundary inputs and remaining capture gap

Harness native-peter-charge-inputs.json retains52 named actual calls across
4387..4394,not the camera callback itself. Motion XMM dt4389/4390 is
0.0510844067/0.0540969670;OnEnter post vy58.8235245,positivegravity34.6020699.
Post-Update driver+1c0Y is1.002387→3.962203→6.998123,carry+1fcY near zero,
+368=1/+372=0/+39d=0. Follow end eye rises2.42147→3.78906→7.02618m
(+1.36759 then+3.23712);host at authored1/30 rises+0.6844 then+1.5186.
Both actual cameras accelerate with the large hero move. Native precharge
eye is1.419m above its hero versus mixed0.130m;target/config/world inputs
remain relevant and are not replaced with guessed values.

Read-only decoded boundaries/provenance in camera/peter-charge-boundaries.json.
This does not substitute neighboring driver snapshots for callback-time input.
Requested sole harness to reuse existing cam_update/ct_update whole-camera,
actor and mover boundaries4388..4391 before any new spec/capture. Exact
callback recording and matching A140/native-dt reference remain unavailable;
no runtime camera fix or acceptance status is justified by current evidence.

Native Peter OnEnter evidence confirms driver gravity is a positive downward
acceleration. Corrected only the controlled chain fixture to store actual
34.6020699 and subtract it from vy;old random inputs unchanged. No native
callback/host implementation change. Fresh shared check follows this fixture
correction rather than claiming the prior negative-gravity chain is native.

## 10-04 00:48 — Final native fixture check and handoff

Shared087162403d4209b47762b7b0ad19c67f696543d6 Linux/WindowsPASS;native
callback1Mrandom+1536controlledframes6,953,244checks0 after the positive
downwardgravity fixture correction. Maxmove2.91233993m unchanged. Logs
charged-gravity-{build,oracle}.log;single detached job finished.

All12 actual cam_update/ct_update boundaries4388..4391 readable:mode0→3,
zero offset,height3e4~1.348→1.345,actorDeltaY2.959816/3.035920,pub1780;
posttarget tracks actor exactly. Native callback runs after movement before
target update,matching hosted order. This supports preserving current
runtime while exact callback/reference inputs remain unavailable.

Viewed existing charge-sheet.png:Trevor crouches,jumps high over the plaza,
lands and stands. It samples actual video frames0/100/…/800 with no native-row
labels. Frozen capture lacks RAW/MONOTONIC clock pairing and latency probe;
exact3491..3496 shown-frame pairing unavailable. Harness owns future timestamp
parity/capture and exact callback request;no retrofilled timing or new take.
Native Peter A90 and Miles counterexamples retain current broad-cut failure;
matching A140/native-dt side-by-side and user Feel acceptance still required.
No additional owned runtime change is justified by saved source.


## 2026-10-04 03:29 — Native Zip entry aim and traversal-dodge replay

Resumed the handed-off run14 Zip4114 failure without changing its frozen d52d622 pin or recordings.
Read the complete inherited zip-port handoff before the lead transferred the narrow web_aim/header,
webzip_enter and existing oracle boundary at03:06. Graph implementation remained anim-blend-owned.

The native HeroStateWebZip vf20(13913b0) restarts layer0, applies its optional rezip tag, then calls
1160dc0(reset) and1393a70(dt0) BEFORE Request. 1393a70 resolves the attach target and calls
HeroWebShooterManager11618b0→11618c0. This helper writes DirectionYaw14c28d6c,
DirectionPitch9d1aea3d, AimHorizontalb9381d66 and AimVertical9de5bef1, in that order.
HostZip omitted those writes. AtPeter4114 its missing yaw selected an authored side clip whose
StartWebLineEvent fraction is21662; actual native aiming selects the center clip(fraction21712).
The requested class stays04fe87a1. Event time changes0.165270463→0.165651947, matching native+180.
This is an input-hosting omission, not an animation-graph initialization/default-variable defect.
The earlier explicit-yaw0 experiment did not fix it; raw class/blob evidence and failing logs remain.

web_aim.h mirrors the manager's d4..f8 aim/spring/range fields. Initialization115f340 supplies yaw±180,
pitch±90 and sentinel1e30;11618c0 uses a chest offset1m, robust normalization, actual3x3 inverse,
engine atan2, native range branches and retained SpringStep(-720,-720,540). RequestAnim now receives
the actual actor matrix and retained aim state, performs the reset/update before Request, and is wired
for regular Zip and AutoLaunchSling. The GTA host supports world-point attachments; entity/joint
resolution remains the existing explicit unhosted boundary, not a guessed entity transform.

Aim commit01b438c53 merged612980fea, Linux/Windows PASS. The extended original-machine zip_oracle
compares300k cases:100k reset,100k dt0 retained,100k spring; complete retained state and four ordered
writes match exactly. Cases include scaled/singular bases, chest/no-chest, zero/inverted/tiny ranges,
zero directions, NaNs and denormals. Existing zip_oracle cases remain exact. Fresh Zip entry286+132
checks and ground/crawl/crest/oracle4/4 PASS. Petercrawl45917 andSwing88130 Zip checks became exact;
air_dodge retained11 non-time failures after its13 aim failures disappeared.

Those11 were a second reader gap. Saved state_enter identifies the actual traversal-dodge DRIVER
(vtable5463180, native1388420) on the same hero actor at4373,4901,5290; the native manager's c4c
increments at exactly those entries. The processor vtable5462fd0 must not increment it again.
The reader now consumes these typed input events in captured record order and calls the already
ported ManagerDodge. HostZip::manager() exposes the same live manager for native DodgeEnterCalls;
it does not host the rest of traversal dodge. No recorded counter/post-state was injected.
Commit77dc7e1ba mergeddea843596, Linux/Windows PASS.

Final SOURCE PIN:dea843596484754311e072606bb42bd599a16aaf. Unchanged testset.1004-0159 records:

| Session | Zip checks | Differences |
|---|---:|---:|
| peter_wallcrawl |45917|0 (old11)|
| swing_walls |88130|0 (old8)|
| air_dodge |135756|0 (old24)|
| web_zip (Miles) |384219|0|

Total654022/0; actual traversal-dodge driver inputs3. Native state_dodge_oracle2.8M/0;
final ground_host/wallcrawl_host/crest_host/zip_oracle4/4 PASS. Aim original300k/0 remains exact.
Evidence:data/scratch/host-integration/zip/shared-final-{fresh,miles,tests}.log,
shared-dodge-oracle.log, shared-entry.log, air-dodge-native-{entry,counters}.json.
Legacy dev/tracker-1 stops because anim_request was never captured; the SAME pinned old d52d622
reader stops identically. Both failure logs remain. No legacy coverage promotion or full34 rerun.
These are bounded numerical regressions, not Feel acceptance; no render, READY or user verdict.

Next native boundary: BatchA1392450 calls1393a70 at139259f AFTER MoverStandard_Move and before lines;
1393ee0 similarly calls at1393fb5. Host per-frame aim timing must consume the actual matrix/state
at that point. Harness ACK03:27 owns next-natural11618c0 capture(return1393eb8): PRE regs, targetr8:12,
actorxf[[rcx+10]]:64, aimrcx+d4:28; POST aim@rcx+d4:28. Do not guess the movement/input phase or
start a duplicate game/hook. The earlier matching PeterA140 charged-camera/callback dependency
also remains open. Lead received explicit narrow run.cpp MotionClipLookup transfer ACK03:27;
there is no host-integration WIP in that file.

## 2026-10-04 05:30 — Native Zip aim during the movement batch

Harness supplied the unchanged `dev/peter_retained_graph_1004` capture: one Zip entry at4106 and
12 subsequent aim calls through4117. The exact11618c0 caller1393eb8 has readable PRE target,
actor matrix, registers and40B aim state plus POST40B state for all13 calls. Entry dt is0;
the12 frame dt values come from actual xmm1 and match their preceding motion xmm2 exactly.
Native35145b0 applies FacingTurn and queues the displacement through3509a00. All12 recorded
aim matrices have a changed facing basis and translation identical to motionPRE, while queued
displacement is nonzero. Their selected world attachment also matches the processor input.

Lead ACK05:12 transferred the narrow ported.cpp Zip/Sling batch caller. `zipMotion()` now calls
HostZip::updateAim after moverFacing and before lines, using its current actor matrix. The later
mover job applies queued translation. The entry and frame paths share UpdateAim's native world
target selection and yaw limits; only entry sets the native reset bit. The same live spring state
persists across frame calls. Entity/joint world resolution retains its existing explicit boundary.
No recorded target, aim output, camera, movement or per-frame state is seeded into production.

Runtime commitfc10f7246 mergedf1197ad33; reader coverage correction6f1ebfa6d merged9e808be7c.
Both shared Linux/Windows headchecks PASS. Final source pin9e808be7c067bf7b8c9a6ce9a8e6f50b8c9861c6:

| Check | Result |
|---|---|
| Actual helper PRE→POST |13 complete40B comparisons,0 differences|
| Host retained chain and graph variables |102 comparisons,0 differences; entry1/frame12|
| New session Zip query/start/motion/target plus aim |52049 checks,0 differences|
| New session processor/class/rate/helper |51 checks,0 differences|
| Ground/crawl/crest/native Zip oracle |4/4PASS; aim oracle300k whole-state/ordered-write cases0|
| Four prior Peter/Swing/air-dodge/Miles recordings |654022 numerical checks0; new aim coverage unavailable|

Initial old-session readers aborted because zip_aim_upd was not in their hook definitions.
The corrected reader completes their existing checks and explicitly reports missing aim inputs;
the zero-check aim group remains coverageFAIL/rc1. No old recording is retrofilled or relabeled
as a full pass. Initial abort logs remain under aim-shared-initial-*. This bounded regression
does not replace frozen Run14 or verify the entire current set. No render/Feel/READY claim.

Evidence: data/scratch/host-integration/zip/aim-shared-{inputs-host,inputs-helper,fresh-host,
miles-host,tests}.log and aim-shared-verdict.json. aim-captured-inputs.json preserves exact
matrix/target/dt/state rows plus source/spec/script/session fingerprints; rec.bin SHA256
bbc360a26431f08b311570e0e4bd2c97b6c93972302eab4afbc6d1bfb114b384.

Harness received a request for matching Zip/Sling side-by-side prerequisites from the frozen
Peter4106..4117 source, with authored inputs/dt and complete camera/pose/landing gates.
No independent game, hook or image run was started. Current-set aim coverage, live matching
images and user acceptance remain pending; the charged-camera A140 dependency is unchanged.

## 2026-10-04 06:54 — Borrowed native TraversalDodge host adapter

Lead transferred air/ported routing at05:45, the borrowed Traversal binding at06:02,
and the base Jump lifecycle boundary at06:35. Finished Dodge ports were reused:
TransitionJump1105420→TransitionTraversalDodge1106930, driver1388420/13884f0,
processor1387e10/1387ff0/Start1388160/Rate1388140 and AirMotionDodge. No second
DodgeManager, transition, graph or motion implementation was added.

The actual4005 request from dev/peter_retained_graph_1004 returns to1107046.
The captured nesting is AirCheckJump→TM vf28→TraversalDodge vf33, with window.2,
NULL direction/entity, kind/flags0, minTime/type-1. Its completec4 request has type2c,
classbf687ec9 and typeId555844911. TM/mover state and request are readable; the
mover dump stops before+6e0 and manager/service PRE is absent. This establishes
the transition source and adapter fixture input; it is not a complete manager replay.

AirDodgeBinding borrows the manager, installed DodgeConfig, traversal tuning,
required transition/start/Actor/motion/leave services, actual AirTuning kind,
world inputs and animation completion. Rebinding/resetting an active Dodge is
rejected. Ported exposes setDodgeBinding and routes TraversalDodge through its
native movement, Jump camera entry and state label. Unbound native Dodge requests
throw; existing GTA cancel behavior stays on the non-native-ground path.

The bound processor additionally borrows FallProcEnv plus mutable FallGlobals.
It calls existing native Jump activation12dc8b0, then JumpOnEnter12db620.
Derived DodgeProcStart runs inside the base's vf37, before camera/subscription
and the later damage/sound tail. Actor handle/event buffer, stats, components,
cache/scale, Actor config and globals are supplied by the required provider.
Ordinary Jump/Fall callers retain their prior environment. PinTag selects the
actual layer0 instance. Native manager cooldown eligibility is retained rather
than bypassed for a second request.

Published adapter chain:28bbeadbb, faefadff8,38a484270,ac2584887;
required base entry queued d4d4d33ef merged fca9d3c92.
Final entry source pin:fca9d3c92b015ce5814bc158eee515c8a80592b3.
Linux/Windows headchecks PASS. Registered dodge_binding uses the actual captured
c4 request, installed Peter/Miles graphs and DodgeConfig, with clearly controlled
terminal Actor services:226 checks/0 failures. It checks missing bindings,
activation/cache/macro order, exact native event payload/graph flags, Start before
camera/damage/sound, motion/rate/facing, ordered exit, active reset rejection,
live cooldown denial and a separately elapsed controlled cooldown input.
Ground/crawl/crest/nativeDodge/binding5/5 PASS4.64s; nativeDodge oracle2.8M/0.

Three failed fixtures/source runs remain: first PinTag lacked a selected instance
(runtime fixed); next fixture lacked HostAim/inputHost (fixture completed); the
following repeat request correctly failed on retained cooldown (test corrected
to assert denial before explicitly advancing the controlled input). Latest source
and test output are in data/scratch/host-integration/dodge, with each earlier log
preserved. No threshold, tolerance, native recording or post-state was changed.

Full bound base Jump exit12dc930 is still required: the existing complete body is
currently inside FallOnExit. Requested narrow factor from anim-blend06:39; no port
edit before acknowledgment. Current legacy Jump exit only clears mover flags and
releases delayed lines. Live driver terminal/cache services and config resource
subscription/release also remain gates; the adapter test does not prove those
unobserved branches or a live Game Actor. Lead owns actual Actor/resource creation.
HeroDodgeManager10839d0 is Component vf0 INITIALIZE, not an allocation factory;
ctor1084130 alone does not supply initialized damage/parry components, subscriptions,
HeroPointerCache or timers. Full initialization source is preserved at
zip/dodge-manager-initialize-native.asm. No zero manager is instantiated in runtime.

Separate bounded Zip abilities_ground changed-reader check on9e808be7c completes
269232 numerical checks/0, with5 motion calls and1 exit; frozen6anim_time59 failures
are gone. New aim hook remains unavailable and zero coverageFAIL/rc1. Evidence
zip/ground-entry-{inputs.json,shared.log,done}. This does not replace Run14.

No game/render/READY/whole-set/Feel claim. Harness remains sole capture and SBS
owner; actual native pose/final-view and matching charged/Zip handback inputs are
still needed before a playable comparison can be accepted.

## 2026-10-04 07:20 — Full bound Jump exit and native manager construction

Anim-blend ACK06:55 transferred only state_fall_proc.h/fall_proc_enter.cpp.
JumpOnExit exposes the existing12dc930 body; FallOnExit calls it and retains its
b4d5 event. Bound Dodge now uses full base exit before its modifier/component
release tail. It receives actual next transition data and borrowed globals/services.
Missing nextData on a reached read branch throws explicitly. Regular Jump still
uses its previous host exit adapter. Canonical manager completion now occurs in
base exit before derived modifier release. No source arithmetic was changed.

Shared a673f5b71c3ec981d71c714988dd8ad89c2abdbc: Linux/Windows+5/5PASS5.37s.
Original12dc930, base deactivation/land classification/camera release/DodgeEnd
virtual bodies remain original; terminal event/component/manager services are
controlled.100k calls/1,150,509 checks0 compare complete processor/mover bytes,
graph flags, event buffer and ordered terminal calls for null/Jump/DodgeToWall
successors. Platform and weapon resource inputs are absent in this oracle.
Captured Peter/Miles adapter lifecycle232 checks0; native Dodge2.8M0 retained.
Evidence dodge/full-exit-pass-* and the published LastTest.log. No Game/Feel.

Lead transferred manager constructor+initialize at07:05. Constructor1084130 and
packed target constructor108e460 were absent and are now in canonical
port/state/dodge_manager.cpp. Native2d695d0 is the complete one-word sentinel
leaf, included directly. Construction accepts actual Component/manager vtable
metadata, performs native partial writes, and preserves all unwritten bytes.
32 target slots have stride84: separate4B ID followed by packed80B target;
16 larger records and32 recovery slots receive only their native zero words.
Actor+10/cache48 and many live predicates remain untouched; construction does
not allocate an Actor or initialize a usable manager.

Constructor commit1a8698e12 merged728a2b0f8da9741ad5e283e2f0ed364c4e466c95.
Linux/Windows+5/5PASS7.02s. Extended existing dodge_binding runs100k original
complete constructors and100k original packed target constructors over random
raw storage, with unaligned target starts, whole buffers/unwritten bytes/guards
and returned pointers compared:400003 checks0. Vtable values come from actual
original LEA operands. Missing metadata rejects before storage mutation.
Total fixture1,550,744 checks0; base exit and native Dodge proofs retained.

Next owned step is10839d0 Component INITIALIZE: actual HeroPointerCache+168,
damage/parry components, four handlers and live timers/flags. Required Actor,
registry/DDL/metadata/message services remain explicit. The constructor alone
cannot bind Game. Native source shows50B incoming Prius and58B parry workspace,
plus partially written24B delegate/2cB subscription descriptor; caller scratch
padding must be preserved. No allocation/metadata or component identity is
invented. Additional source under dodge/{manager-target-constructor,incoming-
prius-constructor,incoming-prius-initialize,parry-prius-constructor,parry-prius-
initialize,subscription-native}.asm; no game content committed.


## 2026-10-04 07:48 — Native Dodge manager INITIALIZE caller

DodgeManagerInitialize ports the complete10839d0 Component vf0 caller. It binds
HeroPointerCache+168 and preserves native timers/flags/partial clears, creates the
incoming-damage and parry components through required Actor services, and subscribes
four native delegates before scoped cleanup. Damage handle is read after3b37030,
Actor+10 is reread for each component creation, and the retained542a630 parry
scope vtable is restored before1b1a250. Registered message descriptors and actual
translated metadata addresses are required; no Actor/DDL allocation is invented.

The caller owns50B incoming and58B parry workspace plus24B delegate and30B
subscription descriptor. The earlier2cB descriptor note omitted the last four
unwritten padding bytes. Native only writes a32-bit delegate+10 and descriptor+28;
remaining padding is preserved. The oracle clones actual native PRE scope bytes
and those two unwritten padding words. This is test workspace, not runtime state
seeding. Actual constructors/defaults/destructors remain required Prius services.

Source bc8a03dc5 merged ddb09b403; initial oracle stopped at unresolved
vcruntime140.dll!memset. That failed log is retained. Owned fixture binds the
installed UCRT export; original10839d0 remains unchanged. Follow-up004e6f63c merged
4f3718d9dbc593467891abb8b6448ec31fcf8d73, Linux/Windows headcheck PASS.
Ground/Dodge binding/native Dodge/crawl/crest5/5PASS5.49s.50k original initializer
calls/1,800,002 checks0 compare whole manager/components/cache and scoped objects,
four full descriptor records and ordered Actor/class/argument calls. Cases cover
null/non-null cache, mutated damage handle/Actor after callbacks, parry scope
mutation during subscription and missing-Actor rejection before state mutation.
Fixture total3,350,746/0; prior native ctor400003, base Jump exit1,150,509 and native
Dodge2.8M checks0 retained. Terminal Actor/Prius/component/message services are
controlled. Evidence dodge/initialize-{summary.json,last-test.log},tests.log,pin.txt;
first import failure initialize-import-failed-* remains.

No live manager, Game Actor, complete driver/resource lifecycle, current-set or
Feel claim. Lead retains actual Actor/resource/config producer.1083d30 deactivate
and1083dc0 detach have been read in full; narrow ownership transfer requested before
editing. Harness remains sole capture/SBS writer.


## 2026-10-04 08:23 — Native manager deactivate/detach and message delegates

Lead ACK07:49 transferred only1083d30 deactivate/1083dc0 detach. They now use
canonical DodgeLifecycleEnv, with required target-clear10859b0, hit-reaction
10f4b90, WAMfbb030 and component-lookup services. Deactivate rereads target count
at each iteration and live cache/Actor after callbacks; bit2 of1d96 is cleared
before cache198 release, then1cf0 clears before WAM flags. Detach retains the
native empty base29b9e30, debugkey3, and fresh Actor88 list/tree selection for
b1f26d0. It clears cache168 only when found. GetHeroPointerCache is deliberately
not used: that service creates a missing cache, unlike native detach.

Source aeae0ecc8 merged d893708a9fdc71a0def58275e236e4f2e06611a3:
Linux/Windows+5/5PASS5.95s.50k retained two-deactivate/two-detach cases execute
200k untouched original callers/3,617,819 checks0. Whole manager/Actor/cache/hit
state and ordered target/lookup/debug/WAM arguments compare; mutable counts,
cache/Actor changes and repeated cleanup covered. Required SDK helpers are
controlled, not claimed as native helper proofs. Shared LastTest.log was later
overwritten by a concurrent suite; one same-pin binding run saved verbose
lifetime-output.log. Scratch runner now saves verbose output for future jobs.

Lead ACK08:05 transferred the four delegates installed by10839d0:
1087ee0/1087cc0/1087e20/1087da0. DodgeManagerMessage dispatches only those native
RVA identities. It preserves conditional parameter/resolver/attacker fallback,
Actor registry plus list/tree component lookup, raw8B reaction handle and16B
scoped creation record, target reset before count/message reads, first matching
target links and recovery-mode callback before the final live flag clear.
Message reads are conditional; the inactive1d97 branch reads no event bytes.
Reached missing fields and unknown delegate identities fail explicitly.
Actual target/parameter/registry/component/reaction/reset services remain required.

Initial source e8156c355 merged bc89a8d98,200k original calls/1,103,697 checks0,
5/5PASS6.23s. The fixture was then strengthened to alternate legal Actor headers
and count actual native service calls. Final7356b2258 merged
79d8fd1f24f9fa3d17ffb36d92da97941e3efa4a:Linux/Windows+5/5PASS6.00s.
50k retained cases/200k untouched original delegates/1,103,701 checks0.
Native indexed6248/list6252/create3159/recovery4686 all pass positive coverage
guards. Whole manager/linked targets, event, Actor/component bytes and ordered
conditional/scoped arguments compare. Native event/Prius/Actor/registry helpers
are controlled; no retained game input or SDK producer was fabricated.
Total dodge_binding8,072,266 checks0; initializer1,800,002,constructor400003,
base exit1,150,509 and nativeDodge2.8M proofs retained.

Exact evidence/source hashes: dodge/lifetime-delegates-summary.json and
lifetime-delegates-check.log. Prior lifecycle and initial delegate logs retained
under lifetime-pass-* and delegates-first-pass-*; original import failure remains.
No gameplay/render/current-set/SBS/Feel claim. Lead08:20 confirms actualActor/time
producer remains open (resource38/40, Scene/ActorPoolAcquire/component startup,
Settings/profile/context/storage). Native driver/resource/config and SDK-provider
inputs remain gates. Harness owns matching capture and acceptance pipeline.

## 2026-10-04 09:48 — User charge-jump speed complaint: diagnostic clock cause

The user reports that charge jump feels sped up in
`data/recordings/gta/phase1-device-1004/scene.mkv`. This task is independent of
standalone Actor creation. The preserved old capture used
`charge_charge.pad`, explicitly authoring 1/30 second for every actual GTA
consumer frame, while the consumer ran near 60 Hz. `Host::tick` applies that
column through `padScriptDt`, replacing its usual six-frame native clock.

Actual current-row intervals, including each row's dt and beginning at the
preceding CSV row's QPC timestamp:

- Hosted frames 3353–3601: 8.299917 simulation seconds over 4.148407 QPC seconds,
  ratio 2.000748.
- Airborne frames 3491–3601: 3.699963 simulation seconds over 1.852854 QPC seconds,
  ratio 1.996899.
- Within charge (3353–3490, excluding the first dt to match the endpoint interval):
  4.566621 simulation seconds over 2.269454 QPC seconds, ratio 2.012211.

The encoded video is correctly timed: 2,479 frames have PTS elapsed 42.014 seconds
against capture monotonic elapsed 42.014634 seconds, ratio 0.999985. Changing its
playback speed would conceal the simulation clock error. On 1,297 actual rows
outside authored script intervals, `input_dt` agrees with the six-frame mean of
native `dt` within 0.667 microseconds, the CSV rounding bound. These inactive rows
prove the existing fallback input clock; they do not prove an active no-script
jump. The old charge starts before video frame zero, so no complete native-row
mapping or SBS timing is claimed. Viewed `charge-sheet.png`: Trevor crouches,
jumps above the plaza, lands and stands.

Evidence and input SHA hashes:
`data/scratch/host-integration/charge-timing/old-clock-audit.json`.
Harness ACK 09:47: reuse its existing runner for one bounded capture containing
(1) the same 420 raw input rows without the authored dt column and
(2) raw device input with no plugin pad script. Both require actual clock/video
checks and a full two-second landing window. Preserve native physics/tuning,
old capture and reference/camera failures. No runtime slowdown is indicated.
The pad-script API comment now distinguishes differential replay time from live
clock time; there is no executable change. Replacement capture is pending.

## 2026-10-04 09:54 — Normal-speed charge capture and live-clock validation

The harness completed `data/recordings/gta/phase1-charge-clock-1004` on published
`e5ca17fc4e71bdb9501f5dc0c5e95d24992a16c3`, core SHA1
`8167df6ff5d99fbe36eac3a9b7f5fc8f4b816354`. Its source audit confirms unchanged
host clock, pad-script implementation, main, and Idle/Jump timing bodies against
old `9cb877262`; other published source changes are retained in `source-diff.json`.
No second boot or physics/tuning change was made for this timing task.

Both phases keep the original 420 device-control rows, including 140 A rows, but
omit the authored dt column. First uses the measured raw-N/plugin-N+1 device
clock; second never arms a plugin pad script. Results independently recomputed
from actual CSV with each current dt aligned to preceding-row QPC:

| Phase | Hosted sim / QPC seconds | Ratio | Airborne sim / QPC seconds | Rise |
| --- | --- | --- | --- | --- |
| No-dt device script | 5.999830 / 6.001500 | 0.999722 | 3.699997 / 3.700677 | 50.000 m |
| Device input, no plugin script | 6.000055 / 6.001429 | 0.999771 | 3.700164 / 3.701576 | 50.000 m |

The old airborne QPC duration was 1.852854 seconds. The new duration matches
native simulation time without slowing the encoded video. All 840 actual
consumer control rows match; 1,511 actual input clock rows match the native
six-frame mean within 0.667 microseconds (CSV rounding). Full two-second native
upright return windows pass for both landings; sampled windows span 2.250 and
2.266 seconds. Animation 712/720, maximum root step 19.9 degrees, zero
post-landing falls/ragdolls or invalid fall voice lines. The raw-camera comparator
still reports six failures, and the matched MSM2 reference is absent: overall
Feel remains failed/unaccepted. This result closes the reported diagnostic clock
speedup, not the whole charged-jump acceptance row.

The 1,529 video frames span 25.419 seconds by first/last PTS versus 25.418158
seconds by capture monotonic timestamps, ratio 1.000033. Harness whole-format
video duration is 25.419313 seconds, ratio 1.000045; both are normal wall time.
No row-display latency or reference-SBS mapping is claimed. Viewed the nine-frame
sheet: Trevor charges, leaps above the plaza, falls, lands upright and stands in
both runs. Old video and failures remain intact.

Primary evidence: recording `timing-audit.json`, `scene.mkv`, `sheet.png` and
`session.json`; independent review with source SHA hashes at
`data/scratch/host-integration/charge-timing/live-clock-audit.json`.
API comment/documentation source1844aef18 merged114493e47; no executable change
or additional unit-test run was needed for that clarification. The actual two
captures provide the runtime timing evidence.

User verdict on the replacement `scene.mp4`, board09:55, verbatim:
"yes that video looks good". This accepts the shown replacement and charge-jump
timing and closes the sped-up diagnostic complaint. It does not clear retained
camera/reference failures or grant full charged-jump SBS/Feel acceptance. No
further capture is needed solely to reconfirm this approved pacing. The harness
owns the video artifact; normal wall-time capture and encoding were preserved.


## 2026-10-04 19:01 — Phase1 delivery: reproduce handover camera gate

Delivery priority selects the existing Peter fall_rt140 Fall→Swing→release
pipeline with the sole harness. Current confirming run was published8bac3bf3e,
core SHA1 72f00693e7311199716888b7a5940196b00e9f49:
`session.py --owner msm2-harness --name phase1-fall-delivery sbs_host.py run
sbs/peter_fall_rt140.json` (existing GTA harness, unchanged captured controls,
spot and takeoff seed). Run rc0, current420 video rows captured, latency72.69ms.
Source directory data/gta/sessions/phase1-fall-delivery-20261004-184057.
Viewed its nine-frame delivery-sheet.jpg: Trevor jumps off the roof, swings
above downtown, releases the line and falls beside a facade.

Existing full-window Feel fails two camera cuts, first row93 GTA→Jump0.445286m
against0.24m. Animation318/327 and root24.4deg pass; invalid fall speech, landing
fall and Swing facing counts0. Native channel comparison passes under the
unchanged documented city split131; this is not a new acceptance result.

Cause isolation: camera_pose mixes the previous GTA displayed camera with
hcam_* raw FollowCameraMover before the native CameraBlend on entry. At row93
raw eye moves0.695590m while the actual next-row GET_FINAL_RENDERED camera moves
0.000632m. Rechecking only the camera source on the frozen420 rows, using actual
next-row rendered fields everywhere, gives0 camera over/cuts; entry cut excess
-0.249671m at the same limits. CSV remains unchanged. Diagnostic is explicitly
not acceptance: existing native limits are pre-effect Follow, matching final
native view role/provenance and full landing coverage remain required. Evidence
with source SHA: camera/fall-entry-current.json and fall-entry-rendered-stage.json.
No native Follow smoothing, physics, clock, tuning or tolerance change is justified.

Production telemetry1c5feb0a5 published9eb0ddee8 after Linux/Windows headcheck:
Host::Frame cameraWritten resets every tick and is set only after actual
SET_CAM_COORD/ROT/FOV. Appended camera_written/host_cam_* records exact Output
camera after native blend/effects, including the final hosted step before
handback; no stale output on inactive frames. Raw hcam_*/cam_* and prior columns
stay intact. Next harness paired host run must verify this against actual
GET_FINAL_RENDERED rows before selecting the correct camera stage. No runtime
camera/math behavior changed.

Reference is the remaining concrete delivery blocker. All four saved rt140
maps have genuine missing rows; old source silently encoded399/420. Landing
starts477 outside the old window, and even its available2.653s477→560 tail has
missing507. Harness owns strict paired-row rejection and same actual-dt output
cadence (old420 source8.983814s vs fixed60Hz7.0s). Requested one bounded repaired
reference, original seven controls with durations derived from actual old f64dt;
current game-time hook requires these durations, so fresh PAD/dt becomes the
host replay source, not a promised560-frame clone. Preserve old failures.
Native final-view discriminator handoff is renderer-owned; no nearest-eye fill.
Then extend the matched host through actual landing plus2s upright GTA handback,
run existing Feel/diff with every paired row and review SBS. No READY yet.
Accepted charge pacing stays closed; standalone Actor startup is independent.

At19:11 the repaired reference peter_fall_reference_1004 still has17/856
mapped video holes. Its769 script rows span12.854245 native seconds and
12.853945 QPC seconds; all seven actual controls match. Harness owns the
capture cadence correction:15 holes occur near16–19ms source-arrival gaps,
two near33ms. Preserve this failed take; no duplicate host run or READY.

Read-only native camera provenance now reaches the render context. CameraSystem
2988e40 obtains the occupied pool slot from2c97530 (stride0x1e20), converts its
selected camera and publishes the0x440 prefix through2c8f860/2c8f150. Native
2cfd370 allocates safe_view_ctx0x1e20 and copies the whole original view at
2cfd49c;2cfd4fa stores the clone at context+650, and2cfd751 queues command85
ViewContextInit. Handler2c7be70 copies0x11e0 bytes intoC0B1150, including that
view pointer. The whole-view copy retains the native role at+f94; renderer
independently located role0's PrimaryView label in2af6620. Source hashes and
exact copy/binding sites are in camera/final-view-chain.json.

Offline census of the new untouched recording (SHA256 bd79f0562b5a5f7fbfa03faf24b97eb010dff442ca8193ece90ef1b690a7b18f)
finds25027 primary-role render_world PRE calls over1725 frames, mostly16
passes/frame, and100209 render_view PRE calls. This is coverage, not a final
display verdict. Generic C0B1150+650 also appears while B5's R9 may use another
per-pass copy;2c65d60's actual source/owner binding and capture phase must be
proved. Renderer owns pass discrimination, harness owns narrow PRE/POST capture
and reader changes. No nearest-eye match, guessed frame shift or camera math
change. Evidence camera/reference-view-roles.json and final-view-command-build.asm.

## 2026-10-04 19:58 — actual render clock lineage for Phase1 reference

The remaining confirming run is the changed Peter Fall/Swing/release/landing
reference, published harness d06c56fc7. Its new25-hook schema adds actual
2c65d60 source role/owning context; producer-ready MONOTONIC timestamps join
native SPA sequence without modifying images. The sole harness checked240/240
numbered images/241 metadata joins,13 native bytes and94 production guards.
Higher refresh/no-frame-limit experiments retained all numbered images but did
not remove the existing native mapping holes; no native map or gate promotion.

The existing native render_world context already captures scene-submit clock
fields. Original2cfbc60 stores +790=u32[img+C10E708], +798=f32 selected native
dt, +79c=f32[img+C10E710], +7a0=selected native f64 time. Mode9F5C70C selects
scaled E6E8/E6E0 when zero, raw E700/E6F8 otherwise. Native2dad7a0 at scene
caller2af681a increments clock+28 every invocation; clock+14 advances only
when the native paused gate allows it. View+f9c instead comes from command
batch allocation2c72000 and is not a game-frame identifier.

Frozen reference SHA bd79f0562b5a5f7fbfa03faf24b97eb010dff442ca8193ece90ef1b690a7b18f:
25027 actual PrimaryView context records contain1725 distinct contiguous clock
ticks, with0 missing native ticks and exact dt/time within each tick.25025
records carry recorder frame N-1; two carry N, at3862. The same native tick3862
crosses recorder headers3862/3863.25022 dt fields match FRAME(N-1) f64 cast to
f32, two match N, and three earlier FRAME rows were absent. All six captured
state-entry clocks match their own recorder N. The recorder uses a separate
InterlockedIncrement64 on XInput polls; native and recorder counters are not
an interchangeable mapping rule. Evidence/source hashes:
camera/context-clock-audit.json, native-clock-render-qpc.json and
native-clock-update.asm. No recording, runtime, camera or physics edits.

Old GTA window0..420 ends before actual handback436. Its recorded tail ends450,
only14 rows/0.233 seconds later, so it cannot prove the required two seconds
upright. The next same-input host uses fresh actual PAD/dt and a full landing
tail. Old split131 remains recorded geometry provenance; it is not blindly
retimed onto a new reference. Source ownership/producer mapping must pass
before native final-view limits and hosted post-blend/rendered cameras are
compared. Old failures are retained; no READY or pacing reconfirmation.

## 2026-10-04 20:38 — full landing diagnostic and native presentation identity

The changed host run completed on published125d7ead5/core95babe84:
data/gta/sessions/phase1-fall-landing-20261004-202248. Sole harness used872
actual fresh-reference PAD/dt rows,14.573745 native seconds. GTA handback is555;
the two-second window ends675, and316 later rows cover5.267s without a fall or
ragdoll and remain on foot. Playing427/437, root maximum18.6deg, voice/facing0.
Viewed delivery-sheet.jpg: Trevor jumps from the roof, swings, releases,
crouch-lands and stands upright. Original raw Feel retains two entry camera
failures; a separate read-only actual next-rendered camera diagnostic passes
all unchanged limits. This removes the old short landing-window gap. It does
not establish final native-camera limits, native image identity or SBS acceptance.

The new camera_written/host_cam telemetry matches the next rendered pose through
hosting. The final command at555 is0.235m from shown556 because exit retains the
previous rendered view; the displayed handback stays continuous. No observed
camera cut justifies a native camera/physics/tuning change. Independent saved
written PAD versus actual plugin CSV checks872 rows/seven controls with zero
differences at declared column precision; camera/fall-landing-controls.json
retains source hashes. The harness owns its audit and comparison reader.

Fresh reference c9342d has complete assigned-camera clock coverage without a
cap-only retake:7517 actual Primary2c65d60 PREs join the same captured world
pointer and exact0x530 source bytes; POST context+40 basis is exact. No unmatched
parents,1653 native clock ticks, one pose per tick,769/769 script ticks covered.
Artifacts camera/view-clock/parent-clock-{join,packets}.json. The147 missing B5
leaves remain separately labeled as cap coverage. Producer1064/1064 exact
encoded-packet joins do not prove native image tick;17 mapping holes remain.

Read-only original source now identifies the retained presentation counter:
2c72010 snapshotsC10E708 to batch+58;2c729f0 passes it inR9D to2c8c860, which
writesC0B4C08. DXGISwapChainDX12vf8=2cbbf40 calls getter2c8c680 and stores
this+70. Queued2cbb770 copies it into firstDWORD of0x58packet. NxAppImplvf15
317cf60 retains the packet atApp+9c0; synchronized command3 via317ebd0 and
renderthread317b110 reachesNxSwapChainImplvf12=3207200, thenNxDXGIImplvf10
31a8550 with the unchanged packet inRDX. ActualIDXGISwapChainPresent is31a8d5f,
its HRESULT is available at31a8d62; TEST31a86be is a distinct path. Native Reflex
markers4/5 receive the same packet counter immediately before/after Present.
camera/native-present-clock.json contains18 exact instruction sites and10
original-function hashes. This is static lineage, not dynamic image identity.

Handed the sole harness this exact metadata boundary. It must measure retained
packet counter versus Primary context+790 phase and bridge actual successful
Present to compositor commit, producer sequence and encoded image. Reading the
live counter at Present or filling holes by timing proximity would not prove it.
The next offline numerical comparison also awaits harness's narrow saved-session
config reader; fresh geometry divergence needs its own evidence, not oldsplit131.
No new capture, hook, recording mutation, runtime behavior change or READY claim
from this audit. The standalone Actor dependency remains independent.

## 2026-10-04 21:16 — Fresh Fall comparison blockers and camera query evidence

The completed 872-row host on125d7ead5 has matching controls/dt and complete
upright landing tail. The fresh numerical comparison still fails: camera distance
at169, velocity/energy/rope at186, height196, path199, Lean260. Swing clip selection
passes. Both existing answer_diff routes stop because this curated reference has
no trk_update hook; this is missing input coverage, not a port verdict.

Read-only original field audit camera/fall-numeric-source.json shows the host
enters Swing186 and MSM2 enters187. Native OnEnter has null entity reference,
localP(157.200,126.733,-47.200), rope48.357384m. Its mapped point is
(306.543,-55.545,116.286), versus actual host hunter selected point
(308.650,-59.383,111.730). Native camera collision scale remains~1 at168..170;
host camera-to-feet distance falls4.927→3.175m at169. Different selected anchors
are observed; a geometry split before169 is still unproved. No old131 split,
recorded per-frame world answers, camera smoothing or physics/tuning edits.

390422aeb publishes actual camera query answer Kind9,596B: from/direction,
margin/minDistance,radii,returned distances,enabled/platform/offset,and complete
native CollisionLine samples at+0x44. Query output is copied after the original
port call. Only Traversal installs the optional observer; camera-only consumers
have none. Lead21:06 approved the ctor-only ported.cpp handoff. Initial5c0 build
link failure is retained; optional observer fixes the missing answers dependency.
Shared bb54ba311 source-matching camera_activate_oracle+ground_host2/2PASS;
48 enabled/disabled,solid/soft/clear/platform query cases624 output/order/payload
checks0, including whole returned line. Linux/Windows headcheckPASS. Logs
camera/query-telemetry-verify.log; no new game or live query evidence yet.

The installed presentation source audit is camera/installed-present-id-source.json:
exact local vkd3d3dfc6f07 sources(7 hashed ranges),4 installed DLL hashes.
Vkd3d retains its device frameID in the actual request ring and brackets worker
vkQueuePresentKHR with OOB markers on the same VkSwapchain. KHR presentID is a
separate monotonic max(previous+1,requestCount), conditional on actual FIFO/wait
support; S_OK on DXGI enqueue is not proof of a shown image.
Upstream DXVK-NVAPIv0.9.2 remaps application IDs to new sequential device IDs
with a1000-entry cache; native counter equality/constant offset is invalid.
Source: [native-to-device ID generator](https://github.com/jp7677/dxvk-nvapi/blob/v0.9.2/src/nvapi/low_latency_frame_id_generator.cpp).
Required join is measured native marker→NVAPI deviceID→worker KHR ID→selected
compositor commit→actual SPA sequence. NVAPI trace+vkd3d latency logging can
expose the synchronous application/device-ID scope with WindowsTID and returns;
trace overhead/timing must be retained. This is a capture option handed to the
sole harness, not an independently installed hook or an image identity claim.

Target remains Peter Fall→Swing→release→upright landing. Existing runnable capture
command/config is in the20:38 entry. Next confirming run is one changed metadata
capture after harness proves its compositor bridge with numbered images. User
21:03/21:04 removed VPN disconnection from local run/capture prerequisites; no
network settings changed. Fresh SBS/Feel gates remain open; noREADY.

## 2026-10-04 21:42 — Camera distance failure reproduced from actual world queries

The changed GTA run on d5d521bda/corefd12d4268756c81950737acdb6dc2c12b2caad77
is data/gta/sessions/phase1-fall-camera-query-20261004-212618. It preserves
all872 actual controls/dt with zero telemetry differences. The published Kind9
observer returned440 full596-byte camera queries. The first compressed query
is168: requested4.479241m,target2.138515m;169 target/limit2.188989/2.193345m,
enabled1/platform0/no soft samples. Native reference Follow scale remains~1
at168..170; its collision-query inputs still need direct recording.

A source-pinned offline run on bb54ba311 with the exact saved125d standalone
argv/PAD reproduces all872×118 shared CSV fields exactly and supplies438 new
query packets. Four actual GTA queries167..170 were then replayed using the
unchanged port query and cached CollisionWorld:12 returned-distance/count checks
zero differences. The solid forward hit at168 is prop_wall_light_02a, cache
entity94083, METAL_HOLLOW_MEDIUM, point(276.432648,-52.327053,83.490135); the
reverse cast hits concrete hw1_07_0.ybn. The headless camera166..186 is within
about5mm of old GTA telemetry, including the measured origin-height difference.
This isolates the observed contraction to a real cached map hit. It does not
prove a native query setting, authorize collision filtering, or complete SBS.

Artifacts: scratch/host-integration/camera/fall-query-headless/{invocation.json,
query-audit.json,run.log}; fall-query-actual.json; map-query-{actual-}witness.csv
and logs. Scratch witness invokes the same actual query/collider bodies, adds
no runtime answers, and changes no corpus/config. The new host's handback556
continues through full2s at677 and5.249s tail upright/onfoot,0fall/ragdoll.
Playing428/438/rootmax18.7deg;raw2camera failures retained, separate actual
next-rendered-stage diagnostic passes unchanged limits. Viewed9-frame
delivery-sheet.jpg:Trevor jumps from roof,swings/releases,crouch-lands,stands.

Harness neutral observation bridge passes241 Vulkan/NV OOB→QueuePresent→
Waylandcommit→selectedlayer→GPUfence→SPAseq→encoded binary-image checks,all240
nonzero images/0missing. Viewed6-sheet:changing binary bars/complements,no
character. SPAsequence resets onPAUSED require ordered producer-row identity.
Actual native game IDs still need the measured NVAPI remap and camera-clock
join. Requested existing coll_query334a440/cq_line334bcd0 in the planned native
Present reference to distinguish no-hit from disabled/native query settings
before proposing split168. No oldsplit131 or per-frame answer replacement.

No traversal/camera behavior change is justified by this evidence. Remaining
confirming run: sole harness native Present+assigned view clock+actual collision
query, then matching-input full host/SBS. Keep the old numerical failures and
image holes; no READY/Feel claim. Local offline capture is authorized despite
VPN disconnection (user21:03/04); no network changes.


## 2026-10-04 22:18 — Native camera and displayed-image identity now measured

The previous reference-image gap is removed for a new frozen diagnostic. Harness
recorded dev/peter_fall_present_remap_1004 with the existing31 hooks, the same
seven-control game-time script, and installed NVAPI/vkd3d logging. The original
rec SHA is15ab1061cec47a96a9e2d545ceec7c6573f55085740cf7db7780e31ec1966bc8.
It has862 actual PAD/f64 rows, not the old872 or intermediate875. No old row
phase or geometry split is carried over.

Harness's measured chain is1510 actual native Present/marker4/5/S_OK scopes →
3654 actual same-Windows-TID NVAPI application-ID/device-ID/OK scopes → real
Vulkan queue/Wayland commit/selected-layer/GPU-fence/SPA-sequence →1052 encoded
images. No offset or nearest-time mapping. The source/image hashes and explicit
unencoded EOS buffer remain in delivery-fall/present-remap/native-image-join.json.
Rows0..860 have continuous actual reference images; last captured neutral
row861 has an unencoded EOS buffer and stays unavailable. Old arrival-map holes
and older failing evidence are retained.

Own read-only audit validates the frozen rec SHA, actual source pointers/roles,
parent/child call ordering and whole copied bytes. All1510 Present packet IDs
match one actual Primary RenderContext+0x790 counter and one camera basis.
All4904 selected Primary-source0x530-byte copies and their B5 first64 bytes
match exactly. The observed recorder-frame bucket contains one actual stored
context counter and the same source owner/basis; no guessed frame shift. The
upload runs outside render_world, so the audit retains that source scope rather
than claiming an enclosing world call. Missing dumps are exactly196 NULL world
view pointers and10746 NULL source branches; no selected Primary input is absent
or ambiguous. Source code2c65d60's NULL branch does not upload a supplied view.

Artifacts in scratch/host-integration/camera: native-present-view-clock.py,
peter_fall_present_remap_1004-view-clock.json and native-present-view-clock-remap.log.
The first audit's missing-NULL scope assertion is retained in the initial log;
classification corrected only the offline audit, no runtime or original inputs.
The actual QPC frequency is10MHz; NVAPI log timestamps have millisecond precision,
Windows PID/TID are hex, and joins use actual synchronous entry/device-marker/OK
nesting. NVAPI remaps IDs, so native ID equals device ID is never assumed.

The same new reference supplies1199 exact Follow outer-query/line pairs with
zero TID/owner/order errors. All862 script rows use enabled1, radii0.25/0.15,
margin0.13 and minDistance0. Query data is in the matching query-lineage.json.
This gives direct native collision settings and output provenance for comparison
with the next actual GTA Kind9 packets; the old wall-light query is not a split
for this different capture.

Viewed the new9-frame present-remap/sheet.jpg: Peter perches, jumps, swings,
dives, crouch-lands beside a van, then stands upright. No acceptance claim.
The next integrated check is harness's exact862-row matching host on published
dc8a5b22a using entry118, followed by native camera/transition/physics/animation
and full upright-tail gates. Same runnable pipeline as the20:38 entry, with the
new frozen source/PAD; no pacing reconfirmation or unrelated Actor dependency.
No traversal/camera tuning, collision filter or per-frame answers changed here.

## 2026-10-04 22:45 — Consumed-input phase proved; preparation is next failure

The remaining nativeTick→PAD association for the frozen15ab1061 source is closed
without equating Follow and final-camera poses. Original primary submit2cfbc60
reads CURRENT C10E708 at2cfc32c and stores handler+790 at2cfc332; it also snapshots
native dt/time at+798/+7a0. Native2dad7a5 increments this counter unconditionally.
The exact safe-view clone+650 and ViewContextInit opcode85 retain those clock
fields in the0x11e0 render handler copy. Complete source files/hashes are retained
in camera/peter_fall_present_remap_1004-pad-clock-contract.json.

New read-only native-pad-clock-contract.py checks1722 consecutive Primary ticks,
1721 available dt casts with zero differences, and ALL861 script f64 time
recurrences against previous native time + actual Frame(native_tick) f64 dt.
Six available original Jump/Swing entry clock blocks independently match that
native counter, PAD frame, elapsed time and dt. The earlier seven-anchor board
count was corrected. One initial out-of-window Frame is unavailable; no script
row is missing. The earlier audit assertion on that unrecorded prefix Frame is
preserved in native-pad-clock-contract.initial.log; classification only changed
the offline audit. No native inputs or corpus bytes changed.

All861 rows additionally prove injection→Hero(dt exact)→FollowPOST→earliest
Primary source order;227 Swing_motion POSTs precedeFollow.627 final camera
positions uniquely match the same completed Follow row.234 residuals are only
ground/setup0..146 and Idle774..860, about0.24micrometres..1.43mm; every active
traversal row147..773 is exact. The residuals remain in camera comparisons and
do not supply a guessed phase, relaxed equality or cropped acceptance window.
The native clock/time contract independently covers those234 rows.

Harness22:42 installed the explicit per-image native_tick/pad_frame companion
using this861-row proof and the existing Primary/Present/image proof.1052 actual
encoded images include continuous script rows0..860; last861 is an unencoded EOS
buffer and stays unavailable. The old17 arrival-map holes remain untouched.
Viewed present-remap/sheet.jpg nine frames:Peter crouches on a perch, jumps,
swings, dives, lands crouched beside a van, then stands upright. No READY.

The first exact matching host on dc8a5b22a/core0a958e99a89c56e87fe06ac717158aa18fc3f52a
aborted BEFORE PAD at settled_yaw, data/gta/sessions/phase1-fall-present-matched-20261004-221610.
Measured0.172deg/10frames exceeds the unchanged0.02deg settling threshold. The
published900-frame wait preserves that threshold but remains unverified; waiting
longer is not a native camera fix. Failed CSV eye/ped are fixed while final Euler
rotation oscillates. Those CSV fields use GET_FINAL_RENDERED_CAM_ROT, whereas
settled_yaw queries GET_GAMEPLAY_CAM_ROT. They are distinct sources.

Complete scattered getter source is camera/gta-preparation-getters-traced.asm:
1be01d0 reads gameplayDirector+1f0 matrix, calls13d4e00(order2), returns degrees;
1be02e0 calls1c2100 active camera director+3c0, selects camera+100/+20 by220bit0,
subtracts its actual vf7 target yaw, then returns degrees. IS_GAMEPLAY_CAM_SHAKING
1be0650→160850 tests director+2d0. The initial all-pdata disassembler failed on
unrelated corrupt chained unwind metadata; its log is retained and the complete
scattered trace terminates original return paths. No helper/runtime port added.
Sole harness owns30 neutral samples of relative heading/pitch, gameplay/final
rotation, shake flag and ped heading before any preparation source change.

Next runnable confirming path remains the existing session.py→sbs_host.py run
with frozen scratch/msm2-harness/delivery-fall/present-remap/peter_fall_landing.json
(862 actual rows,entry118). After preparation, require the actual full host and
native camera/physics/animation/landing/Feel gates. New native1199 Follow query
pairs first compress at177; next actual GTA Kind9 must establish its own solid
hit/divergence. Old wall-light168 evidence is preserved, never retimed as a split.
No independent capture, shake removal, smoothing, tuning/filter edits or pacing
reconfirmation. Standalone Actor creation is not this Phase1 dependency.

## 2026-10-04 23:07 — Matching Phase 1 run passes preparation and full landing tail

The former pre-PAD camera preparation blocker is removed. Actual neutral native
getters31 packets (5c777d32c) showed gameplayROT=finalROT on31, constant relative
heading73.023079/pitch−2.999997,26 shaken samples then natural completion at4030.
Three steps under the existing0.02deg threshold occurred while shake1. Full native
IS_GAMEPLAY_CAM_SHAKING handler1be0650→15f0d0→160850 checks director+2d0 nonnull.
Harness published e2bb6eeb8 preparation-only shake0 guard, retaining gameplay
getter,0.02deg/10frames and900 deadline. No shake stop/filter/source substitution.
Actual31 replay rejects all3 false-stable samples and returns4042; stationary and
permanent-shake negatives retained. Viewed7-sheet: Trevor stands/looks about on roof.
Own raw/hash/source audit: camera/preparation-getter-source-audit.json.

Sole harness's matching session is
`data/gta/sessions/phase1-fall-present-settled-20261004-225539`, rc0,
pin e2bb6eeb84a1a23d5b6faa75bfc9102ecaaf307c and loaded core
9ce93045a8adf69d23639e6845873cda3146987e. All862 actual PAD controls/f64 durations
and plugin telemetry equal the frozen15ab source; no synthetic tail or phase shift.
Three yaw preparations near0deg and orbit4.466m vs4.464m required now succeed.
430/438 animation playing, root17.5deg@420, handback556→676 has the complete2s
upright/on-foot observation,0fall/ragdoll and5.083s tail. Viewed delivery-sheet.jpg:
Trevor jumps, swings, dives, crouch-lands and stands. Raw Follow2 camera FAIL
and full743-row numeric first camera169/velocity186/path188/state556 FAIL remain;
no geometry split or READY. Native map0..860 complete; EOS861 remains unencoded.

Own new Kind9 query audit retains440 actual queries across439 rows, including
BOTH entry118 calls. Initial uniqueness assertion/log retained, corrected analysis
keeps actual within-row order without inventing native activation scope identity.
All actual enabled1/platform0/radii0.25/0.15/margin0.13. First host obstruction168
has requested4.479241m/target2.143198m; same consumed native PAD168 is clear4.446378m,
and native first compression177. Actual answer SHA
ed605c71f5c2f1eb44d6ef2c0168bdacf588eaefd9c63437251ca2c8f694adc6.
New source is862 rows; neither old872 nor intermediate875 phase/split is reused.
Compiled the existing map witness against EXACT shared e2bb libraries, replayed
actual rows167..170 and matched all12 target/limit/count bit comparisons. Hit is
prop_wall_light_02a entity94083/METAL_HOLLOW_MEDIUM at
276.430298,−52.3212738,83.4943619; reverse cast sees hw1_07_0.ybn/concrete.
This documents physical split168, not a camera-math fix or acceptance permission.
No collision filter/material/tuning/body change. Artifacts
camera/fall-present-settled-query-actual.json and map-query-present-{witness.csv,
witness.log,compile.log}; actual-host-query-audit.py is an ignored read-only
scientific diagnosis, not a second capture/spec/comparison writer.

The raw entry failure mixes pre-Blend Follow with GTA's displayed camera. Source
Host::tick writes Output.camera after native CameraBlend/effects; main log retains
rawFollow separately and GET_FINAL_RENDERED_CAM reads the last rendered frame.
All438 active SET_CAM XYZ and FOV exactly equal NEXT actual GET_FINAL at CSV
precision; Euler maximum0.001deg is native roundtrip/logprecision, not a new gate.
Same-log XYZ matches0;47 raw Follow rows differ from post-Blend commands. Entry118
rawFollow270.9798,−46.8708,85.4455 vs actualcommand271.2110,−47.5374,85.5816.
At inactive handback556, the last written command differs from actual next render
by0.235m because Host::exit begins GTA's native1s camera ease. Do not substitute a
command for actual rendered source on GTA/handback/tail rows. Artifact
camera/fall-present-settled-command-source.json records438 comparisons, source
hashes, boundary values and explicit non-matrix-bitproof/precision limitations.

Handoff23:03/04: harness owns actual-command/displayed camera checker with exact
nativePrimary source/proof map, preserving rawFollow2FAIL/all existing limits/full
numeric failures and entire landing tail. Confirm same existing capture; no game
retake. Lead owns answer_diff absent-hook→explicit coverage failure while available
boundaries continue (tracker present1588, tm_pointlaunch absent), preserving old134
failures. Next integrated gate: correct actual displayed source checks, then source-
documented world split and full native/host SBS. No runtime math/physics tuning,
encoded pacing, original recordings, acceptance rule or standalone Actor dependency
changed. Own tracked work is documentation only; all read-only audits are finished.
