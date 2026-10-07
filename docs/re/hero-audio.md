# MSM2 hero audio data (PENDING Phase 2 row 11)

From `data/msm2/asset_list.txt`. Audio is Wwise: `.soundbank` assets (3019, in `d/soundbank`, with
per-language copies in `d/soundbank.<lang>`) and streamed media in `d/wem_a`, `d/wem_b`, `d/wem_c`
and `d/wem.us` (English voice). The exe-free bank readers, packed Vorbis/Opus decoders and
diagnostic Player are ported (`docs/re/wwise.md`). Native positioned mixing and gameplay
event/suit/voice lifecycle are still being connected; a decoded event is not runtime acceptance.

## Banks per hero (Peter = `spip`/`spiderpete`/`spid`, Miles = `spim`/`spidermiles`)

- Traversal: `chr_playable_traversal_spiderpete`, `_spidermiles`, `_shared`, `_wingsuit*`, `_symbiotevenom`.
- Foley: `chr_playable_foley_spidermiles`, `_shared` (Peter's foley is in `_shared` or the traversal bank;
 to confirm).
- Footsteps per suit: `chr_playable_vanity_foot_<suit>` (e.g. `spip_advanced`, `spip_tuxedo`,
 `spim_classic`); cloth per suit: `chr_playable_vanity_cloth_<suit>`. The suit picks them through its
 vanitytor1 config's `SwitchGroupList` (`SpiderHero_Vanity` = suit value) and `ConduitOverrideList`
 (docs/re/suits.md).
- Voice (efforts and lines): `spid_{2d,nv,scripted,cine,emergent}_vo` (Peter), `spim_*_vo` (Miles).
 Lip sync: `localization/spid/*.animclip` (7446) and `localization/spim/*` (6488), grouped by prefix
 (`spid_gp`, `_gen`, `_ow`, `_crime`, `_nv`, `_hero`, ...).

## Still to locate (exe)

Who posts the events: animation clip events (footsteps, efforts on jumps and landings), traversal code
(HeroTraversalTracker UpdateAudio 0xf33910 sets tracker audio fields), and the emergent-VO system that
chooses lines. The Wwise event IDs come from those call sites and from the clips' event tracks.

## Suit audio application

`audio::ApplySkinAudio` ports SkinManager3654250 without changing the skin/cloth
lifecycle. Config PartType+8c is resolved through the installed skin controller
(3655120), supplied by `SkinAudioEnv::PartIndex`; it is not the loadout-list index.
Missing config, slot or part storage returns before reading authored audio.
Only the first two switches are processed. The full names are hashed by307b760,
both cached names are cleared at byte0, and an active higher-index part with the
same group suppresses dispatch. Accepted names are copied with30822a0 semantics
(63 bytes plus NUL, remaining cache bytes preserved). Fewer new switches leave
the unused cached slot intact. Switches dispatch through3654530 and SoundSource
2d38b30. Authored RTPC records then dispatch in order with native time0/curve0
and context `SkinManager::ApplyRTPCValue`; name hash0 is not filtered.

`skin_audio_oracle` runs native3654250 and3654530, retaining native name hashing,
copying and priority decisions. Asset/controller/component lookup and lower source
calls are controlled services. Twenty thousand retained scenes/200000 applications,
347751 calls/800001 checks/0 include full part buffers/guards, absent actor/source,
truncation, overlapping active groups, excess switches, empty names and RTPC bit
patterns. Common SuitAudio authored fields are read by ResolveSuit (4a1bad516).
Controller slot resolution, conduit lifecycle and Player hosting remain open;
this helper does not establish audible suit behavior. Typed RTPC defaults and
removal are checked below.

`SkinParameterConfig` now uses the actual SkinItemRTPCListElement fields: OnAddValue
+18 defaults to1; OnRemoveValue+1c defaults to0. Original39550d0 verifies the full
40-byte default initialization/guards in20000 cases. `ReadSkinAudioParameters`
binds raw authored nodes with these defaults, retaining native order and borrowing
their name strings. All264 installed looks/794 parts/4 RTPCs pass; the four RTPCs
author only ParamName, so their native add/remove values are1/0.

`RemoveSkinAudio` ports3658310: for each nonzero cached switch group, restores the
first matching slot of every other valid active part in active-list order (using
the removed part's group name and the other slot's value name). If none restored,
or manager+a9 forbids restoration, dispatches value0 with diagnostic value name
"0" and context `SkinManager::RemoveSwitchGroup`. Cache bytes remain intact. All
authored OnRemoveValue RTPCs follow. Add/remove/default oracle now400000 calls/
723225 source/probe boundary calls/1420001 checks0. Runtime skin-controller slot,
conduit/actor lifecycle and audible gameplay binding remain open.


## SoundSource locator lifecycle

AcquireLocator ports2d360f0 over the actual fixed16 locator rows. Existing first
match returns unchanged; absent locator appends before root source creation,
then initializes cached switches followed by all cached parameters. Capacity
returns8001 without writes. Native source creation2d37330 still requires actual
actor matrix/ID and source-pool services; there is no replacement transform.
InitializeCachedSwitches/InitializeCachedParameters/ClearCachedSwitches port
2d36320/2d361f0/2d38220. Initialization applies every parameter regardless of its
active flag and dispatches directly; clear sets switch0/name"0", keeps caches.
Source-lifecycle oracle200000 operations/650001 complete-state/order checks0.

The graph's authored Sound/Footstep/Dialog payload API is now merged e44aa493b.
Sound native defaults2fb2090 are action0,Id0,UseNpcVersion=false, empty names.
Authored numeric IDs must be retained; missing fields use these defaults.
Full source event2d37b10 applies NPC remapping, native play policy2d331e0 and
distance rejection before posting; no name-only shortcut establishes playback.
Source creation/destruction, metadata/locator/footstep and voice hosting remain open.


ReadEventPlayPolicy ports2d331e0, keeping complete24-byte result write boundaries.
A matching disabled row updates resource/flags but preserves kind/distance and
remaining bytes; missing metadata updates nothing. Enabled flags derive native
kind/distance flags/source type; nonpositive or NaN distance uses1e30. Native
binary-search middle equality selects duplicates. Native+portable400000 retained
queries/800000 complete-output/input checks0; whole native lookup unmodified.


## SoundSource event dispatch

DispatchSourceEvent ports full2d37b10 for actual Sound/Dialog events. Metadata
readiness, actor/hero/NPC identity, resolved assets, source creation/destruction
and final sound-engine calls are required services. The metadata special flag
can be replaced by a successful policy's source-type flag; metadata identity
1274b991 is then passed to native post. The event scans all locator matches and
uses the last; invalid handles acquire via first-match AcquireLocator. Action
0Play/1Pause/2Resume/3Stop retain native zero-ID behavior and callback/user/flags.

Distance kind1 without bypass compares maxDistance squared to (dy²+dx²)+dz².
Equal distance posts; NaN/outside/null source rejects. If acquisition was attempted,
rejection clears/destroys/removes the first matching locator via whole12-byte
last-row swap; only empty count clears sharedSlot to-1. No generic fallback
position or asset. Native+portable240k retained dispatches/960001 complete-state/
service-order checks0, including16049 distance queries/9140 removals. Meaningful
result is status/token; fallback's two tail bytes are native undefined stack.
Authored TriggerLocator hash initialization is now bound through the native DDL
loader proof below. Actual runtime bindings remain open; this helper does not
establish audible/recorded gameplay acceptance.


## Compiled event lookup

