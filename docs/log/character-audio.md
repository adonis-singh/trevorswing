# Character audio

## 2026-10-03 20:05 — Astra migration and native positioned geometry

Read character-audio migration/complete source swing-port handoff and current audio log.
Both worktrees clean; source's packed-codebook, attenuation, HDR and parameter ports
already preserved on main. No surviving audio worker/job found; no game started.
Scope transfer announced on board; graph/common readers remain anim-blend.

First commit e5e5a9083 published d6bfebdfa: geometry4db82a0, spherical angles4dba790,
built-in dispatch4df7d60. Shared Linux/Windows headcheck PASS; CTest position,
attenuation and parameter oracles3/3 PASS. Geometry400k cases/1.6M checks/0;
portable targeted arithmetic linked to shared oracle libs also1.6M/0.
Logs data/scratch/character-audio/{shared-position,position-portable}.log.

Follow-up adds native listener transform setter4dbbbf0 and strict recorded reader.
Targeted oracle linked to published libraries400k cases/2.2M checks/0. Shared follow-up
and portable setter checks pending. Native angles use listener while optional probe
changes attenuation distance; same-owner scale avoids multiplying emitter scale twice.
No inferred distance law or std trigonometry used. Full ray bytes are compared.

Requested bounded ak_ray_position capture from msm2-harness, with exact label/offset
schema on board. Reader rejects missing nonzero probe/owner targets. No recorded
geometry replay yet; no render, audio mix, gameplay integration or acceptance claim.
Next: per-listener ray selection/spread/focus normalization and Player binding lifecycle.

Follow-up fe865f764 published052d67acb Linux/Windows PASS; full existing Wwise suite
11/11 PASS (16.55s), including2.2M geometry/setter checks0. Portable setter2.2M/0.
Logs wwise-suite.log and position-portable.log. Strict replay source compiles;
required recording still pending. No new game or render.

Per-listener selection4dbaa70 and spread/focus normalization4db85c0 implemented.
Targeted native+portable checks400k geometry +200k selection cases each:
4,004,194 checks/0;0..16 rays including empty/filter-none, routes0..4, minimum
tracking, arbitrary IEEE gains and clamp inputs. Linked existing shared oracle
libraries; shared publication of this addition pending. It leaves panning/channel
matrices and Player binding open. RE chain for next step in scratch/character-audio:
ray-geometry.asm is4db9730 panner dispatch; panner.asm is2D fallback4db9570;
source swing-port/attenuation_rays.asm is spatial preparation4db7870.

## 2026-10-03 20:15 — Spatial frame preparation

Selection/spread1c7301ee3 published070ff631e Linux/Windows PASS, shared position
oracle4,004,194 checks/0. Then ported native4db7870 preparation into the same module:
source frame composition, listener-relative/nonoriented/oriented emitters, exact
scale/distance, curve aliases, spread/focus and channel mask. Original native table
builder/evaluator execute in the oracle; no preparation math callbacks are stubbed.
700k combined cases/4,303,579 checks/0 native and portable. Includes100k preparations
of1..8 rays across both float modes, varied curves/interpolations and special source
orientation values. Evidence position-oracle.log, position-portable.log; shared
publication pending for preparation. Existing suite052d67acb11/11 remains valid.

The recorded reader correctly rejects old dev/swing-contexts (no ak_ray_position),
0 rays/2 failures, rather than claiming an empty pass; position-missing-hook.log.
New source capture remains harness-owned/pending. No Player or audio/render claim.
Next downstream native panner4db9730 calls4dc50e0 (speaker-panner.asm),4db8a30,
4dc7f10; the2D fallback is4db9570 ->4dc79d0. This is necessary before full positioned
Player wiring. Parameter manager subscriptions/value propagation also remain open.

Preparation ac6eebdba published7d4e578c1 Linux/Windows PASS; shared position oracle
4,303,579/0 (shared-spatial.log). Harness added the requested capture and recorded
dev/swing-ray-position681 pairs; its shared replay audit is running. Anim-blend owns
retaining common suit switches/conduit overrides/RTPC fields, acknowledged20:21.

## 2026-10-03 20:27 — Gameplay parameter cache

Added SoundSourceComponent SetParameter2d38870/2d38900 and ResetParameter2d38590.
Native30838d0 is a TLS thread-id comparison; its result is an explicit environment
input. Other-thread calls queue to component1c without touching the cache. On the
designated thread, first matching parameter hash wins; active equal **or unordered**
values suppress updates. Existing entries preserve name and unrelated flags; new
entries retain reserved bytes and use native final-build name. Capacity overflow
only logs; reset clears active bit and fans out only when previously active. Ordered
source callbacks are2d53300/2d52830, queued callbacks2d4c400/2d4c390. These boundaries
remain unported here; no silent Player fallback or gameplay-host edit.

Original executable lookup/dispatch/cache logic runs in sound_source_oracle; only
thread query, lower dispatch and diagnostic logger are captured boundaries. Native
and portable each200k scenes/2.4M chained operations/10,198,326 calls/7.2M checks/0.
Whole cache+guard bytes and component compared after each operation, both float
modes,0..16 sources/cache slots, duplicates,full capacity,reset/set cycles,IEEE data.
Logs sound-source-{oracle,portable}.log. Shared publication pending.

Sound cache fb018791d published3ee51f380 Linux/Windows PASS; shared
sound_source_oracle7.2M/0 (shared-sound-source.log). Harness shared469066f63
recorded geometry dev/swing-ray-position681/0,0 incomplete,486 same-object;
all probes native-null. Audit scratch/msm2-harness/swing-ray-position-inputs.json.

## 2026-10-03 20:33 — Channel matrix prerequisites

Native DefaultMatrix4dc79d0 (including sparse ambisonic channel order), LfeMatrix
4dc7e50 and SpeakerMatrix4dbf660 ported. Exact native coefficient tables for18
speaker positions, seven downmix layouts, separate height-speaker identity pass;
unwritten rows/padding remain unchanged. Unsupported table extent/short buffers
fail explicitly. wwise_matrix_oracle runs original full helpers plus actual UCRT
memset:400k cases/600k whole-matrix+guard checks/0. Evidence matrix-oracle.log;
shared publication pending. No float arithmetic in these helpers: coefficients
are copied bitwise. Source-position panner4dc5690 remains open (2292 instructions,
cache/speaker configuration dependencies in pan3d-core.asm). No centered-mix
fallback or positioned-playback claim.

Matrices b33dbdf41 publishede480ecfac Linux/Windows PASS; shared
wwise_matrix_oracle600k whole matrices0 (shared-matrix.log).

## 2026-10-03 20:40 — Directional panning math

Added native direction rotation4dbf2d0, sample transform4dca600, zero-spread
sample generation4dc4540 and horizontal pair power4dbe1d0. Direction rotation
preserves near-axis,zero,NaN/signed-zero branches; transform preserves fourth
lanes and original unrolled operand order,in-place too. Pair selection uses exact
native half-plane tests and last-pair fallback; epsilon,power normalization and
ordered possibly-aliased channel accumulation preserved. Native source/output
speaker caches remain caller inputs; no hardcoded stereo pan law.
Native+portable each400k cases/2M whole-output checks0 (panner-{oracle,portable}.log).
Original arithmetic runs; only Windows small-stack probe bypassed for Linux.
Shared publication pending. Next device horizontal pair builder4dc1f20, which
uses existing SinCosF-compatible packed CRT routine5067ac3; then spread samples
and full4dc5690 dispatch. The larger panner and Player lifecycle remain open.

Base panner609550f75 published901b73db9 Linux/Windows PASS; shared2M/0
(shared-panner.log). Added horizontal speaker-pair builder4dc1f20: exact channel
rings2..7 and matrix inverses from actual device angles. Initial SinCosF reuse
failed22/400k near tiny angles; retained panner-builder-initial.log. Packed5067ac3
instead adds {0,pi/2} to each angle before native vector sine. Lead ACK20:44 narrow
shared math wrapper: Vsinf now exposes existing private vsinf_lane with no math
change. Builder+base each400k cases/2.4M checks0 native+portable, including signed,
zero,subnormal and ±100000 angles; panner-builder{,-portable}.log. Published check
pending. Renamed parameter query OnDirectThread to avoid guessing which thread id
native a018c98 names; behavior unchanged. SuitAudio data fields4a1bad516 received,
no reader edits by us; native suit application is next alongside panner dispatch.

Builder fa2a25d73 published3e35e9fb1 Linux/Windows PASS; shared2.4M/0
(shared-panner-builder.log). Narrow shared math ownership returned after Vsinf.

## 2026-10-03 20:53 — Source switches and suit dispatch trace

Extended sound_source with native2d38b30 switch cache: first group match,
identical value suppresses; changed/appended value fans out in source order;
other threads queue without cache mutation. New48-byte entries retain31 reserved
bytes,clear byte16,set native final-build name,publish count via atomic increment.
Native307b760 name hash now ports C-locale tolower/FNV1 with null/empty0. Oracle
uses actual mapped UCRT tolower,200k random byte strings incl high bytes and null.
Combined parameter+switch oracle200k scenes/4.8M operations/22,962,229 calls/
14.6M checks0 native+portable; sound-source-switch{,-portable}.log. Publication
pending. Source lower dispatch remains mandatory environment,not a Player claim.

Located skin audio application3654250. Config8c PartType maps to manager slot via
3655120; missing config/slot/parts returns. First two switch records only; stores
hashes in part+630+88*i and clears diagnostic names,then suppresses a group when
an active higher-index part contains it. Otherwise copies63 chars+NUL and calls
3654530 actor SoundSource lookup ->2d38b30. All authored RTPC records then hash
ParamName and call source parameter with context SkinManager::ApplyRTPCValue,
time0/curve0. Native RTPC entries40bytes (name+8,value+18), switch entries96bytes
(names+30/+40). Asset string getter3098730 remains existing reader boundary.
This audio-only application is next; no skin/cloth/graph reader edits planned.

## 2026-10-03 21:11 — Suit audio application and shared suite

Sol/xhigh migration continued the same claim and dirty SkinAudio draft. No games,
subagents or duplicate jobs launched. Source switch/hash63bc9701d published in
6f9fcf8df. Pinned shared31fd4872798 full audio CTest14/14 PASS
(shared-audio-suite.log), including native cache14.6M checks0 and panner2.4M0.

SkinManager3654250 audio decisions now ported in skin_audio.{h,cpp}: only two
switch slots; full-name hash before63-byte diagnostic-name truncation; active
higher part index suppresses duplicate group; unused prior slots retained; all
RTPCs then dispatch in authored order. PartIndex3655120 and actor component
lookup remain required native service boundaries. No cloth/skin lifecycle edits.
Original3654250/3654530 with actual UCRT hash+copy versus typed port:20000 retained
scenes/200000 applications/347751 ordered calls/800001 checks0; full part buffers,
guards, component branches, absent sources, long/high-byte/empty/null names and
RTPC NaN bits checked. Log skin-audio-oracle.log. Runtime config defaults/conduits,
positioned Player mix and native timing remain open; no recorded/Feel claim.

## 2026-10-03 21:20 — Suit removal and authored defaults

Application b43e96081 published803faf444 Linux/WindowsPASS; shared native
skin_audio_oracle800001/0 (shared-skin-add.log). Native39529c0/39550d0 initializes
SkinItemRTPCListElement OnAddValue=1,OnRemoveValue=0; independent reflection confirms
these are not ParamValue. ReadSkinAudioParameters binds raw SuitAudio entries with
exact defaults. Every installed264 looks/794 parts/4 RTPCs passes, all four have
only ParamName (skin-audio-assets.log). Names borrow retained source strings.

Native removal3658310 restores all matching active-part groups in list order,
first match per part, then OnRemoveValue RTPCs. Manager+a9 skips restoration;
unrestored groups setvalue0/name"0" with native RemoveSwitchGroup context. No cache
clear. Expanded retained oracle20000 scenes/400000 add-removes/723225 calls/
1420001 checks0; includes20k actual39550d0 defaults/whole-record guards. Native
actor/component/source boundaries unchanged (skin-audio-remove.log). Graph audio
payload reader requested from anim-blend on board21:19; no shared graph edits.


## 2026-10-03 21:42 — Complete horizontal speaker dispatch

Suit removal/default bundle44e1bd5c3 published29138f14e Linux/WindowsPASS;
shared skin_audio_oracle +skin_audio_asset_test2/2PASS (shared-skin-remove.log).
Retained add/removes1420001 checks0; installed264 looks/794 parts/4 RTPCs bind.

Added full native4dc5690 horizontal dispatch in speaker.cpp/speaker.inc, generated
with lift_panner.sh and typed algorithm-only tables. Eight new translated math
functions reuse all existing direction/default-matrix helpers. Native device pair
and spread caches remain mandatory services; empty caches preserve native no-write.
Mono through seven horizontal channels, headphones, selected inputs, spread/focus,
center blend, normalization and padded-row square roots are compared as a whole.
Ambisonic/height/LFE unsupported; no substitutes. Oracle retains original native
arithmetic and actual UCRT copies, controlling only two device-cache calls.
Native+portable40000 cases each/120001 checks0, covering both MXCSR modes,
continuous/grid knobs, guarded complete matrices and ordered cache calls. Logs
speaker-{oracle,portable}.log. Shared publication pending; no Player/runtime claim.
Next native spread template4dc2b30 and actual device cache lifecycle before wiring.


## 2026-10-03 21:52 — Spread templates and shared speaker proof

Full speaker b21450393 published2ec2a9ab8 Linux/WindowsPASS; shared speaker,
panner,skin add/removes and installed look bindings4/4PASS (shared-speaker.log).
Added typed native4dc2b30 templates+4dc8680 resize, actual device density/allocator
required. Horizontal four-sample groups and3D eight-azimuth spherical-cap rows;
reuses existing SinCosF/crt_cosf, no duplicated trig. Native5*pi/4 literal is
407b53d2, oneULP above initially guessed407b53d1; this caused retained-buffer
mismatches in first run (spread-initial.log), fixed by exact literal only.
Native+portable each80000 retained calls/9769 reallocations/1937 failures/
240001 metadata/full-sample+guard/allocation-argument checks0 (spread-{oracle,
portable}.log), including both MXCSR modes and density row-boundary inputs.
Required pool0 aligned allocator preserves data on failed realloc; caller owns
release. Device cache lookup/lifetime, Player geometry/attenuation/subscriptions/
timing and audible gameplay remain open. No games/jobs duplicated.


## 2026-10-03 22:03 — Persistent device caches

Spread6dad288e4 published0a67d6f91 Linux/WindowsPASS; shared240001 checks0
(shared-spread.log). Added native device pair/spread lookups4dc4ac0/4dc7bf0,
creation4dc2990/4dc2fb0,growth4dc7ca0/4dc7d00 and ownership move4dc9dd0. Reuses
checked pair/sample generators. Exact full-config/sign-bit keys,hits do not
rebuild after device inputs change; growth,move/free and append failure rollback
preserve native bytes. Required pool0 allocator and two locks; owner retains
native invalidation/teardown, no runtime Player behavior changed.
Native+portable64000 retained lookups/185240 ordered services/6595 misses/
320000 checks0: same-address heap restore checks all allocated/retained/released
bytes,pointers,headers,live ownership and allocator/lock arguments. Complete
native math/cache helpers retained,only pool/OS services controlled; logs speaker-
cache-{oracle,portable}.log. Shared publication pending. Common audio payload
reader ACK from anim-blend; exact {Sound,Footstep,Dialog} fields inspected read-only,
no common edits. Native handler trace is next alongside positioned mix boundary.


## 2026-10-03 22:17 — Locator source lifecycle and authored events

Device cache92d16c4a0 publishedf56a0c793 Linux/WindowsPASS; shared speaker/cache/
spread3/3PASS (shared-speaker-cache.log). Authored clip event reader merged
e44aa493b from anim-blend: Sound/Footstep/Dialog payloads and native defaults
retained; no common reader edits by character-audio. Actual Sound rows carry
Id+Name together (Peter8105/Miles9562); absent fields retain native defaults,
not name-derived IDs.

Added source locator acquisition2d360f0, cached switch/parameter initialization
2d36320/2d361f0 and cached switch removal2d38220. Native fixed16 rows, first
matching locator, count visible before CreateSource, invalid8001 on capacity;
new entries keep reserved bytes. Original context concatenation3082180 truncates
at63 bytes and stops at first null argument. Every cached parameter is applied,
including inactive records; native direct initialization does not query thread
or queue. CreateSource remains required actual actor/transform/source-pool service.
Native200000 retained operations/50000 acquisitions/875222 boundary calls/
650001 checks0; original context builder and actual UCRT copies retained, only
source creation and final switch/parameter dispatch controlled. Whole component,
locator rows, caches, returned pointer/guards and ordered call strings compared.
Evidence source-lifecycle-oracle.log. No runtime audible/recorded acceptance.

Full event2d37b10 trace saved; action0Play/1Pause/2Resume/3Stop. Required metadata
resolves NPC variants and native distance policy2d331e0, locator source selection,
callback/token flags and rejected newly-created source cleanup. Event wrapper
2d38e60 filters actual Sound tag and excludes Dialog. RTTI COL addresses in prior
handoff are not vtables: Sound actual832f5b0/default initializer2fb2090, Dialog
832f6f0, Footstep830d070. The default Sound Id/action/NPC flag are0, strings empty.
Standalone Player attenuation, subscriptions/HDR timing, actor/source lifecycle,
footstep collision and voice selection remain open.


## 2026-10-03 22:23 — Native event play policy

Locator bundleba2814b0c published538432b70 Linux/WindowsPASS; shared locator+
source caches2/2PASS (shared-source-lifecycle.log). Added ReadEventPlayPolicy
2d331e0 over native16-byte rows/resource offsets and24-byte output. Missing rows
preserve all bytes; disabled matches write only resource pointer and full flags.
Enabled kind/distance/source flags and positive-distance fallback1e30 are exact,
including duplicates and arbitrary NaNs/subnormals under both CSR modes.
Native+portable400000 retained queries/185292 matches/97135 enabled/800000
complete-output/guards/metadata immutability checks0. Original native function
and binary search unmodified; no patched services (sound-event-{oracle,portable}.log).
Full event source2d37b10 and actual actor/source-pool/metadata/playback remain open.


## 2026-10-03 22:33 — Full SoundSource event dispatch

Event policy2e8c13bff published59c5b9584 Linux/WindowsPASS; shared policy+locator
2/2PASS (shared-sound-event-policy.log). Added full2d37b10 DispatchSourceEvent
with native Sound/Dialog type gate, NPC remap/warnings, metadata asset resolution,
last-matching locator selection versus acquisition's first match, native handle
validity, action0Play/1Pause/2Resume/3Stop, callback/user/token/flags and distance
policy. Successful policy lookup replaces the special metadata flag with source
type even for non-distance kinds. Outside/NaN/missing source rejects; a newly
acquired locator then clears switches, destroys source, removes first matching
row by whole12-byte swap, resets component18c=-1 only if empty. Nonplay actions
can run with ID0; play ID0 returns after source acquisition.

Required actor/hero, metadata/asset, source-pool and final playback services stay
explicit. Native metadata binary search, NPC index/pointer arithmetic, strings,
policy and acquisition remain original in the oracle. External services and empty
fixture caches controlled; cache initialization/removal tested separately. Only
status/token are native-defined on fallback; final two result padding bytes are
undefined stack, not compared as semantic output.
Native+portable240000 retained dispatches/345044 ordered calls/22042 posts/16049
position queries/9140 removals/960001 whole-component/input/output+guard checks0.
Dedicated exact/adjacent-float thresholds, NaN/overflow, missing source, duplicate
locators, zero/capacity handles and policy bypass flags strengthen the continuous
retained cases. Logs source-event-{oracle,portable}.log. Native policy2d331e0 has
independent unpatched400k/800k0 coverage. TriggerLocator native174 hash binding
requested from anim-blend; common reader untouched. Player geometry/attenuation/
subscriptions/HDR timing and live event/voice/footstep hosting still open.


## 2026-10-03 22:47 — Installed compiled event lookup

Full source handler5302f2969 published60d01dc4e Linux/WindowsPASS; shared event/
policy/locator3/3PASS (shared-source-event.log). Added owned EventLookup using
Archives and retained user Events.wwiselookup bytes, no executable data/runtime
loader. Native2d53f90 binds DAT1 type3ecef00c and sections7f9a96aa IDs,52b343e8
12-byte bank records,739b21e0 36-byte event records. Missing sections/type preserve
all output fields; count uses native byte-size floor division. Native2d54400
ID lookup and308def0/3099fa0 middle equality share one owned event_search helper
with play policy. Typed asset/NPC/flags preserve exact native record fields;
owned vectors retain pointer lifetime, copy disabled, move checked. Constructor
also rejects truncated record data before indexing.

Original complete loader,header check,section search and ID query are unmodified.
Native+portable all115005 installed events/3567 banks,215005 ID queries/138 NPC
mappings and50000 retained missing/type/partial-count initializer cases:265148
whole-output/guard/input checks0 (event-lookup-{oracle,portable}.log). After shared
search consolidation, policy800000 and fullsource960001 checks0 repeated in
native+portable modes, no arithmetic/lifecycle change. Runtime bank/source/player
binding, locator field initialization, footsteps/voice and subscriptions/HDR
still open. No game or detached jobs started.


## 2026-10-03 22:58 — Native per-bank playback metadata

Lookup38245e2ab publishedbefdf9619 Linux/WindowsPASS; shared lookup/policy/full
source3/3PASS (shared-event-lookup.log). BankEventMetadataView ports2d32ff0
DAT1type66350fbb, required header4765351a. Optional events0e19e37f16-byte rows,
resources3e8490a3,024a788b8-byte records and53f25238 payload preserve native
pointers/nulls, uint16 count truncation and zero runtime flags. Unused metadata
bytes/tail remain untouched; wrong type/missing header preserves whole view.
This binds actual data for existing ReadEventPlayPolicy, no bank/player decoder
or common reader edits.

