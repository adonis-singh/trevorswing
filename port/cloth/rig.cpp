#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>

#include "msm2/cloth.h"
#include "msm2/cloth_hcl.h"
#include "msm2/bitmap.h"

namespace msm2::cloth {
namespace {

constexpr uint32_t kClothSection = 0xEFD92E68, kClothRemapSection = 0x5A39FAB7, kModelListsSection = 0x811902D7,
                   kSkeletonSection = 0x90CDB60C, kSkeletonJointsSection = 0x15DF9D3B,
                   kSkeletonHashesSection = 0xEE31971C, kLocalBindSection = 0xDCC88A19,
                   kInverseBindSection = 0x2C2CA205, kMeshesSection = 0x06EB7EFC, kLooksSection = 0x4CCEA4AD;
// system +0x1ea80 the record pool (0xe0 bytes each), +0x277d8 the hclWorld; bitsets of the records (0x28 bytes: +0x10
// the words, a set bit k is word k / 64 bit 63 - k % 64, +8 and +0 the words above, a bit per full word below; +0x18
// the bit capacity, +0x1c the count set, +0x20 the highest set, +0x24 the most ever set; 0x312b110 sets, 0x312af80
// sets the first clear, 0x312b1a0 lists): +0x277e0 the pool's used records, +0x27808 those to deactivate, +0x27830
// those with their own gravity, +0x27858 those to create
constexpr size_t kSystemBytes = 0x27890, kRecordPool = 0x1ea80, kWorld = 0x277d8, kGravityRecords = 0x27830;
constexpr size_t kBitsets[4] = {0x277e0, 0x27808, kGravityRecords, 0x27858};
// The hero's model instance +0x88 flags (dev/cloth-arachknight1); the setup reads bit 60, place the sim instances at
// the root joint.
constexpr uint64_t kHeroModelFlags = 0x1000200390400000;
// The hero's cloth gravity: -9.8 m/s^2 along the root joint's -Y (hash 0xb11bab9), set through 0x2bdf650 (record +0xa4,
// +0xb0, flag 2) by HeroClothGravityManager; constant over the 3395 frames of dev/cloth-arachknight1.
constexpr float kHeroGravity[3] = {-0.f, -9.8f, -0.f};
constexpr uint32_t kRootJointHash = 0xb11bab9;

void put(uint8_t* at, const void* p) { std::memcpy(at, &p, 8); }
void* alloc(size_t bytes) { return ::operator new(bytes, std::align_val_t(16)); }
[[noreturn]] void fail(const char* what, size_t a, size_t b) {
  std::fprintf(stderr, "msm2::cloth: %s (%zu vs %zu)\n", what, a, b);
  std::abort();
}

}  // namespace

Calls lifted() {
  return {hcl::worldCtor, hcl::setup, hcl::frame, hcl::postStep, havok::ClothFinishLoaded, hcl::address, hcl::worldGravity, hcl::removeRecord, hcl::worldDtor};
}

Rig::Rig(const Calls& calls, const assets::Dat1& model, float* joints, size_t joints_count, const float root[16],
         const Config& config)
    : calls_(calls), tag_(model.Section(kClothSection)) {
  tag_.setVtables([&](const std::string& t) { return calls_.address(havok::VtableRva(t)); });
  tag_.finishLoaded(calls_.finishLoaded);
  world_ = static_cast<uint8_t*>(alloc(0x130));
  const uint8_t cinfo[8] = {1, 1};
  calls_.worldCtor(world_, cinfo);

  const std::span<const uint8_t> remap = model.Section(kClothRemapSection);
  remap_.assign(remap.begin(), remap.end());
  system_.assign(kSystemBytes, 0);
  put(system_.data() + kRecordPool, record_);
  put(system_.data() + kWorld, world_);
  for (int k = 0; k < 4; k++) bitmap::Init(system_.data() + kBitsets[k], 64, bitsetWords_[k]);
  std::memcpy(minst_, root, 0x40);
  std::memcpy(minst_ + 0x88, &kHeroModelFlags, 8);
  *reinterpret_cast<uint16_t*>(minst_ + 0x94) = 0xffff;
  *reinterpret_cast<uint16_t*>(minst_ + 0x98) = 0xffff;
  std::memcpy(config_, &config, sizeof config_);
  put(minst_ + 0xd0, config_);
  put(minst_ + 0xd8, joints);
  put(minst_ + 0x80, model_);
  // model +0x52 the mesh count and +0x90 the meshes (0x40 each), +0xc0 their lists (0x50 each, the section offsets
  // at +0 .. +0x30 become pointers), +0x54 the look count and +0xc8 the looks ({u16* meshes, u16 count, u64 hash}
  // 0x18 apart after the count byte, the meshes an offset from the first look), as the model loader 0x2afe8b0 has
  // them; a model instance shows a look's meshes (0x2b16da0)
  const std::span<const uint8_t> meshes = model.Section(kMeshesSection), lists = model.Section(kModelListsSection),
                                 looks = model.Section(kLooksSection);
  meshes_.assign(meshes.begin(), meshes.end());
  lists_.assign(lists.begin(), lists.end());
  looks_.assign(looks.begin(), looks.end());
  const uint16_t meshCount = uint16_t(meshes_.size() / 0x40);
  for (uint16_t m = 0; m < meshCount; m++)
    for (int k = 0; k < 7; k++) reinterpret_cast<uint64_t*>(lists_.data() + 0x50 * m)[k] += uint64_t(lists_.data());
  for (uint8_t k = 0; k < looks_[0]; k++) {
    uint8_t* look = looks_.data() + 1 + 0x18 * k;
    put(look, looks_.data() + 1 + *reinterpret_cast<uint64_t*>(look));
  }
  *reinterpret_cast<uint16_t*>(model_ + 0x52) = meshCount;
  put(model_ + 0x90, meshes_.data());
  put(model_ + 0xc0, lists_.data());
  model_[0x54] = looks_[0];
  put(model_ + 0xc8, looks_.data() + 1);
  put(model_ + 0x138, skeleton_);
  uint8_t* container = tag_.object("hclClothContainer");
  put(model_ + 0x150, container);
  put(model_ + 0x168, remap_.data());
  std::memcpy(skeleton_, model.Section(kSkeletonSection).data(), 8);
  const uint16_t skeletonJoints = *reinterpret_cast<uint16_t*>(skeleton_ + 2);
  if (skeletonJoints != joints_count) fail("skeleton joints vs joint matrices", skeletonJoints, joints_count);
  // skeleton +8, +0x10, +0x18, +0x20: sections, as 0x2afef60 builds it
  const uint32_t skeletonSections[4] = {kSkeletonJointsSection, kSkeletonHashesSection, kLocalBindSection,
                                        kInverseBindSection};
  for (int k = 0; k < 4; k++) {
    const std::span<const uint8_t> sec = model.Section(skeletonSections[k]);
    skeletonSections_[k].assign(sec.begin(), sec.end());
    put(skeleton_ + 8 + 8 * k, skeletonSections_[k].data());
  }

  calls_.setup(system_.data(), 0, minst_, container);
  setGravity({kHeroGravity[0], kHeroGravity[1], kHeroGravity[2]}, kRootJointHash);
  // record +0xd0: the instances, 0x18 apart (instance, IgWindAction, Sim state, Skin state); instance +0x30: its
  // transform sets
  const uint8_t* entries = *reinterpret_cast<uint8_t* const*>(record_ + 0xd0);
  size_t transforms = 0;
  for (uint16_t i = 0; i < *reinterpret_cast<uint16_t*>(record_ + 0xb4); i++) {
    uint8_t* inst = *reinterpret_cast<uint8_t* const*>(entries + 0x18 * i);
    uint8_t* set = **reinterpret_cast<uint8_t***>(inst + 0x30);
    insts_.push_back(inst);
    if (sets_.empty() || sets_.back() != set) {
      sets_.push_back(set);
      transforms += *reinterpret_cast<uint32_t*>(set + 0x20);
    }
  }
  // remap header: u16 offset of the joint indices in 16-byte units, u16 their count (all sets back to back)
  const uint16_t remapCount = reinterpret_cast<const uint16_t*>(remap_.data())[1];
  if (remapCount != transforms) fail("remap joints vs transforms", remapCount, transforms);
}

Rig::~Rig() {
  if (framePending_) finishFrame();
  // PhysicsSystem2bdf800 drops world references before record buffers/tagfile data go away.
  calls_.removeRecord(system_.data(), 0);
  calls_.worldDtor(world_);
  ::operator delete(world_, std::align_val_t(16));
}

size_t Rig::step(const float root[16], float dt) {
  const size_t tasks = beginFrame(root, dt);
  finishFrame();
  return tasks;
}

size_t Rig::beginFrame(const float root[16], float dt) {
  if (framePending_) fail("frame already pending", 1, 0);
  std::memcpy(minst_, root, 0x40);
  const size_t tasks = calls_.frame(system_.data(), minst_, dt);
  framePending_ = true;
  return tasks;
}

void Rig::finishFrame() {
  if (!framePending_) fail("frame not pending", 0, 1);
  calls_.postStep(system_.data(), minst_);
  framePending_ = false;
}

void Rig::setWind(uint32_t slot, const WindSource& source) {
  if (slot >= 8) fail("wind slot", slot, 8);
  const uint8_t* entries = *reinterpret_cast<uint8_t* const*>(record_ + 0xd0);
  for (uint16_t i = 0; i < *reinterpret_cast<uint16_t*>(record_ + 0xb4); i++) {
    uint8_t* action = *reinterpret_cast<uint8_t* const*>(entries + 0x18 * i + 8);
    std::memcpy(action + 0x18 + 0x34 * slot, &source, sizeof source);
  }
}

void Rig::setGravity(const Vec3& source, uint32_t joint, bool enabled) {
  if (!enabled) {
    clearJointGravity();
    calls_.worldGravity(record_, &source);
    return;
  }
  record_[0xbb] |= 2;
  std::memcpy(record_ + 0xb0, &joint, sizeof joint);
  uint64_t head;
  std::memcpy(&head, &source, 8);
  std::memcpy(record_ + 0xa4, &head, 8);
  uint32_t tail;
  std::memcpy(&tail, reinterpret_cast<const uint8_t*>(&source) + 8, 4);
  std::memcpy(record_ + 0xac, &tail, 4);
  // 2bdf6d4/6db tracks record+c2 through the shared bitmap setter.
  bitmap::Set(system_.data() + kGravityRecords, *reinterpret_cast<uint16_t*>(record_ + 0xc2));
}

void Rig::clearJointGravity() {
  if (!(record_[0xbb] & 2)) return;
  record_[0xbb] &= uint8_t(~2);
  // 2bdf5fa..2bdf61b clears tracking only when flag2 was present.
  bitmap::Clear(system_.data() + kGravityRecords, *reinterpret_cast<uint16_t*>(record_ + 0xc2));
}

}  // namespace msm2::cloth