EventLookup loads the user's sound/banks/Events.wwiselookup through existing
Archives/Dat1, retains its bytes and typed SourceEventMetadata. Native initializer
2d53f90 requires type3ecef00c and ID/bank/event sections7f9a96aa/52b343e8/739b21e0.
Its32-byte view matches native object30..4f, byte-size floor counts and no-write
failures. Event records have bank asset64 at0,NPC index at1c,flags at22. Actual
115005 IDs/3567 banks and138 NPC mappings checked against complete unpatched
native loader/search. Native+portable265148 checks0, including50000 bad-type/
missing/partial-count initializer cases. Lookup owns source storage; actor/pool
and per-bank post policy/playback remain required runtime bindings.


BankEventMetadataView binds native2d32ff0 over the user's soundbank DAT1 header
and optional resource/event/payload sections. Header type66350fbb and required
4765351a; optional sections0e19e37f/3e8490a3/024a788b/53f25238. Native30..6f
write edges, uint16 count truncation, zero runtime flags and preserved unused
bytes checked100k retained cases; development32 installed banks/184 exact
ReadEventPlayPolicy queries. Original whole loader/policy are unpatched; full
installed shared check pending. Views borrow retained bank bytes.

## Authored Sound payload view

BindAuthoredSoundEvent reads the existing AnimEvent Sound/Dialog payload without
consuming graph events. Native string loader30c91f0 stores the serialized hash
verbatim; TriggerLocator uses ConfigNode.stringHash, not its text. Numeric
SoundEventId is retained, and EventInitiator/locator names borrow payload storage.
The view must be used before the graph's next frameStart/reset or payload release.

Native Action field30a37c5 uses hash reader309f690 and enum lookup30bcfd0 against
descriptor832d5b0:87e724f8/9d933326/be3f2db4/6038ecf4 map to0/1/2/3. Numeric
serialized values are hashes, not enum indices. Missing Action retains native0;
present unknown hashes resolve to UINT32_MAX. Original reader/descriptor oracle
50000 cases plus all18490 installed Peter/Miles Sound events:465608 checks0.
This is a payload view only; Dialog delivery rules and Footstep collision remain
separate native runtime paths, and actor/source/Game ownership is still required.

## Native actor source creation

CreateActorSource ports2d37330 with actual ActorSoundSource ownership, root,
component flags and property tables. Name is cached before optional404800 root
normalization; owner ID rereads the actor after that service and packs generation
and index as29ba730 does. A null root uses native initialized identity. Existing
source-pool creation/lookup are reused, including allocated failed registrations.

Source+70 and property buffers9f73ce8/9f73938/9f740f8 preserve native field order,
live strides and writes. Activity bit6 suppresses shared-slot updates. First shared-slot acquisition
allocates2d55fb0; subsequent sources publish sharedSlot then retain2d56160.
Original actor caller/lookup with checked pool boundary: native+portable200000
retained calls/800000 complete-state/order checks0. Normalization, property manager,
registry and actual Game actor lifecycle remain required; this API does not allocate
a hero actor or establish audible playback.

Component+18c/sharedSlot is an index, not a frame/timer. Its actual manager
2d55fb0 allocates high-bit-first occupied slots, zeroes only the first16 of a48B
record and stores reference byte1. Retain2d56160 increments the byte with wrap;
release2d55f20 ignores-1, decrements with wrap and clears bit/first16 bytes only
at0. SourceSharedSlots provides actual occupied/refcount/record storage; no
replacement clock. Native+portable800000 retained operations/1600000 whole
state/guard/overlap checks0. Actual manager allocation/initialization still required.

## Voice matrix routing

UpdateVoiceChannelMatrix reproduces4db92a0 with actual routing/voice fields:
prepared frame+28, settings+5c (positioned+70), output config+c8/stored input+d0,
current/previous matrices+108/+110. Bus query4e21d00 reads routing+168→168;
device path4e21cf0 selects routing+168→70 then4dcdce0. These remain required
actual bus/device services. Object-bus default, prior-matrix copy, forced2D and
positioned dispatch reuse the checked matrix/panner ports. Missing positioned
device preserves matrix; mask637 selects spatial channels before final LFE write.
Native+portable20000 voice dispatches plus existing20000 frame-mix cases:
120000 whole output/input/order checks0. Height/ambisonic3D panner
domains remain explicit gaps; horizontal output-LFE coverage follows below; actual voice lifetime/PCM accumulation/Player and
native parameter/HDR scheduling remain open.


## Horizontal output with LFE

PanSpeakers4dc5690 accepts horizontal output masks with native LFE bit8; input
remains horizontal without LFE, as its native enclosing caller filters mask637.
Only validation changed, generated body retained. Existing native+portable
speaker oracle40000 cases/120001 checks0, half with LFE output. Complete voice
oracle mixed-LFE coverage20000 voices plus20000 routing cases/120000 checks0.
Pure-LFE2D, height/ambisonic3D and actual Player/voice/gain/timing remain open.
Evidence docs/log/character-audio.md, speaker-output-lfe and voice-matrix-lfe logs.


## Voice gain matrices

UpdateVoiceChannelGains reproduces complete4db9730/4d6ab60 around existing
panners. Actual gain state contains panning, optional output-channel gains and
channel config; actual parameter context contains accumulation mode and optional
vf6 maximum override. Per-frame weights apply after channel gains. One frame
replaces the matrix; multiple frames sum in mode1, otherwise retain greatest
magnitude per entry (ties choose new), including native vector/tail NaN behavior.
Native+portable20000 gain calls/60000 whole-output/order/input checks0, combined
routing/voice/gain180000 checks0. Actual voice allocation/PCM accumulation and
parameter/HDR timing remain open. See docs/log/character-audio.md, voice-gain-*.


## Voice matrices and cached settings lifetime

VoiceInputMatrix40B preserves4e374e0 input metadata and pool6 lifetime; output
VoiceOutputMatrices32B owns pool5 current/previous matrices through4e4a650/4e4a710.
Native partial resets/exact-size reuse/allocation failures retain all unwritten
bytes. Actual allocator/lifetime required. Voice+d0 is stored input config, also
object-output fallback/previous row count, as enclosing4e3aa80 demonstrates.
MergeVoiceChannelSettings4e3ade0 names minimum/index without layout change and
retains operand order, byte priorities and unordered minimum selection.
Original native+portable100000 matrix operations/300000 checks0 plus320000
settings merges/640000 checks0, including allocator metadata mutations and
allocation/header overlap. Combined1120000 checks0; voice-settings-lifetime logs.
Enclosing live listener/context and Player PCM/timing remain unbound.


## Audio command writer boundary

Native source-pool registration4d60390 and RTPC caller2d53300 pass their live
SourceRecord address as the Wwise object key; actor ID remains row+68. The owned
record must stay stable through its native release lifecycle. QueueRegisterAudioObject/
QueueUnregisterAudioObject/QueueRtpcValue port the original command writers,
retaining status/key/float gates, exact partial message writes, actual playing
scope and atomic publication to the current queue. Reservation/drain/thread
services remain mandatory. Native+portable400000 cases/1600000 checks0,
including live queue replacement and record/counter aliases; command-* logs.
This does not initialize the native registry or connect audible Player playback.

