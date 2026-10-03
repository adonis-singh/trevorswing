// A suit's cloth on its model instance, as Insomniac's cloth system has it: an hclWorld, the system, its record, the
// model instance, model and skeleton (layouts in msm2/cloth_hcl.h) around the model's cloth tagfile (section
// 0xEFD92E68), set up by Insomniac's setup 0x2bdc220 (one instance per cloth data). Each step runs the system's frame
// and the post-step, which writes the cloth joints into the caller's joint matrices.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "msm2/assets.h"
#include "msm2/cloth_wind.h"
#include "msm2/havok_tagfile.h"

namespace msm2::cloth {

// The calls that build and step the world: msm2::hcl's (lifted()), or the exe's (tests/cloth/cloth_oracle).
struct Calls {
  void (*worldCtor)(void* world, const void* cinfo);
  void (*setup)(void* system, uint32_t handle, void* modelInstance, void* container);
  size_t (*frame)(void* system, void* modelInstance, float dt);
  void (*postStep)(void* system, void* modelInstance);
  void (*finishLoaded)(std::string_view type, void* object);
  uint64_t (*address)(uint64_t rva);  // resolves the original vtable RVA to this implementation's table
  void (*worldGravity)(void* record, const void* source);  //2bdf700 applies world gravity to every simulation
  void (*removeRecord)(void* system, uint32_t handle);   //2bdf800 removes instances and record-owned storage
  void (*worldDtor)(void* world);                       //454c1c0; object storage remains caller-owned
};
// msm2::hcl's calls with owned constants and symbolic vtables.
Calls lifted();

// Model instance +0xd0, read by setup 0x2bdc220. The creation flags include the QST warm-up path (bit 3).
struct Config {
  uint8_t flags = 0, warmupSteps = 8, warmupFrames = 1, pad = 0;
  float teleportSquared = 256;  // model-instance allocator2b13070; actor PhysicsComponent may lower it
};
static_assert(sizeof(Config) == 8);

// PhysicsComponentPrius defaults2f27800 and reflected fields+14..1a.
struct PhysicsConfig {
  float teleportDistance = 16;
  uint8_t warmupSteps = 8, warmupFrames = 1;
  bool settleOnSpawn = false;
};
PhysicsConfig LoadPhysicsConfig(const assets::Archives& archives, std::string_view actor);
// PhysicsComponent2be3ce7..2be3d1b, applied to the body's existing model config.
Config BodyConfig(const PhysicsConfig& physics, Config prior = {});
// SkinManager365e00e..365e039, after SkinBinding::Initialize. Native suit creation
// overwrites flags/threshold/steps, retaining the model's existing warmupFrames.
Config PartConfig(const PhysicsConfig& physics, bool helperPlaced, Config prior = {});

class Rig {
 public:
  // joints: the model instance's joint matrices (skeleton order, hkMatrix4 storage, model space), which the caller
  // animates before each step; root: the model's world matrix (hkMatrix4 storage).
  Rig(const Calls& calls, const assets::Dat1& model, float* joints, size_t joints_count, const float root[16],
      const Config& config = {});
  Rig(const Rig&) = delete;
  ~Rig();

  // One frame of dt seconds with the model at root: Insomniac's cloth frame and post-step, which overwrites the cloth
  // joints; returns the number of tasks run.
  size_t step(const float root[16], float dt);
  // Split the same step at the native task/finish boundary. Temporary vertex buffers
  // are valid between these calls; finishFrame frees them and writes retained joints.
  size_t beginFrame(const float root[16], float dt);
  void finishFrame();
  // 0x2be0690(system, handle, slot, source): the wind source into slot (< 8) of every IgWindAction of the record.
  void setWind(uint32_t slot, const WindSource& source);
  // HeroClothGravityManager's source:2bdf650 joint-space,2bdf5a0/2bdf700 world-space when enabled=false.
  void setGravity(const Vec3& gravity, uint32_t joint, bool enabled = true);
  //2bdf5fa..2bdf620: remove joint-space tracking without overwriting existing simulation gravity.
  void clearJointGravity();

  const std::vector<uint8_t*>& instances() const { return insts_; }
  const std::vector<uint8_t*>& transformSets() const { return sets_; }
  uint8_t* record() { return record_; }

 private:
  const Calls calls_;
  havok::Tagfile tag_;
  uint8_t* world_;
  std::vector<uint8_t*> insts_, sets_;
  std::vector<uint8_t> system_, lists_, meshes_, looks_, remap_, skeletonSections_[4];
  alignas(16) uint8_t record_[0xe0] = {}, minst_[0x100] = {}, model_[0x180] = {}, skeleton_[0x50] = {},
                      config_[8] = {};
  uint64_t bitsetWords_[4][3] = {};
  bool framePending_ = false;
};

}  // namespace msm2::cloth