Native+portable100000 retained initializer cases (all optional combinations,
arbitrary count overflow/truncation and header bit patterns) plus32 installed
banks/184 authored policy queries:200248 checks0; complete original loader/
section search/policy unmodified. Logs bank-event-metadata-{oracle,portable}.log.
Full installed bank check runs from the shared publication, not this development
subset. Source creation/registration/listener/Player/native scheduling remain
open; no audible/recorded acceptance. Native source pool create2d4ea40 traced
next, requiring actual actor transform and sound-engine registration services.


## 2026-10-03 23:20 — Native source allocation and registration

Per-bank metadata396fba44e published9f16aff36 Linux/WindowsPASS. Full shared
bank_event_metadata_oracle loads3018 installed banks/92245 authored policies
and100000 retained initializer cases:298281 checks0 (shared-bank-event-
metadata.log). No runtime source/Player acceptance implied.

SourcePool ports original2d4ea40 and row initializer2d4c130 without executable
data. Free slots preserve their generations and native handle masks; count
increments before property initialization. Registered properties are visited
high bit first, reset only when their own flag requests it, and initialized
with the current caller output handle. Actual registry/command/listener
services remain mandatory. Failed registration retains the allocation,
queues both updates, clears the slot status, warns and applies requested
default-listener work. Empty pool writes8002 and changes nothing else.

Native root/source alias write order, raw initialization bytes, unordered
zero-axis fallback, scalar normalization and NaN operand order are retained.
The first portable run found one NaN payload difference; moving scalar
arithmetic through tse/simd.h removes it. Canonical test constants837c640/
644/648 are all zero; they are not an identity-axis test. SourcePool oracle
keeps original creation/initialization bodies, with controlled property,
Wwise registration and queue services only. Native+portable200000 retained
creates/20000 aliased initializations,160000 allocations,127965 failed
registrations and4845002 service calls:820000 wholeheap/ordered-call/return
checks0 (source-pool-{oracle,portable}.log). Both MXCSR modes, empty pools,
aliased root/output, callback mutations and untouched bytes are covered.

Lead confirmed real actor/entity ownership and listener/probe objects are
not yet hosted by Game. Rig identity/pointers cannot substitute for them.
GraphSwingAnim::events() already provides const, non-consuming authored
payloads until next frameStart/reset, per anim-blend; no reader duplication.
Source release/registry and positioned Player integration continue.


## 2026-10-03 23:31 — Native source release, reuse and lookup

Creationfecbf982d published126ff673d Linux/WindowsPASS; shared source-pool/
locator/full-event/bank-metadata4/4PASS (shared-source-pool.log). Release ports
complete2d4eff0→2d4df60, retaining special8001 success, invalid/stale handle
rejection, deferred generation-bit marking, property-vf3 order, clear/queue/
unregister calls, failed-unregister warning and unconditional storage return.
Native active count, slot index/free head, owner keys, auxiliary-link append
and generation wrap are preserved. Lookup2d4c6e0 ignores the pending generation
bit as native does; destruction requires the full slot generation to match.
Actual property/registry/command services remain explicit required boundaries.

Native+portable320000 retained destroys/160000 subsequent creates/1280000
lookups:103901 immediate releases/reused slots,52099 deferred generations,
83204 unregister failures,6485260 service calls and3200000 wholeheap/order/
return/handle checks0 (source-release-{oracle,portable}.log). All original
creation/release/lookup bodies remain intact; engine services are controlled.
Both failure paths, stale/invalid handles, free-list preservation, generation
wrap, zero/one/multi-link auxiliary lists and callback field mutations are
covered. Adding actual allocation after release first exposed an omitted
fixture status-table pointer at manager+338; GDB showed native write2d4ee7a.
Fixture fixed, no production code or comparison relaxed.

Pool bindings now have a checked lifetime, but actual actor/listener ownership,
Wwise registry/queue execution, positioned Player mix and native event/parameter
subscriptions are not yet hosted. No audible, frame or Feel claim.


## 2026-10-03 23:44 — Native prepared channel-frame routing

Source release98ec547b8 publishedc010d27c1 Linux/WindowsPASS; shared source-
release/creation/full-event3/3PASS (shared-source-release.log).
MixChannelFrames ports full4db8a30 for the checked horizontal-panner domain.
It consumes actual prepared frames, source/spatial/device channel configs,
persistent caches and caller matrices. Native spread correction, lowest
nonnegative minimum selection, full-spread or2D base matrix and per-frame
blend are preserved. Runtime parameter23 lookup uses the actual subscription
context: missed queries still scale the preserved output by0.01, as native.
Vector/scalar multiply operand order retains distinct NaN payload behavior.

Original4db8a30 and full4dc5690 remain unmodified. Native+portable20000 routing
cases/89615 prepared frames/221885 service calls,26516 parameter reads and
16012D fallbacks:60000 wholematrix/padding/guard/input/call-order checks0
(wwise-mix-{oracle,portable}.log). Device cache misses, all1..7 horizontal
channel counts/headphones, distinct base/spatial counts, both CSR modes,
NaN weights and failed/absent parameter contexts are covered. Portable check
compiles the mixer and existing panner/matrix/speaker dependencies through
tse/simd.h. The initial cache fixture used a non-multiple-of-four sample count
which the existing typed panner rejected; corrected to the native cache domain.
Actual stereo mode is device+30, not+50. No production helper changed.

2D fallback and parameter queries are controlled boundaries in this oracle;
actual2D panner and runtime subscription/initialization services remain needed.
Player attenuation/geometry/HDR timing and gameplay bindings stay open;
this is an enclosing routing proof, not audible or Feel acceptance.

## 2026-10-04 00:04 — Native 2D balance/steering and integrated fallback

Enclosing mix dfbee0404 published bd59b7443, Linux/Windows PASS;
shared mix/speaker/matrix/parameter4/4 PASS (shared-mix.log).

New Pan2D reproduces native4dc50e0/4dc5440 balance4dbe2d0 and steering
4dc8340, including default center, LFE and eight-float row padding. Existing
DefaultMatrix/LfeMatrix/SpeakerMatrix are reused. The compiled direction and
routing constants contain no installed media. Horizontal1..7 channels with
optional LFE are supported; ambisonic/height configs remain explicitly rejected.

Original complete2D tree, including its matrix helpers, is unmodified. Native
and portable40000 cases across both FTZ/DAZ modes and panModes0..3 give40000
whole matrix/padding/guard checks0; NaN controls and center are retained. Logs
wwise-pan2d-{oracle,portable}.log. The first wrapper failed because registering
a rejected table evaluated its throwing expression; replaced it with an absent
pointer in the unreachable/rejected branch, not an initialized runtime table.

MixChannelFrames now calls the checked2D panner directly; the former controlled
Pan2D environment boundary is deleted. Original4db8a30/4dc5690/4dc50e0 stay
unmodified; device caches and parameter23 subscription lookups remain required
services. Native+portable20000 cases/89615frames/220284services/26516parameter
reads/60000 wholeoutput/order/input checks0. Logs wwise-mix-native-2d{,-portable}.log.

The initial generator hit native REP STOSD4dc0ebb. Published common emitter
be2c07d45 now emits the complete original direction-product leaf. Regenerated
from that exact published file without changing the dirty worktree common
lifter; removed the temporary checked leaf helper before committing. Native
and portable2D +enclosing tests above pass again with the full generated tree.
No Player geometry/attenuation integration, audible runtime or Feel claim.

## 2026-10-04 00:13 — Parameter masks and actual invalidation routing

Native4d77330/4d773c0/4d77450/4d78670 allocate/initialize the40-byte node
mask row, retain existing pointers, preserve allocation failures and wrap
single-property bits modulo64. Repeated bits do not invalidate; bulk OR emits
no callback. The reader's mask is word0, subscriptions word8; allocator and
subscriber lifetime remain actual services.

The first callback signature incorrectly treated the incoming argument
registers as inputs. Original4d8b600 ignores them: it queries the current
thread, sets global dirtyc2ea1f8 on the actual audio thread, otherwise walks
all subscriber buckets and invokes vf8. Links are read after callbacks;
bucket pointer/count reload only after nonempty subscriber chains. Typed
InvalidateParameters now preserves that behavior and mandatory thread/vf8
boundaries, including mutations. No parameter values/caches are inferred.

Native+portable mask800000 retained operations/134884services/44596allocation
attempts/90288invalidations/2400000 wholeheap/node/guard/order checks0.
Native+portable invalidation60000 live cases/1288270callbacks/19920audio-thread
dirty calls/180000 body/link/header/order checks0. Logs parameter-{mask,
invalidation}-{oracle,portable}.log. Current-thread queries can mutate globals
before comparison; callbacks alter live table/count/subscriber next pointers.
Uninitialized parent/default context and full parameter manager propagation
remain open; this does not yet wire positioned Player audio or authored events.

## 2026-10-04 00:34 — Authored Sound payload binding

BindAuthoredSoundEvent borrows Sound/Dialog payload strings, preserves numeric
SoundEventId and raw TriggerLocator stringHash, and applies native missing-field
defaults. Action uses the stored serialized hash and original descriptor832d5b0:
Play/Pause/Resume/Stop0..3; unknown hashes resolve to-1. Numeric Action values
are hashes too. No event-name lookup, text rehash or Footstep collision fallback.
Native30c91f0/309f690 loader proof supplied by anim-blend closes the locator-hash
dependency; original309f690/30bcfd0 remain unmodified in the oracle.

50000 generated scalar cases plus all18490 installed hero Sound payloads give
465608 checks/0 differences. Peter8478 sounds/8104 nonzero IDs/3 Stops/3531
locator hashes; Miles10012/9561/4/4105. Borrowed pointer identity and consumption
are checked, including empty names with nonzero hashes and contradictory text.
Log data/scratch/character-audio/authored-sound-oracle.log. The first fixture
omitted the native scalar-count metadata bit:15024 consumption differences with
all binding values equal. Corrected fixture only; negative log retained.

GraphSwingAnim::events() already exposes non-consuming borrowed authored data
until frameStart/reset. Actor/entity owner, source/listener/probe lifecycle,
Dialogue scheduling, Footstep collision and Player positioning/timing remain
required runtime inputs. Payload binding is not audible or Feel acceptance.

Authored binding8fa4cec24 published648b1b6ad, Linux/Windows PASS; shared authored
Sound/full-event/pool/release4/4PASS. Exact result shared-authored-sound.json.

## 2026-10-04 00:46 — Native actor source creation

CreateActorSource ports full2d37330 around the checked CreatePoolSource and
FindPoolSource. It caches the actor name before optional404800 normalization,
rereads the owner after that service, and packs actual generation/index. Null
root uses native initialized identity; source creation flags7 and registration
failure retains native property work. Source+70 flags and the three live property
tables keep authored component flags, native strides, OR/assign write boundaries
and order. Activity bit6 skips shared-slot updates; otherwise first shared-slot acquisition calls
2d55fb0, retained sharedSlot increments its reference byte through2d56160 after publishing the property row.
Actual normalization, property storage, registry and shared-slot services are required.

Original2d37330/2d4c6e0 remain unmodified. Both sides use the separately checked
source-pool creation at that boundary; this oracle checks the actor caller rather
than rechecking the pool implementation. Native+portable200000 retained calls:
26685 normalizations/70419 shared-slot services/805993 service calls/800000 whole
actor/component/root/source/properties/output/guards/order checks0. Includes
callbacks changing owner/name/flags, failed registration, pool exhaustion, empty
root, all nonzero normalized bytes, output/value aliases, zero/unaligned property
strides and property tables aliasing source records. Logs actor-source-{oracle,
portable}.log. Initial callback overwrote an aliased handle with an out-of-range
value and native lookup faulted; constrained that fixture mutation to the native
invalid sentinel8001, preserving its early-return check. Production unchanged.

Game's actual native actor allocation/registry lifecycle remains absent per lead;
29ba730 only packs existing owner fields. No Rig ID, pointer or zero identity is
substituted. Actual listener/probe/Player wiring and audible acceptance remain open.

## 2026-10-04 00:54 — Shared source-slot lifetime and naming correction

Audit of the actual callees corrects the previous firstActiveFrame name:
component+18c stores a shared-slot index. Native2d55fb0 finds the first free bit
(high bit first), sets it, zeroes only16 of48 record bytes and sets reference byte1.
2d56160 increments that byte with native wrap;2d55f20 ignores-1, decrements with
wrap, and clears the occupied bit/first16 record bytes only when the count hits0.
There is no clock input. Renamed owned actor/event APIs and docs to sharedSlot,
AllocateSharedSlot/RetainSharedSlot. No numerical actor/event behavior changed.

AllocateSharedSourceSlot/RetainSharedSourceSlot/ReleaseSharedSourceSlot now port
the unmodified native bodies. Native+portable800000 retained operations/373376
allocations/257710 full sentinels/213040 retains/213584 releases/1600000 whole
manager/bitsets/refcounts/48-byte-record/guard checks0. Zero/full/nearly full pools,
byte counts0/1/255, retained reuse and overlapping buffers covered. Logs
shared-source-{oracle,portable}.log. Renamed actor and full-event regressions
800000/960001 checks0. Actual initialized manager storage remains required.
The actor caller initially published3f02f5781→ef7e957b5; this correction supersedes
its inferred frame terminology, not its exact state/call-order evidence.

Shared-slot correction4078b9d75 publishedefc4cd661 Linux/Windows PASS;
authored/event/pool/release/actor/shared-slot6/6 PASS (shared-actor-lifetime.log).

## 2026-10-04 01:06 — Native voice channel-matrix dispatch

UpdateVoiceChannelMatrix ports4db92a0 around existing DefaultMatrix, Pan2D and
MixChannelFrames. Native bus config query comes first; object-bus routing uses
default matrix. Non-positioned unforced voices copy the prior matrix using the
actual stored input channel count. Forced/flagged non-positioned voices use2D;
positioned voices require a resolved device, otherwise preserve all matrix bytes.
Positioned routing filters spatial mask637, clears padded current rows, invokes
one prepared-frame mix and preserves the native final LFE coefficient write.
Actual routing flags/parameter context, bus/device and persistent caches required.

Extended existing mix oracle, no duplicate panner fixture. Full native4db92a0,
4db8a30/4dc5690/4dc50e0 and matrix helpers remain unmodified; only actual
bus/device/cache/parameter services controlled. Native+portable20000 existing
complete routing cases/89887 frames/221013 services/26650 parameter reads plus
20000 voice dispatches/82409 services:120000 whole matrix/padding/guards/input/
service-order checks0. Logs voice-matrix-{oracle,portable}.log. Parameter misses,
device misses, object config fallback, prior-row counts and LFE-only positioned
write are covered. Initial LFE-only non-positioned fixture selected a previously
explicitly unsupported2D layout; bounded that fixture to positioned dispatch.
Height/ambisonic3D remain explicit panner gaps; output-LFE horizontal coverage follows below.

This closes the enclosing matrix dispatch in the checked panner domain, not
actual Player PCM mixing. Native voice creation/context, per-ray accumulation,
runtime parameter values and HDR/audio-thread scheduling are still required.
Player remains centered diagnostic; no audible runtime/Feel claim.

## 2026-10-04 01:14 — Horizontal speaker output-LFE coverage

The native4dc5690 body already accepts horizontal output plus LFE. Its port
validation incorrectly required the entire output mask to be a horizontal mask.
Permit output bit8 while keeping input without LFE; generated panner unchanged.
Existing speaker oracle now includes20000 output-LFE cases:40000 total cases/
77258 actual cache calls/120001 whole matrix/order checks0 native+portable.
Existing complete voice fixture includes mixed horizontal+LFE inputs and outputs:
20000 voice cases/81978 services plus20000 routing cases/89894 prepared frames/
220675 services/26488 parameter reads/120000 whole matrix/input/order checks0
native+portable. Full native panner/helper tree remains unmodified.
Logs speaker-output-lfe{,-portable}.log and voice-matrix-lfe{,-portable}.log.

Horizontal output-LFE is now supported in the enclosing matrix dispatch.
Height/ambisonic3D and pure-LFE2D remain explicit unsupported domains. Actual
Player PCM/gain accumulation, voice lifetime and native timing are still open.

## 2026-10-04 01:26 — Native voice gain accumulation

UpdateVoiceChannelGains ports complete4db9730 with its4d6ab60 accumulation
query. Gain state supplies actual panning+94/output gains+30/config+38; routing
supplies actual parameter context+8→8,+3a mode and optional+1c8/vf6 override.
Required device/cache/parameter/override services remain caller-owned. Finished
MixChannelFrames/Pan2D are reused through their typed APIs, no second DSP body.
Native frame weighting, output-channel matching, sum versus greatest-magnitude
selection, ties, LFE, padding and vector/scalar NaN operand order are retained.
Height/ambisonic and pure-LFE2D dependencies remain explicit unsupported paths.

Extended the existing mix oracle with original COMPLETE4db9730/4d6ab60 and
unmodified panner/helper tree. Actual optional vf6, device/cache/parameter services
are controlled. Native+portable20000 gain calls/89842 prepared frames/79723
services/8696 override calls:60000 whole-output/order/input checks0. Includes
aliased gain input, aliased previous matrix, unavailable devices/caches, all mode
bits, optional override, negative/subnormal/infinite/NaN gains and both CSR modes.
Combined original routing/voice/gain fixture180000 checks0. Logs voice-gain-
{oracle,portable}.log. Existing native shared voice/LFE4/4 CTestPASS on814f1c5bc;
new gain bundle shared check follows publication. No actual Player PCM/voice
allocation, native subscription/HDR scheduling or audible/Feel acceptance claim.

Read COMPLETE next enclosing4e3aa80 caller (voice-update-caller.asm): selects
listener rays, optional spread normalization, resolves live listener4dbacd0,
resizes output matrices on actual channel count changes, swaps previous/current,
updates cached settings4e3ade0, prepares frames, invokes this gain caller and
notifies4db7520. Actual routing/listener/matrix allocation/context services needed.
This trace is located, not a completed enclosing runtime port.

## 2026-10-04 01:39 — Voice matrix lifetime and cached settings

ResetVoiceInputMatrix4e374e0 preserves the complete40B input metadata reset:
config and byte flags, pool6 Free even for null, aligned count*32+56 allocation,
whole allocation zero and the two internal row pointers. Failed allocation emits
a second Free(null) and retains native result2. EnsureVoiceOutputMatrices4e4a650
and ReleaseVoiceOutputMatrices4e4a710 preserve exact-size reuse, pool5 aligned
padded-output*input*64B double-buffer allocation, partial field resets and untouched
reserved0c. A zero-capacity record skips old-pointer release as native does; failed
allocation preserves remaining zero-capacity state. Required allocator is actual.

MergeVoiceChannelSettings ports complete4e3ade0. It combines cached center/XYZ/
blend with native operand order, nonzero panMode priority, spreadCorrection AND,
minimum/index COMISS rules (unordered selects incoming), and minimumControl OR.
Named minimum+18/index+1c in existing ChannelMixSettings without layout change.
Enclosing4e3aa80 confirms voice+d0 is stored INPUT config, updated from pending
+11c before gain dispatch; renamed alternate→storedInput, no numerical change.
It also remains the object-output fallback and previous-matrix row count.

Existing mix oracle retains all native complete bodies, including allocation and
settings leaves. Native+portable100000 retained matrix operations/114556 allocator
calls/8463 failures/5883 overlapping headers/300000 whole storage/return/order
checks0;320000 retained merges/64000 self aliases/640000 whole-voice/contribution
checks0. Allocator callbacks mutate actual metadata on both sides, guards and
all allocation bytes are checked; raw floating/flag payloads use both CSR modes.
Combined original routing/voice/gain/lifetime/settings fixture1120000 checks0.
Logs voice-settings-lifetime{,-portable}.log; earlier matrix-only proof100000/
114400 services/8559 failures also retained. Shared publication check follows.
Actual enclosing live listener/voice/context, Player PCM and native timing remain
open; no audible/Feel claim.

## 2026-10-04 01:53 — Native audio command writers

QueueRegisterAudioObject4d60390 and QueueUnregisterAudioObject4d65e60 preserve
readiness-first status102, reserved top32 key status31, actual queue reservation
kinds11/12 and native16/12B record sizes. Register writes object key+4 and byte+c0;
unregister writes only key+4. QueueRtpcValue4d66460 (object wrapper4d63b20 playing0)
rejects nonfinite values and positive FLT_MAX with95 after readiness, but accepts
negative FLT_MAX. It retains native command2/24B or command3/36B selection from
milliseconds/bypass, key/id/value/playing fields and optional fade/curve/bypass.
Initial header and every unused byte stay with the actual reservation service.
Publication reloads the actual current queue writer counter after reservation and
atomically decrements it. No replacement ring allocator/drain/thread scheduler.

Original complete writers/object wrapper and size getters remain unmodified;
only4d85e40 reservation is controlled. Native+portable400000 cases/224431 actual
reservations/20458 queue changes/17233 record/counter overlaps/1600000 whole
record/queue/return/order checks0. Includes raw key boundaries, readiness priority,
float payloads, atomic wrap, current queue replacement and unused-byte guards.
Logs command-{oracle,portable}.log. Both source-registration and lower RTPC call
sites pass their ACTUAL live SourceRecord address as Wwise object key. Actor
identity is separate row+68; this is not permission to use a Rig/other pointer.
Source pool lifetime/actual queue reservation/drain/registry and Player binding
still required; no audible/Feel claim.

Read COMPLETE4d85e40 reservation and4d85d50 fast ring body (command-reserve*.asm).
The slow path retains critical-section/counter/wait/4d82b80 consume services.
command-consume.asm2383lines has been created but NOT completely read or ported.
Source component vf5 2d33e10 is a destructor, not its per-frame position update.

## 2026-10-04 02:03 — Native command ring fast reservation

TryReserveAudioCommand ports complete4d85d50: actual borrowed ring read/write/
begin/end, atomic writer increment before uint32 size rounding, compare-exchange
reservation and strict four-byte guard. Wraps preserve native kind63/length store
order and the no-marker edge at the end. Success retains a pending writer for
publication; failure/null result rolls it back. No wait/drain or storage defaults.