`TryReserveAudioCommand` ports complete4d85d50 fast ring leaf. Actual queue+10 read,
+18 write,+20 begin,+28 end,+b4 pending writers are required. Increment precedes
uint32 rounding; CAS uses strict size+4 guard, wrap emits kind63 then truncated
length, and failed/null reservations roll back. Native+portable120000 cases/
360000 checks0 (6547 wraps/3871 size aliases), plus eight-thread511/511 unique
reservations and exact full bytes/pointers/counter. Slow4d85e40 still requires
actual critical section, writer wait and4d82b80 consume; no initialized queue or
thread is inferred by this API.

`ReserveAudioCommand` ports complete4d85e40 using the checked fast leaf for both
inline slow attempts. Capacity is checked only after failed fast/retry; actual
critical section, outstanding-writer wait, fence and consume1 precede the second
retry, then Leave before header writes. `WaitForAudioCommandWriters` ports
complete4d7ed90, using actual counter/CPU hint/Sleep and scalarc2ea234. Complete
4db3ba0 producer stores QueryPerformanceFrequency*0.001: ticks-per-millisecond;
the native0.01 factor is a0.01ms spin window followed by1ms sleeps. Outputs start
0, failed reads retain values, signed deadline addition wraps and frequency is
reloaded after Counter. Native+portable100000 reserve300000 checks0 and100000
wait300000 checks0; combined command fixture2560002 checks0 per build. Actual
queue initialization/4d82b80 consumer/registry/audio thread are still required.

`AudioCommandQueue` owns the original0xd0 record; `Ring()` borrows its fields so
atomics and capacity reads share actual queue storage. `ConstructAudioCommandQueue`
ports4d7e6e0 plus4db5210 native stamp initialization, preserving every unwritten
field. `InitializeAudioCommandQueue` ports4d80b50: required actual configured
capacity/allocator/Counter, pool16 ring and two pool0 32x24B chains, partial
failure/status2/52 and unconditional Counter exact. Native+portable100000 cases/
500000 whole record/heap/order checks0;62106 failures/8730 zero sizes/14286
non-writing Counter calls. Combined command3060002 checks0 per build.
Actual parent4d5bba0 engine startup, teardown/consume/thread/registry still open.

Queue teardown4d87b40 ports actual drain/cancel/context-ref/action destruction
order, then ring/list storage release. Required action-processing, native
context vf10/vf3, action vf1 and allocator services stay external. Pending list
4d87a50 frees only out-of-pool nodes individually, retains native live-count
wrap/partial resets. History4d7e820 clears count before Free and pointer/capacity
after, preserving callback effects/null no-write. Native+portable120000 cases/
360000 whole memory/refcount/callback-order checks0;69536 context destroys/17144
outside frees/32000 history frees. Combined command3420002 checks0 per build.
Queue discard4d85670 COMPLETEread next, distinct from unported normal4d82b80
consumer. Actual parent quiescence/startup/registry/thread still required.

`DiscardAudioCommands` ports complete4d85670 native queued-message cleanup. Its
two-level table routes reference/cancellation/cookie/payload ownership and
registered history callbacks; all unknown commands only advance. History passes
row+8 ADDRESS and payload+8/headerLength-4 exactly. Callback-updated metadata/
headers and current read pointer are reloaded as native;63 advances by capacity.
Kind25/action3 releases twice; kind43 frees null and clears,18 conditionally
frees/clears,49/61 preserve released pointer bytes. Native+portable100000 cases/
227401 records/300000 whole bytes/refcount/callback-order checks0;11484 wraps/
6962 history callbacks. Combined command3720002 checks0 per build. Actual
quiescence/resources/callbacks required; normal4d82b80 execution still unported.

Native Footstep preparationc40a20 searches the actual runtime type chain then
sets left/right locator hashes6c8e2082/96811de1 for foot0/1. The actual local
hero sender enables a0.2m collision query; other senders preserve authored
collision settings. PrepareFootstepAudioEvent and subtype defaults2f5f3d0
retain the native record/dirty masks. Original native+portable120000 records/
320000 whole bytes/order checks0, existing policy800000 checks0 retained.
GroundEvent collision3439cb0/34399f0 is located, not ported: real actor/joint,
controller, ray/result and material-response services remain required. The
post-material c21b288 callbackc40ab0 is Handplant audio only. No sound name or
actor identity synthesized; authored Footstep view and graph delivery unchanged.

GroundMaterialLoudnessTracker refresh3c94d0/batch3c96d0/apply3c9a20 now ported:
actual controller45f/420 feeds cached material70 before configuration checks.
First authored material row selects raw reduction, missing row0; native RTPC
3af373a3/time0/curve0 uses existing SetParameter service. Native+portable60k
entries/180k full-memory/ordered-service checks0;20997 parameter calls. Actual
registry, resource rows and parameter backend still required. Batch gate25&3==1
and callback-mutated config/count/material/handles preserved. Combined existing
sound-event fixture1.3Mchecks0 per build; no material-response sound invented.

Native Conduit WWise response29cc5b0 is now ported around mandatory actor,
source-component, DDL string/field and lower audio services. Kind1 RTPC/2 state/
3 switch/4 trigger; kind0 native2d53110 no-op. Switch only accepts the component
actor's actual packed ID; dynamic bit18 reads response180 and uses checked
NameHash. Parameters/triggers use native8004 only when actor resolution fails.
Actual locator count/handles/names/IDs reload around services; no synthetic
source/actor/cache. Native+portable120k retained entries/360001 state/order/
coverage checks0 in existing sound-event fixture;combined1660001 checks0.

Authored footstep routing lives in installed suit Conduits: serializedCEB30E68/
refs2F4056CE. Four hero/default-suit roots parsed exactly with existing Python
reader; common C++ LoadConduit remains reader-owner work. Native29d20a0 creates
32 actual Conduit Sound Proxy actors/SoundSources, requiring actual actor
factory. Native Sound response29cc9a0 located/complete-read, generic selector
29cd590 partly read; runtime filter/response override execution remains open.

Playback signature clarification: native2d51bf0 s20 and control2d53b40 R8
are event-name C strings, not output flags. SourceEventEnv now names/types them
constchar*eventName. Complete2d37b10 deliberately supplies a local empty name
while preserving EventInitiator separately; no name inferred from the ID.
Existing full caller oracle240k/960001checks0 native+portable includes exact
nonnull/empty-name and ordered argument checks. Conduit Sound response supplies
its authored148 name to the same native backend. Prior flag naming is superseded.


Conduit Sound response 29cc9a0 is now ported after native selector/override
execution. It uses the actual actor-key table (proxy key 78cf500e), not a class
hash or generated actor. Explicit position comes from response 88/8c/90 after
HasPosition(response+48,0); otherwise the owner transform service supplies it.
Proxy source updates queue first, then copy position and deltas. Native root
row1 goes to front and row2 to up here, unlike source initialization; this
ordering, including aliases, is preserved. Other responses select first matching
locator or acquire the authored/default locator. Material group e6640542 uses
checked native name hashing and per-locator cache; bank lookup uses the existing
actual Events.wwiselookup binary search. Native 29a2fe0 is a complete no-op,
but its argument construction still reads the name before bank resolution.
Required runtime services have no default answers. Native+portable 100000 retained
cases / 300001 complete-state/order/boundary/coverage checks each pass. This
is a response execution port, not a completed Conduit selector or audible Player.


Conduit source cache 29cd3f0 now ports the complete parent. A live cached
component with actual SoundSource class returns immediately. Missing/wrong-type
cache falls back to actual owner lookup; creation is allowed only by component264
and owner flag400, with the native scoped Prius lifetime, config24-to-Prius15
copy and owner reload. First default locator match skips acquisition. Current
source bit0 follows component260 and source1c updates the cached generation handle258.
The native actor/config/registry/type/factory/DDL/locator services are required.
Native+portable 100000 retained cases / 300001 full-state/order/boundary checks0
include 34434 fast cached returns and 1517 failed factory lifetimes.


