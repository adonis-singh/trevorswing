// MSM2 pad script files (harness/hook pad format, harness/pads/**/*.pad), native-free so the plugin and tse_game
// share it: `<frames> <buttons> <lt> <rt> <lx> <ly> <rx> <ry> [<dt> <input dt>]` per line, '#' comments, buttons
// '-' | hex | names joined with '+'. Raw values map as XInput does: sticks /32767 (clamped to -1), triggers /255.
// dt: the seconds MSM2 ran the row with (its game dt f64 0xc10e6e8), input dt: the raw frame time f64 0xc10e700 its
// input clock 0xc10e6f8 advanced by (sbs pads from gta/harness/sbs_host.py); a file has both on every line or on none.
#pragma once
#include <string>
#include <vector>

#include "traversal.h"

namespace msm2host {

struct PadRow {
    Pad pad;
    float dt;        // 0 when the file has no dt columns
    double inputDt;  // 0 when the file has no dt columns
};

// One row per frame.
std::vector<PadRow> loadPadFile(const std::string& path);

}  // namespace msm2host