The same command oracle now runs original fast leaf unmodified. Native+portable
120000 cases/108468 reservations/6547 wraps/3871 size-counter aliases/360000 whole
ring/header/size/return checks0. Oversized uint32 rounding, signed counter wrap,
empty/full/near-end and every unused guard byte are included. Eight contending
threads reserve511 distinct16B records on BOTH sides; full contents/write pointer/
writer count match, all publications complete. Combined writer/fast fixture
1960002 checks0 on each build. Logs command-fast{,-portable}.log. Slow4d85e40
critical-section/wait/consume and actual queue initialization remain required;
registry/audio thread/Player still unbound, no audible/Feel claim.

## 2026-10-04 02:17 — Complete reservation and writer wait

ReserveAudioCommand ports complete4d85e40: a fast attempt precedes the native
capacity guard; a failed attempt enters actual global critical section, retries,
waits for outstanding writers, fences and consumes with half-buffer flag1, then
retries and leaves. Failure repeats the outer guard/lock cycle. Both success
paths retain the writer and write rounded length then kind. Actual critical
section and4d82b80 consumption remain mandatory; no dummy storage, drain or lock.
The same fast leaf is reused for the two identical inline slow reservations.

WaitForAudioCommandWriters ports complete4d7ed90. It initializes both counter
outputs0, reads actual Counter, then reloads actual timing scalar and forms the
wrapping signed deadline with native double conversion/multiply/truncate. Native
4db3ba0 initialization stores float(QueryPerformanceFrequency*0.001) atc2ea234:
this is ticks PER MILLISECOND, so the spin factor0.01 is0.01ms, not10ms. It spins
with actual CPU hint/counter services, switches after a strictly greater signed
counter to actual1ms Sleep, and observes actual atomic writer count throughout.
Failed counter writes retain prior values; both CSR modes and raw scalar payloads
preserve native conversion behavior. No clock or platform sleep default is added.

Original complete reservation/fast/wait roots remain unmodified; only lock,
consume and counter/Sleep imports are controlled on their respective runs.
Native+portable100000 reservations/85233 successes/124462 waits+drains/36167
repeated locks/300000 whole ring/header/return/callback-state checks0. Wait has
100000 cases/232124 counter reads/120237 sleeps/9091 live frequency changes/
300000 exact count/scalar/order checks0. Both scalar zeros, NaNs, infinity,
signed deadline wrap, in-flight writers completing/starting during Counter and
non-writing imports are covered. Combined command fixture2560002 checks0 PER
build, including earlier400000 writers/120000 fast cases and eight-thread proof.
Logs command-reserve-wait{,-portable}.log. Earlier fast publication056b4e1d0
Linux/WindowsPASS, shared command1/1PASS shared-command-fast.log. Full consumer
4d82b80 is still only partially read and unported; initialized registry/audio
thread/voice/listener/Player playback remain required, no audible/Feel claim.

## 2026-10-04 02:23 — Native command queue construction/storage

AudioCommandQueue preserves original0xd0 layout. ConstructAudioCommandQueue ports
complete4d7e6e0/4db5210: only native fields cleared, capacity/reserved bytes kept,
actual globalc2ea780 stamp copied, byte98 cleared. InitializeAudioCommandQueue
ports complete4d80b50 using actual settingsc2e9d1c: pool16 ring allocation, actual
read/write/end/capacity writes, two pool0 allocations of32x24B and exact free
links. Failure retains partial fields/allocations with native status2 or52;
every path calls actual Counter onqueue+a0 without changing an unwritten result.
No size/default/allocator/clock is inferred and this is not whole engine startup.

AudioCommandRing is now a borrowed field view, returned by AudioCommandQueue::Ring:
CAS/read/pending counter and capacity accesses address the actual owned queue,
not copied bookkeeping. Existing algorithms unchanged and the SAME oracle retains
all original writer/fast/reserve/wait roots; fixture snapshots own their copies
only in tests. Native+portable100000 queue lifecycle cases/232629 allocations/
62106 allocation failures/8730 zero sizes/14286 omitted Counter writes/500000
whole record/heap/guard/address/ordered service checks0. Allocator side effects
on actual writer counts are checked at each callback. Combined command fixture
3060002 checks0 per build, including all earlier contention/aliases/order proof.
Logs command-queue{,-portable}.log. Prior slow/waitb437f85ea published3fd10e539
Linux/WindowsPASS/shared command1/1PASS shared-command-reserve-wait.log.

Complete parent4d5bba0 engine init is located/read, not ported: actual memory/
stream-manager/global services, settings/defaults, engine boot and final thread
start still required. Native queue teardown4d87b40/4d7e820 and list4d87a50
completely read for next owned lifecycle milestone. Consume4d82b80 still only
partially read/unported. Actual actor/resource/event services remain lead/
anim-blend dependencies; registry/voice/listener/PCM/HDR thread not bound.
No audible/Feel claim and no game or detached job owned.

## 2026-10-04 02:34 — Native queue teardown and pending/history lifetime

ReleaseAudioCommandQueue ports COMPLETE4d87b40: required actual4d85670 drain
first; list60 actions then list38; actual kind503 prepare and403/503 context vf10;
playing cancellation on current manager, unlink/free-list restoration, live-count
decrement, atomic context+14 release with vf3 only for prior1, then action vf1
flags0 and pool0 Free. Ring pool16 Free precedes exact native list38/list60
release. Context and action services are actual mandatory boundaries, not stubs
in the port. Caller frees the0xd0 queue record separately as native does.

ReleaseAudioCommandPendingList ports COMPLETE4d87a50: active heads return to
free list, live count decrements without a final reset, nodes outside owned
capacity*24 range free separately, owned pool frees once and only native fields
reset. DestroyAudioCommandQueue ports COMPLETE4d7e820: historyCount clears BEFORE
pool0 Free, pointer and historyCapacity clear AFTER, leaving callback changes to
the count. Null history is a complete no-write branch. The native queue record
now names its two40B lists and24B nodes; layout remains0xd0. Ring accesses stay
borrowed. No actual bank/context, playing manager, allocation or thread invented.

SAME original-root command oracle: native+portable120000 cases,40000 each full
teardown/list release/history destruction;838911 INPUT active nodes,17144 actual
outside-pool frees,69536 actual context destroys and32000 history frees. Whole
record/pools/guards/action/context/refcount/links/history and exact ordered
callback input-state checks360000/0. Raw refcount/live decrement wraps, contextual
action kinds, first/last/free nodes, null history and Free-callback partial-reset
effects included. The native full teardown/list/history bodies run unmodified;
only required external processing/destructor/allocator services controlled.
Combined command fixture3420002 checks0 per build, retaining all earlier roots.
Logs command-release{,-portable}.log. Shared queue-storage check is pending.

COMPLETE native4d85670 queued-command discard read (command-pending-drain.asm):
separate from normal4d82b80 message execution. Handles reference cancellation,
owned payload release, native history callback table and gap/record cursor
advancement. Actual queue thread must be quiesced by its parent before teardown;
this leaf does not invent a writer wait. Next port this existing required drain
with original two-level switch tables. Engine Init/term/normal consumer and
registry/positioned Player remain open. Lead confirms actual live actor identity
still unavailable; graph delivery remains animator-owned. No audible/Feel claim.

## 2026-10-04 02:47 — Native queued command discard

DiscardAudioCommands ports COMPLETE4d85670 including original two-level tables
4d85888/4d858b8 (all1..63 classes, all others cursor-only). It retains actual
playing cancellation/context atomic release, optional cookie4d607f0, native
kind25 double release for action3, unconditional43 Free(null)+clear versus
conditional18 clear/49+61 no-clear, history first-ID lookup and registered callback.
History callback receives ADDRESS of row+8 and payload+8 with headerLength-4,
not a copied context/value or adjusted span. The callback may change history
count and subsequent records observe it. Cursor advance reloads actual read after
services and header length after callbacks; marker63 uses rounded capacity.
Actual quiesced/published queue, resource and callback services mandatory. This
is teardown discard, NOT normal4d82b80 command execution or fake queue consumption.
The three resource operations are shared with checked queue teardown.

Native+portable100000 cases/227401 records/11484 wraps/6962 callbacks/8492 cookies/
31764 cancellation calls/37915 payload frees/300000 whole queue/ring/owned words/
context refs/history/state/guards/ordered service inputs checks0. Empty queues,
unknown kinds, nullable fields, reference underflow, first duplicate history ID,
misses and callbacks changing history count are retained. Original4d85670 body
and jump tables run unchanged; only required resource/cookie/callback services
controlled. Same-address heap restores compare every byte, including payload
clears and reserved matrix/pool words. Combined command fixture3720002 checks0
PER build, retaining all prior original roots and contended reservation proof.
Logs command-discard{,-portable}.log. Queue initialization4a1819e67 published
3fbd6abb0; teardownf0c24230f published2b2ff4e8cff69cf7080836b9a5d5593b6cf191fd,
Linux/WindowsPASS and shared command1/1PASS (shared-command-release.log).
Full engine startup/normal consumer/registry/voice/listener/PCM/HDR thread still
required. Actual actor/resource identity remains lead-owned unavailable, event
executor animator-owned; no sender/source/listener/probe fabricated and no Feel.

## 2026-10-04 03:06 — Native footstep preparation

Complete nativec40a20 prequeue hook and2f5f3d0 Footstep field defaults now
port in existing sound_event.cpp/header. The hook searches the actual borrowed
+130 type chain against current c13e3d8->u16, preserves non-Footstep records,
sets left/right locator hashes6c8e2082/96811de1 for foot0/1, leaves other
authored locator values intact, then reads actual99c92c0 local hero ID. Only
a matching sender enables DoCollision,CheckDistance0.2 and dirty masks1400.
Defaults overwrite only native subtype fields and masks; all base-event fields,
reserved words and pointers retained. IDs/record/type chain remain actual
caller-owned state; no Actor/AssetID/source substitute or event bus instantiated.

SAME existing sound_event_oracle fixture executes both original roots unchanged:
native+portable100000 retained records,66616 matching type chains,13314left/
13337right,60035 no-write cases,300000 full record/guards/type immutability
checks0;20000 additional mapped-image records overlap actual hero global with
written locator/collision/masks,20000 whole-record/order checks0. Native ID
reading occurs after locator writes, confirmed by true shared-cell cases.
Prior400000 policy queries/800000 checks0 retained, combined1120000checks0
PER build. Logs footstep-prequeue{,-portable}.log. Existing packed player and
common authored payload reader unchanged. Shared build check pending queue.

Read-only collision trace:GroundEvent parent type7ec34fe2; EventBasebedf127a.
Complete3439cb0 OnGroundEventQueue selects actual actor/controller/joint
transform and ray; complete34399f0 consumes its collision result, records
material198/asset1a0/found1b1, applies native GroundEventMaterialOverride or
actual locator material, normalizes only material-1 to0 and invokes optional
c21b288. These are located, NOTported as audio. c40c80 registers footstep
c40a20 and handplant hooks; c21b288 targetc40ab0 sets hand_material only for
actual hero HandplantEvent, not footstep sounds. Footstep audio material
response still to trace; no inferred sound event name. Complete grounded
loudness roots3c94d0/3c96d0/3c9a20 send authored reduction3af373a3 to existing
SetParameter; material/source/resource resolution must stay real.

Discard40bdcad09 publishedc8948ef7472ea187fda14b75e4cf01efb8f2b138; published
6aa5dbc1573f6dc807c2d32c630bc35d15e96cd9 command1/1PASS. Actual
shared-command-discard.log reports12.33s,3720002checks0. No audible/Feel claim.

## 2026-10-04 03:12 — Native footstep material loudness

Complete GroundMaterialLoudnessTracker roots3c94d0 refresh,3c96d0 batch and
3c9a20 apply port in SAME sound_event files/fixture. Actual registry resolves
borrowed handles48/4c; controller contact validity45f/material420 feed cached
tracker70. Material cache updates before configuration/source availability
checks. Authoring config50/count38/rows30 retain actual getter3098730: first
material match at row+8 supplies raw float+12, absent row supplies positive0.
Exact hash3af373a3,nameFootstep_Material_Loudness_Reduction/context/time0/curve0
are passed to existing required2d38870 parameter service. Batch only selects
component25 flags&3==1. All other fields retained, getter mutations observed
through native config/material/count reloads. No constructed controller/source
or substitute authoring asset/RTPC value. Registry/asset-reader/backend remain
required services; shared actor startup remains lead-owned pending.

Native+portable60000 entries,20000 each original root unchanged;55605 registry
resolves/97219 row reads/20997 parameter calls/5888 contactmisses/5199 soundmisses.
180000 full tracker/contacts/config/rows/source/guards/return/order/boundary
checks0, including raw float payloads/duplicate/absent rows, disabled batch
records, stale/unchanged materials and service callbacks changing actual handles,
configuration pointers, row counts, cached materials and later batch flags.
Combined sound-event fixture1300000checks0 PER build retains policy800000/0
and footstep320000/0. Logs footstep-loudness{,-portable}.log. No audible/Feel.

Footstep preparation03a890d8c published321e47f0bb36c7f635c54b265b201c444c0c80bd
Linux/WindowsPASS; shared sound_event_oracle1/1PASS1120000/0,
shared-footstep-prequeue.log. Next actual material response-to-sound dispatch
trace; full GroundEvent collision roots only located, not implicitly ported.

## 2026-10-04 03:30 — Authored Conduit Wwise responses

Installed hero/suit audio uses authored Conduits. Existing Python ConfigReader
parses serializedCEB30E68 (native DAT1 type35f7afa5), refs2F4056CE; four exact
roots/section ends saved in ignored conduit-authored.json. Peter default suit
has3 Footstep filters, Miles6; event fields drive strength/speed switches and
material on authored sound IDs. Native runtime selectors/scope/continue/cooldown
still require their execution port: no hand-written replacement evaluation.
Common LoadConduit reader is anim-blend-owned (ACK03:19,ed787df5b pending shared).
Native29d20a0 startup creates32 actual actor/SoundSource proxies; lead actual
actor factory/resource dependency retained, no manufactured actors/IDs.

Complete WWise response29cc5b0 now ports in existing sound_event files. Kind1
parameter,2 state,3 switch,4 trigger;0 native2d53110 no-op and unknown kinds
preserve state. Switch requires the component actor's actual packed ID; bit18
can choose dynamically overridden value-name via checked native NameHash.
Parameter/trigger missing actor uses actual native global handle8004; existing
actor with missing source does not fall back. Actual actor registry, Conduit
source lookup/create/cache29cd3f0, actor component lookup, DDL strings/query and
lower audio backends stay mandatory. Names/IDs/values/counts/handles reload in
native order, including callback mutation. No Player/graph/common reader edits.

Original full29cc5b0 unmodified; only required external services controlled;
original307b760 and actual UCRT tolower retained. Native+portable120000 retained
entries/360000 full component/event/actors/sources/guards/ordered-calls checks
plus positive branch guard; combined fixture1660001checks0 per build. Raw float
payloads/null and high-byte strings/dynamic names/foreign or missing actors,
missing components/zero sources/multiple sources and service mutations covered.
First fixture guard failures came from reading byte0 as image base rather than
using PeImage.base; outputs/call order already matched, original failure log
retained conduit-wwise-initial-fixture.log. Final logs conduit-wwise-{oracle,
portable}.log. Actual native Sound response29cc9a0 complete read, not ported;
Conduit generic event selector29cd590 generated but only initial and audio
branches read. No audible/Feel claim.

Conduit response10b7028e7 publishede22f373a02f1bb079bbfff2543794b6e3c85c43d
Linux/WindowsPASS; sharedsound_event_oracle1/1PASS1660001/0 in1.64s,
shared-conduit-wwise.log.

## 2026-10-04 03:34 — Playback event-name contract

Native2d51bf0 fifth argument and control2d53b40 third argument are constchar*
event names, as their original guards/diagnostics show. Native2d37b10 passes
a local one-byte empty C string, deliberately, alongside EventInitiator.
Previous SourceEventEnv called this pointer an output flag byte and the fixture
mutated it. Corrected owned API to constchar*eventName; caller preserves native
empty string and all numerical arguments. Updated SAME source_event_oracle
records actual name contents/nonnull+empty guard and removes invented output
flag writes. Original caller remains unchanged and external backend controlled.
Native+portable240k retained dispatches/345044 calls/22042 posts/16049 position
queries/9140 removals/960001checks0, unchanged previous state/results/order.
source-event-name-{oracle,portable}.log. Native backend itself still required;
Conduit Sound29cc9a0 passes authored response148 event name, not an empty flag.


## 2026-10-04 03:52 — Native Conduit Sound response

Complete original 29cc9a0 now ports in the existing sound_event header/source
and sound_event_oracle fixture. It selects the actual proxy actor by native
actor-key lookup, moves its root from the authored response or owner transform,
queues source positioning, and preserves delta/position/basis copies in native
order. It otherwise reuses the component source and first matching authored
locator, acquiring only when missing. Material switches propagate to all live
locators with the native cache/count reloads. Event bank lookup, both authored
name reads and playback arguments retain the native order and flags. Actual
actor registry, transforms, locator/source lifecycle, position queue, installed
lookup, bank resources, DDL strings and playback backend remain required.

Native and portable builds each pass 100000 retained entries / 300001 complete
state, ordered-service, boundary and coverage checks, with 18816 position queues,
26583 locator acquisitions, 98679 material switches, 10306 bank resolves and
80605 posts. They include 17647 source/matrix aliases, 7693 original-event aliases,
raw float bits, missing actors/sources/roots, strings, mutable lookup pointers
and callbacks changing counts, handles, roots and event fields. The original
response body, native position extraction and binary bank-ID search are unchanged;
only the mandatory external services are controlled. Combined existing policy,
Footstep, loudness and Wwise response fixture: 1960002 checks / 0 mismatches in
each SIMD build. Logs conduit-sound-{oracle,portable}.log. No new test/reader.

SourceEvent name correction ff1133e65 published 85424c0642448012ecc156b04006e322c4567058,
Linux/Windows PASS; shared source_event_oracle 1/1 PASS in 0.63s,
shared-event-name.log. Player remains centered diagnostic; authored Conduit
selectors, real actor/source bindings and native playback runtime are still open.


## 2026-10-04 04:00 — Native Conduit source cache

Complete 29cd3f0 now ports through FindConduitSoundComponent in the existing
sound_event files. Actual generation-registry lookup and virtual class/type
check can return the cached SoundSource immediately; that path deliberately
skips locator/flag updates. Otherwise the owner supplies its actual component
lookup; allowed creation requires owner flag400 clear and sets component265
before scoped DDL construction/default initialization. It reloads actual config
and owner around callbacks, copies config24 into Prius15, invokes the required
actor/component factory and always releases/destroys the temporary after normal
factory return, including failed creation. First matching default locator is
retained; missing locator uses the existing checked acquisition service. Native
source flag bit0 and actual component generation handle are cached last.

Registry, class metadata, actor lookup/factory, DDL storage/defaults and locator
backend are mandatory services. This does not implement the factory or invent
actors, IDs, DDL values or source allocations. Original complete parent is
restored in the existing sound-event fixture; only these services are controlled.
Native+portable 100000 retained cases / 300001 complete state/result/order/boundary
checks each pass: 34434 early cached returns, 78520 owner lookups, 3891 factory
calls, 1517 failed creations, 18737 locator acquisitions and 27272 config aliases.
Callback-mutated owner/config/flags/default locator/handles and temporary DDL
lifetime/bytes are compared. Combined fixture 2260003 checks / 0 mismatches per
build. conduit-cache-{oracle,portable}.log.

Previous Conduit Sound f46ccabee published 1d470c75fd710616bc4d28061ed8f6f52055afc9
Linux/Windows PASS; shared sound_event_oracle and source_event_oracle 2/2 PASS
in 2.63s, shared-conduit-sound.log. Positioned Player and Conduit selectors remain open.


## 2026-10-04 04:09 — Native source RTPC backend to command writer

Complete SetSourceRtpc (original 2d53300) and policy query 2d32f90 now use the
checked source pool and Wwise QueueRtpcValue writer, rather than leaving the
lower set-parameter boundary unanswered. Actual runtime flags/log level, installed
metadata and interpolation-name table, live SourcePool and initialized command
state are borrowed. A missing name is rejected before the native bit20 bypass;
an empty name is accepted. Source lookup occurs before metadata flag20 validation.
Missing source/ID diagnostics and verbosity gates preserve the original order.
Fade seconds multiply by1000, native roundf then CVTT signed integer bits; only
curve1 maps to5, all others4. Commands use the actual live SourceRecord address,
playing0 and bypass0; only writer status1 succeeds. Diagnostics and reservation
remain mandatory services, and normal audio-thread consumption is still open.

Extended the existing wwise_command_oracle, retaining original backend, metadata
binary search, pool lookup and full RTPC command writer. Only external diagnostics
and actual queue reservation are controlled. Native+portable120000 retained calls
/480001 added status, whole command/counters/state, ordered diagnostic/reservation,
source-slot-metadata guards and coverage checks each pass. 2665 posts use2665
actual SourceRecord keys;45759 diagnostics/53427 native suppressed calls. Covers
raw float values, fade rounding/overflow/nonfinite/negative/signedzero, duplicate
policy IDs, byte/flag aliases, pending source generations, empty/null names,
unknown IDs, readiness, current-queue changes and diagnostic mutation. Existing
command suite3720002 checks0 retained;combined4200003 checks0 each. Portable
run includes the actual command.cpp unit. Logs source-rtpc-{oracle,portable}.log.

Conduit cache bff875992 published315757b059ab2678844ec4aea8cf480950fc2839
Linux/Windows/sharedsound-event1/1PASS2260003/0 (1.74s), shared-conduit-cache.log.
Actual scene/actor/source creation, native registry/thread, subscriptions and
positioned PCM remain open. No audible runtime or Feel claim.


## 2026-10-04 04:15 — Native state/switch backends and commands

Complete 2d53550 state and 2d536a0 switch backends now use the actual installed
policy metadata and checked command writers. Both require nonnull names first;
empty names remain valid. State then supports flags40 bypass, verifies groupbit2
and nonzero valuebit4, and logs value0 as native None. Switch has no flags bypass,
looks up the actual live source before groupbit8, and does not validate valuebit16.
That distinction preserves authored switches whose value has no metadata row.
Missing names/IDs/sources preserve diagnostic order, including native Unknown
name substitution. SourceRecord address remains the switch object key. Actual
metadata, source pool, flags/readiness/queue and diagnostic/reservation services
are required. No replacement actor, ID, policy or command-consumer answers.

