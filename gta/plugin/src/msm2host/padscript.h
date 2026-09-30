// Replay of an MSM2 pad script (harness/hook pad format, harness/pads/**/*.pad) through the pad injection, one
// row per GTA frame, so the same script drives MSM2 (hook) and the host build (side-by-side videos).
//
// Row k is injected on the frame tick before the one where readPad() returns it (SET_CONTROL_VALUE_NEXT_FRAME);
// `startFrame` is the GTA frame count on which readPad() returns row 0, i.e. script frame = frame - startFrame.
// Raw values map as XInput does: sticks /32767 (clamped to -1), triggers /255.
// While GTA drives the ped (no traversal active) MSM2's A also presses INPUT_JUMP: the MSM2 jump button is GTA's
// jump. Every other button reaches the host through the frontend actions as with the `pad` command.
#pragma once
#include <string>
#include <vector>

#include "traversal.h"

namespace msm2host {

struct PadScript {
    std::vector<Pad> rows;
    int next = -1;        // next row to inject, -1 when idle
    int startFrame = -1;  // GTA frame on which row 0 is read
};
extern PadScript g_padScript;

// Loads the script (Windows path) and starts it on the next tick. Returns the number of frames.
int padScriptLoad(const std::string& path);

// Called once per tick before the host reads the pad. Returns true on the tick on which the last row is read.
bool padScriptStep(bool traversalActive, int frameCount);

}  // namespace msm2host
