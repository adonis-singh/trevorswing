// MSM2's Havok Cloth runtime (hcl, SDK 2020.2): Spider-Man2.exe's own functions, lifted by re/cloth/lift.sh over
// cloth_oracle's executed-instruction traces of all 21 cloth suits (port/cloth/hcl.inc). They work on the exe's
// object layouts: the cloth data a msm2::havok::Tagfile loads (vtables at imageAddr(VtableRva(type))), the
// instances, the hclWorld, Insomniac's transform set and instantiation util. A path no trace executed aborts.
#pragma once
#include <cstdint>
#include <vector>

namespace msm2::hcl {

// The image the lifted code finds the exe's .rdata and .data at: Spider-Man2.exe's sections at base, relocated to
// it (vtable slots are code pointers base + RVA). Set once, before any other call.
void setImage(uint64_t base);
uint64_t imageAddr(uint64_t rva);

// RVAs of the exe functions behind each call, for the oracle.
// hclWorld::hclWorld(world 0x130 bytes, cinfo {u8 ?, u8 ?}); PhysicsSystem 0x2bfd820 passes {1, 1}.
void worldCtor(void* world, const void* cinfo);                                    // 0x454bf50
void setupDefaults(void* setup);                                                    // 0x45520f0
void* createInstance(void* clothData, const void* setup);                           // 0x4552570
void bindTransformSet(void* instance, uint32_t index, void* transformSet);          // 0x4555000
void instantiate(void* util);                                                       // 0x454b1d0
void addInstance(void* world, void* instance);                                      // 0x454d750
void setActive(void* instance, bool on);                                            // 0x4554670
// The step memory hclWorld::step needs for threads (out: shared flag, size), over the instances array (+0x18).
void stepMemory(void* world, uint32_t threads, uint8_t* shared, uint32_t* size, void* instances);  // 0x454ca20
// Insomniac's per-frame fill of a cloth record's transform sets from its model instance's joints (0x2be2560): each
// transform k = the matrix of joint remap[k] times root, rows normalized, translation relative to the instance's
// origin, then their inverse transposes. Record +0xb4 instance count, +0xd0 instances (0x18 apart, the instance
// first); model instance +0x80 the model, +0x94 0xffff, +0xd8 joint matrices; model +0x138 the skeleton (u16 +2 joint
// count), +0xc0 a block with the u16 transform list at +0x18 and its count at +0x3e, +0x168 the cloth joint remap
// (model section 0x5A39FAB7). Instances sharing a set are consecutive.
void fillTransforms(void* record, void* modelInstance, const float* root);        // 0x2be2560
// hclWorld::step: assigns the memory and adds the frame's hkTasks (taken by the next runTasks).
void worldStep(void* world, uint32_t threads, float dt, void* memory);             // 0x454e660
// Processes the tasks the last worldStep added, Post tasks last, and releases them; returns how many ran.
size_t runTasks();
void removeReference(void* object);                                                 // 0x4781730

}  // namespace msm2::hcl