Native complete writers 4d640e0 and4d642f0 emit kinds7/8 and exact16/20-byte
records, preserve the supplied header, then publish against the current queue
counter. Existing command test compares100000 direct writer calls /300000 checks0,
including75000 writes, arbitrary/reserved keys, readiness, queue changes and
buffer aliases. Complete original backends retain the native policy search,
source lookup and both actual command writers; only diagnostics/reservation
are controlled. Native+portable200000 retained backend calls /800001 added
whole command/counters/state, ordered-service, source/slot/metadata guard and
coverage checks0 each:1541 state posts,7994 switch posts,144727 diagnostics,
43407 state bypasses,2625 unknown switch values and464 None states. Combined
existing command/RTPC/state/switch fixture5300004 checks0 each. Same fixture,
no CMake/new binary. Logs source-gamesync-{oracle,portable}.log.

Lower RTPC8d91b0641 published10b6e8eecd0e02bd05950b1fc9934b6f7e8db2c1
Linux/Windows/shared sound-source+command2/2PASS (15.03s), shared-source-rtpc.log.
Actual runtime registry, thread, subscriptions, actor event dispatch and positioned
PCM remain open. No audible or Feel claim.


## 2026-10-04 04:28 — Native voice matrix observer

Complete4db7520 now ports in the existing mix files and mix oracle. The actual
voice record supplies child count, configs/current matrix, geometry references
and context. One child forwards its actual input/output configs and matrix;
object output falls back to stored input. Other counts retain native300/no matrix.
Node query and context vf1 identity occur before the actual receiver ID is read,
so mutations can change the playing/bus branch. Playing callbacks retain native
unset payload00/10. Bus callbacks clear00/10, retain the fetched identity08,
then reload context and resolve the actual bus identity. Node/context/receiver
registry callbacks remain required; no object, geometry, channel or ID is inferred.

Native+portable100000 retained entries /300001 full voice/children/context/receiver,
ordered callback/defined-payload, scratch guard/no-write and coverage checks0 each.
83316 playing/16684 bus callbacks,25058 single voices,81230 object/fallback configs
and60080 nodes; service mutations affect receiver/context/child/count. Existing
matrix/gain/lifetime/settings fixture1120000 checks0 retained,combined1420001/0.
Uninitialized native stack padding is excluded explicitly; every defined payload
byte is compared and caller scratch no-write edges asserted. Same fixture.
Logs voice-observer-{oracle,portable}.log.

Initial fixture used controlindex164, corrupting the actual contextpointer160 high
word; native fault4db75df/GDB saved voice-observer-initial-gdb.log. Moved only
fixture control outside the native record. First comparison then exposed wrong
bus offset08 clear in the port (16684 failures, one per bus): actual native
clears00/10 and retains08. Corrected exact offset, no input/tolerance change;
voice-observer-initial-compare.log retained.

State/switch e59373483 published148d4d12600a16fc02693a3ffe6756b83f0ee506
Linux/Windows/sharedsound-source+command2/2PASS (18.55s),5300004 checks0,
shared-source-gamesync.log. Enclosing4e3aa80, actual voice/actor/registry/thread
creation and positioned PCM remain open. No audible runtime/Feel claim.


## 2026-10-04 04:44 — Native RTPC reset backend and queue writer

Complete2d52830/4d60c40 now port in the existing source/command files and command
fixture. Reset checks a non-null name before flags20 suppression, resolves the
actual source before metadata policy20, and always diagnoses an invalid ID (with
actual source name or native <INVALID SOURCE>) and a valid reset regardless of
log verbosity. Fade retains roundf(seconds*1000), signed CVTT bits and curve1-to5,
other-to4. Wwise key is the actual stable SourceRecord address, never actorID.
Kind5/6 records preserve native20/32-byte fields, playingID0 and current-queue
publication; no arbitrary key-validation gate. Actual source pool/metadata/queue,
diagnostics, reservations, engine startup and normal consumer remain required.

Native+portable100000 direct writer calls/300000 whole record/state/order checks0:
2192 plain/72808 faded/5769 aliases. Native+portable120000 retained backend calls/
480001 whole source/slot/metadata/command/counter/guard/diagnostic-order/coverage
checks0:4076 posts/66231 diagnostics/53769 suppressed/4076 actual source keys/
7059 metadata aliases/309 curve5. Original backend/policy/pool/size-getters/writer
remain unchanged; only diagnostics and actual reservation services controlled.
PE fallback literal is compared by content, real source-owned name pointers must
agree. Native/portable each combined6080005 checks0. Same fixture, no new binary
or CMake entry. Logs source-reset-{oracle,portable}.log.

Voice observer236b3a2b7 published b90fe18c3f4e7837c652d716d46c919a6c1d1d17:
Linux/Windows/sharedwwise_mix1/1PASS0.96s,shared-voice-observer.log.
Actual actor/voice/registry/thread creation and positioned Player PCM remain open;
no audible runtime, whole recorded-set verification or Feel claim.


## 2026-10-04 05:02 — Retained native voice-update caller

Complete4e3aa80 +small4d6c110/4dbacd0 now ports in the existing mix files and
fixture. It borrows actual1a8B root,40B mix contribution,1d0B routing and actual
128B children; selection writes borrowed minimum/index, registry lookup still
runs on zero selected rays. Actual optional context vf6 controls the already
checked spread normalization. Registry lookup returns actual object+20 listener;
no object or listener is created. Missing listener/rays/children preserves the
native no-write path. Native configured minimumGain is a required reference.

The caller holds requested input config/count across allocator calls, reuses the
checked Reset/Release/Ensure/Settings ports on actual child matrices, zeros both
buffers after a successful reconfiguration, then swaps current/prior before
mixing. Frame callback is followed by native max-type write using the held prior
byte. Gain, optional observer and fresh+118 history copy use the same root/child,
with native callback reloads for config/pointers/count. Child loop reevaluates
actual live count and base after each pass. Allocation failures preserve partial
native state; nothing is truncated or replaced with synthetic rows.

Selection/frame/gain/observer remain mandatory VoiceUpdateEnv adapters to their
existing checked ports with actual registry/curve/parameter/subscription context.
This commit is the complete retained caller orchestration, not an audible Player
or real actor/thread/voice startup implementation. No new geometry/panning
algorithm and no default stage answers were added.

Native+portable100000 retained entries/300001 whole root/input/routing/children/
heap/guard/history, exact service-input/order and boundary/coverage checks0 each:
144324 allocations,109163 frame+gain stages,87994 observers,3449 aliased
contributions,19417 shortened/10003 expanded child lists,9383 missing listeners.
Callback mutations change type, force, config, pointers/history flags and live
count; original parent/optional getter/registry getter/selector/normalization/
settings/matrix lifecycle bodies execute unchanged. Frame/gain/observer and
pool/virtual/registry services are controlled explicitly. All old1120000 mix+
300001 observer checks retained;combined1720002/0 native+portable. Portable build
includes the actual owned mix AND position units. Same fixture/CMake unchanged.
Logs voice-update-{oracle,portable}.log. Runtime controlled-adapter boundary,
not recorded-set verification or audible/Feel acceptance.

RTPCresetf42872e6a published691901dc973942b95b64999c5810d6f997ac282c
Linux/Windows/sharedsound-source+command2/2PASS15.71s,shared-source-reset.log.


## 2026-10-04 05:11 — Native trigger backend and command writer

Complete2d53810 and4d5e450/4d86e70 now port in the existing source/command
files and same command oracle. Trigger validates non-null name before actual
InitBank metadata43==3; empty names remain accepted. It resolves the source
before sorted16B policybit1, diagnoses invalidID before invalidsource, and always
logs post with actual source name before the writer. It has no RTPC/state flags
bypass and no log-level gate. Stable SourceRecord address is key. Kind10/16-byte
writer preserves header/key4/idc/unwritten bytes, readiness102 and actual current
queue publication. Actual metadata/source/diagnostics/queue/reservation services
remain required; no authored rule or event is inferred.

Native+portable100k direct writers/300k full record/state/order checks0 each:
75000 writes/5769 aliases. Native+portable120k retained backends/480001 state,
source/slot/policy guards, diagnostics/order and coverage checks0 each:3295 posts,
120000 diagnostics,1588 posts with bit20 set,3295 actual source keys,7059 metadata
aliases and63460 InitBank-unavailable cases. Diagnostic mutations change metadata
ready byte, flags and queue readiness; prior decisions are retained. Original
backend/policy/pool/size getter/writer execute intact; only diagnostics and actual
queue reservation controlled. Existing6080005 command checks retained;combined
6860006/0 native+portable. Logs source-trigger-{oracle,portable}.log. Quiet-aware
heavy runner waited for measured capture release; no game/GPU jobs owned.

Voice-update9a1c0583e publishede9badd6e06fbac57a79b1d452b59dcf39cc236b1,
Linux/Windows/sharedwwise_mix1/1PASS2.57s;shared-voice-update.log. Actual actor,
voice/registry/thread startup, normal consumer and positioned Player PCM remain
open. No recorded-set verification, audible runtime or Feel claim.

## 2026-10-04 05:37 — Native source event instance lifetime

Complete2d4d4c0 acquisition,2d4da20 release and2d4f8c0 radius setter now port
in existing source_pool files. SourceInstanceContext borrows the actual manager
and c0de078 property source-base reference;32B instance rows,264B active buffers,
high-bit-first occupied words and actual property objects retain their storage.
Actor lookup consumes source68 actual ActorID, then native indexed/list component
lookup; only a returned SoundSource has flag40 cleared. Property vf5/vf6/vf4,
diagnostics, lower source release and position queue remain mandatory services.
No actor/source/listener/voice identity is invented.

Allocation pops the free row before initializing fields, preserves existing
linked instances and activates only the first. Full active bitmap diagnoses
before calling complete release, including native guarded negative active-index
rollback and wrapped source reference count. Release invokes property removals
before unlinking, reloads current-next gate, returns the row to the free list,
clears/deactivates last-source storage and rechecks actual pending generation.
Pending completion uses the already checked2d4df60 body, now exposed as
ReleasePoolSource; DestroyPoolSource shares that body. Surviving radii retain
native MAXSS operand order and16383.5 MINSS clamp; position queues before source60
is written, including callback mutation. No extra event or playback decision.

SAME source_release_oracle retains320k destroys/160k subsequent creates/1.28M
lookups/3.2M checks0. Original parent/acquire/release/first-clear-bit/memset/radius
and lower source release run unchanged; actual property/actor/diagnostic/queue
boundaries are controlled. Native+portable12k retained lifetimes +12k direct
radii add608516 whole-heap/global/guard/order/argument checks0 each:64041
acquisitions,63274 releases,15814 failures,10142 pending sources completed,
13312 guarded exhaustion rollbacks and2010676 service calls. Callback mutations
exercise property bitmap snapshots, live source-base/row/count reads, instance
flags/count, actor index selection and queued position. Radii include raw floats,
NaNs/infinities/subnormals in FTZ/DAZ on/off. Combined3808516/0 per build.
First native attempt safely rejected unresolved vcruntime memset; fixture now
binds actual Wine CRT memset, as existing matrix oracle does. Initial failure
source-instance-unresolved-memset.log retained; no port/math/input fix was needed.
Final source-instance-{oracle,portable}.log underdata/scratch/character-audio.
Shared build/tests follow normal queue. This is controlled lifecycle evidence,
not recorded-set verification, runtime audio consumer, positioned PCM or Feel.

Trigger c4b464733 published e634e95c77359eef61c58cfda21937777dd280ce:
Linux/Windows +sharedsound_source/wwise_command2/2PASS16.99s,
shared-source-trigger.log. All development/shared jobs completed before queue.

## 2026-10-04 05:46 — Owned external source cookie lifecycle

Complete4d59710 allocation and4d607f0 release now port in existing command
files and same command oracle. Borrowed32B external rows produce pool0-owned
cookie (reference/count header8B); filenames are copied as native UTF-16 including
terminator. First/second16B descriptor copies remain ordered, source filename is
reread after allocation and actual output references may alias source fields.
Filename allocation failure returns52; memory with zero bytes setsflags97/status31
and reclaims only completed rows. Required actual4daf740 memory inspection
returns!=1 setflags16 while creation continues. Auxiliary inspection outputs
are ignored by the native caller. No filename/memory fallback is supplied.
Release is native non-atomic decrement; non-last owners preserve storage, and
last-owner frees reload count after each allocator callback. Full failure cleanup
reuses the same release body. Allocator and memory service remain mandatory.

Native+portable100k builds +100k retained releases add600001 full heap/guard/
output/status/order/argument/coverage checks0 each:78433 builds,21567 failures,
34377 memory inspections,75485 frees,5883 source/cookie aliases and20008 last
owners. Original allocator parent/release execute intact with controlled actual
pool0 allocator/memory boundaries and actual Wine CRT memcpy. Filename/flag/count/
reference callback changes and output-source aliases are retained; all prior
6860006 command checks0 unchanged,combined7460007/0. Logs external-cookie-
{oracle,portable}.log. No normal consumer/real cookie allocator/PCM claim.

Source instances ecef8510b published97ae745227123d170a369129e247a35b0997a4c7
Linux/Windows +sharedsource_pool/source_release/actor_source3/3PASS6.46s,
shared-source-instance.log. Prior queued status superseded.

## 2026-10-04 05:58 — Native audio event-post writer

Complete4d5d700 and size4d86b50 now port QueueAudioEvent in existing command
files and same command oracle. AudioEventPostContext borrows actual event registry
c2e9cc8, playing counterc2e9c58, registration managerc2e9cd8 and checked command
state. No playing ID is synthesized; atomic fetch-add retains wrap to0. Native
registry108 reader lock preserves negative-count critical-section acquisition/
retry/release, actual waiter140 event and hash-bucket/linked context lookup.
Context14 atomic retain precedes unlock; missing/readiness return0 without a
command. Actual Enter/Leave/SetEvent, reservation, playing registration4d730f0
and context vf3 remain mandatory runtime services.

Kind1/52B writer retains context28/event30, alias-aware20B external info copy,
source key4, playing IDc, scope10 and every native untouched byte. Actual current
registration manager and context eventID feed callback registration with address
of key+playing12B; callback changes are preserved. Failure releases held context,
vf3 only on previous1, then writes kind64; publication reloads live queue. Success
returns actual record playing ID after callback, including callback modification.
Registry root changes never replace the held lookup owner during that call.

Original complete writer/size getter execute unchanged; only actual platform
locks/event/reservation/registration/context destructor are controlled. Native+
portable200k retained entries/600001 added full registry/context/external/command/
queue/counter/guard/status/order/argument/coverage checks0 each:90470 reservations,
72351 registration failures,43384 context destructions,50000 locks,19366 signals,
7033 record aliases and5337 native counter wraps. Prior7460007 command+cookie
checks0 retained,combined8060008/0. post-event-{oracle,portable}.log. This is
single-thread controlled registry/writer evidence; runtime bank/context/playing
registry providers, normal consumer and actual positioned PCM remain required.
Outer4d5d620 and fullSourcePost2d51bf0 are next; no audible/Feel claim.

## 2026-10-04 06:08 — Native external event-post wrapper

Complete4d5d620 now ports PostAudioEvent in the existing command files and oracle.
Nonzero external count constructs the checked cookie BEFORE writer readiness/
registry lookup; count0 uses a null external-info pointer without allocation.
The native20B info is cookie pointer8+12 zero bytes: cookie builder flags are
ignored by this parent. Writer return0 releases the cookie through checked
4d607f0; a nonzero actual playing ID transfers ownership. Native playing-counter
wrap0 still releases it even when registration succeeded. No extra ID policy.

Unchanged original4d5d620/4d59710/4d607f0/4d5d700 execute together; only actual
allocator/memory/platform/registry services are controlled. Native+portable
200k direct+100k full outer entries/1000001 added checks0 each:112648 reserves,
90061 registration failures,54010 context destructions,68574 locks,22490 signals,
8709 record aliases,6675 counter wraps;122032 cookie allocations/99033 frees/
25751 inspections/4339 ownership transfers. Prior cookies/commands retained,
combined8460008/0. post-event-outer-{oracle,portable}.log. Published direct writer
63d2f1f3e shared command1/1PASS17.13s (8060008/0),shared-post-event-writer.log.
Actual source/event registry, playing callbacks, allocator, normal consumer/thread
startup and positioned PCM remain open; full source-post2d51bf0 is next.

## 2026-10-04 06:27 — Complete native source-event posting

PostSourceEvent now ports complete2d51bf0 (589 instructions/all chunks), using
existing FindPoolSource/AcquireSourceInstance/ReleaseSourceInstance/ReadEventPlayPolicy/
SetSourceRadius/PostAudioEvent. Borrowed SourcePostContext retains actual source
manager/global rows, callback48B records/high-bit-first bitmap/count/capacity,
live flags/external event+codec/pause+frame/kind names/instance callback and Wwise
registry/queue. The actual SourceRecord address is the Wwise object key; no Actor
or playing ID substitution. Required diagnostics/ExternalPolicy/delay allocator/
dialog/early-callback/tracker/pause services remain explicit.

Native null-name path has no early callback. Invalid sources/instance exhaustion/
bank errors/missing events/failed posts retain ordered early callback+instance
release. Preallocated rows clear bit2; unloaded banks enqueue the original40B
request with instance bit2, failure releases it but returns its held index. Ready
policy retains kind suppression, unconditional kind3 duplicate query, callback
allocation/sentinel behavior, flags derivation, normal/external cookie posting,
track flags, COMISS negative/NaN diagnostic, retained instance fields, MAXSS radius
operand order/UCOMISS unordered no-write, dialog registration and pause-frame
work. Only defined result status/u16 token are written. Native invalid preallocated
indices explicitly reject; no null-pointer write. Delay padding+22 is undefined.

Same command oracle executes original2d51bf0 plus original lookup/instance/policy/
radius/cookie/writer unchanged. Actual external-policy/delay/dialog/diagnostic/
callback/tracker/pause/Actor/position services controlled; property mask0 here
(full property sweeps remain in source_release_oracle). Native+portable60k retained
entries/240001 whole source/instance/callback/bank/policy/manager/result/writer/
cookie/registry/queue/live global/order/argument/guard checks0 each:3594 successes,
2127 delays,8583 suppressed,25847 early callbacks,38319 positions,8572 external,
15000 preallocated. Both FTZ/DAZ settings and raw NaN/infinity/subnormal/signed-zero,
result aliases and live callback writes included. All prior8460008 retained,
combined8700009/0. source-post-{oracle,portable}.log. First fixture crash was a
literal array stored instead of bank-name pointer; corrected fixture only,
source-post-crash.log. Published wrapperf2f2919d1 shared1/1PASS18.61s.

This is controlled-services/retained-state evidence, not recorded-set verification
or audible gameplay acceptance. Actual Actor/Scene/source/bank/playing registry,
normal consumer/thread and positioned Player producers remain open. Instance
callback2d52560 complete source located; callback/delay consumers next.

## 2026-10-04 06:31 — Actual external event metadata policy

ReadExternalEventPlayPolicy ports complete2d2bc80 in existing event_lookup files.
Requires actual lookup9f740e8 byte0==4, checked native ID search/36B record,
external mask22 bit1, actual9f6aad0 distance and stable empty resource name. Special
rows write kind2/resource/distance/distanceFlags0/sourceType1 only; outputflags and
padding stay untouched. Native order loads distance AFTER kind8 but BEFORE
resource0 write; output-distance aliases retain it. Normal rows require nonzero
actual asset identity and asset registry3093c20; actual bankBase/stride reread
after Resolve, then existing bank policy used. Missing/unready/unknown paths
preserve output; resolved disabled rows retain native partial output.

Same event_lookup_oracle retains original2d2bc80/2d54400/2d331e0; only actual asset
registry service controlled. Native+portable120k retained entries/360001 added
whole metadata/bank/policy/output/alias/liveglobals/argument/order/guard checks0
perbuild:41315 successful,30783 special,30552 actual asset resolutions,5218
output-distance aliases. FTZ/DAZ/rawfloats and callback root/stride/distance writes
included. Installed115005 events/3567 banks/138 NPC +50k initializer cases265148/0
unchanged, combined625149/0. external-policy-{oracle,portable}.log. Actual asset
registry/readiness/banks still required; no captured-set/audible claim.

SourcePosta834b1fcc shared sound_event/source_event/source_release/command4/4PASS
30.17s,8700009 command checks0 and prior readers/lifetimes retained. Evidence
shared-source-post.log. Callback2d52560 complete body audited; float conversion
3079ae0 already private in webmesh, ownership requested engine-render06:25.

## 2026-10-04 06:44 — Native instance callback and canonical half conversion

Complete2d52560 +enum gate2d42d00 port in existing sound_event files and same
command oracle. SourceInstanceCallbackContext borrows actual high-bit bitmap
9f6a608. Types1/80/8 read actual info0 instance pointer/+6 callback index; null/
ffff/unoccupied exits preserve storage. Queue exact4B index plus1000 for80,
plus2000+native half of info18 for8. Other types route only native enum100/200/
400/800/1000/2000/4000, combined flags reject. No synchronous instance/source
release; actual queue3097bf0(9f6a620) and dialog2d42930(c0dd150) required. Callback
payload/bitmap guards explicitly reject unbound native inputs.

Engine-render06:35 handed off ONLY existing ToHalf in spline_tube.cpp+its public
webmesh_tube.h declaration. Kept one implementation, moved only this function
outside anonymous linkage; no other tube/renderer functions changed. Native
3079ae0 is6 instructions, VCVTPS2PH immediate0 fixedRNE. Existing tiny-value
nearbyint branch incorrectly used caller rounding:100k raw cases exposed10447
failures,instance-callback-half-original.log. Replaced ONLY tiny branch with exact
integerRNE, signed zero and min-half/2 tie preserved. No x86 intrinsic/alternate
conversion implementation added. Original native helper remains unmodified.