Lower RTPC backend 2d53300 now calls the checked source-pool and Wwise writer
ports. It validates the name before bit20 suppression, resolves the source before
sorted16B metadata flags20, and retains native diagnostics/read order. Fade uses
roundf(seconds*1000) then signed CVTT bits; curve1 becomes5, others4. Actual
SourceRecord pointer is the Wwise key, not actorID68. Original backend+policy+pool+
writer oracle120000 calls/480001 checks0 in each SIMD mode, including2665 exact
source keys; current command suite combined4200003/0. Runtime metadata, source
allocations, queue/readiness, diagnostics, reservation and normal consumer are
required. Source reset/switch/state/trigger backends are not claimed by this port.


State2d53550/switch2d536a0 complete backends and kind7/8 writers now ported.
State name checks precede flags40 suppression; groupbit2 and nonzero valuebit4
use actual policy metadata. Native value0 logs None. Switch validates groupbit8
only and has no flags bypass; actual SourceRecord address is key. Names can be
empty but not null. Queue writers preserve original16/20-byte fields/header and
current-queue counter publication. Native+portable100k direct writer /300k checks0
and200k backend /800001 checks0 each;2625 switch posts with unknown value IDs
prove no invented value-metadata gate. Combined command fixture5300004/0.
Metadata/source/queue/diagnostic/reservation and normal consumer remain required.


Native matrix observer4db7520 now ports actual child/config/matrix/geometry
references and registered playing/bus callbacks. Its context vf1 identity and
node queries precede receiver ID selection; bus reloads context after callbacks.
One child supplies configs (object output falls back to input), others native300
and no matrix. Playing payload00/10 remain unset; bus clears00/10 while retaining
identity08. Required native context/node/bus/receiver services have no answers
manufactured. Native+portable100k retained cases/300001 defined-payload/state/
order/scratch checks0 each; combinedmix1420001/0. First bus-offset mismatch and
fixture-pointer fault retained, exact native order corrected without tolerances.
Enclosing4e3aa80 and actual Player positioning remain open.


ResetSourceRtpc ports complete2d52830 and QueueResetRtpc complete4d60c40,
reusing actual SourcePool and native metadata policy20. Name precedes flags20;
invalid ID and valid reset always diagnose, unlike Set verbosity gates. Source
address is key; fade roundf/CVTT and curve1-to5 retain exact native timing.
Command kind5/6 sizes20/32, playingID0, reservation/publication and unwritten
bytes are preserved. Original backend/policy/pool/getters/writer compare0 over
native+portable120k backend+100k writer cases/780001 added checks each;
combined6080005/0. Actual metadata/queue/services/consumer remain required.


UpdateVoiceMatrices ports complete4e3aa80 retained caller with native optional
4d6c110 query and4dbacd0 registry-to-listener20 lookup. Native root/routing/child
records and configured threshold are borrowed; stage adapters must connect the
existing checked selector/frame/gain/observer ports to actual runtime bindings.
Reset/Release/Ensure/Settings and spread normalization are reused directly.
Dynamic child count, held allocation dimensions, buffer swap/clears, max-type
reload, optional observer and fresh-history copy preserve full native order.
Native+portable100k caller entries/300001 state+service-order+coverage checks0
each,combinedmix1720002/0. Original selector/normalization/lifecycle/settings
run intact; frame/gain/observer/pool/virtual/registry boundaries are controlled.
This is caller orchestration, not a real voice registry or positioned Player.


PostSourceTrigger ports complete2d53810 +kind10 writer4d5e450/size4d86e70.
Non-null name precedes InitBank metadata43==3; source lookup precedes policybit1.
Invalid ID is diagnosed before invalid source; post always logs actual source
name before queuing. There is no bit20 bypass or log-level gate. ActualSourceRecord
address is key,16B record key4/idc and live-queue publication preserved. Native+
portable120k backends+100k writers/780001 added checks0 each,1588 posts withbit20,
combinedcommands6860006/0. Actual metadata/pool/queue/diagnostics/reservation and
normal consumer remain required; no Conduit rule inferred.


AcquireSourceInstance/ReleaseSourceInstance port complete2d4d4c0/2d4da20,
with SetSourceRadius2d4f8c0. Borrow actual manager/source/32B instance/property
rows and live c0de078 reference. Actor68 identity/registry and property vf5/vf6/
vf4 remain required; bitmap/free/link/active-buffer order and callback rereads
match native. Last pending source completes via existing ReleasePoolSource
2d4df60 body; no duplicate lifetime. Native+portable12k lifetimes/12k direct
radii608516 added checks0 each;10142 pending completions/13312 guarded full-pool
rollbacks,combinedsource-release3808516/0. Negative active-index exhaustion
rollback is retained in guarded fixture, not normalized into a new state.
Property bitmap count>64 is explicitly unsupported (inline380 word,388 actual
object table). Actual pools/Actor/property/position services and full event-post,
normal consumer/voice/thread startup remain open; no positioned Player claim.


External source cookie4d59710/4d607f0 allocation/release now ported in command
files: owned8B header+32B rows and copied UTF-16 filenames, memory inspection
required. Native52allocation/31zero-size errors and flags97/16 retained. Last
owner reloads live count between frees; creation failure releases only completed
rows via same body. Native+portable100k builds/100k releases600001 addedchecks0
perpath,5883 aliases/21567 failures;combinedcommands7460007/0. Full event-post
4d5d620/4d5d700 registry/refcount/playing-ID/callback writer next; normal consumer
and actual cookie/source/voice/thread startup remain open.


QueueAudioEvent now ports complete4d5d700 (size4d86b50=52). Actual registry
c2e9cc8+108 reader lock/+148 buckets/+150 count, context8 next/10id/14refs,
playing counterc2e9c58 and registration managerc2e9cd8 are borrowed. Native
critical-section retries/waiter signaling, retains/releases, playing wrap0,
callback-key address and failure kind64/publication retained. Mandatory platform/
reservation/playing registration/context-destruction services. Native+portable
200k retained/600001 added checks0 each,combinedcommands8060008/0. Actual normal
consumer/playing registry/thread/source/voice producers remain open; no PCM claim.


Complete native outer4d5d620 now reuses checked cookie/writer/release. Count0
passes NULL; nonzero creates cookie before readiness, passes pointer8+12ZERO
bytes (builder flags ignored), releases on writer0 including nativecounterwrap0,
transfers on nonzero actualplaying ID. Original parent+allchildren retained;
native+portable200kdirect+100kouter/1000001 addedchecks0,combined8460008/0.
Actual alloc/registry/locks/playing callbacks/normal consumer/thread/SourcePost
and positioned Player remain required; no audible or captured-set claim.


Complete SourcePost2d51bf0 now uses checked pool/instances/policy/radius andWwise
post. Borrow actual callback48B pool/bitmap/count/flags/pause-frame/external IDs;
required delay/dialog/callback/track/pause/diagnostic/external-policy services.
Preserves null-name/no-callback, early cleanup, preallocated/delayed/suppressed
indices, callback sentinel/flags, actualsource-address key, nativefloat/radius
ordering and automaticpause. Result status/token only; native invalid instance
index rejects explicitly,delay padding undefined. Native+portable60k retained/
240001 checks0,originalparent+allcheckedchildren intact,combinedcommands8700009/0.
Propertymask0 composition here; fullproperty sweeps retained in instanceoracle.
Actor/source/registry/thread/normal consumer+positioned PCM remain required.


