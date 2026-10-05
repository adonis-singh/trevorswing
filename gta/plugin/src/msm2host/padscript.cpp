#include "padscript.h"

#include "input.h"
#include "padfile.h"

#include <limits>

namespace msm2host {

PadScript g_padScript;

int padScriptLoad(const std::string& path) {
    g_padScript = {loadPadFile(path), 0, -1, 0};
    return static_cast<int>(g_padScript.rows.size());
}

int padScriptLoadDevice(const std::string& path, int startFrame, int currentFrame) {
    if (startFrame <= currentFrame || currentFrame < 0)
        throw std::runtime_error("device pad script must start at a future GTA frame");
    auto rows = loadPadFile(path);
    if (rows.empty() || rows.size() > static_cast<size_t>(std::numeric_limits<int>::max() - startFrame))
        throw std::runtime_error("device pad script has no rows or exceeds the GTA frame range");
    g_padScript = {std::move(rows), 0, startFrame, 0, true};
    g_inject = {};
    return static_cast<int>(g_padScript.rows.size());
}

bool padScriptStep(int frameCount) {
    PadScript& s = g_padScript;
    if (s.next < 0) return false;
    if (s.device) {
        if (frameCount < s.startFrame) return false;
        const int row = frameCount - s.startFrame;
        if (row != s.next)
            throw std::runtime_error("device pad script skipped or repeated GTA frame: row " + std::to_string(row) +
                                     ", expected " + std::to_string(s.next));
        if (++s.next == static_cast<int>(s.rows.size())) {
            s.next = -1;
            return true;
        }
        return false;
    }
    if (s.next == static_cast<int>(s.rows.size())) {
        g_inject = {};
        s.next = -1;
        return true;
    }
    if (s.next == 0) s.startFrame = frameCount + 1;
    const Pad& p = s.rows[static_cast<size_t>(s.next++)].pad;
    g_inject = {true, p};
    s.aHeld = (p.buttons & Pad::A) ? s.aHeld + 1 : 0;
    return false;
}

namespace {
const PadRow* readRow(int frameCount) {
    const PadScript& s = g_padScript;
    const int k = frameCount - s.startFrame;
    if (s.startFrame < 0 || k < 0 || k >= static_cast<int>(s.rows.size())) return nullptr;
    return &s.rows[static_cast<size_t>(k)];
}
}  // namespace

float padScriptDt(int frameCount, float frameTime) {
    const PadRow* r = readRow(frameCount);
    return r && r->dt > 0.0f ? r->dt : frameTime;
}

double padScriptInputDt(int frameCount, double frameInterval) {
    const PadRow* r = readRow(frameCount);
    return r && r->inputDt > 0.0 ? r->inputDt : frameInterval;
}

}  // namespace msm2host