Native+portable100k retained callbacks+enum gate+raw half values under all4 caller
rounding modes/FTZ/DAZ:400001 added whole payload/instance/bitmap/queue/dialog/
argument/guard and half-bit checks0 each. 5190 four-byte queues/1783 durations/
31078 dialogs/1356 sentinels. All prior8700009 commands/SourcePost retained,
combined9100010/0. instance-callback-{oracle,portable}.log. Portable fixture sets
host modes through Cfesetround after SIMDRNE config; shared SIMD unchanged.
FP exception/status bits not an assertion here. Actual normal callback consumer
2d51090 complete151 instructions located/read, next; no Actor/audio-thread/PCM
claim. ExternalPolicy89a57a824 shared lookup+sound2/2PASS2.51s,625149/0.

## 2026-10-04 07:08 — Native callback consumer composed with retained posts

DrainSourceInstanceCallbacks ports complete2d51090 (151 instructions, all chunks)
in existing sound_event files. Borrows actual callback rows/bitmap/count and
9f6a690 eight-byte completion rows/count9f6a69c through SourcePostContext. Native
Peek3097930 and Consume3097b80 of queue9f6a620 remain required services. Copies
both u16 message fields BEFORE consume, reads the current high-bit bitmap after
consume, and preserves unoccupied skips. Type0 releases nonloop instances through
checked ReleaseSourceInstance; loop bit10 first sets bit2, resolves external or
bank policy, then reposts the same retained instance through checked SourcePost
with native reload context and external tag1274b991. Failed policy leaves native
held instance state. Completion scan snapshots count and clears only the first
matching u16 toffff; dialogkind3 unregisters before current bitmap clear/count
decrement. Callback rereads current row fields and carries native type/raw half
duration. Duplicate completion sees cleared occupancy and does not release twice.
Invalid actual instance/bank/bitmap/row inputs explicitly reject. No queue/thread
startup or actual Actor/voice/PCM claim.

Same command oracle retains all60k SourcePosts and original2d51090+SourcePost/
instance/policy/radius/cookie/writer bodies. Adds3006 successful retained
lifetimes/1486 loop lifetimes, five-message chains with duration/marker/completion/
duplicate completion and callback row retention. Consume deliberately overwrites
packet storage to prove copy-before-consume, with optional bitmap change after
consume. Full source/instance/callback/completion/metadata/registry/playingcounter/
queue/globals/guards and cross-stage ordered arguments/snapshots:12024 added
checks0 native+portable each, combined9112035/0 including coverage assertion.
Propertymask0 here; complete property sweeps remain in source_release_oracle.
Actual queue/external policy/dialog/Actor/position/registry services controlled.
Logs source-callback-consumer-{oracle,portable}.log under scratch/character-audio.

Initial composed fixture abort was Env::Reserve accepting only queue0 although
checked event writer can publish queue1 before reload repost. Corrected ONLY
fixture allocator to use actual passed queue and registration span address;
prior60k post and300k event writer metrics remain unchanged. Failure preserved
source-callback-consumer-abort.log. Production consumer needed no correction.

Callback/half6f6158ea4 shared spline_tube/sound_event/source_event/source_release/
wwise_command5/5PASS42.52s, fulltube20k/19972built/319552subsetwords/330771knots0.
No rendered session; no contact sheet/audible/recorded-set acceptance claimed.
NormalWwise consumer4d82b80, actual Actor/asset+banks/playingregistry/thread/delay
startup and positioned Player still required. GTAcontact source creators now
physics-runtime-owned; no GTA audio edits in this workstream.

## 2026-10-04 07:22 — Actual callback/delay scatter queue

Existing command files now port complete3097700 constructor/30978c0 initialize/
3097930 peek/3097b80 consume/3097bd0 reset/3097bf0 scatter-copy. SourceMessageQueue
borrows native storage0/capacityc/read10/packedwrite20. Native partial constructor
writes and64-bit initialize shift/truncation retained. Peek/consume preserve
unsigned packed-index subtraction, wrap normalization,64-bit size gate and field
load order. Producer prevalidates every chunk before copying, keeps strict read
guard on wrapped writes, copies each chunk in native order, then publishes low32
write/high32 max contiguous-end. Nonpositive counts still normalize final packed
indices. Native source/header overlaps retained via portable memmove (original
WineCRT memcpy unchanged in oracle). read/write acquire/release atomic references
preserve published lifetime; producer serialization/storage allocation/quiesced
init/reset remain caller-owned. No new common-reader or engine/Game edits.

Same command oracle:10k init/constructor/reset,100k rawpeek/consume cases,10k
retained24-step lifetimes and50k storage/header aliases;985558 added wholeheap/
return/partialfield/guards checks0 native+portable each. 91961 successful copies/
44859 failures/423 wraps/182243 buffer sources/1197 actual source-destination
overlaps/58453 nonpositive counts. Original six bodies +actual WineCRT memcpy
retained, not controlled queue answers. Logs source-message-queue-{oracle,portable}.log.

Retained SourcePost consumer fixture now runs both overwrite-on-consume service
mode and actual9f6a620 ring mode on the same3006 live sources/1486 loops. Native
consumer's Peek/Consume original code is restored unchanged for actual mode;
ported parent borrows checked real queue directly. Queue storage/indices included
in full snapshot; callback pool cleanup/repost/service trace and full20B consume
agree,24048 composed checks0 each (prior12024 still retained). Combinedcommand
10109617/0 perbuild. Runtime callback/delay providers can reuse this same API;
actual Actor/banks/registry/thread producers+normalWwise consumer/positioned PCM
still required. No recorded-set verification or audible/Feel claim.

Previous consumer7415f97d8 shared sound/source/release/command4/4PASS29.41s,
Linux/Windows. Queue-specific shared proof follows publication. Delayed native
consumer2d51340 complete252-line source read next; no implementation yet.

## 2026-10-04 07:34 — Delayed bank-event consumer

DrainSourceDelayedEvents ports complete2d51340 (all252 source lines/chunks) in
existing sound_event files. Borrows checked actual9f6a5d0 queue and pendingpause
event/source arrays9f6a678/680 with live count688/capacity68c. Ready43==3 reposts
the retained request with native stable blank names BEFORE consuming, then
retains native pending pause query/boolean result/append+swap removal, live array
pointers/count rereads and signed compare/last-index behavior. SourcePostEnv::
Pause corrected to actual bool return (sole owned fixture implementation);
existing Post automaticpause still ignores return. Failed43==2/5 orasset0/5
retains actual source lookup/inline bank status/asset diagnostic/early callback,
then signextends instance word for checked release, consumes, swap-removes first
pending pair. First still-loading request copies ALL40B before consume, requeues
through same checked scatter-copy, ignores its status and returns; it does not
loop over unchanged waiting requests. Native bank status2d53ef0 canonical pure
mapper also ported, reused for actual inline branch;256 original enum/fallback
names match without adding a fictitious status-provider call to that branch.
Actual bank/source/queue/pause/registry services remain required.

Same command oracle adds2127 actual retained delayed requests from unchanged
60k SourcePosts, two calls with bank status transition:889 waits/961 errors/277
ready/515 pendingpause calls. Original consumer+queue peek/consume/copy+SourcePost/
instance/policy/radius/cookie/writer remain unmodified. Pause/asset/dialog/Actor/
position/registry services controlled. Wholeheap/source/instance/callback/ring/
pausearrays/globals/guards and full cross-stage ordered arguments/snapshots:
8508 addedchecks0 native+portable each. Includes failedpause append, callback
pause-count reset and guarded native negative last index. All prior proofs
retained,256 bank status checks added;combinedcommands10118382/0 perbuild.
source-delayed-consumer-{oracle,portable}.log. No captured-set/audible/Feel claim.

Initial fixture coverage gate incorrectly used play-kind byte0 as allocation;
actual delayed allocated row keeps kind0 until post. Corrected ONLY fixture gate
to held source index+4!=ffff; all2127 retained requests now tested. Zero-coverage
failure retained in source-delayed-consumer-kind-gate.log; production unchanged.

Queue d451b1a03 shared sound/source/release/command4/4PASS29.25s,Linux/Windows;
combined10109617/0. Actual Actor/asset+banks/playingregistry/thread/normalWwise
consumer/positioned Player remain open; shared delayed checks follow publish.

## 2026-10-04 07:47 — Native event action writer

QueueAudioEventAction ports complete4d59e80 +size4d86b60=40 in existing command
files. Borrows actual c2e9cc8 registry and initialized command state. Readyfalse
returns102; missing eventcontext15; retained context1. Kind34 record retains
ordered writes curve20/playing24/contextc/event14/key4/action18/milliseconds1c
then currentqueue publication. No new playing ID, registration or context release
on success. Actual retained registry locks/context/storage/serialization remain
required. Existing QueueAudioEvent lookup/retain/reader-lock body factored into
one private RetainAudioEventContext, shared with action writer; no duplicate
registry implementation. Narrow AudioEventRegistryEnv supplies required reserve/
criticalsection/signal boundaries; PostEnv derives it without new virtual slots.

Same command oracle adds200k original action entries on pristine retained
EventPosts inputs, no new fixture/CMake. Native+portable600001 added whole
registry/context/ref/record/counter/livequeue/guards/arguments/order checks0 each:
90470writes/59530missing/50000unready/50000locks/19366signals/7033recordaliases.
Original action+size and original existing Post parents unchanged; reservation/
platform services controlled. All300k previous Post/outer inputs/counters exact
and old consumer/source proofs retained,combinedcommands10718383/0 perbuild.
event-action-writer-{oracle,portable}.log. Initial output grouped600k newchecks
under EventPosts print; formatter now separates retained1000001 and added600001.
No test behavior changed. SourcePause/control2d50640 enclosing backend next;
actual Actor/banks/playingregistry/thread/normalconsumer/positionedPCM remainopen.

Delayedconsumerd34fec1b8 shared sound/source/release/command4/4PASS28.99s,
Linux/Windows;2127 retained two-step lifetimes/8508 composed0,10118382commands0.
No rendered/audio session or captured-set/Feel acceptance claim.

## 2026-10-04 08:03 — Native source pause, resume and stop

ControlSourceEvent ports complete2d50640 through actual SourcePool, instance
manager, loaded event metadata9f740e8, external event9f6aae8, operation table
9f73fa0, event registry and command state. Type0/1/2 maps pause/resume/stop to
action1/2/0. Nullname37a and invalid source385 diagnose; blank name remains
valid. Complete FindSourceInstance2d4d980 walks source6c/instance1e and returns
null on a matched out-of-capacity index; a malformed unmatched chain is an
explicit invalid binding instead of native NULL dereference. External query
2d543b0 uses canonical FindEventKey and authored36B row22bit1. External events
use global event+playing0; specific instances retain actual playing+c and their
external flag. Log then checked QueueAudioEventAction with source ADDRESS key,
curve4 and cached native fields; Wwise non1 diagnoses3b2. No fabricated identity.

Native millisecond conversion is SIMD seconds*1000, installed Wine roundf6e2f0
and CVTTSS2SI. First stdround port differed811 full-body cases; scratch1M raw
probe found9693 converted-integer differences under caller rounding, including
large integer floats. Replaced only the private audio round helper with the
complete installed 2^23 add/sub sequence, comparison order and sign behavior.
No commonmath edits, FPU mode override or fixture restriction. Failure preserved
in source-control-host-round-failed.log, microprobe in roundf-probe.log and
complete original helper in wine-roundf.asm.

Same command oracle adds120k unchanged original source-control callers plus
120k native instance queries, all raw float/4 caller-rounding/FTZ modes, null/
blank/invalid/missing/duplicate metadata/external/specific-token cases and
logging/reservation mutations. Native+portable600001 added whole source/
instance/lookup/registry/queue/state/guards/order checks0 each:26201writes,
30000nullnames,8443invalidsources,19256missinginstances,36100Wwisefails,
13662externalevents,16199specificplaying,26494lookupgates,772recordaliases.
Original parent+instance search+external query+Wine roundf+action writer remain
unpatched; allocator/reservation/platform/logging boundaries controlled. All
previous proofs retained,combinedcommands11318384/0 perbuild. Logs source-control-
{oracle,portable}.log. No new fixture/CMake. Event action writer b0220855a shared
audio4/4PASS30.11s,Linux/Windows. Native playing-token registration4d730f0/4d73130
next; actual Actor/banks/registry/thread/normalconsumer/positioned PCM remainopen.

## 2026-10-04 08:14 — Native playing registration and bucket growth

Complete4d73130 core +4d730f0 payload adapter +4d74860 registry growth now
share existing command files. Borrow actual c2e9cd8 manager prefix40B with
buckets0/count8/capacityc/live10/critical18; nativeheap and locks required.
Core enters lock, allocates112B, preserves zero/ordered playing-row writes,
actual source key/playing ID/event/callback/user/flags, opaque external fields
and plain wrapped cookie retain. Callback0 masks flagsfff02004. Ratio float
live/count uses SIMD/current rounding; cap0 or ratio>.9 grows. Native insertion
rereads live count/buckets after growth and returns1 even if growth leaves
count0 (allocated unlinked row),allocation-null returns52. No generic cleanup.

Growth preserves actual27-entry table8c18750, pointer/count/capacity partial
clears, allocation/free callbacks and failure restoration, live initialization
counts, original linked-row rehash order and old-buffer release. Allocation
uses4cec990(pool0,flags0,64-bit byte size),row allocation4cec980(pool0),free
4cec920(pool0). Current registry prefix has no fabricated startup fields.
AudioEventPostEnv payload extent corrected12->36B: native4d730f0 derives20B
externalinfo atkey+16; every real registration provider must receive those
bytes. Sole existing owned fixture still hashes first12 for its retained proof.

Same command oracle compares100k unchanged original core/wrapper calls plus
100k complete growth calls, whole guarded registry/rows/cookies/buckets/payload
and ordered heap/lock snapshots. Native+portable500001 addedchecks0 each:
80000registered/20000rowfails/35696growths/86461growfails/388288 existing
rehashrows/5883inputaliases/75294cookieretains/33334nullcallbacks/5792cookie
wraps/11428unlinked/86461restored. Every native growth-table boundary tested;
large allocation requests fail only via required allocator service. Complete
original core/wrapper/grow remain unpatched. All prior inputs/proofs unchanged,
combinedcommands11818385/0. Logs playing-registry-{oracle,portable}.log.

SourceControl d3ef99ac2 published0f5bdf80b223064af6c9bfcecd35d332a3307757
Linux/Windows+audio4/4PASS33.29s,shared-source-control.log;120k/600001 new0.
Next compose original Post with actual registration instead of controlled
RegisterPlaying result; then native cancel/release4d747d0/4d73540, whose full
sources are read in playing-{cancel,release}.asm. Actual Actor/banks/registry
startup/thread/normalconsumer/positionedPCM remain required; no recorded-set
verification or audible runtime/Feel claim.

## 2026-10-04 08:22 — Post composed with actual playing registry

Same command oracle now has50k complete original4d5d700 ->4d730f0 ->4d73130
->4d74860 compositions. Required heap/critical-section/reservation callbacks
only; controlled numeric RegisterPlaying result removed in this newmode, old
300k Post+200k action+200k playing fixture inputs/counters unchanged. Port
Post provider forwards the actual36B native payload to checked registration.
Actual playing-manager pointer is reread after reservation; its borrowed
registry and event registry have separate native locks and ordered callbacks.
Whole both registries/rows/cookies/records/queues/global counter/live manager
and cross-stage order compared native+portable200001 newchecks0 each:
29146actualregistrations/4140allocationfails/13871grows/25006cookies/1278
zero-ID wraps/2252recordaliases. Original Post/core/wrapper/grow all unpatched.
Combinedcommands12018386/0;playing-post-{oracle,portable}.log. No new production
implementation or fixture/CMake.

Playingregistryd0eab7818 publishedbe5f66f262fe15ec2eb31eb346eb129d65b91494
Linux/Windows+sharedaudio4/4PASS41.56s,shared-playing-registry.log. Native
cancel4d747d0 +release4d73540 fullsources read;actual imports529a888/529a880
are ResetEvent/SetEvent (not semaphore calls), manager event handle at40.
Observation drain4df88d0 and route4da3ab0 complete sources read. Native
registered-token lifetime next; actualActor/banks/registry startup/thread/
normalconsumer/positionedPCM remainopen. No audible/captured-set/Feel claim.

## 2026-10-04 08:34 — Native playing cancellation and completion lifetime

Complete CancelAudioPlaying4d747d0, ReleaseAudioPlaying4d73540 and
DrainAudioPlayingObservers4df88d0 reuse checked external-cookie release.
Actual registry prefix+completion event40 and voice/observer globals are
borrowed. Cancel enters playing lock, looks up actual token, decrements plain
ref20 including wrap, then releases under that same lock. Missing token only
unlocks. Release guardrow18/20 only unlocks; otherwise native pending free,
optional FinishVoice, cached callback/flags/fully-defined24B end payload,
first matching token unlink/live--, observer drain with live count/manager,
voice-context reload/ref60/flag64/retire/vf0/pool4 free, live cookie release,
observer/row pool0 free. Cached flag1 invokes actual ResetEvent, unlock,
callback1, then SetEvent with event handle reread after callback. Every release
return unlocks; no duplicate lock acquisition. Actual heap/critical/event/
voice/context/observer/callback providers mandatory. No generic handles.

Observer48B descriptor has native undefined scratch padding. Compare only
its six defined fields0ptr/8token/10zero/18ff/20ff/28zero; port initializes
padding0 without a semantic claim. End callback24B is fully defined and
compared whole. Native observer drain original remains unpatched, its
4da3ab0 removal service remains a required registry backend; read complete
removal/entries in playing-observation*.asm. No native observer-registry
startup/consumer or actual audio-thread claim.

Same command oracle100k original release/cancel cases, three-entry collision
chains, live-context/resource/cookie inputs and mutating free/observer/event
callbacks: native+portable300001 added whole-heap/globals/service-order/
defined-payload checks0 each.76376released/23624retained/14785missing-or-
retained cancels/148113observers/20348retired/16965destroyed/27948endcallbacks/
45844FinishVoice/24463cookiefrees/27948Reset-Set pairs. Original cancel/release/
observerdrain/cookierelease intact; required native services controlled only.
All previous proofinputs/counters retained,commands12318387/0 perbuild.
playing-lifetime-{oracle,portable}.log. Initial compile only needed explicit
fixed-span constructors in fixture wrappers; no numeric failed run.

Post composition7de1c205f shared Linux/Windows+audio4/4PASS42.80s,
shared-playing-post.log. Next compose actual Post->registered token->Cancel/
Release, then observer registry and normal consumer prerequisites. Actual
Actor/banks/registry startup/thread/positionedPCM remainopen; no recorded-set
verification/audible runtime/Feel claim.


## 2026-10-04 08:51 — Actual event-post tokens through native cancellation

The same command oracle now runs 50k unchanged native Post4d5d700 ->
Register4d730f0/4d73130 -> Cancel4d747d0 -> Release4d73540 lifetimes. The
returned token is passed directly to Cancel, including successful zero-ID
counter wrap. Only required reservation/heap/critical/context/event/voice
services are controlled. Native observer drain and cookie release remain
intact; the registered row is actually linked and removed from the same
seven-bucket manager. No growth in these legal empty-manager inputs; full
growth coverage remains in the retained earlier fixture. Actual callback
pointers or null are used, with the native callback-null flags mask.

Native+portable each200001 new whole-heap/live-global/cross-stage order checks0:
24884 registered/released,4147 allocation failures,8361 End callbacks,2774
cookie frees,1087 successful zero-ID wraps and2265 command aliases. Current
queue/reservation aliases, registry signal/reader-lock mutations, callback
flags/cache timing and live completion-event handle changes are retained.
All old proof inputs/counters unchanged;combined commands12518388/0 each.
Logs data/scratch/character-audio/playing-token-{oracle,portable}.log.

The first new fixture run crashed at native4d7370b calling null: its mock
FinishVoice had illegally enabled End on a null-callback registered row.
Corrected only that mock-service mutation, preserving the null-callback
inputs and original production parents. Both failed logs and the saved
core/backtrace remain in playing-token-*-fixture-failed.log and
playing-token-crash.log. No production change or tolerance/input restriction.

Lifetime f337c8a52 published55d681b2d8b4b3fe99467ab3a91002ff33efee0c
Linux/Windows+sharedaudio4/4PASS45.19s,shared-playing-lifetime.log. Next
native observer routing4da3ab0/4e1d230/4dbd1c0 (complete source read), with
actual subscription/metadata services still mandatory. Actual Actor/banks/
registry startup/thread/normal consumer/positioned PCM remain open; no
recorded-set verification, audible Game or Feel claim.


## 2026-10-04 09:01 — Native playing observer removal routes

Complete RemoveAudioPlayingObserver4da3ab0, entry cleanup4e1d230, event
registry4dbd1c0 and four-instruction leaf4e04d10 now reuse one canonical
private registry reader/retain sequence. Native Post/action use reader108;
event observers use268, with identical relative lock/notification/table
fields. Public lock callbacks are a narrow AudioRegistryLockEnv base; no
Actor/asset/common reader edits. Old Post/action proofinputs are unchanged.

Typed route uses byte32..39 of the actual observer ID, native signed16
recursion guard48, plain increment/decrement including wrap and live guard
reread after callback, then its authored24B hash table and actual node0
chain/idc. Entry passes active=node48/deferred=node30 and the SAME native
48B empty descriptor as fourth+fifth arguments; its six defined fields are
checked, undefined stack padding excluded. Actual fields4c/58 after the
subscription callback control cleanup. Type4 bypasses the typed manager AND
recursion guard; event registry268 reader/retain, node58+null/info arguments,
atomicref14 decrement and actual vf3 last-owner destruction are preserved.
Registry pointer is cached across signal callbacks that change the global.
Actual subscription4e19060, cleanup4e1c2d0 and metadata4e01dd0 providers are
still required; no synthetic registry or subscriptions. Full child sources
4e19060(154lines)/4e1c2d0(33) read, not ported by this change.

Same command oracle150k typed/entry/event cases native+portable450001 new
wholeheap/live-registry/ordered-service checks0 each:73409typed,52447event,
36642cleanups,26257context destroys,9515recursive guard returns,12500locks,
4072signals and8824input aliases. Original routers/entry/four-instruction
leaf remain intact; only required backend/platform services controlled.
All prior command proofs retained,12968389 combined checks0 each. Logs
data/scratch/character-audio/playing-observer-{oracle,portable}.log. Initial
compile found only an extraneous header brace, fixed before numeric tests.