External policy2d2bc80 now uses actual lookup/asset registry/bankBase+stride and
existing bank policy. Special rows write kind2/resource/globaldistance/0+1 only,
flags/padding unchanged; kind→distance-load→resource-store alias order preserved.
Native+portable120k/360001 checks0,30552 registry calls/5218 output-distancealiases;
installed265148 retained,combinedlookup625149/0. Registry/bank producers mandatory.
SourcePosta834b1fcc shared sound/source/release/command4/4PASS30.17s.


Callback2d52560 +enum2d42d00 now queue actual occupied instance indices/durations
with native4B flags (80=>1000,8=>2000+RNEhalf),or route specific dialog enum;no
synchronous teardown. Actual queue/dialog/payload/bitmap required. Reuses single
public ToHalf3079ae0 fromwebmesh (render06:35 handoff). Tiny branch fixed integer
RNE independent of caller mode (10447 initial failures). Native+portable100k/
400001 payload/order/half-bit checks0,combinedcommands9100010/0;FPUstatus not
compared. Actual callbackconsumer2d51090 andnormalconsumer/thread/Actor/PCM open.


DrainSourceInstanceCallbacks ports complete2d51090 (151ins). Copies queue4B
before consumption, then reads live occupancy. Completion releases nonloop or
reloads loop via checked policy/SourcePost, clears first8B completion-list match,
unregisters dialog, clears livebitmap/count, then rereads callback fields.
Actual9f6a620 queue services required; no duplicate lifetime/consumer body.
Native+portable3006 retained successfulposts/1486loops/12024 composedchecks0,
combinedcommands9112035/0; fullheap/globals/guards/cross-stage order, original
consumer+checked children intact. Actual Actor/banks/registry/thread/delay/normal
consumer/positioned PCM remainopen. Callback6f6158ea4 shared5/5PASS42.52s including
fulltube20k/19972built0 after canonicalhalf fix.


Actual source callback/delay queue3097700/30978c0/3097930/3097b80/3097bd0/3097bf0
now shares one borrowed SourceMessageQueue API in existing command files. Partial
init, packed producer/end, wrap/read guard, unsigned raw-size and ordered scatter
copy retained; storage/thread/serialization remain actual caller requirements.
Native+portable985558 fullheap/guard/return checks0,1197 actual overlaps/50k header
aliases/423 wraps. Source callback consumer adds actual original queue reader/
consume composition:3006 retained lifetimes/1486loops/24048 checks0,combined
commands10109617/0. Actual normal consumer/Actor/banks/registry/thread/positioned
PCM still open. Consumer7415f97d8 shared4/4PASS29.41s.


Complete2d51340 delayed consumer now reuses actual source queue/Post/Release.
Loaded posts before consume then resolves pendingpause pair; failed banks
diagnose/callback/release before consume+remove; first waiting row copies40B,
consumes/requeues and RETURNS. Pending array live count/pointers, boolean Pause,
signed last-index/append-swap ordering retained. Pure2d53ef0 status names reused
for inline branch,256 original checks0. Native+portable2127 retained two-step
requests/8508 checks0,889 waits/961 errors/277ready/515pauses;original consumer+
queues+checked children intact,controlled actual engine services. Combined
commands10118382/0. Allocated delayed instances have kind0; source+4!=ffff is
the fixture live gate. Actual Actor/banks/registry/thread/normalconsumer/
positionedPCM remain required. Queue d451b1a03 shared4/4PASS29.25s.


Complete actionwriter4d59e80/size4d86b60 now emits kind34/40B around actual
retained eventregistry. Ready102/missing15/success1 and native ordered field
stores/currentqueue publication preserved. Shares ONE private registry lookup/
retain/lock body with QueueAudioEvent; actual platform/reservation services
mandatory. Native+portable200k/600001 whole state/order checks0 each,90470writes/
59530missing/50000unready/7033aliases; priorPost/outer unchanged,combinedcommands
10718383/0. SourcePause2d50640 enclosing backend next; no normalconsumer/Actor/
thread/positioned PCM claim. Delayedconsumerd34fec1b8 shared4/4PASS28.99s.


Complete source controls2d50640 now use actual SourceRecord address, retained
instance playing token and authored external-event22bit1; native null/blank/
missing gates, action1/2/0, curve4 and original Wine roundf milliseconds retained.
FindSourceInstance2d4d980 shares existing manager/rows; no fake playing IDs.
Native+portable120k controls+queries/600001 new whole-state/order checks0 each,
26201writes/13662external/16199specificplaying/772aliases,commands11318384/0.
First811 host-round differences preserved; private complete Wine6e2f0 sequence
fixes them across raw/FTZ/all4 caller modes. Actual playing registry registration
4d730f0/4d73130 next; Actor/thread/normalconsumer/positionedPCM stillrequired.
Actionwriter b022 sharedaudio4/4PASS30.11s; controlled-native proof only.


Native playing registry4d73130/4d730f0 +complete growth4d74860 uses actual112B
playing rows and27-size table, external cookie retain, callback masks and actual
source/token/event identity. Required heap/critical services remain external.
Native+portable100k register+100k growth/500001 added0,80000success/20000null
allocations/388288 existingrehashrows/5792cookiewraps/5883inputaliases;combined
commands11818385/0. Native cap0-afterfailedgrow stillsuccess/unlinked retained.
Post registration payload is actual36B, including20B external data at+16;
previous12B view corrected,sole owned provider updated. SourceControl0f5b shared
audio4/4PASS33.29s. ComposedPost+registration and cancel/release next;actual
registry startup/Actor/thread/normalconsumer/positionedPCM remainrequired.


Post->actualplayingregistry composition now checked50k originalparents/200001
new whole-state/order checks0 nativeportable;29146registrations/4140allocfails/
13871grows/25006cookies/1278zero-IDwraps/2252aliases. Controlled registration
answer removed onlynewmode;all original bodies and old proofinputs unchanged,
commands12018386/0. Playingregistrybe5f sharedaudio4/4PASS41.56s. Native token
cancel/release next;completion imports are actualResetEvent/SetEvent,not
semaphores. Registry startup/Actor/thread/normalconsumer/positionedPCM remainopen.


Native token cancel4d747d0/release4d73540+observerdrain4df88d0 now preserve
plain ref guards/wrap, already-held lock, live pointers/counts, cached End
payload and resource order through checked cookie release. ActualResetEvent/
callback1/SetEvent use reread event handle40. Native+portable100k/300001 new
whole-state/order/defined-payload0;76376releases/148113observers/16965context
destroys/24463cookiefrees/27948End+event pairs,commands12318387/0. Observer
descriptor undefined padding excluded;24BEnd compared whole. Required
heap/voice/context/observer/event/callback services explicit;no startup/thread
claim. Post7de1 sharedaudio4/4PASS42.80s. ActualPost-token lifetime composition
next;Actor/registry startup/normalconsumer/positionedPCM remainopen.


Actual Post->Register->Cancel->Release returned-token composition now checked
50k original parent lifetimes/200001 new whole-state/global/order checks0
nativeportable;24884 registered and released/8361End/2774cookiefrees/1087
successful zero-ID wraps/2265 aliases,commands12518388/0. Required native
heap/registry/voice/event services only controlled. First fixture null End
crash corrected only illegal mock voice mutation; original production
unchanged, failure/core retained. Lifetime55d681 sharedaudio4/4PASS45.19s.
Observer routing/metadata backend next;Actor/thread/normalconsumer/positioned
PCM integration remain open.


