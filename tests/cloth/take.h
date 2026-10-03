// The cloth takes (re/specs/cloth/*.spec: hooks cl_fill 0x2be2560, cl_step 0x454e660): the hero's cloth record per
// session, found as the record whose joint remap dump equals a cloth suit's (re/cloth/suits.txt) section 0x5A39FAB7.
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "msm2/assets.h"
#include "recording.h"

struct ClothTake {
  std::string session, model;
  std::vector<uint8_t> asset;      // the suit model
  std::vector<ts::Call> calls;     // the record's cl_fill calls in order (pre: regs, record, minst, joints, xf, ...)
  std::map<uint64_t, float> dt;    // cl_step's dt (xmm3) per frame
  std::shared_ptr<const ts::Recording> rec;  // what calls point into

  size_t joints() const;  // the suit skeleton's joint count
};

// The sessions with cloth hooks: the test set's and data/recordings/dev/cloth*.
std::vector<std::string> clothSessions(const std::string& recordings, const std::string& testset);
// The hero cloth records of a session (none if no record matches a cloth suit).
std::vector<ClothTake> loadClothTakes(const std::string& session, const msm2::assets::Archives& archives);
