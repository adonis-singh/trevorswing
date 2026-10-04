// GTA Enhanced world-process boundary 0xc4fde0, invoked by gameSkeleton update mode 2.
#pragma once
#include <cstdint>

struct LiftCpu;

namespace tse::traffic {

struct WorldServices {
    virtual ~WorldServices() = default;
    // Run the translated system at target (a live code pointer). Arguments are the defined integer inputs;
    // unused volatile registers are not inputs. Every call is mandatory, including unknown virtual targets.
    // rsp points to the native return slot; the final 135ec40 call is a tail call on the original rsp.
    virtual void call(uint64_t rsp, uint64_t target, uint64_t rcx = 0, uint64_t rdx = 0, uint64_t r8 = 0) = 0;
};

// Uses caller-owned globals, rereading gates after callbacks. The c50bf0 control pass includes entity control,
// AI drains and physics slices; supplying only a simulator step is insufficient. No captured state is loaded.
void WorldProcess(uint64_t rsp, WorldServices& services);

struct ControlServices {
    virtual ~ControlServices() = default;
    // Native c50bf0 callees: defined integer inputs and the raw scalar XMM0 input (15de6b0).
    // Returns RAX. Registered-reference, query and entity callbacks may write the native stack buffers.
    virtual uint64_t call(uint64_t rsp, uint64_t target, uint64_t rcx = 0, uint64_t rdx = 0,
                          uint64_t r8 = 0, uint64_t r9 = 0, uint32_t xmm0 = 0) = 0;
};

// Entity control, deferred AI, physics slices and post-physics bookkeeping in native order (0xc50bf0).
// Requires at least 0x1720 bytes below rsp plus the callees' stack needs; buffers retain native addresses.
void WorldControl(uint64_t rsp, ControlServices& services);

// c7fa50: paused-world entity pass and optional phase2 zero-dt physics; preserves104ac00 tail slot.
void PausedWorldControl(uint64_t rsp, ControlServices& services);

// d8cc60 CPopCycle frame: live budget/counters, position selection and change notification. Its six
// query/streaming/cycle callees remain mandatory; requires native stack space and boot-created state.
void PopulationCycleUpdate(uint64_t rsp, ControlServices& services);

// fed200/fed280: clear the32 callback slots or register RDX at popcount(uint32(RCX)-1).
// Full register file preserves the native XMM0 clear and RAX/RCX outputs; zero mask writes slot32.
void InitializeEntityCallbacks(LiftCpu& cpu);
void RegisterEntityCallback(LiftCpu& cpu);

// d8d160: native2000ms counter435290c from the live encoded CPed pool434a928.
// Requires the initialized pool; cached calls retain its native clock/return/register behavior.
void PopulationPedCount(LiftCpu& cpu);

// d8cd20: live zone/density/quality spawn budgets4352900..08. Existing interpolation/getter,
// model/player queries and sqrt import require TrafficServiceScope; no resident state is initialized.
void PopulationTuning(LiftCpu& cpu);

// 1332470: indexed flags at [[RCX+d0]]+uint32(EDX)*70+4c in the live population-entry table.
void PopulationEntryFlags(LiftCpu& cpu);

// All12 native c7f entity registry callbacks registered by CGameWorld c4f210. Domain/reference
// calls and virtual queries/tails require TrafficServiceScope with actual entity/context/stack inputs.
void WorldEntityCallback(LiftCpu& cpu,uint64_t target);

// c4f210: native CGameWorld mode initialization and callback registration. Allocation, list
// construction/attachment and existing fed200/fed280 require fullCPU services on the caller stack.
void InitializeWorld(LiftCpu& cpu);

// d8cb20 initializes population resources from the authored typeB/default descriptor and retained model list.
// Parser/reset/model services and the live registry are required; no resource table is initialized here.
void InitializePopulationResource(LiftCpu& cpu);

// d90100 reallocates/clears retained population model flags and resolves authored b98b07d0 indices.
// Native heap services and constructed32B model records remain mandatory.
void ResetPopulationModelFlags(LiftCpu& cpu);

// 9398e0 builds the native resource path and parses into the retained request descriptor.
// Existing102020/938dc0 parser services and actual streams remain required.
void ParsePopulationResource(LiftCpu& cpu);

// 939940 initializes the caller-owned parser context from actual TLS638/7c0.
// Native TLS initialization and1bb0 thread service remain mandatory.
void CreatePopulationParserContext(LiftCpu& cpu);

// d8c030 merges authored model resources into the retained three-list bank.
// Existing ac68a0 lookup/d8bf00 reset, heap and resource lifetime services remain required.
void ApplyPopulationModelResource(LiftCpu& cpu);

// d902b0 retains the native model-ID cache, applies its resource even for duplicate IDs,
// then resets model flags. Getter/table, heap, resource application and flag services are required.
void CachePopulationModelResource(LiftCpu& cpu);

// d8b2e0 parses authored POP_SCHEDULE data; six native record helpers retain their own lifetimes.
// d90520 parses the authored zone overrides; d905e0 applies them to live zones and schedule indices.
// File/token/integer/hash and heap services, plus constructed model banks, remain mandatory.
void PopulationSchedule(LiftCpu& cpu,uint64_t target);

// Actual5906b63 continuation selected by d8c8c0 guards, not a replacement startup entry.
// Mode/resource/schedule/zone order and live file-list rereads; guard/platform services stay required.
void PopulationCyclePhase(LiftCpu& cpu);

// Actual1a6db12 continuation consumes d90a30's prior outer frame at nativeRSP-0x48.
// Restores XMM6/RBX/RDI/RSI and returns at suppliedRSP+0x48; guarded root stays required.
void PopulationZonePhase(LiftCpu& cpu);

// Native d90c50 groups live zone56B records by type, averaging signed20B bounds and radius.
// Actual zone/bounds arrays and count remain caller-created; sqrt import stays mandatory.
void PopulationZoneBounds(LiftCpu& cpu);

// dadfa0 grows32B resource records; dae240 copies their nested16B references;
// d8a890 releases the three-list bank. Native heap and virtual clone/release are mandatory.
void PopulationResourceList(LiftCpu& cpu,uint64_t target);

// Native region/reaction wrappers787030/c1f7a0/15c6d30/e153e0, plus the existing traced791610
// selector. Live region tables/pools and reaction callees are required; unseen selector paths stop.
// c6fd40/c67000 resolve/build native entity resource handles; encoded pools and handle services remain required.
// 93b6e0 reads the constructed resource registry's three native chained hash tables and active slots.
// c10830 resolves authored model keys through the native unsigned tree into A8 descriptor records.
// 1109390 queries the native embedded type5 component, retaining both required model-vf78 calls.
// 20e7a30 tears down an actual registered GameObject: deferred queue/capacity scan,
// both native handles, base vtable and protected stack writes; registry/audio services required.
// a84250 removes its registered source links/slot and native pool references; lock services required.
// a9c120 atomically releases a live native handle count. Both use actual caller-owned managers/pools.
// a87520 activates constructed registry storage, initializes cold free lists and publishes3fa3278.
// Actual metadata a87810/update a839b0/a83ae0 services and the20B stack descriptor at RSP+28 are required.
// Canonical boot a834c0/a84190 constructor/registration remain the producers for their existing stages.
// a839b0 updates live registered owners, preserving filter gates and active-counter transitions;
// a83ae0 retires inactive reference objects and updates their source lists with the native clock descriptor.
// Actual source-list a83720/a83d40, owner/reference virtual calls and lock services remain mandatory.
// a83720 drains a native owner's source chain, preserving retained links and pooled reference releases;
// a83d40 processes that chain using RDX owner-row/R8d tick/R9 16B descriptor, returning freed node IDs to D018.
// Actual4f1c920 banks/4f1c8f8 source stride/4f1c8fc record stride, source owners and initialized locks are required.
// Lower source entries1fabd50/1fac130/1f9ce90/1fabc80 retain native owner refs/pose/parent chain/ring flags.
// Ring3fa37c0 must be initialized0..3; pose settera9c290 reuses canonical boot through required fullCPU services.
// Record refresha9c140 uses RCX record with nullable +198 aligned reference pose.
// Packeta9be90 uses RCX record, EDX tick, R8 four-u32 ring descriptor with valid indices0..3;
// caller supplies live3fa37bc/3fa37b9/controller3f89650 and3fa02a4 timestep inputs.
// Existing12c880 clock/12c870 wait and actual owner/resource virtual providers remain mandatory.
// Bank producer1fab540 uses ECX source size, EDX source count, R8D record size, R9D record count,
// stack+28 bank count/+30 reserved count. a9a910 uses RCX header, EDX source size, R8D source count,
// R9D record size, stack+28 record count/+30 bank count/+38 reserved count. Counts/divisors/backing must be valid.
// It produces native aligned strides, bank pointers/free lists and locks via required allocator/18a0/12c140/CRT services.
// Startup a76ed0/20e7970 allocate60/600 backing via required18a0 and clear their native global tables/counts.
// They publish3f9e9c0/4f33f10; actual stable backing and existing native CRT services must outlive consumers.
// No metadata/pool input is synthesized.
void WorldEntityHelper(LiftCpu& cpu,uint64_t target);

// Native entity vf78 getters4831d0/f33740/1b849c0 from installed c1ea70 vtables (e.g.26cf240).
// Existing canonical population bodies read live model fields; no model pointer/table is constructed.
void EntityModelInfo(LiftCpu& cpu,uint64_t target);

// Native975500 queries/requests the component's physical resource; creation/physics services are required.
void WorldComponentResource(LiftCpu& cpu);

// Existing traced791610 selector; actual encoded model/entity pools are caller-owned.
void EntityRegionIndex(LiftCpu& cpu);

// Existing c1ea30 virtual entity-component lookup/query, retaining native CALL/tail stack and outputs.
// Live entity/component vtables are required; absent/disabled components return native zero.
// Active type5 creation and unrecorded creation-query branches stop explicitly.
void WorldComponentQuery(LiftCpu& cpu);

// Native9412e0 world-list object construction,940940 retained-node replacement and1597e0 manager
// reset,93e670 reference-store construction and159880 retained storage allocation. Pool/coalescing/
// allocation/list services and live storage are required.15a180 compacts64B storage,159a90
// reinserts/joins/grows free ranges;15d270 inserts retained8B cells. Encoded managers and headers
// are never initialized here. dae3e0/dae510 grow native56B/20B population-zone record arrays,
// preserving unwritten fields and requiring actual heap allocation/free services.
void WorldList(LiftCpu& cpu,uint64_t target);

// fed690/fed6e0: update registered entities whose flags match mask. The callback table and registry are live
// boot-owned globals. TLS590 bit0 enables native deferred removals; needs a further0x30c0 bytes of stack there.
void UpdateEntities(uint64_t rsp, uint32_t mask, uint64_t context, ControlServices& services);

// f03510: wait for the vehicle-population job, consume its results and enqueue the next work descriptor.
// Worker wait, result application and enqueue remain mandatory services, including on an inline job host.
void PopulationPost(uint64_t rsp, ControlServices& services);

// f03640: apply population results from the live vehicle pool/bitmap. Uses native intelligence and velocity
// callbacks; caller owns result storage439d960 and its capacity. No held vehicle/pool snapshot is loaded.
void PopulationResults(uint64_t rsp, ControlServices& services);

}  // namespace tse::traffic
