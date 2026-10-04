// GTA Enhanced 1.0.1158.13 phSimulator::Update, 0x1080dd0; state layout in docs/re-gta/ragdoll.md.
#pragma once
#include <cstdint>
#include "tse/gta_timer.h"

struct LiftCpu;

namespace tse::physics {

struct SlicePlan {
    uint32_t count;
    float dt;
    uint8_t inhibitSingleSlice;
};
// 1049744..10497e8 and 1049a1b..1049a30: CPhysics' slice selection after its external query.
// gameStep=G2e97274, rawFrameTime=G2e97234, coarse=G44696b7, inhibit=G44696b6,
// setting=[4b9000(G29c8818)+184]. The caller writes count/dt/inhibit back to native state.
SlicePlan physicsSlices(float gameStep, float rawFrameTime, uint8_t coarse, uint8_t setting,
                        uint8_t inhibitSingleSlice);

// Services called by the native update boundary, in native order. All addresses refer to the
// caller's persistent GTA-layout objects. Implementations must run the corresponding translated
// operation; no service is optional. rsp is the callee's return-address slot on the caller's stack.
struct UpdateServices {
    virtual ~UpdateServices() = default;
    virtual void step(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice) = 0; // 1080ae0
    virtual void flushLevel(uint64_t rsp, uint64_t level) = 0; // 1ec8f30
    virtual void postStepPass(uint64_t rsp, uint64_t simulator) = 0; // 107d630, optional native broadphase pass
    virtual void completed(uint64_t rsp, uint64_t context, uint64_t target) = 0; // [simulator+8b0]
};

// Uses the existing recorded-path solver and level flush translations. The world supplies the
// remaining native pass and completion dispatcher, whose objects/callback targets belong to boot.
// Unknown paths retain the translations' explicit failures. This owns no captured state.
struct NativeUpdateServices : UpdateServices {
    explicit NativeUpdateServices(timer::TimerHost& timer) : timer_(timer) {}
    void step(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice) final;
    void flushLevel(uint64_t rsp, uint64_t level) final;
private:
    timer::TimerHost& timer_;
};

// Runs one native update around the solver slice. Retains all writes in the caller's simulator,
// level and globals; does not seed, reset or own them. The world frame supplies dt/lastSlice and
// initialized globals, TLS and stack. This does not replace CPhysics init or the outer world frame.
void simulatorUpdate(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice, UpdateServices& services);

// CPhysics simulator slice1049a80, between entity ProcessPhysics and post-simulation write-back.
// Completion flags/global queries are evaluated by the translated boundary, not by these services.
struct SliceServices {
    virtual ~SliceServices() = default;
    virtual void update(uint64_t rsp, uint64_t target, uint64_t simulator, float dt, uint8_t final) = 0;
    virtual void afterUpdate(uint64_t rsp) = 0; // 104acd0
    virtual void fragments(uint64_t rsp, uint64_t manager, float dt) = 0; // 1003f60
    virtual void finishSimulator(uint64_t rsp, uint64_t simulator, float dt) = 0; // 1079b90
    virtual void optionalPass(uint64_t rsp) = 0; // 13bf4f0, tail call
};
void simulationSlice(uint64_t rsp, float dt, uint32_t slice, SliceServices& services);

// Simulator completion1828060, reached via callback33e80 in the saved ragdoll states.
// Prunes stale level handles and sorts/groups pending explosion-wave records in persistent globals.
// Writer1827650 is the wave callback, not an ordinary contact callback (EXP_TAG_GRENADE at1895ae8).
// Group reactions and event-manager ownership remain mandatory native services. batch is the
// native temporary array header; its storage is valid only during this call.
struct CompletionServices {
    virtual ~CompletionServices() = default;
    virtual void processGroup(uint64_t rsp, uint64_t object, uint64_t records, uint32_t count,
                              uint64_t batch) = 0; // 1828490
    virtual void submit(uint64_t rsp, uint64_t manager, uint64_t batch) = 0; // 1053e30
    virtual void release(uint64_t rsp, uint64_t batch) = 0; // e8710
};
void collisionCompletion(uint64_t rsp, CompletionServices& services);

struct FrameServices {
    virtual ~FrameServices() = default;
    // Defined native inputs only; scalar XMM slots are raw float bits. Returns RAX. All calls
    // are required, including TLS static initialization and the final140e760 tail call.
    virtual uint64_t call(uint64_t rsp, uint64_t target, uint64_t rcx = 0, uint64_t rdx = 0,
                          uint64_t r8 = 0, uint32_t xmm0 = 0, uint32_t xmm1 = 0,
                          uint32_t xmm2 = 0) = 0;
};
// Complete CPhysics1049720 frame ordering. teb is the caller's actual GTA-layout thread state.
// Entity1047ef0, simulator1049a80 and write-back1049b30 run once per selected slice, with
// native level flags and live globals. Requires initialized world/physics objects, not a snapshot.
void physicsFrame(uint64_t rsp, uint64_t teb, FrameServices& services);

// CPhysics entity passes1047ef0 (XMM0 dt,EDX slice) and1049b30 (ECX slice,XMM1 dt).
// Full register/stack context is retained because virtual entity calls return native status enums
// and write temporary lists. The caller binds TrafficServiceScope for every required callee.
// teb is the actual guest thread state; no state initialization, worker substitute or body selection.
void entityPhysics(LiftCpu& cpu, uint64_t teb);
void entityWriteback(LiftCpu& cpu, uint64_t teb);
// Existing pre/write-back passes plus10485c0 classifier,1079b40 callback-list and
//1034b90 accumulated impact-clear. Preserves the complete native register result.
void runEntityPhysics(LiftCpu& cpu, uint64_t target, uint64_t teb);
// Slice boundaries104acd0/1079b90/1003f60/13bf4f0 and their already-audited small
// state writers1074260/1ef7b50 and contact response104af80. The fifth response argument
// (instance B) is at entry RSP+0x28; required virtual reactions/geometry/queue services
// retain full CPU and stack. Remaining services, including13bd360, are mandatory.
// 1827650 is the explosion-wave instance callback: RCX is the wave, and the actual hit
// instance is the fifth argument at entryRSP+28. Native1827580 appends eligible wave/
// instance pairs to47ca660/47cb660 using installed explosion metadata. It does not
// replace ordinary contact response. Owner/reference/event/damage services and live
// level collision masks remain mandatory; the queue persists until1828060 consumes it.
// 1827c80/1827ad0 append actual linked/array vehicle passengers, retaining capacity,
// owner health/metadata gates and native vehicle policies. Instance vfs stay required;
// existing runSimulatorPhysics1b849c0 reads an initialized CPed+1430 pointer.
//1071d60 transforms a point through both actual instance matrices;1071e10 computes
// relative velocity from actual body/instance state. The solver imports this same
// velocity body; articulated/virtual velocity queries remain mandatory services.
//104bc10 updates the caller's native contact packet and dispatches eligible owner
// callbacks;104c0b0/104bf30 retain native eligibility/material-table thresholds.
// 1dbeee0 retains32 owner-reference history slots/free-list/bitmap/native timestamp;
// its33e90 reference tail remains a required service on the same caller return slot.
// 1dc1f50 consumes the native packet in RDX and manifold in R8, with R9B and
// entry RSP+0x28 reaction flags. Keeps persistent native records and their clocks;
// owner, damage/event reactions and special tails remain mandatory.
// 1dbecb0 searches300 retained B0 records using the bitmap+50;1dbefc0 allocates
// from the native CEC0/CEC2 free list (sentinel300). Both return the actual record
// in RAX; output indices are zero-based. Initialize via native1db8850, not here.
// 1dbed40/1dbedb0 retain a separate32-slot model-contact history at D768,
// including native reference/timestamp and free-list state. Model properties,
// resource release and smoothing initialization remain required boot services.
// 1dc1eb0 updates contact record A5 bit10/returns AL from actual owner types.
// 1dc1de0 similarly handles A5 bit8;98c610 reads the owner's actual model hash
// through initialized object+6d8/child+20/model+18 (null child returns EAX0).
// 1dc3c60 removes both actual owner references in native order through33580.
// 1dbddb0 classifies actual owner types/model categories;1dbce10 selects
// child properties with native fallback. Fragment-instance/child-bit queries,
// initialized resource arrays and the registry remain required native services.
// 1dc33a0 retains record category scaling/flags/material selection on actual owners.
// It requires both native owner references: the original dereferences them before its late null test.
// 1dbe8f0 writes native severity/curve outputs through R9 and entryRSP+28 pointers,
// preserving the original scalar/log approximation and entryRSP+30 curve-choice flag.
// 97f9f0 reads actual owner+558 nullable component/+188 bit0. Curve/resource services are required.
// 1dbe4f0 selects actual reaction owners/components before optional volume queries.
// Its966a80 predicate retains native global override/tail inputs; entity/component,
// player/camera query and actual434a958 registry context remain required services.
// 1dbc870 retains native type-specific reaction source allocation/initialization/virtual tails;
// 1dc1d10 binds actual material entries and preserves absent-resource no-write fields.
// Native pool/entity/registry/handle services remain mandatory; no source body is fabricated.
// 1dbfa30 retains native two-owner contact reactions, material limits, history and event payloads.
// Initialized material state and remaining FX/threshold/virtual services are required.
// 1dc3bc0/1dc3c10 preserve native vehicle/material60/6c limits for the caller XMM2 input.
// a31cf0 writes actual G2e97268 clock to source+4c;97e250 returns the native unsigned cooldown query.
// 1dbdec0 retains native per-side material severity/limit outputs through R9 and entryRSP+28/+30.
// The opposite owner must exist; material/curve/metadata/ped-tail services remain mandatory.
// 1dc2d40 retains ten24B timestamped receiver references using actual instance/level slot generations.
// The initialized level generation table, registered-reference and spatial query services are required.
// 1dc2ff0 retains native motion-event cooldown and192xD0 deferred records; source/event services required.
// It uses actual initialized event queue/reference state and the canonical UCRT config-copy helper.
// 20e8370/20e84a0 retain contact source creation/deferred metadata calls; real registries required.
// 20e84f0 retains256xC0 queued source records and config/reference lifetime; source services required.
// Creation output slot must exist even on native early-rejection paths; null output is illegal.
// 1dbbff0 reclaims contact slots and advances model/owner histories; source/FX/math services required.
void runSlicePhysics(LiftCpu& cpu, uint64_t target, uint64_t teb);

// Reuse boot's canonical1db8850 constructor, retaining the full caller CPU/stack.
// RCX supplies caller-owned16-byte-aligned storage through10a10; its lifetime
// must cover every contact/FX callback. The actual TLS block must be initialized:
// +638 is the native guard and +7c0 selects cold clearing or warm preservation.
// This neither allocates a substitute manager nor supplies TLS/resource services.
void initializeContactManager(LiftCpu& cpu, uint64_t teb);

// 1db9580 resets the constructed contact manager's300-slot pool and resolves its
// native material/event resources. RCX is an actual1db8850-constructed manager;
// its configuration fields extend through109e0. All helpers/registry queries are
// mandatory TrafficServiceScope calls; existing boot translations own those bodies.
// Retains caller storage, globals, actual thread state and native entry stack.
void configureContactManager(LiftCpu& cpu, uint64_t teb);

// Native1db9290 releases all seven owner/reference tables and optional source+20,
// then calls the actual base destructor20e7a30. RCX remains constructed caller
// storage; no storage allocation/free occurs here. Bind mandatory fullCPU
// registry/source/base services through TrafficServiceScope until return.
void destroyContactManager(LiftCpu& cpu, uint64_t teb);
// CRT1db94b0 selects the actual embedded499e3e0 manager, preserving entry stack.
void destroyGlobalContactManager(LiftCpu& cpu, uint64_t teb);


} // namespace tse::physics
