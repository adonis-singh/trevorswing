// MSM2 pad script files (harness/hook pad format, harness/pads/**/*.pad), native-free so the plugin and tse_game
// share it: `<frames> <buttons> <lt> <rt> <lx> <ly> <rx> <ry>` per line, '#' comments, buttons '-' | hex | names
// joined with '+'. Raw values map as XInput does: sticks /32767 (clamped to -1), triggers /255.
#pragma once
#include <string>
#include <vector>

#include "traversal.h"

namespace msm2host {

// One Pad per frame.
std::vector<Pad> loadPadFile(const std::string& path);

}  // namespace msm2host
