// The hero ranged target config (configs/hero/hero_rangedtargetuserconfig.config, type HeroRangedTargetUserConfig) loaded from the
// install through assets::ConfigNode into the native layout of its TargetSelection (HeroRangedTargetSelection, 0x8c8 bytes, user
// config +0xd0) that the ports in port/rangedtarget read at the offsets the engine uses. The layout tables come from the engine's
// reflection (gen_selection_layout.py); a field the asset does not author keeps the engine's constructor default (selection_defaults.inc,
// dumped from the exe's own constructor and defaults function by tests/rangedtarget/defaults_dump.cpp and checked by config_oracle).
#pragma once
#include <cstdint>
#include <deque>
#include <vector>

#include "msm2/assets.h"

namespace msm2::rt::cfg {

enum Kind : uint8_t { kFloat, kBool, kU32, kStruct, kSkip, kFlags };
struct FieldDesc {
  const char* name;
  uint16_t offset;
  Kind kind;
  uint16_t count;  // 1 inline, 0 dynamic array (pointer at offset, u32 count at +8), n fixed array
  uint8_t sub;     // kStruct: index in kSelectionStructs
  uint8_t enumIndex;  // kFlags: 0 HeroRangedTargetAction, 1 the bias type flags
};
struct StructDesc {
  const char* name;
  uint16_t size, first, last;  // fields [first, last) of kSelectionFields
};
struct EnumValue {
  const char* name;
  uint32_t value;
};
struct DefaultWord {
  uint8_t type;   // index in kSelectionStructs
  uint8_t width;  // 1 or 4
  uint16_t offset;
  uint32_t value;
};

}  // namespace msm2::rt::cfg

namespace msm2::rt {

// An owned selection image: `bytes` is the 0x8c8-byte HeroRangedTargetSelection; its dynamic arrays point into `arrays`.
struct SelectionConfig {
  std::vector<uint8_t> bytes;
  std::deque<std::vector<uint8_t>> arrays;
  const uint8_t* selection() const { return bytes.data(); }
};

// The selection of a HeroRangedTargetUserConfig tree (the config's content: the TargetSelection field).
SelectionConfig LoadSelection(const assets::ConfigNode& userConfig);
SelectionConfig LoadSelection(const assets::Archives& archives);
// The engine defaults of a struct type (index in cfg::kSelectionStructs) as a zeroed image with its default words written.
std::vector<uint8_t> StructDefaults(int type);

}  // namespace msm2::rt

namespace msm2::rt::cfg {
#include "../../rangedtarget/selection_layout.inc"
#include "../../rangedtarget/selection_defaults.inc"
}  // namespace msm2::rt::cfg
