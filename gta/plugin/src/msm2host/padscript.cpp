#include "padscript.h"

#include "input.h"
#include "natives.h"
#include "padfile.h"

namespace msm2host {

PadScript g_padScript;

int padScriptLoad(const std::string& path) {
    g_padScript = {loadPadFile(path), 0, -1, 0};
    return static_cast<int>(g_padScript.rows.size());
}

bool padScriptStep(bool traversalActive, int frameCount) {
    PadScript& s = g_padScript;
    if (s.next < 0) return false;
    if (s.next == static_cast<int>(s.rows.size())) {
        g_inject = {};
        s.next = -1;
        return true;
    }
    if (s.next == 0) s.startFrame = frameCount + 1;
    const Pad& p = s.rows[static_cast<size_t>(s.next++)].pad;
    g_inject = {true, p};
    s.aHeld = (p.buttons & Pad::A) ? s.aHeld + 1 : 0;
    if (!traversalActive && s.aHeld % 2 == 1) PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, kInputJump, 1.0f);
    return false;
}

float padScriptDt(int frameCount, float frameTime) {
    const PadScript& s = g_padScript;
    const int k = frameCount - s.startFrame;
    if (s.startFrame < 0 || k < 0 || k >= static_cast<int>(s.rows.size())) return frameTime;
    const float dt = s.rows[static_cast<size_t>(k)].dt;
    return dt > 0.0f ? dt : frameTime;
}

}  // namespace msm2host