Posted-token40382db64 publisheda9ea8b448e925c94ea46f8e0b5eca9b8aa8e90e3
Linux/Windows+audio4/4PASS44.78s,shared-playing-token.log. Next compose the
original playing Release and observer drain with these actual routers, then
subscription/backend prerequisites. Actual Actor/banks/registry startup/
thread/normal consumer/positioned PCM still open; no recorded-set or audible
Game/Feel claim.


## 2026-10-04 09:08 — Actual release and observer registry composition

Same command oracle adds30k retained original Release4d73540 -> observer
drain4df88d0 -> typed/event route4da3ab0 -> entry4e1d230 or4dbd1c0 -> native
leaf4e04d10 lifetimes. All these bodies and native cookie release remain
intact. Original observer-router fixture answers are removed only in this
new mode; required subscription/metadata/platform/heap/voice/event services
remain controlled. Real borrowed typed-manager and event-registry tables,
observer IDs and playing-row observer arrays carry the calls. Native stack
descriptors compare only their six defined fields, excluding undefined
padding and the differing temporary-stack addresses; prior direct-router
proofinputs are unchanged.

Native+portable each120001 new whole-playing/resource/cookie/observer/
registry/live-global/cross-stage order checks0:30000releases,46453actual
typed removals,13893actual event removals,19298cleanups,6948context destroys,
10884End callbacks,8491cookie frees. All old proofinputs/counters retained;
13088390 combined commands0 perbuild. Logs
data/scratch/character-audio/playing-observer-lifetime-{oracle,portable}.log.
No failed numeric run or production change for this composition.

Observerrouter a742b4fa7 published6ac2ab16c926a079527ea2357657f2ffc86594cc
Linux/Windows; sharedaudio4 checks run on that exact pin in
shared-playing-observer.log. Next normal-consumer complete source audit and
required subscription backends. Actual Actor/banks/registry startup/thread/
positioned PCM remain open; no audible Game/recorded-set/Feel claim.


## 2026-10-04 09:28 — Native object/emitter/listener position update

Ported complete native registry parent4ddc440, emitter4df0f30 and listener
wrapper4dbbb40/raw transform4dbbbf0 in existing wwise_position.h/position.cpp.
Registry uses actual buckets28/count30, low32 modulo/full64 key comparison,
flags1 emitter/2 listener/4 lazy acquire, live entry-object reread between
callbacks and count0 listener suppression. Actual source address is the Wwise
key; ActorID is not substituted. Component acquisition remains a required
provider until its native parent is checked.

Emitter retains actual position pointer20/u16 count38, 56B row stride, three
ordered16B chunks+channel mask4B, untouched row padding34, authored low3 type
bits and dirty7c bit1. Native allocation failure still refreshes active spatial
subscriptions and writes flags/dirty state. Listener raw transform copies in
three ordered chunks then caches source scalars and rebuilds basis with native
SIMD order; overlapping source/basis inputs remain exact. Existing typed ray
geometry and mixer code are reused unchanged. Actual pool5 and manager spatial
refresh4defb10/4d869d0 remain required services.

Same position oracle: native/portable120k retained direct emitter/listener/
registry calls,360001 added whole-heap/status/provider-order checks0 each;
39412 allocations/43787 frees/26731 emitter refresh/47539 listener refresh/
8310 emitter acquire/7591 listener acquire/48000 aliases/33566 found/6434 missing.
All4 rounding and both FTZ modes, retained component/registry callback mutations
and raw float inputs. Combined prior geometry/selection/frame tests4,663,580/0.
Original native parents/setter intact; only required providers controlled.
Initial unresolved memset import fixed to actual Wine UCRT; portable setcsr
rounding abort fixed only fixture to existing fesetround convention. Failure
logs/core/backtrace retained. Logs scratch/character-audio/object-position-
{oracle,portable}.log and object-position-portable-crash.log. No new recorded
set, actual Game audio or positioned PCM claim.

Previous observer6ac2 sharedaudio4/4PASS47.26s; actual Release->Drain->Router
ffa4fe6f9 published e33bbe61d Linux/Windows+sharedaudio4/4PASS47.61s,
13,088,390 command comparisons0 (shared-playing-observer-lifetime.log).
Normal consumer4d82b80 complete functional source now read through4d851d6;
66-kind and7-action tables decoded, no consumer port claim. Actual Actor/
banks/registry startup/thread/normal consumer/positioned PCM remain open.


## 2026-10-04 09:35 — Native lazy positioned component acquisition

Complete4dda470 emitter and4dda510 listener parents now ported through one
private shared body. Actual owner+8/+20 cache/key58, pool4 byte sizes128/160,
constructor result, owner binding before vf1, cached component return despite
live slot mutations, initialization status1, vf0(component,0)/pool free then
original owner slot NULL retained. A NULL constructor result is not freed by
these native parents. Actual component constructor/vf/heap services remain
mandatory through AudioPositionComponentEnv. No common Actor/reader edits.

Existing position fixture:60k original direct acquisition or registry->actual
acquisition->emitter/listener parents,180001 added whole-heap/result/ordered
service checks0 each nativeportable.20k cached/12465 created/7535 failed,41918
allocations/36025 constructors/32820 initializers/6426 destroy-free pairs.
Actual native parents restored and left intact; required constructors/virtual
initialization/destruction/heap/refresh boundaries controlled. Cross-stage
provider order and cached versus live owner/key/slot reloads compared. No new
failed numerical runs; combined old+new position4,843,581/0. Logs position-
component-{oracle,portable}.log. No actual Game/captured-set/PCM claim.

Previous position71968705a published41efc9e75b35822aeee6f992cf665989210836bd
Linux/Windows+shared position/matrix2/2PASS4.39s,shared-object-position.log.
Actual Actor/time/Scene startup remains lead-owned/open. Normal Wwise consumer/
registry initialization/subscription and positioned Player integration remain
open; checked CPU boundaries do not establish audible gameplay.


## 2026-10-04 09:47 — Actual positioned class construction and listener initialization

Ported complete emitter leaf4defcb0..4defd39 and listener4db7240 constructors
plus listener vf1 initializer4dbae20. AudioPositionComponentClass borrows actual
24B class-list count0/tail8/head10 and supplied base/derived metadata identities;
no executable loader or guessed runtime vtable. Native intrusive append/counter
wrap, padding preservation and exact default fields retained. Emitter clears
low3 type/sets dirty/scale1; listener front(0,0,1)/up(0,1,0)/world0 and basis
right(1,-0,0), scale1/spatial1/probeNULL. Listener vf1 caches actual owner emitter,
skips missing/empty arrays, uses first emitter position through the existing raw
setter+refresh, then live cached-emitter scale and second live owner-key refresh.
Emitter vf1 is native6-ins unconditional status1 and remains original in oracle.

New60k direct constructor or original registry/acquire->constructor/vf init->
position paths,240002 added whole-heap/class-root/result/order checks0 each
nativeportable.44853 registrations/22432 empty heads/3428 UINT32 counter wraps;
12k cached/10285 created/1715 allocation failures/24335 actual pool4 requests.
ZERO controlled constructor or initializer answers in this new mode. Original
constructor and both vf1 bodies intact; required heap/spatial refresh/destruction
providers controlled, prior full initialization-failure proof retained unchanged.
Combined position5,083,583/0, no new numeric failures. Logs position-constructor-
{oracle,portable}.log. Component class metadata/list initialization, full teardown
and Game startup remain required; this is not audible gameplay or captured-set
verification. Previous acquire2e0549219 shared position/matrix2/2PASS6.80s,
Linux/Windows;shared-position-component.log.


## 2026-10-04 09:56 — Native positioned component teardown

Ported full emitter nested position/metadata reset4defe90, emitter inner
destructor4deff30 and listener deleting destructor4db7710. Actual resource
pool order0/4/5, inline subscription(record50) suppression, live nested
array count/base reloads, partial count/cap/pointer clearing, real intrusive
class head/tail/middle/only removal/counter wrap and supplied terminal metadata
retained. Emitter array deleting wrapper4df03c0 remains separate/unported.
Listener removal keeps actual probe-owner+listener key, reloads probe after
Remove callback, releases native voice-context ref60/deferred64 with live
retirement reread/vf0/pool4, clears probe then rereads owner key for refresh,
releases resource20, removes class entry and conditionally sized C++ deletes160B.

One public ReleaseAudioVoiceContext helper factors the existing checked
ReleasePlaying block rather than duplicating it. AudioPlayingLifetimeEnv and
AudioPositionLifetimeEnv share its required retire/destroy/free interface; no
Actor/assets/common-reader edits. Native heap/probe/metadata/Cpp delete services
remain mandatory; no allocator policy or class startup guessed.

Same position oracle60k original emitter/listener/reset callers,180001 added
whole-heap/class-root/result/provider-order checks0 each nativeportable;78184
pool0/29247 pool4/32000 pool5 calls,15000 probe removals/5658 retire/3247
destroy/15000 refresh/9962 C++ delete/10000 inline inputs. Callback live nested
count growth/shrink, probe+owner replacement, retirement ref changes and all
class member locations retained. Original destructor/reset bodies intact;
required provider boundaries controlled. Combinedposition5,263,584/0. No new
numeric failures. Logs position-lifetime-{oracle,portable}.log.

Previous constructor421fc1155 published e5ca17fc4e71bdb9501f5dc0c5e95d24992a16c3
Linux/Windows+position/matrix2/2PASS7.62s,shared-position-constructor.log.
Actual Actor/time/Scene/settings startup lead-owned/open; banks/registry/
thread/normal consumer/subscriptions/positioned Player PCM remain open.
No captured-set/current Game/Feel verification. Shared command lifetime
regressions run after publication for the factored helper.


## 2026-10-04 10:24 — Native audio-object registration

Ported object lookup4ddaea0, sorted listener-key query4d692e0, base voice
constructor4d8b810, object bucket growth4ddb760 and complete registration
4ddb2d0. The position parent shares one private node reader with lookup;
playing/object growth share the identical native27-prime selector. Actual
registry40, metadata identities, mutable56B default position row and audio
context list are borrowed from required runtime providers. No Actor key or
class startup is invented.

Registration preserves null object slots, cached components, pool4/120B
allocation, original constructor fields/padding, unsigned live/count .9
threshold, growth failure restore, cached node bucket index with live bucket
pointer reloads, pool0/24B nodes, authored default transform/channel mask,
actual component constructors and listener initialization, live context-next
reads and failure destruction/unlink/free order. Complete object destruction
4df0340 remains a required service until its own composition is checked.

Same position oracle100k original growth/lookup/listener-key/voice-constructor/
registration callers,400001 added checks0 each nativeportable. Whole heap,
actual class globals/default-row padding, result and cross-stage service order
match:6363 object allocations/5968 node allocations/17443 bucket allocations/
20537 frees/2037 cleanups/16580 successful registrations/3420 failures.
Original parents, constructors, acquires and VF initializers stay unpatched;
required heap/destructor/spatial services are controlled. Combined position
5,663,585/0 each. Logs object-registry-{oracle,portable}.log; no failed run.

Previous teardown a4aafdf09 published e58c4105cb04d92bb365a6ceaff5ca84e5533098
Linux/Windows+audio6/6PASS56.77s,shared-position-lifetime.log. Existing command
13,088,390/0 after context-release factoring. New shared checks follow publish.
Actual Actor/Scene/time/settings, banks/class registry initialization, thread,
normal consumer and positioned Player PCM remain open. This is CPU boundary
proof, not captured-set verification, audible gameplay or Feel acceptance.


## 2026-10-04 10:34 — Native audio-object teardown and registration composition

Ported complete object4df0340/base voice4d8b850 destruction. Object teardown
builds the native six-field48B observer descriptor, drains the actual object
+68 list, reloads its storage, clears count before pool0 free and clears
pointer/capacity after the callback, then invokes shared base destruction.
Base sets supplied native metadata, visits ten current component slots,
caches each component for vf0(flags0) and pool4 free, then clears the current
slot even if callbacks changed it. Actual metadata/observer/virtual/heap
providers remain explicit.

One DrainAudioObservers API now borrows the actual12B native read extent
and only RemoveObserver service. Both playing rows and object tails use it;
ReleasePlaying uses first12B and retains the original loop, manager rereads
and signed count behavior. No duplicate observer drain or unsafe112B extent
cast for a16B object tail remains.

Same position oracle60k original object/base/drain callers:180001 added
checks0 each nativeportable,109048 observer removals/211090 component
free pairs/13333 list frees/5455 aliases. Whole heap, actual observer-manager
and service order retained, including negative/zero counts, list growth/
shrink/storage+manager replacement, current/future component-slot changes
and observer-free count/capacity mutations. Six defined descriptor fields
checked; native undefined padding is not compared.

Another100k exact registry inputs now compose original registration through
unpatched object/base/drain and real emitter/listener destruction, replacing
the former controlled object-destructor boundary only in this new mode.
400001 added checks0 each nativeportable:2037 actual cleanup/20987 free
calls/16580 registrations/3420 failures. Actual class roots/default row/heap/
result/order checked; no controlled destructor or component VF answer in
this composition. Empty actual initialized observer lists in registration
are distinct from the positive removal proof above. Combinedposition
6,243,587/0. Logs object-{lifetime,registry-lifetime}-{oracle,portable}.log.

Initial compile-only helper argument errors were corrected to existing
pointer APIs; no numerical failure or native/input patch. Registryc3b2e729d
Linux/Windows+audio6/6PASS58.43s,shared-object-registry.log. Shared command
lifetimes remain required after drain interface factoring. Actual Actor/time/
Scene/settings, initialized banks/class registries, thread/normal consumer
and positioned Player PCM remain open; no captured-set/Game/Feel claim.


## 2026-10-04 10:49 — Native object unregister and retained-list sweep

Ported complete one-key4ddcad0 and retained-list4ddc900 removal. One-key
caches the owner, unlinks/frees the node and rereads live count before ref60
subtract/flag64 clear/zero-only retirement/current-zero vf0+pool4 release.
Sweep preserves sentinel key−2 and actual sorted listener keys; it releases
the owner before caching current next/iterator, scans live buckets/count,
unlinks/frees current node, rereads live count and resumes the saved next/
predecessor. Existing node lookup/position/registration share one private
node+link reader. Actual retire/virtual/heap/key-registry providers required.

Same position oracle60k original one-key/sweep roots, half with real native
object VF0→object/base→positioned component teardown. 180001 added checks0
each nativeportable;96288 node frees/34607 retirements/16696 destroyed owners/
23242 pool4 frees/40000 retained-list inputs/8572 sentinel inputs/3530 missing
keys. Positive real3278 emitter and3268 listener frees have explicit coverage
guards. Whole heap/class roots/provider order match under node-free bucket
relocation/count shrink/live-count growth, retire ref restore/next mutation,
zero/one/two/max reference counts and collision/multiple-bucket chains.
Original removal/sweep/query/object VF0/destructors unpatched; no controlled
destructor/VF answer in the actual teardown routes. Combinedposition
6,423,588/0. Logs object-removal-{oracle,portable}.log.

Initial new fixture7542 differences each were caused by earlier acquire
fixture leaving emitter VF0 patched; save/restore original entry fixes only
the fixture. Production removal unchanged, all cases retained; failures in
object-removal-*-fixture-failed.log. Coverage correction: earlier registration
cleanup had450 positive listener destructor calls and zero emitter teardown
calls; its broad emitter-chain wording was not positive emitter evidence.
The new removal inputs now prove both real component teardown paths.

Prior fullobject/base/drain ea89a25af Linux/Windows+audio6/6PASS64.40s,
shared-object-lifetime.log,commands13,088,390/0; current position/matrix
shared checks follow publication. Actor/time/Scene/settings/banks/registry
startup/thread/normal consumer/positionedPCM remain required. No captured-set
verification, audible Game or Feel claim.


## 2026-10-04 10:59 — Native retaining lookup and active-emitter registry

Ported retaining object query4ddaef0, active emitter add4ddb5c0, growth
4ddb8c0 and retire4ddcb80. Retain preserves ref60/flag64 branch+wrap,
zero-to-one versus one-to-two revival behavior, and returns the live object
slot after callback. Actual context emitter+8 address drives the native
low32 Murmur finalizer/hash-only bucket identity and next70 chain. Add caches
emitter before growth, retains .9 unsigned ratio/growth failure/count reread,
duplicate hash and status1 edges; retire keeps null-emitter suppression,
context+18 component word48 clearing and native unlink/live-count behavior.
Actual24B c2ea998 registry initialization remains a required provider.

One narrow AudioObjectBucketEnv factors existing allocation/free methods;
private GrowPositionBuckets shares the identical allocation/header-clear/
failure-restore/slot-zero/free stages. Explicit rehash policy preserves object
key8/next0/live count versus emitter address/next70/cached selected prime,
including next-pointer read order. Existing object inputs pass unchanged;
playing growth continues using the same checked27-prime selector.

Same position oracle60k original grow/add/retire/retain/composed callers,
180001 added checks0 each nativeportable;11381 allocations/10441 frees/1910
controlled revives/17834 found/2166 missing/5463 changed add counts/4196
changed retirement counts/14770 cleared component words. All four rounding
modes/FTZ, ref0/1/2/MAX, zero/no-emitter/duplicate/missing paths, allocator
partial-state failure/restore, old-table free live count/emitter replacement,
and actual retain→original revive→add/grow with live slot replacement retained.
Original parents and actual revive wrapper remain unpatched in composition;
only required heap services controlled there. Separate mock-revive route
checks callback ref/slot changes. Whole heap/actual registry/result/order0;
combinedposition6,603,589/0. Logs active-emitter-{oracle,portable}.log. No failed
numeric run. This is CPU boundary proof, not captured-set verification.

Previous removal6230aab84 Linux/Windows+position/matrix2/2PASS21.00s,
shared-object-removal.log. Full object/base/drain ea89a25af audio6/6PASS64.40s
remains positive. Actor/time/Scene/settings/banks/class-registry/thread/normal
consumer/positioned Player PCM still required; no audible Game or Feel claim.


## 2026-10-04 11:06 — Actual unregister-to-retirement composition

Same oracle adds another60k original one-key/sweep roots through original
4d8ba30 wrapper→4ddcb80 active-emitter retirement and original object/base/
positioned component teardown. The former controlled retirement cases stay
unchanged. New mode supplies the actual24B native registry with initialized
emitter-address chains and unique actual component slots; no original parent,
retirement wrapper/leaf, query or destructor is patched. Only heap/other
required services remain controlled.

Nativeportable each240001 added checks0;95499 node frees/34475 destroyed
owners/51999 pool4 frees,7006 actual emitter+10518 listener frees,7006 actual
active-emitter removals/1755 cleared component words. Zero controlled retirement
answers. Fullheap/class roots/actualregistry/resulting service order match;
positive native registry removal and word clearing have explicit guards.
Combinedposition6,843,590/0. Logs object-removal-retire-{oracle,portable}.log.
No new production change or numeric failure; native retirement entry is saved
before earlier required-provider fixtures and restored only in composition.

Active303ff466d Linux/Windows+position/matrix2/2PASS21.00s,
shared-active-emitter.log. Actual Actor/time/Scene/settings/banks/registry/
thread/normal consumer and positioned Player PCM initialization remain open;
this is CPU composition proof, not captured-set/audible Game/Feel acceptance.


## 2026-10-04 11:24 — Scalar/array emitter allocation destruction

Complete native4df03c0 deleting wrapper ported on the checked4deff30 inner
destructor. Flags2 borrows actual16B preheader, caches count for reverse128B
component destruction and returns preheader even for empty/no-delete arrays.
Flags1 uses actual sized scalar128B or array LIVE header-count*128+16 delete;
uint64 size wrap preserved. Actual class metadata/heap providers remain required.

Same oracle40k original scalar/array roots,120001 added checks0 each native
and portable;79980 component destructions/144944 pool0 frees/20032 pool4/39924
pool5,10000 scalar and10000 array Cppdeletes,2860 empty arrays/3650 live delete
size changes. Wholeheap/class roots/result/order exact,combinedposition
6,963,591/0. Includes reverse linked-class removal,inline suppression,nested
array live count grow/shrink and preheader changes to0/6/UINT64MAX during
callbacks. Original wrapper/inner/reset/constructors unpatched. Required
allocation callbacks remain controlled; no captured-set/audible Game claim.

Initial native+portable crash at original4defed0 proved fixture callback
set count3 with NULL metadata. Corrected ONLY that callback to grow count
when allocated metadata exists, retained all40k inputs;production unchanged.
Failedlogs emitter-allocation-{oracle,portable}-fixture-failed.log/core and
gdb emitter-allocation-core.log retained;passing logs emitter-allocation-
{oracle,portable}.log. Prior actual-retire659255571 sharedLinux/Windows+
position/matrix2/2PASS23.58s,shared-object-removal-retire.log.
Actual Actor/settings/Scene/banks/registry/thread/normalconsumer/positioned
PCM remain open.


## 2026-10-04 11:33 — Actual positioned-audio dirty queues

Complete global dirty-list union4defb10/listener insertion4d869d0 and native
find4d7ee20/growth4d80980 ported. Actual c2ea56032B list and emitter+50
subscription list use inlinekey0/data10/count18/cap1c. One private sorted-key
query serves existing4d692e0 listener query and new slot+found semantics.
Growth preserves oldcapacity+additional unsigned wrap,inline<=1,distinct
Allocate versus Reallocate pool4/16alignment,cached oldcount/32B copy extent.
Listener insert keeps cached search/count/index and actual extra1.5capacity
(or1),live capacity gate/live count/sorted overlapping move order. Union
keeps intersection-size calculation,inline/temp heap allocation,live input
header rereads after allocator,oldcount0/free4/inline suppression/cap clear
and final install. Required heap/list initialization remains explicit.

