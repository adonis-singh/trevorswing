// Runs the exe's constructor + defaults function of each selection config struct (shared by defaults_dump and config_oracle).
#pragma once
#include <vector>

#include "msm2/ranged_target_config.h"
#include "rt_oracle.h"

namespace rtest {

namespace rcfg = msm2::rt::cfg;
struct TypeRva {
  const char* name;
  uint32_t vtable, defaults, ctor;
};
#include "selection_types.inc"

class DefaultsRunner {
 public:
  DefaultsRunner();
  int structs() const { return int(sizeof kTypeRvas / sizeof kTypeRvas[0]); }
  // The leaf scalar words of type t (flattened through inline structs and fixed arrays) after ctor + defaults.
  std::vector<rcfg::DefaultWord> Defaults(int t);
};

}  // namespace rtest