Observer removal4da3ab0/entry4e1d230/event4dbd1c0+leaf4e04d10 ported;single
private reader-lock/retain layout supports108 Post/action and268observer.
Native signed16 recursion/wrap/live guard,actual typed hash/chain,forwarded
same empty descriptor alias/live entrycleanup,kind4 null-manager bypass,
cached eventregistry+atomicref14/vf3 retained. Required subscription/metadata
services explicit. Nativeportable150k/450001 new0 each:73409typed/52447event/
36642cleanup/26257destroy/9515recursionguard/12500locks/4072signals/8824aliases.
Original parents intact,12968389commands0. ActualPostTokensa9ea sharedaudio
4/4PASS44.78s;actual Actor/thread/normalconsumer/positioned PCM remainopen.


Actual Release->Drain->typed/event Router->entry/leaf composition30k original
lifetimes nativeportable120001 added0 each;30000release/46453typed/13893event/
19298cleanup/6948contextdestroy/10884End/8491cookiefrees. Onecheckedrouter
replaces oldfixture answers onlynewmode;undefinednative scratch padding/
stackaddresses excluded,definedfields+wholeheaps/global/order compared.
Originalparents intact,13088390commands0;actualsubscription/metadata/Actor/
thread/normalconsumer/positioned PCM remainrequired.


Native object position4ddc440/emitter4df0f30/listener4dbbb40+raw setter4dbbbf0
ported: actual low32 bucket/full64 key, live owner reload, flags1/2/4 and
count0 gates. Emitter u16 count/native56B rows preserve padding/copy alias
order, failure refresh/type/dirty writes; listener raw source reload/basis
order exact. Required lazy component, pool5 and spatial manager providers
explicit. Nativeportable120k/360001 new0 each,48k aliases/39412 allocations/
26731 emitterrefresh/47539 listenerrefresh; combined position4,663,580/0.
Original parents intact; actual Game source/Actor/startup/normalconsumer/
positioned PCM integration remains open. Observer6ac2 sharedaudio4/4PASS47.26s;
actualRelease->Router e33bbe61d sharedaudio4/4PASS47.61s,commands13,088,390/0.


Lazy emitter/listener acquire4dda470/510 ported:actual owner cache8/20/key58,
pool4 allocation128/160, constructor-result/vf1 ownership binding, status1
return, failurevf0+free+clear ordering. Required native constructor/vf/heap
services explicit. Nativeportable60k original direct/registry parents,180001
added0 each;20k cached/12465 created/7535 failed/6426 destroy-free pairs.
Actualacquire->position composition replaces mocked acquire onlynewmode.
Combined position4,843,581/0; position41efc sharedposition/matrix2/2PASS4.39s.
ActualActor/startup/registry/normalconsumer/positionedPCM remainopen.


Actualemitter4defcb0/listener4db7240 construction+listenerVFinit4dbae20
ported,borrowed24B nativeclass roots+suppliedmetadata. Nativeappend/counter
wrap/default fields/signedzero/preservedpadding exact. Listenerinitializer
cachedemitter transform+live scale+two liveowner refreshes;emittervf1 native
status1 leaf. Nativeportable60k/240002 new0 each,44853 registrations/22432
emptyheads/3428 counterwraps;actualconstructor+VF unpatched,zero controlled
answers. Combinedposition5,083,583/0. Acquire2e054 sharedposition/matrix
2/2PASS6.80s. Metadata/heap/refresh/teardown/startup/Actor/normalconsumer/
positionedPCM services remainrequired.


Nativeposition reset4defe90/emitterinner destructor4deff30/listener
4db7710 ported:pool0/4/5+inline suppression/live nested arrays/classunlink
exact;actualprobe/owner reload,sharedchecked ReleaseAudioVoiceContext
(count60/deferred64),conditional160B sizeddelete. Actualmetadata/heap/probe/
startup services required;emitter arraywrapper4df03c0 is checked below.
Nativeportable60k/180001 new0 each,15000 removedprobes/5658 retired/3247
destroyed/9962 Cppdeletes,combinedposition5,263,584/0. Original parents intact.
Ctor e5ca17fc4 Linux/Windows+position/matrix2/2PASS7.62s. Shared command
lifetimes check required after helper factoring;Game/normalconsumer/PCM open.


Object lookup4ddaea0/listener-key query4d692e0/base voice constructor4d8b810/
object growth4ddb760/registration4ddb2d0 ported. Actual registry40 and borrowed
metadata/default56B row/context list required; one private lookup and one
native27-prime selector shared with positioned parent/playing growth.
Original registration, growth, constructors/acquires/VF initializers remain
unpatched in100k nativeportable cases/400001 added checks0 each;6363 object/
5968 node/17443 bucket allocations,16580 registered/3420 failures. Full heap,
class roots/default padding/result/service order exact;combinedposition
5,663,585/0. Complete object destruction remains a required provider; actual
Actor/startup/normal consumer/thread/positionedPCM remain open. Prior teardown
sharedaudio6/6PASS56.77s,commands13,088,390/0.


Complete object4df0340/base4d8b850 teardown ported: native six-field descriptor,
shared12B observer drain, current storage free/clear, ten cached component
vf0/free4/current-slot clears. Required metadata/observer/heap/virtual services
explicit. Nativeportable60k original callers/180001 new0 each,109048 observers/
211090 component frees/13333 lists/5455 aliases. Another100k actualRegister→
unpatched object/base→real positioned component destruction/400001 new0 each,
2037 cleanups/20987 frees,zero controlled destructor/VF answers. Fullheap/
globals/defaultpadding/order exact;combinedposition6,243,587/0. Existing
playing release uses the same narrow drain;registryc3b2e sharedaudio6/6PASS
58.43s. ActualActor/startup/normalconsumer/positionedPCM remainopen.


Object unregister4ddcad0/retained-list sweep4ddc900 ported. Actual node/owner
release order, flag64 clear, zero-only retire/current-ref reread, sentinel−2,
sorted listener keys and live bucket/iterator policy retained. Nativeportable
60k original roots/180001 new0 each,96288 node frees/34607 retirements/16696
destroyed/23242 pool4 frees,positive3278 original emitter and3268 listener
teardowns. Fullheap/classroots/order exact;combinedposition6,423,588/0.
Earlier fixture left emitter VF0 mocked; originalhead restored, production
unchanged and all cases retained. Prior registration cleanup proved450
listeners/zeroemitters, not positive emitter teardown. Fullteardownea89a25af
sharedaudio6/6PASS64.40s; retirement registry/startup/Actor/normalconsumer/PCM
remainrequired.


Retaining object query4ddaef0/active emitter Add4ddb5c0/Grow4ddb8c0/Retire
4ddcb80 ported. Actual24B registry c2ea998 provider required;low32 ADDRESS
Murmur-finalizer/hash-only identity+next70 retained, no Actor IDs substituted.
Shared bucket allocation/reset/restore/zero/free body preserves explicit
object/live-count versus emitter/cached-prime rehash/read order. Nativeportable
60k/180001 new0 each,11381 alloc/10441 frees/17834 found/2166 missing/14770
cleared words;all4rounding/FTZ and actualRetain→originalRevive→Add/Grow exact.
Fullheap/registry/result/order0,combinedposition6,603,589/0. Originalparents
unpatched,heap required;separate mock-revive mutation proof retained. Previous
removal6230a sharedposition/matrix2/2PASS21.00s. Registry startup/Actor/thread/
normalconsumer/positionedPCM remainopen.