Same oracle100k original find/grow/mark/merge roots300001 new checks0 each
nativeportable:4564 allocations/48300 reallocations/20201 frees/4085 failure
inputs/2403 duplicate inserts/10991 inline results/862 capacity wraps/2273
source aliases. Required callbacks mutate count/cap/source/buffer and retain
same-pointer reallocation. Wholeheap/result/found/provider order exact.
Another30k ORIGINAL emitter/listener/registry Update roots through unpatched
dirty queues/find/grow90001 new checks0 each:450 allocations/16632 reallocs/
11073 frees/22936 dirty-global changes/11722 position allocs/13217 position
frees/769 missing objects. Entire positionedheap/keysheap/actual global32
and interleaved required-provider trace exact. Zero controlled queue answers.
Combinedposition7,353,593/0. Initial run reached unbound vcruntime memmove
import; fixture now binds actual Wine UCRTmemmove+memcpy,parents unchanged.
Logs position-dirty-keys-{oracle,portable}.log;failed *-import-unbound.log kept.

Prior emitter898c63063 Linux/Windows+position/matrix2/2PASS25.96s,
shared-emitter-allocation.log. ActualActor/settings/Scene/banks/audio-thread/
normalconsumer/positioned Player PCM remain required. These are CPU original
boundary/composition checks,not captured-set verification or audible Game/Feel.


## 2026-10-04 11:50 — Observer subscription cache lifetime

Complete4e1c560 nested-entry teardown,4e1c920 state reset and4e1c2d0
deferred release ported. One depth-bounded helper preserves four24B array
levels/cached signed(count−1) backwards loops/live pointer reloads,leaf flag4
before free,parent flag4/6 after free and conditional pointer/count/cap clears.
State reset keeps first live40B-row pass/observer vtable+actual registry
unregister,flag recoding,second cached pass including repopulated observers,
owned buffer frees and final free-list headffff. Deferred release keeps32B
entries/current buffer/flag1c/reset ordering. Metadata/pool0+16/observer
registration services remain explicit actual-runtime inputs.

Same command oracle40k original entry/reset/deferred callers120001 added0
each nativeportable:151138 pool0 frees/17731 pool16/9937 unregisters/13272
empty tables/3455 negative signed-count branches/1655 second-pass observers.
Whole nested heap/actual metadata+registry argument/provider order exact,
all old inputs retained,command13,208,391/0. Original parents/tree bodies
unpatched;only required heap/registry terminals controlled. Source/input
providers for observer creation/removal matching remain required.

First original4e1c9ed crash proved fixture Store template copied48B observer
array into a row instead of a pointer. Corrected only callback argument
decay,all40k inputs retained,production unchanged. Failedlogs/core and
subscription-lifetime-core.log kept;passing subscription-lifetime-
{oracle,portable}.log. Prior dirty0c9149bbd Linux/Windows+position/matrix
2/2PASS29.25s,shared-position-dirty-keys.log,position7,353,593/0.
ActualActor/settings/Scene/banks/thread/normal consumer/positioned Player
PCM remain required;no captured-set/audible Game/Feel claim.


## 2026-10-04 11:56 — Actual subscription observer unregistration

Complete leaf4d8a300 ported. Native manager argument is unused;actual
reference+28 pointer array/count30 are borrowed. Linear pointer identity
search swaps last element into a non-last removed slot,keeps unused tail,
decrements live count and returns1 found/2 missing. No allocator/Actor key
or registry lookup substituted. This is the cache owner's exact operation.

Another40k ORIGINAL subscription entry/reset/deferred roots through unpatched
4d8a300+all actual cache destruction bodies120001 added0 each nativeportable.
3499 actual observer removals/149199 pool0 frees/15496 pool16/1075 second-pass
objects,zero controlled unregister answers. Required heap only controlled;
actual references/observer slots supplied by fixture,creation remains a
runtime prerequisite. Existing40k controlled-unregister cases/PRNG retained;
extra reference inputs use an independent generator. Entire original heap
and reference heap/service order exact.

Another100k original pointer-list roots200001 added0 each:38415 found/61585
missing/16634 last matches/9731 duplicate lists/14286 null-object tests/16667
empty. Status/whole references/slots/unused tail exact. Combined commands
13,528,393/0;subscription-unregister-{oracle,portable}.log. No new numeric
failure or original body patch. Previous teardown5cc1676f6 Linux/Windows+
audio6/6PASS76.07s,shared-subscription-lifetime.log;position7,353,593/0.
Subscription match/removal metadata,actualActor/thread/banks/normalconsumer/
positioned Player PCM remain required;no captured-set/audible Game/Feel claim.


## 2026-10-04 12:17 — Subscription removal parent and observer caller

Complete4e19060 parent,4e1ca80 row reset,4e1a210 query and4e1d0d0
erase are ported. The active24/deferred48 records and actual observer
vtable remain borrowed. One private sorted-key helper serves existing
position/listener stride8 queries and command stride32 queries with the
same unsigned64 comparisons and signed32 midpoint addressing. Row reset
reuses the checked observer teardown and preserves its property buffer.

The parent caches reverse iteration bounds and entry pointers, rereads
current storage/counts after matching and teardown, moves following32B
entries, tests the live defined descriptor fields and returns the native
flag/count result. Free-list release caches the row index but reads the
live head after row teardown. Empty-array free clears count before the
provider and clears pointer/capacity afterward. Scratch/output/info aliases
and provider count/storage/descriptor changes remain observable. Required
4e18940 lower property matching is explicit; it is not a completed backend.

Same command oracle100k original query/erase/row/parent roots400001 added
checks0 each native/portable:7120 finds/7040 erases/13712 property calls/
4853 free-list changes/37225 pool0 frees/2384 pool16/38462 aliases/5076
storage relocations/210 negative signed counts/1209 actual unregistrations/
1837 live post-free counts. Another30k original4e1d230 observer callers
compose actual overlapping active/deferred records, the same48B fourth
and fifth scratch argument and original conditional4e1c2d0 release.
120001 added0 each,16557 property calls/4412 free-list changes/6051
relocations/1446 actual unregistrations/2185 post-free counts/1926 releases.
Entire arrays/descriptors/nested heap/reference slots/guards/result and
ordered provider state snapshots match. Original parents/query/erase/row/
cache/unregistration bodies remain unpatched; only required property matcher
and heap are controlled. No new failure; all prior inputs retained.

Combined commands14,048,395/0;subscription-observer-removal-{oracle,portable}.log.
First100k-only check was also positive, retained in subscription-removal-
{oracle,portable}.log. Previous unregistration623b1d9d6 Linux/Windows+audio
6/6PASS76.05s;shared-subscription-unregister.log. Shared position regressions
follow publication because the private key reader moved. Actual Actor,
metadata creation, banks, thread, normal consumer and positioned Player
PCM remain required; no captured-set/audible Game/Feel claim.


## 2026-10-04 15:41 — Property entry removal resumed after shutdown

Preserved four owned dirty files and checked saved outputs before starting
any jobs. Pre-shutdown corrected native/portable logs both completed
100k original query/erase/cache/entry/outer-parent roots with400001 new
checks and zero differences. This continuation resumes that result; it
does not repeat completed ports.

Complete4e18940 entry parent,4e1a0c0 uint32-key24B query,4e1d010 erase
and4e1c790 cache destruction are ported. Private sorted-key helper now
reads the native key width; existing uint64 queries retain their exact
behavior. Four24B array levels reuse the checked depth3 destruction.
One shared row-return helper keeps cached index/live free-list head and
flag clearing between the entry and outer parent. Native signed pointer
difference/24 followed by wrapping32-bit move size is retained. Required
lower4e18d10 matching remains explicit.

Same oracle100k original roots/400001 added0 each:5629 finds/5682 erases/
19203 lower-matcher calls/9745 free-list changes/86068 pool0 frees/1720
pool16/38462 descriptor aliases/6622 storage relocations/168 signed-negative
counts/862 actual unregistrations/2361 post-free counts. Actual outer
4e19060→unpatched4e18940 composition is included. Entire arrays, cache,
rows, reference slots, guards, result and ordered provider state snapshots
match; only lower matcher and heap are controlled. Original parents, query,
erase, destruction and unregistration bodies remain intact. All prior
14,048,395 checks/inputs retain zero differences; combined14,448,396/0.

First failed original4e1c7e7 core proved fixture Store copied24B raw node
array instead of a pointer. Fixed explicit decay and added a compile-time
raw-array rejection to the fixture helper; all prior inputs still compile
unchanged. Source audit also corrected the new cache reuse from depth2
to depth3 and provided the actual four-level tree. Failed native/portable
depth logs/core are retained alongside passing subscription-property-
{oracle,portable}.log. Prior removal76638d07b Linux/Windows+audio6/6
PASS77.27s,shared-subscription-removal.log;position7,353,593/0.
Actual metadata creation, Actor, banks, thread, normal consumer and
positioned Player PCM remain required; no captured-set/audible Game/Feel.


### 2026-10-04 15:56 subscription value parent and three-level cache

Complete4e18d10 property parent and4e1c380 cache teardown ported.
The two original uint32-key24B query/erase copies4e1a010/4e1cfa0
reuse checked4e1a0c0/4e1d010. Property free-index4/flag6/data8/count10
and lower24B descriptor remain actual borrowed inputs. Destruction uses
depth2, distinct from the earlier four-level property cache. Cached
matching pointers/reverse bounds, live storage/count/key reloads and
row/free-list/flag ordering are retained. Required4e18400 remains explicit.

Original query/erase/cache/property/entry/outer roots100k/400001 new
checks0 each native/portable:4754 finds/4768 erases/27693 lower calls/
10712 free-list changes/109198 pool0/4400 pool16/38462 descriptor aliases/
9785 storage relocations/140 signed-negative counts/2234 actual unregisters/
3333 post-free counts. Whole parents, values, descriptors, cache, rows,
reference slots, guards, result and ordered provider-state snapshots match.
Only4e18400 and heap are controlled; original outer/entry/property/query/
erase/cache/row/unregistration bodies remain intact. All prior14,448,396
inputs/checks retain0; combined14,848,397/0. Same oracle, separate new
fixture/PRNG. Compile first rejected missing derived registry override;
fixture binding corrected before execution, no source/body/input exclusion.

Passing subscription-value-{oracle,portable}.log and saved compile logs.
Prior94861ec1a Linux/Windows+audio6/6PASS77.10s,
shared-subscription-property.log;position7,353,593/0. Actual metadata,
Actor, banks, thread, normal consumer and positioned Player PCM remain
required; no recorded-set/audible Game/Feel claim.


### 2026-10-04 16:15 complete typed subscription removal backend

Complete4e18400/4e18700/4e18210 +4e19f60/4e19eb0 byte24B
query/erase4e1cf30/4e1cec0 +4e1a170/4e1d080 uint64-key16B query/
erase +4e1c4b0/4e1c340 depth1/0 destruction are ported. Owned sorted
reader and cache teardown are reused; byte-parent template retains native
index4/flag6 versus index2/flag4. Final context first returns its owner
row before reading the key. All-key iteration caches reverse bounds but
rereads storage/count/work-key; keyed removal intentionally keeps an
empty buffer. Row-index helper preserves cached index/live free-list head
and before/after callback flag ordering. RemoveAudioSubscriptionTree
composes4e19060→4e18940→4e18d10→4e18400→4e18700→4e18210,
with supplied actual metadata and required heap/reference registry only.
Event-context subscriptions4e01dd0 are a separate unported family.

Same oracle60k/12 original query/erase/cache/context/kind/value/whole-tree
routes/240001 new checks0 each native/portable:4029 finds/4037 erases/
13756 free-list changes/26470 pool0/5777 pool16/23076 descriptor aliases/
328909 storage relocations/59 signed-negative counts/2880 actual unregisters/
3661 post-free counts/353 keyed empty buffers retained. Every native typed
matcher/cache/row/registry/parent body is original; only the heap boundary
is controlled. Full five heaps, guards, descriptor aliases, result and
ordered provider snapshots match. All prior14,848,397 inputs/checks retain0;
combined15,088,398/0. New fixture and PRNG leave the prior proofs unchanged.

First original4e1a1b2 crash: controlled heap callback grew a NULL context
array to count4 without supplying storage. Fixture growth now installs
its initialized four-row buffer before the count; production untouched.
Failed subscription-tree-{oracle,portable}-first-failed.log and85489 core/
core.log retained. Corrected subscription-tree-{oracle,portable}.log pass.
Prior2112cc1f6 Linux/Windows+audio6/6PASS78.66s,
shared-subscription-value.log;position7,353,593/0. Actual registry creation,
Actor, banks, thread, normal consumer and positioned Player PCM stay required;
no captured-set/audible Game/Feel claim.


### 2026-10-04 16:20 suit audio uses canonical bounded string copy

Common strings3082be0/30822a0 transferred to anim-blend with lead ACK;
checked bundle972b74d39 published862d8cace. Removed private CopyName
from skin_audio.cpp and use msm2::CopyBounded directly for switch group/
value names. Native copied prefix, capacity-1 truncation, terminator and
untouched tail remain unchanged; no common header/skin/asset edits.
Existing original3654250 add/remove oracle passes native/portable each
20k retained scenes/400k add-removes/723225 calls/1,420,001 checks0.
Logs skin-audio-strings-{oracle,portable}.log; all inputs unchanged.
The complete typed removal bundle6d266380c publishedf4006796c Linux/
Windows; its shared audio checks will run with this consumer change on
one published pin. Actual Actor/source/observer registration/thread/
normal consumer/positioned PCM are still required; no audible Game claim.

### 2026-10-04 16:46 native registration cleanup

Ported complete4e06b50 first exact-pointer match in16B rows, preserving
remaining order and flag10 recode; complete4d8d380 source list removes all
matches, defers while iterating, returns inline nodes to the actual free
list and decrements live count after external frees. Complete4dac6e0
drains observer IDs using live data38/count40 and currentc2e9cd0 per ID;
4e15b10 sets statec0=3 before drain and state98=0 after. Mandatory4da3730
registration routing remains explicit; no invented registry/defaults.

Same native oracle retains all prior15,088,398 cases/checks. Added80k
four-root cases/320001 checks0 per native/portable:17111 found,2889
missing,8467 duplicate rows,11429 null references,1294 inline nodes,
15588 heap frees,16803 deferred nodes,99660 registration calls,14984
manager changes,15883 shifted/5917 expanded bounds,5417 late count
reloads,8106 empty drains. Wholeheap/globals/result/service order0;
only4da3730 and pool0 free boundary controlled, original parents intact.
Independent RNG/storage preserve older inputs. Total15,408,399checks0
each; registration-cleanup-{oracle,portable}.log, compiles clean.
Priorce8f2399c combined shared8/8PASS83.22s includes typed removal,
actual264 suit looks and source/position regressions. No Game/PCM claim.
Actor/registry creation/thread/normal consumer/positioned mix stay open.

### 2026-10-04 16:56 registration routing through native finalizer

Complete4da3730 dispatch preserves uint8(observer>>32):type3 uses actual
c2e9c80 source, type4 actualc2e9cc8 event registry, other types use24B
manager table/bucket/id-c chain. Type3/4 do not read typed manager.
4da37c0 reuses RetainAudioRegistryContext(+268), actual node retention/
reader decrement/lock/signal, then reference removal and atomic last-owner
vf3. Native status15 miss,1/2 reference result retained.4e1b040 copies
actual vf0 descriptor48B and selects typed row+8 or node+60 fallback.
4e06e90 selects event row's context+48 or node+18 fallback. Both use
checked first-reference16B remove. Actual selectors4e1a420/4e04a10, vf0,
vf3, OS/heap remain explicit services; no Actor/registry defaults.

Added same-oracle100k five original root modes,20k actual finalizer→drain
→original router lifetimes. All original parents/source/reference removal
intact; only required selectors/descriptor/OS/heap/vf3 controlled. Separate
heap/RNG preserve old15,408,399 inputs. Nativeportable each400001 new0:
58035 found/16176 missing/5789 unregistered/68634 typed/45051 event,
12527 destroys/9961 locks/1850 signals/10165 heap/40061 manager changes/
3794 source changes/5883 aliased descriptors. Wholeheap/globals/result/
service order0;combined15,808,400checks0. registration-routing-*.log.
Prior5fe8ce75a Linux/Windows+audio6/6PASS85.71s, cleanup80k/3200010.
Actual registry creation/Actor/thread/normal consumer/positioned PCM open.

### 2026-10-04 17:16 native descriptor selection and complete finalizer tree

Six selectors4e1a520/6a0/420 typed and4e04710/4890/4a10 event ported.
Shared templates preserve distinct24B typed vs40B event row strides,
zero uint32/uint64 keys andff byte fallbacks. Typed returns native cached
uint16 index mapped to actual40B owner row; event returns native context
pointer slot. Existing byte/u32/u64 query reused; event40B query uses sole
sorted-key reader. AudioRegistrationRemovalEnv selector defaults now call
these actual native ports; prior oracle boundary overrides stay explicit.
Actual metadata/vf0, heap, locks and context destruction still required.

Original resets copy uninitialized stack padding into descriptor output.
API declares reset padding unspecified; tests compare actual semantic
key64/u32/u32/byte/byte/context fields separately and compare whole tree,
owner rows, globals and guard bytes without exclusions. No numerical
limits/masks changed. Nativeportable120k six original selectors/360001
new0 each:85127 selected/34873 missed/116515 fallback changes/3461
context hits. Independent storage/RNG retain old15,808,400 inputs.

Added actual30k finalizer→drain→router→ORIGINAL selectors→reference/
registry chains/120001 new0 each:64264 actual descriptors/5409 last-owner
destroys/2736 locks/505 signals/17811 owner rows/1765 metadata aliases.
Only metadata/OS/heap/vf3 boundaries controlled; zero selector answers.
Per-service snapshots include whole actual tree and heap. All original
parents/queries intact; wholeheap/globals/result/order0. Combined
16,288,402 checks0 each nativeportable. registration-tree-lifetime-*.log;
earlier pure-only registration-selectors-*.log16,168,4010 also retained.
Priorf8b4404e8 Linux/Windows+audio6/6PASS84.41s. Actual registry creation/
Actor/thread/normal consumer/positioned PCM stay open; no Game/Feel claim.

### 2026-10-04 17:27 borrowed event context traversal

Complete4e031b0 calls default reference if nativeflag10/control qword
allows, then reads the current context key. Zero key visits16B rows with
current data18/count20 bound reloaded after every callback; keyed query
uses existing canonical16B lookup. Scratch qword0 resets after/missing
paths; DL flag unused exactly as original. Complete4e03550 calls default
only forff/context0 metadata; ff branch caches signed40B count and
rereads storage18 per child, including each default/current terminal key.
Keyed byte lookup reuses checked40B query and leaf; scratch byte resetsff,
context qword clears only in traversed paths, other bytes untouched.
Native control is a borrowed live qword, not a snapshot bool.

Added same-oracle100k two original roots/300001 checks0 each native/
portable:80191 finalizer calls/1504 root defaults/13123 aliases/1613
signed negatives/6217 shifted terminal bounds/20659 relocated outer
arrays/25000 disabled controls. Wholeheap/record/info/control/scratch/
reference/guards and call order snapshots exact; original parents and
queries intact, only required4e15b10 boundary controlled. Independent
heap/RNG retains all prior16,288,402 checks. Negative-count fixture uses
legalff signed branch with defaultflag0, avoiding invalid unsigned query
length; no post-failure input removal. Combined16,588,403checks0 each.
Logs event-subscription-context-*. Prior9fea7de39 Linux/Windows+audio6/6
PASS84.75s; actual Actor/registry/thread/consumer/positioned PCM open.

Next full-source4e03290/4e03950/4e03720 parents can reuse these lower
operations. Outer4e01dd0 caches current entry key in R15 for inline gates,
while called lower paths read live scratch control; preserve that
distinction before any whole-family claim. No Actor/shared files edited.

### 2026-10-04 17:36 borrowed event kind/entry/property parents

Complete4e03290/4e03950/4e03720 reuse checked lower operations via
one private N24(byteff)/N32(u32zero)/N40(u32zero) branch template.
Default reference gates precede current metadata key reads; signed outer
counts cached after root defaults,40B storage reloaded each iteration,
only semantic scratch key reset. Existing40B queries reused; no duplicate
algorithms/allocator/default records. All original lower/query functions
remain intact in oracle; only required4e15b10 finalizer controlled.

Same-oracle60k original parents/180001 new0 each nativeportable:7138
callbacks/7874 metadata/control/scratch aliases/1936 signed negatives/
2178 current storage relocations/2175 late counts/15000 disabled.
Whole tree+reference/info/control/scratch/storage guards and call order
snapshots exact; independent RNG/heaps retain prior16,588,403 inputs.
Negative fixture takes legal all-root/no-default branch before execution.
Combined16,768,404checks0 each,event-subscription-branch-*. Prior04cb
Linux/Windows+audio6/6PASS87.57s,position7,353,5930 retained. Outer
4e01dd0 and actual registry/Actor/thread/consumer/positioned PCM open.

Outer source control invariant: local descriptor firstqword is initialized
from cached entry key, never passed as mutable output to lower helpers;
their scratch starts at+8. Its cached R15 and live local qword therefore
remain equal through exposed finalizer API. Verify complete original
outer before any whole-family claim; no captured controls/default seeds.

## 2026-10-04 17:54 complete borrowed event subscription traversal

Complete outer4e01dd0 composes checked lower40B branches with native private48B
descriptor/control. Entry key is cached before traversal; lower scratch starts+8
and cannot change private control through the finalizer API. Signed outercount
cached, live data reloaded, initial source key snapshot retained. No metadata
seed, allocator substitute or Actor/common reader edit.

Native/portable each40k original687-line roots/120001 new0:1263 finalizers,2353
input/opaque-state aliases,1291 legal negative counts,259 data relocations,279
late counts. Only required4e15b10 finalizer controlled; all native lower/query
bodies intact. Whole tree/reference/input/guards/order exact. Prior60k parent
inputs unchanged; combined16,888,405checks0 per build. Logs event-subscription-
outer-{oracle,portable}. Priorca6b733bc Linux/Windows+audio6/6PASS85.54s.
Actual observer→outer→finalizer composition next; registry creation/Actor/time/
thread/normal consumer/positioned PCM remain required.

## 2026-10-04 18:00 actual event observer subscription lifetime

