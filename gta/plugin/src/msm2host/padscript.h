// Replay of an MSM2 pad script (harness/hook pad format, harness/pads/**/*.pad) through the pad injection, one
// row per GTA frame, so the same script drives MSM2 (hook) and the host build (side-by-side videos).
//
// Row k is injected on the frame tick before the one where readPad() returns it (SET_CONTROL_VALUE_NEXT_FRAME);
// `startFrame` is the GTA frame count on which readPad() returns row 0, i.e. script frame = frame - startFrame.
// File format and value mapping: padfile.h. While GTA drives the ped (no traversal active) MSM2's A also presses
// INPUT_JUMP: the MSM2 jump button is GTA's jump. GTA jumps only on a fresh press and only once the ped moves, while
// MSM2 jumps from standstill (scripts press A on the first stick frame), so a held A presses INPUT_JUMP on every
// other frame of the hold: GTA's own jump starts on the first frame it accepts one. Every other button reaches the
// host through the frontend actions as with the `pad` command. Device replay instead supplies only this
// clock: the recorder owns XInput, and both sides read row k on native GET_FRAME_COUNT startFrame+k.
#pragma once
#include <string>
#include <vector>

#include "padfile.h"
#include "traversal.h"

namespace msm2host {

struct PadScript {
    std::vector<PadRow> rows;
    int next = -1;        // next row to inject, -1 when idle
    int startFrame = -1;  // GTA frame on which row 0 is read
    int aHeld = 0;        // consecutive injected rows with A
    bool device = false; // clock only; no control or frontend injection
};
extern PadScript g_padScript;

// Loads the script (Windows path) and starts it on the next tick. Returns the number of frames.
int padScriptLoad(const std::string& path);

// Arms a clock-only replay at a future native GTA frame. The recorder must arm the same device rows at it.
int padScriptLoadDevice(const std::string& path, int startFrame, int currentFrame);

// Called once per tick before the host reads the pad. Returns true on the tick on which the last row is read.
bool padScriptStep(int frameCount);

// The traversal's step on this frame: the dt of the row read on it when the script has a dt column (MSM2's frame
// time for differential replay), else the supplied live clock. Host::tick supplies the native six-frame mean;
// an authored dt is not paced to wall time and must be omitted in a real-time diagnostic capture.
float padScriptDt(int frameCount, float frameTime);
// MSM2's input dt (its raw frame time f64 0xc10e700, the step of its input clock 0xc10e6f8) on this frame: the input
// dt of the row read on it when the script has dt columns, else the supplied live frame interval.
double padScriptInputDt(int frameCount, double frameInterval);

}  // namespace msm2host
