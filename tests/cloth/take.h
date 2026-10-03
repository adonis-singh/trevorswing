// The cloth takes (re/specs/cloth/*.spec: hooks cl_fill 0x2be2560, cl_step 0x454e660): the hero's cloth record per
// session, found as the record whose joint remap dump equals a cloth suit's (re/cloth/suits.txt) section 0x5A39FAB7.
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "msm2/assets.h"
#include "msm2/cloth.h"
#include "recording.h"

struct ClothTake {
  std::string session, model;
  std::vector<uint8_t> asset;      // the suit model
  std::vector<ts::Call> calls;     // the record's cl_fill calls in order (pre: regs, record, minst, joints, xf, ...)
  std::map<uint64_t, float> dt;    // cl_step's dt (xmm3) per frame
  std::shared_ptr<const ts::Recording> rec;  // what calls point into

  size_t joints() const;  // the suit skeleton's joint count
  msm2::cloth::Config config() const;
  // The external gravity and wind sources, as recorded at this fill. Never infer wind from the root's motion.
  void sources(msm2::cloth::Rig& rig, size_t call) const;
};

// Only the supplied test set's sessions with cloth hooks; dev takes are passed explicitly to the executables.
std::vector<std::string> clothSessions(const std::string& recordings, const std::string& testset);
// The hero cloth records of a session (none if no record matches a cloth suit).
std::vector<ClothTake> loadClothTakes(const std::string& session, const msm2::assets::Archives& archives);

// The hero's wind (msm2::cloth::HeroWindUpdate, started) on a rig moved by root matrices (hkMatrix4 storage): the
// velocity is the root's translation over dt (the mover's is not recorded), the strength 10.
class RootWind {
 public:
  explicit RootWind(const float root[16]);
  // Sets the rig's wind slot 0 for the step to root over dt.
  void apply(msm2::cloth::Rig& rig, const float root[16], float dt);

 private:
  msm2::cloth::HeroWind wind_{};
  msm2::Mat4 prev_;
};