Actual unregister4ddcad0/sweep4ddc900→original4d8ba30→4ddcb80 retirement→
original object/base/components composed:another60k nativeportable roots,
240001 added0 each,7006 active-emitter removals/1755 component-word clears/
7006 emitter+10518 listener frees,zero controlled retirement answers.
Fullheap/class/actual24Bregistry/service order exact;combinedposition
6,843,590/0. Earlier controlled-retire cases retained,all native parents
unpatched;heap/startup still required. Active303ff466d sharedposition/matrix
2/2PASS21.00s;actualActor/normalconsumer/thread/positionedPCM remainopen.


Complete emitter deleting wrapper4df03c0 ported:cached array count/reverse128B
inner destruction,16B preheader return,scalar sized128B delete or array LIVE
count*128+16 sizeddelete/uint64wrap. Required class/allocator remain explicit.
40k original nativeportable roots/120001 new0 each;79980 components/10000
scalar+10000 array deletes/2860 empty arrays/3650 live size changes.
Fullheap/class/result/order exact,combinedposition6,963,591/0. Invalid fixture
count3+NULLmetadata corrected onlycallback,all cases retained;failedlogs/core
kept. Actual-retire659255571 sharedposition/matrix2/2PASS23.58s.
ActualActor/consumer/thread/positionedPCM remainopen.


Position update dirty backend4defb10/4d869d0 +find4d7ee20/grow4d80980 ported.
Actual32B c2ea560 list/inline1+pool4 aligned buffers remain borrowed;no startup
keys fabricated. Checked sorted-key helper reused with existing4d692e0.
Intersection sizing/merge/live callback rereads,oldbuffer free+inline suppression,
cached sorted insertion/livecap/count and oldcap+additional wrap exact.
100k original nativeportable roots300001new0 each,plus30k actual positioned
Update→unpatched queues/find/grow90001new0 each;wholeheap/actualglobal32/order
exact. 22936 globalchanges/zero controlledqueue answers;position7,353,593/0.
Requiredheap/registry/Actor/consumer/thread/positionedPCM remainopen.
Prior emitter898c63063 sharedposition/matrix2/2PASS25.96s.


Observer subscription4e1c560/4e1c920/4e1c2d0 cache teardown ported: four24B
array levels/backward cached counts/live pointers,flag-before/after-free
ordering,two40B-row passes/current metadata+unregister,pool0+16 storage
and free-list headffff exact. 40k original nativeportable callers120001
added0 each,151138 pool0/17731 pool16/9937 unregisters/1655 second-pass
observers;wholeheap/provider order0,command13,208,391/0. Fixture-only
raw-array/pointer Store correction retained allcases;failedlogs/core kept.
Required actual observer registry/metadata/heap services remain explicit.
Native subscription matching4e19060/4e18940 and actual producers remain
open;normal consumer/Actor/thread/positionedPCM not claimed.
Dirty0c9149bbd sharedposition/matrix2/2PASS29.25s,position7,353,593/0.


Native4d8a300 observer unregistration leaf ported: borrowed actualreference
+28 pointer array/count30,exact identity/swap-last/no-tail-clear/livecount--,
status1/2;manager argument unused. 100k original nativeportable roots200001
new0 each,38415 found/61585 missing/9731 duplicate lists. Another40k actual
cache lifetime→original unregistration120001new0 each,3499 actual removals/
zero controlled unregister answers. Fullheap/reference/slots/order exact,
commands13,528,393/0;requiredheap+reference creation/metadata remain explicit.
Old40k mock-registry lifetime inputs retained;teardown5cc1676f6 sharedaudio
6/6PASS76.07s. Actor/thread/consumer/positionedPCM remainopen.


Subscription parent4e19060/query4e1a210/erase4e1d0d0/row reset4e1ca80
ported. Borrowed active24/deferred48,actual observer metadata and required
4e18940 lower matching remain explicit. Private sorted-key reader shared
with owned positioned/listener queries(stride8/32);signed32 midpoint,
unsigned64 keys and original missing/slot semantics retained. Cached
reverse bounds/entry pointers,live array/count rereads,conditional32B moves,
defined descriptor aliasing,free-list and before/after-free ordering exact.
Nativeportable100k original roots400001 new0 each plus30k original observer
callers120001 new0 each;overlapping records/same48B scratch+output compose
actual cache/row/unregistration/release. 1926 releases/1446 actual removals,
zero parent/registry answers controlled;property matcher+heap remain required.
Whole heaps/guards/result/order0;commands14,048,395/0. Prior unregistration
623b1d9d6 audio6/6PASS76.05s;metadata/Actor/thread/consumer/positionedPCM open.


Subscription entry4e18940 +uint32-key24B query4e1a0c0/erase4e1d010
and cache4e1c790 ported. Native cache has four24B levels(depth3), reusing
checked destruction;private key reader retains explicit32/64-bit widths.
Live property storage/cached matching pointers/descriptor aliases/row/free-
list and before/after-free ordering match. Nativeportable100k original
roots400001 new0 each,including actual4e19060→unpatched4e18940;19203
required lower-matcher calls/862 actual unregistrations/2361 live post-free
counts. Wholeheap/result/order0,combined14,448,396commands0. Required
4e18d10 matcher+heap remain explicit. Initial raw-array fixture fault and
new depth reuse corrected;failedlogs/core retained. Pre-shutdown passing
outputs recovered after explicit resume. Prior76638d audio6/6PASS77.27s;
Actor/thread/normalconsumer/positionedPCM remainopen.


Subscription property4e18d10/value cache4e1c380 ported. Actual24B
property free-index4/flag6,data8/count10; required lower4e18400 consumes
24B descriptor tail. Three cache levels(depth2) reuse checked destruction;
identical uint32-key queries/erases4e1a010/4e1cfa0 reuse4e1a0c0/4e1d010.
Nativeportable100k query/erase/cache/property/entry/outer roots400001 new0
each;27693 lower calls/2234 actual unregisters/3333 live post-free counts,
wholeheap/result/order0. Original parent chain retained, only lower matcher
and heap controlled. Combined14,848,397commands0;prior94861ec audio6/6
PASS77.10s. Lower byte/context matching, metadata, Actor, thread,
normal consumer and positioned PCM still required.


Typed subscription removal backend4e19060→4e18940→4e18d10→4e18400
→4e18700→4e18210 is composed via RemoveAudioSubscriptionTree. Lower
byte-key24B and uint64-key16B queries/erases reuse the sorted reader;
cache depth1/0 reuse native teardown. Terminal owner row returns BEFORE
key read; keyed removal keeps an empty buffer, all-key removal conditionally
frees it. Actual observer metadata/heap/reference registry required; no
lower-matcher placeholder in this full path. Nativeportable60k original
roots/240001 new0 each,2880 actual unregisters/353 keyed buffers retained,
wholeheap/result/order0. Only heap controlled;combined15,088,398commands0.
First invalid NULL-growth fixture corrected,failedlogs/core retained.
Prior2112cc audio6/6PASS78.66s. Separate event family4e01dd0, registry
creation, Actor, thread, normal consumer and positioned PCM remain open.