Corrected AudioPlayingObserverEnv event-removal second argument from a mislabeled
pointer to native uint8 flag (4e04d10 supplies0). Only owned header/cpp/oracle
users changed; old mocks and proof inputs retained.

Original4dbd1c0→4e04d10→4e01dd0→all lower/query bodies→4e15b10→4dac6e0→
4da3730→4d8d380 now compared together. Finalizer/selector/source answers are NOT
controlled. Eight actual c4 references with type3 ID arrays/source-owned nodes,
40B borrowed hierarchy, native registry retention and vf3 release retained.
Only required OS/vf3 boundaries controlled; actual registry startup mandatory.

Each native/portable40k roots/160001 new0:10561 finalized/7911 drained/6322
inline removed/1589 deferred/13334 locks/2432 signals/15199 destroyed/2106
metadata aliases/1291 legal negatives/2353 missing. Whole observer/tree/reference/
ID/source/free-list/guards/globals/order exact; input can alias reference+78,
whose state98 write mutates kind during traversal. Separate heap/RNG preserves
prior16,888,405 inputs. Combined17,048,406checks0 per build. Logs
event-observer-lifetime-{oracle,portable}. Prior0f5e566eb Linux/Windows+audio6/6
PASS89.92s. Actual Actor/time/metadata/banks/registry/thread/normal consumer/
positioned PCM remain required; no live/audible/Feel claim.

## 2026-10-04 18:11 concrete checked observer backend

AudioPlayingObserverBackend composes complete typed tree/removal/cache release
and event traversal→finalizer/drain through required borrowed actual vtable,
heap/unregistration, registration manager/drain and lock/vf3 providers. Narrow
AudioObserverLifetimeEnv separates those required lock/destructor services;
no fabricated registry/Actor/thread/default allocator. Removed test-only full
event finalizer adapter; existing40k event inputs/expected chain unchanged and
now use this concrete backend directly.

Added20k original4e1d230→full typed tree→4e1c2d0 cases with actual overlapping
node deferred30/active48 and cached empty-descriptor alias. Only heap controlled;
all parents/cache/registry bodies intact. Nativeportable each80001 new0,8495
free-list changes/56801 pool0/7274 pool16/7693 aliases/415342 current-storage
relocations/3682 actual unregisters/3020 last-row releases. Whole node/tree/
references/guards/heap call snapshots/order exact. Old60k inputs/RNG and every
prior command proof retained. Combined17,128,407checks0 each; observer-backend-
{oracle,portable}. Prior3e47c3a9e Linux/Windows+audio6/6PASS90.52s.
Actual source/metadata/registry startup/Actor/time/thread/normal consumer/
positioned PCM still required; no audible Game or Feel claim.

## 2026-10-04 18:28 normal audio consumer control boundary

ConsumeAudioCommands ports4d82b80 control loop, inline marker0/output30,31/
listenercache65 and actual no-op table cases4/9/15/50/51/63/64 plus unknown>65.
Other authored execution is mandatory AudioCommandExecutionEnv::Execute, never
discarded/defaulted. Actual queue/countc2eaa58/listenercachec2ea1dc borrowed.
Signed low32 available-byte gates/half threshold, cached unrounded-header byte
budget, live read/end/begin after services, truncated wrap/roundcapacity,
markerzero stop BEFORE advance/count, sticky cache-change+currentword preserved.
This is a checked control boundary, not complete command execution or PCM.

Intact original normal root100k/400001 new0 each nativeportable:67204 entered/
32796 skipped/38602 wrapping/51876 markerchanges/15466 output configurations/
5105 actualclock callbacks/15596 resets/16084 output aliases/27043 cachechanges/
37904 markerstops. Whole queue/ring/out/cache/globalcount/guards and service
arguments/order/snapshots exact; all prior17,128,407 checks retained. Combined
17,528,408checks0 each; command-consumer-control-{oracle,portable}.

First abort was an older Reserve fixture Consume mock still patched at original
root. Saved original head before old patch/restored for new test; production and
new100k inputs unchanged. Both failedlogs and core/stack retained in
command-consumer-control-*-first-failed.log and command-consumer-control-crash.log.
Prior e0810ad4f Linux/Windows+audio6/6PASS93.62s.

User18:25 delivery priority received: preserve checked work, pause next parameter
helper port, coordinate concrete playable/host integration contract with lead.
Game inspection shows GTA ambient event CSV only, no MSM2 hero audio sink; actual
Actor/source identity/time/banks/registry/thread/full execution/positioned PCM
remain required. No live/audible/Feel claim or Phase1 helper expansion.


## 2026-10-04 19:13 — Authored Actor heap configuration (lead delivery transfer)

Observed blocker: Game Actor configured heap312c7b0 requires MemoryBudget30f7cc0,
but actual SystemMemory.Limits storage and EngineAllocator settings were missing.
Transfer source: data/scratch/lead/game-loop/allocator-settings-transfer.md.
Owned allocator_settings.cpp reuses canonical strings/context and ports complete
HeapTemplate/EngineAllocator/AllocationLimit/SystemMemory lifecycle parents.
ReserveStructArray30c1450 and AppendStructArray30c1280 preserve owned reallocation,
borrowed row construction/copy/poison, native32-bit sizes and live count reloads.
Heap allocation/reallocation/context and DDL copy callbacks remain required.
SettingsSource now owns four actual selector tables, enum wrappers, direct bitmask
headers, fixed16-element size arrays, dynamic Limits metadata and native opaque
callback identities through+108. Installed callbacks are never executed by runtime.

Changed direct original/ported and portable proofs:42k Heap/Engine roots252000
whole-state/storage/string/context/order checks0,28k System/row roots1680000
(including7000 borrowed arrays and16000 frees),20k array roots1000000
(3333 borrowed allocations,6667 reallocations,6666 actual callback copies).
Existing42k input RNG unchanged; new families use independent retained inputs.
Full installed91265B original/owned parser composition:16 profile/mode variants,
208 state/order/native budget checks0,368 authored rows (19–24 per parse),6016
exact notices,96 nonzero native budget results. Both ordinary and portable
canonical lexer/selector/assignment/array bodies pass; no budget literals.
Required heap/context backend in this oracle is controlled, not a live Actor.
Logs data/scratch/character-audio/allocator-settings-{oracle-array,portable-array,
source,source-portable}.log. First test import failure (unbound installed Wine
UCRT memcpy) retained in allocator-settings-*-first-failed.log; fixture binding
corrected, original parents untouched. Shared relevant batch follows publication.

Runtime consumer remains lead; checked ReallocateHeap backend transfer physics,
Msm2Heap routing vehicle. Common DDL owner transfer agreed with anim-blend after
this bundle publishes; preserve the complete authored parser check on that move.
No playable/Actor/audio/Feel claim. Normal audio consumer control earlier published
a54444b0b with audio6/6PASS94.74s; later audio refinement remains deferred.


19:18 shared result:565e0affc published8fd5922fc4a9cc245890d10305d64dc00e7a2d84
Linux/Windows PASS. One pinned batch8/8PASS25.68s: four new allocator default/
source tests plus retained settings_input and asset_settings ordinary/portable.
allocator-settings-shared.log/pin.txt; waiter92317DONE0, no duplicate checks.
Lead received actual Limits/configuration API; anim-blend common DDL owner may
now move private selector out of settings_source.cpp. No own source WIP/jobs.
Actual live heap/Actor integration still required; no playable claim.

## 2026-10-04 21:48 — reached input-process token producer

Lead21:21 authorized ambient21:16's narrow transfer for the same first-Expose
bootstrap: create_process3f850 requires token_create_admin69380. New
engine/src/boot/input_token.{h,cpp} implements the complete69380/68420/68490/
68e50/687f0 parents and owns their actual cold LUID/local SID. Canonical object
allocation/reference and raw heap services are reused. World owns the Token
ops/type metadata; actual UID/file/parser/error, security-descriptor validation/
application and object cleanup remain required providers. No audio behavior or
first-Expose/boot-return claim; existing normal audio17,528,408 checks retained.

Published0c27605ef5c6d650730e643721ba9a107c6ff080 after shared builds. New
boot_input_token_test and boot_input_token_portable_test2/2PASS3.41s, each
24000 cases/120013 whole-arena/global/order/fault/body checks/0 mismatches:
9864 created,4703 released,5217 labels,365 guards,2606 failures,59 actual
machine-id/UID cases. The original five token parents plus alloc_object,
mem_alloc,memdup,grab_object,release_object and token_destroy remain intact.
InitSID→Admin composition, raw-vs-filled allocation, callback mutations,
low-word-only LUID wrap, null-token fault and guard/cleanup paths are compared.
SD/OS provider responses are controlled where declared; actual file reads are
additional evidence, not substituted runtime state. No game/input/GPU locks.

First4bcbfe546 failed the cold-state guard before any root comparison: native
local_user_sid's final RID is1000, not0. Corrected the production constant;
the failed log remains input-token-cold-failed.log. Current shared log/pin and
runtime API contract are under data/scratch/character-audio/input-token-*.
Ambient receives the checked API for actual process binding; its same bootstrap
must report the next reached missing service. No forced token/UID/SD success.

## 2026-10-04 22:16 — required token security closure

Ambient21:53/21:59 took the narrow SD/default transfer: actual Admin69380 label
68e50 requires688f0 validation and3e530 application. The complete lower closure
is682a0 ACL validation,3dbe0 descriptor merge,68b20 label replacement and three
native token getters; all sources read, no prior ports found. Owned input_token
APIs validInputSecurityDescriptor/setInputSecurityDefaults now supply these
exact providers. Object+28 owned descriptor replacement, raw layout/control
bits, label-size limit, cached lengths/revision, live input reloads after label
allocation and temporary-free order are preserved. Actual raw heap and live
current-thread/error references remain canonical required providers.

Publisheddc8a5b22a8a3fcb0f7cc5f9c157c875d9fde7e06 after shared builds. One
pin changed security native/portable2/2PASS12.44s plus retained token2/2PASS4.02s.
Each security run6000 cases/30020 whole-arena/global/callback/fault/body checks0:
4810 positive,1190 zero,965 invalid descriptors,6 label-size overflows,15 actual
machine-id/UID cases. Nineteen original parents/getters/ownership bodies remain
intact; SD/default answers are not controlled in this new composition. Covers
all information bits, owner/input alias, callback mutations, malformed bounds,
failure cleanup and original InitSID→Admin→actual SD→release. Prior24000 cases/
120013 checks0 each retained. No new renders/games or actual boot-return claim.

API handoff22:16 to ambient: validDescriptor=validInputSecurityDescriptor;
setDescriptor forwards to setInputSecurityDefaults with actual object state/
heap. Their real SID/token bootstrap is the confirming run. Actual UID/file/
object cleanup/typed destructor remain required. Offered narrow token68290/
68370 lifetime virtuals if that real probe reaches them; no peer edits without
scope ACK. Evidence data/scratch/character-audio/token-sd/{shared.log,shared-pin.txt,
security-comparison.log,retained-comparison.log}; earlier firstcold log retained.


## 2026-10-04 22:30 — reached Token release and process session getter

Ambient's actual dc8a5b22a bootstrap passed InitSID→Admin with real UID, FILE,
heap and the supplied security closure, then stopped in canonical release at
Token ops+90 getter68290. Ambient22:16 explicitly transferred this getter and
+a0 destructor68370, then22:17 requested process-required session getter69cd0.
Only the owned input_token.{h,cpp} and its existing original/portable oracle
changed. Reuse World freeInputKernelObjects/unlinkInputNamedObject; no duplicate
common body or peer file. Native kernel getter returns object+48 with wrapping
u64 addition. Native destructor validates actual ops, frees user SID, unlinks
and frees cached-next privilege/group nodes, then frees default DACL. Canonical
release owns descriptor+28, object/type/list teardown; no pointer clearing.
Session getter reads u32+a4. Existing request/Admin names had session and
impersonation reversed; corrected names while preserving aggregate slots,
call argument order and all stored numeric values. Admin now names its original
slots(primary,impersonation,elevation,session);+b0 primary gets -1 as before.

Source b8ac9dac3 publishedbf8b62fd8, followup359da981b published
3750192af96dcf5c6f5f8bb6189447efa47bf2ca, shared Linux/Windows buildsPASS.
One related pin: boot_input_token_security_test and portable2/2PASS16.88s,
retained boot_input_token_test and portable2/2PASS3.92s. Each new run6000cases/
42024 whole-arena/global/service-order/fault/body/getter checks0;4810 positive,
1190 zero,965 invalid,6 label-size overflows,15 actualfiles. Twenty-three
original bodies remain intact, including native canonical release/kernel/name
cleanup and token destructor/getters. New composition uses checked World
cleanup and ported typed destructor, not controlled cleanup/SD answers. Native
wrong-ops assertion and u64 kernel-head wrapping additionally compared. Old
24000/120013 checks0 each retained unchanged, including9864 creates/4703
releases/5217 labels/365 guards/2606 failures/59 actualfiles.

Evidence token-lifetime/{shared.log,shared-pin.txt,security-comparison.log,
retained-comparison.log}; earlier token-sd and cold-failure logs preserved.
API/runtime handoff input-token-runtime-handoff.md delivered ambient22:30.
Its same actual SID/Admin/release→process probe is the next confirming run;
no firstExpose/boot-return/Actor/Feel claim. Actual heap/UID/file/live object
providers still required. No own running jobs/game/input/GPU locks; existing
audio and voice/event WIP preserved, exhaustive refinement remains deferred.


## 2026-10-04 23:12 — physical private heap for reached Asset mode4

Lead22:51 transferred the platform-only blocker from actual authored Asset heap
startup: backend4 first calls HeapCreate(0,min(bytes,1MiB),0). Vehicle retains
3131440/1480/14c0/14e0/1510/1540 wrappers, native page/range/dispatch and actual
ActorHeaps consumer. New PlatformHeap in tse/platform_heap.h and
render/vk_platform_heap.cpp owns raw opaque heaps and allocation lifetimes.
Create flags0/max0, Alloc0/8, Free/Size0 are the reached checked policies;
unproved policies require a provider. Windows calls real Heap* APIs; other
hosts use checked PlatformMemory for committed initial storage and growth,
owned requested-size records and reusable/coalesced spans. No malloc-usable-size
inference, picked heap mode, selected capacity or captured heap. Valid zero-byte
allocation reports0, pointers16-aligned/nonmoving, zero-flag allocation cleared,
Destroy and owner teardown release outstanding physical backing. Free-span map
nodes are retained with allocations, so Free needs no new bookkeeping allocation.

[Microsoft HeapSize](https://learn.microsoft.com/en-us/windows/win32/api/heapapi/nf-heapapi-heapsize)
documents requested byte counts; the installed GE-Proton11-3 Win32 calls are the
actual contract oracle. Successful native calls preserve thread LastError;
failed oversized allocations returnNULL/error8 in this installed Wine. Initial
invalid HeapSize(NULL) probe stopped, as source unsafe block inspection explains;
its logs are preserved rather than inventing a failure result. Valid rerun
completed. Uninitialized bytes and foreign/released allocation behavior are not
native defined payload contracts; explicit ownership/provider guards prevent
fabricated size/free success.

Source8dfbfaa05 publishedfc64f6317, Linux/Windows shared buildsPASS. One related
shared batch platform_heap_test+retainedplatform_memory_test2/2PASS2.17s.
Private heap364 original Win32 events/1092 name-value-error fields0; full payload
stability under growth/reuse, requested sizes0..4MiB, overflow, zeroing, alignment,
three independent heaps and outstanding-allocation Destroy checked. Independent
OS access probes verify real mapping release; owner teardown and8x500serialized
allocation/size/free/thread-error casesPASS. Retained physical memory28770checks0
plus64 original LinearHeap/backing chains/4222allocations unchanged.

An additional actual Windows backend run found C++ mutex bookkeeping changed
GetLastError under contention. Production-only fix33cd64fd7 preserves the
requesting thread's error before lock and retains actual Heap* errors after the
native call, restoring after unlock/bookkeeping. Publishedd369e56f9 as31b27775f;
shared changedheap1PASS0.10s, actualWine Windows backend364/1092fields0 plus
4000thread/storage/lifetime casesPASS. First Windows failure remains saved.
No unchanged memory rerun after this Windows-only fix.

Evidence data/scratch/character-audio/private-heap/{manifest.json,reference.txt,
reference.log,windows-backend.log,shared.log,windows-fix-shared.log,*comparison.log,
runtime-handoff.md}. Native oracle executes only OS Heap* APIs in an isolated
owned prefix; runtime uses no Wine/game executable. Vehicle received published
API for its same actual Asset startup confirming run. Loaded Actor and actual
Resource/Game behavior remain lead/vehicle responsibilities, no playable/Feel
claim. Clean tree/no own jobs/locks; preserved voice/event/audio WIP unchanged.


## 2026-10-04 23:37 — normal Actor archive languages and named-object SD reuse

Lead23:22 normal Acquire locale blocker delivered as `ArchiveLanguages` in
`msm2/archive_language.h`/`port/assets/archive_language.cpp`. The owner reads
installed8377a50 pointer pairs and rebases strings; canonical DdlMetadata supplies
the shared32-entry AudioLanguage/TextLanguage enum. Mutable A0160D0 tag and D4/D8
indices come from installed cold data, then actual parsed AssetManager+128/+12c
apply secondary first/primary second. Native copy preserves sequential byte reads
and alias effects. No Settings parser/registry, Archives lookup or Game consumer
was replaced. BD0EF80 localizedAsset is a separate cold source, not guessed from
locale. Live localized-asset production remains separate when reached.

Queuedbbddfc87a published9d4f03ad4bdb8103de715df17c3eab881707d4f6;
Linux/Windows build and sharednewlanguage2+retainedArchive2=4/4 PASS2.34s.
Each new path60000 roots/245136 whole-global/source/table/settings checks0,
55384 overlapping-source cases,20000 intact original295dae0 two-call prefixes,
all1024 installed pairs. Whole91265B parsed settings yield Audio1/Text1/tag.us;
these are observed, not runtime defaults. Both61B setter bodies and52B prefix
remain guarded/unpatched; only return boundary after the calls skips unrelated
manager startup. Signed negative indices, neighboring bytes, source aliases,
reference lifetime and required initialization/index guards are checked. Existing
ArchiveLookup each210373 checks0 retained. Lead owns same normal Acquire binding;
this proof does not claim a loaded Actor, a playable change or Feel acceptance.
Evidence `data/scratch/character-audio/archive-language/{manifest.json,shared*.log,
runtime-handoff.md}`.

Anim23:29 observed named-object startup needs the already checked3dbe0 SD merge.
Added public `mergeInputSecurityDescriptor(descriptor,previous,mask,token,state,
services)` wrapper in owned input_token files; private body unchanged. Caller
owns returned allocation and previous descriptor lifetime. Required actual heap/
object/provider services remain explicit. The existing security oracle adds1500
direct original3dbe0 roots after the unchanged6000-input suite; no previous RNG,
inputs, validation/default/token/release coverage is replaced.

Queued12b1cdcc8 publishedfc0893030ad1b47d41332579377bc8abf296799d;
Linux/Windows build +native/portable security2/2 PASS17.01s. Each path49525
whole-arena/global/return/ownership/fault/provider-order checks0;23 original source
bodies remain intact. Allocation failure, old/input alias and label overflow stay
in retained cases. Return API handed Anim for canonical input_names binding,
not a namespace/bootstrap success claim. Evidence archive-language/descriptor-
shared{,-comparison}.log and exactpin file. Prior audio/voice/privateheap evidence
and WIP remain intact; exhaustive audio/backend work stays deferred.

## 2026-10-04 23:55 — reached pending-load queue identity providers

Lead23:42 transferred the two missing identity services of normal Actor queue
2961410: EventBank2d54730 and Localization2adc1e0 with lazy path2adc210. New
`msm2/asset_queue_identity.h` / `port/assets/asset_queue_identity.cpp` supply
`AssetQueueIdentities(normalSettingsHost.image())`. Queue services delegate to
`eventBankIdentity(out)` and `localizationIdentity(out)`; the owner survives
callbacks/load jobs. Both return the supplied output pointer and write the native
eight-byte wrapper. Lead owns the queue, Game consumer and live admission state.

The runtime derives and checks actual installed RIP-relative sources: Event
81320a8, localization filename5d43028, separator5d43048 and directory5d22a20.
It copies cold512B bd50bf0 and raw flagbd50df0. Cold path construction retains
capacity511, untouched final byte, null-sentinel ordering and post-copy flag1;
any nonzero flag preserves the entire buffer. Canonical `assets::AssetId` and
`msm2::CopyBounded` are reused; native separator trimming precedes the existing
CRC. No alternate CRC, string reader, Settings registry or Archives lookup.
Admissionbaa0ee4 and live localizedAssetBD0EF80 remain required normal producers.

Source7cd4f0ee7 published985fa6592; first shared native/portable pin aborted before
comparison because the fixture requested an absent CRT memcpy import. Fixture
only fixee438fc72 binds installed vcruntime140 memcpy to actual Wine UCRT; the
runtime and all original source bodies are unchanged. First failed logs remain.
Final332cd62d287a3e0fe8df1ea1096e97de6e345285 Linux/Windows headcheck PASS and
native/portable identity2/2 PASS0.88s. Each40000 roots/240037 whole-state-output-
source checks0,11430 output aliases,5007 cold/54993 retained calls and1818
truncation checks. Whole540B path/flag/tail,64B output guards and all mutable
source strings are retained; null/empty/slash/case paths, raw flags, repeated
calls, path/flag output aliases and installed owner/self-output are checked.
Six original Event/Localization/LazyPath/AssetRef/CRC/Concat parents stay intact.
Actual EventBank identitya81ab0a616889cc2 and lazy installed path checked.

Evidence `data/scratch/character-audio/queue-identities/{manifest.json,
runtime-handoff.md,fixed-shared.log,fixed-shared-comparison.log,first-import*.log}`.
Lead receives the API for the same normal pending Actor queue confirming run;
this is component proof, with no loaded Actor, playable session or Feel claim.
No own jobs/locks. Prior audio/voice/locale/SD/private-heap evidence and WIP remain
preserved; completed unchanged suites were not repeated.
