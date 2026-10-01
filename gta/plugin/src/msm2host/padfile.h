// MSM2 pad script files (harness/hook pad format, harness/pads/**/*.pad), native-free so the plugin and tse_game
// share it: `<frames> <buttons> <lt> <rt> <lx> <ly> <rx> <ry> [<dt>]` per line, '#' comments, buttons '-' | hex |
// names joined with '+'. Raw values map as XInput does: sticks /32767 (clamped to -1), triggers /255. dt: the
// seconds MSM2 ran the row with (sbs pads from gta/harness/sbs_host.py); a file has it on every line or on none.
#pragma once
#include <string>
#include <vector>

#include "traversal.h"

namespace msm2host {

struct PadRow {
    Pad pad;
    float dt;  // 0 when the file has no dt column
};

// One row per frame.
std::vector<PadRow> loadPadFile(const std::string& path);

}  // namespace msm2host