Suit switch names now call canonical msm2::CopyBounded30822a0 from
checked common strings bundle972b74d39/862d8cace; private copy removed.
Original3654250 oracle nativeportable20k scenes/400k add-removes/
1,420,001 checks0 each,unchanged inputs/truncation/terminator/untouched tail.
No asset/graph/cloth/common-reader edits. Actual gameplay source binding
and positioned PCM remain open.


Registration cleanup4e06b50/4d8d380/4dac6e0/4e15b10 ported. First matching
reference removed from ordered16B rows; source list removes/defer matches
with live owned range/free-list and post-free count reload. ID drain
rereads actualc2e9cd0 and live data38/count40 for every ID, then clears
count; finalizer writesc0=3 before/98=0 after. Original parents intact,
4da3730 routing/heap required. Nativeportable80k/320001new0 each,whole
state/global/result/order0;combined15,408,399commands0. Priorce8f2399c
sharedaudio8/8PASS83.22s. Actual Actor/registry/thread/normal consumer/
positionedPCM remain open.


Registration routing4da3730(type3 source/type4 event/typed buckets),
event retention4da37c0 and descriptor/reference wrappers4e1b040/4e06e90
ported. Checked retention/ordered16B remove reused. Actual vf0 descriptor,
4e1a420/4e04a10 selection, OS/heap/vf3 remain mandatory. Nativeportable
100k original roots/400001 new0 each includes20k finalizer→original drain
→router chains;12527 last-owner destroys/40061 manager changes/3794
source changes. Original parents intact,wholeheap/global/result/order0;
combined15,808,400commands0. Prior5fe8ce75a sharedaudio6/6PASS85.71s.
Actual registry creation/Actor/thread/normal consumer/positioned PCM open.


Native typed/event descriptor selectors4e1a420/6a0/520 +4e04a10/4890/
4710 ported,40B sorted event branches reuse checked key reader. Real
zero/ff fallback and cache index→40B owner mapping/event context-pointer
slot retained. Native reset padding unspecified, defined descriptor fields
checked separately; whole heap/tree/globals exact. Nativeportable120k
selector roots/360001new0 and30k actual finalizer→original selectors→
reference/registry chains/120001new0 each;17811 owner rows/5409 destroys.
No controlled selector answers. Combined16,288,402commands0;priorf8b
sharedaudio6/6PASS84.41s. Actual metadata/heap/OS/vf3/registry creation/
Actor/thread/normal consumer/positioned PCM remain required.


Event subscription4e031b0/4e03550 ported: borrowed40B branch/16B
terminal rows, live control/default gates, cached signed outer counts/
live storage and live terminal bounds preserved. Native scratch selective
byteff/qword0 resets retain unrelated bytes. Nativeportable100k roots/
300001new0 each,80191 callbacks/6217 shifted/20659 relocated/1613
negative counts;wholeheap/order0. Only actual4e15b10 boundary controlled.
Combined16,588,403commands0;prior9fea sharedaudio6/6PASS84.75s. Higher
event traversal/registry creation/Actor/thread/consumer/PCM still open.


Event parents4e03290/4e03950/4e03720 ported around checked context/
40B queries. Nativeportable60k original roots/180001new0 each,7138
callbacks/2178 storage relocations/2175 late counts/1936 negatives;
whole state/order0,16,768,404commands0. All native lower/query bodies
intact; required4e15b10 only controlled. Prior04cb sharedaudio6/6PASS
87.57s. Outer4e01dd0/registry creation/Actor/thread/consumer/PCM open.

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

## MSM2's hero audio in the GTA host (msm2host/wwise_engine.h, hero_audio.h, conduit.h)

The host runs MSM2's own Wwise 2022.1 from the install inside GTA's process (Spider-Man2.exe mapped by
msm2host/exe_image.h; its export table names the whole AK API) and drives it the way MSM2's game code does. What the
host reads from MSM2 (dev/claude_audio_peter_swing_launch, dev/claude_audio_global; hook spec
data/scratch/claude-audio/audio_dev.spec):

- Engine setup: Sound::Initialize 0x2d2c090's order and values (device IO memory, granularity, buffering, concurrent
  IOs from its live settings c144d48..), the motion sink's state 0x9f6ac20..38, MSM2's initializer-registered audio
  plugins (initializer table indices 30155, 30157-30159, 43890-44207). Low-level IO: MSM2's AkAsyncIOTransferInfo is
  {u64 position, u32 buffer size, u32 requested, buffer +0x10, callback +0x18}; streamed media are assets
  0xE000000000000000 | id. Banks: Events.wwiselookup's bank asset per event, loaded on first use (and for every
  Conduit sound event at start); an event it lacks posts nothing (MSM2's SourcePost has no metadata for it).
- Game objects: listener 0 (main output's default listener), 1 (Wwise Motion output: AddOutput("Wwise_Motion",
  listeners {1}), 0x2d2baf0; the hero's objects add it); the hero's sound source has one object per locator (default:
  the actor's root, objpos within 0.15 m of hero_update's translation; "Spider-Man" objects for named locators).
  Positions go to Wwise with x negated (0x2d40e2d, 0x2d4d02f).
- Listener boom: listener record c0dbe30 + 0x48 i: +0xc boom point A, +0x18 front, +0x24 up, +0x30 camera P; with
  .data c0dbe30 bit 1 the Wwise listener is at P and an emitter e at P + (e - P) |e - A| / |e - P| (0x2d4e1d0), so
  the hero's own sounds sit 0.6-1.6 m in front of the camera (measured). A lies on igLoc_chest -> camera,
  min(max(|P - T| - BoomLength, RangeMin), RangeMax) from the chest (SoundListenerConfig BoomProperties 9, 0.15, 1.2;
  the formula is read from the fields' descriptions, not traced).
- Conduits: Hero_SpiderMan.actor's ConduitComponent Mappings plus the default suit's hero_aud_vanity_spip_default;
  "Unresponded" ends the event's walk in every later Conduit (PlayerSwingStartEvent does not post
  hero_i30_shared_traversal's Wind_Swinging_LP in MSM2). Sound responses' Material sets switch "Material"
  (0xe6640542) on the source before the post (0x29cc9a0); kWWise without a WwiseType is the no-op 0x2d53110.
- Clip events: SoundEvent posts on its TriggerLocator's object (SoundSource 0x2d37b10); FootstepEvent goes through a
  0.2 m ground query at the foot and the Conduits (the suit's FootstepEvent sets FOOTFELL_STRENGTH / FOOTFELL_SPEED
  and posts CHR_SPIP_fs_default_foot_master with the ground's Material); ConduitAnimEvent's Label selects cloth
  (AUD_Fol*) and whoosh responses.
- Parameters: the states' SoundSource parameters (fall: HeroStateJump vf33 0x12dda00; wings: 0x652cd104 /
  0xd28c9b42), CameraHeight (HeroCameraManager_BatchC 0x105a760: source and global), HorizontalSpeed and global
  Speed3D (hero mover manager update 0x10bb960: the mover's horizontal / 3D displacement over min(elapsed, 0.5) s per
  second, reset above 105 m/s; within 0.07 m/s of the recorded values in the air).
- Global state at boot: the non-None states and the settings' parameters of dev/claude_audio_global (hero_audio.cpp
  kStates, kParameters). Emitters get the outdoor aux sends {0xc4aa6cc5, 0xbefa02c9} at 0.5 (the most frequent set).
- Rumble: MSM2's motion sink (NixxesAkMotionSink -> NxInputRumbleSink) publishes peaks to 0x9f6ac18 with bit 63 of
  0x9f6ac28; the host takes them as the sound update 0x2d50e74 does and clamps them as 0x31c12f0.
