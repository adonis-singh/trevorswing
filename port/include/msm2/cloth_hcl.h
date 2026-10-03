// MSM2's Havok Cloth runtime (hcl, SDK 2020.2): Spider-Man2.exe's own functions, lifted by re/cloth/lift.sh over
// cloth_oracle's executed-instruction traces of all 21 cloth suits (port/cloth/hcl.inc). They work on the exe's
// object layouts: the cloth data a msm2::havok::Tagfile loads (vtables at address(VtableRva(type))), the
// instances, the hclWorld, Insomniac's transform set and instantiation util. A path no trace executed aborts.
#pragma once
#include <cstdint>
#include <vector>

namespace msm2::hcl {

// Owned program constants and vtable slots, addressed by their original RVAs. Code slots hold symbolic RVAs
// for the translated dispatch switches; no executable or executable-data image is loaded.
uint64_t address(uint64_t rva);

// RVAs of the exe functions behind each call, for the oracle.
// hclWorld::hclWorld(world 0x130 bytes, cinfo {u8 ?, u8 ?}); PhysicsSystem 0x2bfd820 passes {1, 1}.
// Owned hcl heap allocations, excluding shared TLS/lifo and the caller's world storage.
size_t liveAllocations();
void removeRecord(void* system, uint32_t handle);                                //0x2bdf800
void worldDtor(void* world);                                                     //0x454c1c0
void worldCtor(void* world, const void* cinfo);                                    // 0x454bf50
// Insomniac's cloth setup of a model instance (the handle's; the host's lookup returns modelInstance): a record
// (pool index 0) from its config (+0xd0), and per cloth data of container (the model's root container's
// hclClothContainer, model +0x150) an instance placed at the root, its transform set (shared by consecutive datas with
// the same set name), its IgWindAction and its Sim and Skin states, added to the world (system +0x277d8) inactive;
// then, with model instance +0x88 bit 60, each sim instance placed at the root joint (hash 0xb11bab9).
void setup(void* system, uint32_t handle, void* modelInstance, void* container);  // 0x2bdc220
// Insomniac's cloth system frame 0x2bdec70 with frame time dt (.data 0x9f574a8, time scale 0x9f574b0 1): the pending
// records (0x2be2290), the pre-step 0x2be1250 (per active record: the root, model instance +0 matrix with scale
// removed, each instance's origin, the fill 0x2be2560 of the transform sets from the joints, a teleport when the root
// moved further than record +0x90, squared), the gravity 0x2be1700 (the records of the bitset at system +0x27830:
// record +0xa4 in the space of joint hash +0xb0, then the record's root), the instances' activation (0x2bdfea0) and
// hclWorld::step over max(dt, 1/60) with its tasks; returns the tasks run. Record (0xe0 bytes): +0 root, +0x40
// previous root, +0xb4 instance count, +0xb6 active count, +0xbb flags, +0xd0 instances (0x18 apart, the instance
// first). Model instance: +0 world matrix, +0x80 model, +0x94 and +0x98 0xffff, +0xd8 joint matrices. Model: +0xc0
// section 0x811902D7 (u16 list A at +0x10, count +0x3c; list at +0x18, count +0x3e), +0x138 skeleton (u16 +2 joint
// count, +8 +0x10 +0x18 +0x20 sections 0x15DF9D3B 0xEE31971C 0xDCC88A19 0x2C2CA205), +0x150 the root container,
// +0x168 joint remap 0x5A39FAB7.
size_t frame(void* system, void* modelInstance, float dt);                         // 0x2bdec70
// After the frame's tasks: the state switches of the instances in list A, then each cloth transform back into its
// joint's matrix in model space (keeping the joint's row lengths).
void postStep(void* system, void* modelInstance);                                  // 0x2be1920
void worldGravity(void* record, const void* source);                               // 0x2bdf700

}  // namespace msm2::hcl
