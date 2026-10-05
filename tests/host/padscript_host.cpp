// The same expanded script has one GTA read-frame clock in software and recorder-owned device replay.
#include <climits>
#include <cstdio>
#include <stdexcept>

#include "input.h"
#include "padscript.h"

namespace msm2host { PadInject g_inject; }

namespace {
int checks = 0;
void check(bool value, const char* what) {
    ++checks;
    if (!value) throw std::runtime_error(what);
}
template<class F> void rejects(F&& f, const char* what) {
    bool rejected = false;
    try { f(); } catch (const std::runtime_error&) { rejected = true; }
    check(rejected, what);
}
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    using namespace msm2host;
    try {
        auto rows = loadPadFile(argv[1]);
        check(rows.size() > 2, "fixture has multiple actual input rows");
        const int count = static_cast<int>(rows.size());
        check(padScriptLoad(argv[1]) == count, "software expanded length");
        for (int k = 0; k < count; ++k) {
            g_padScript.rows[static_cast<size_t>(k)].dt = 0.01f + k * 0.00001f;
            g_padScript.rows[static_cast<size_t>(k)].inputDt = 0.02 + k * 0.00001;
            check(!padScriptStep(99 + k), "software injects before final read");
            check(g_inject.active && g_inject.pad.buttons == rows[static_cast<size_t>(k)].pad.buttons &&
                  g_inject.pad.ly == rows[static_cast<size_t>(k)].pad.ly, "software next-frame input preserved");
            check(g_padScript.startFrame == 100, "software read start remains next GTA frame");
            if (k) check(padScriptDt(99 + k, 0.5f) == 0.01f + (k - 1) * 0.00001f, "software dt belongs to read row");
            if (k) check(padScriptInputDt(99 + k, 0.5) == 0.02 + (k - 1) * 0.00001, "software input dt belongs to read row");
        }
        check(padScriptStep(99 + count) && !g_inject.active, "software done on last read clears injection");
        check(padScriptDt(99 + count, 0.5f) == 0.01f + (count - 1) * 0.00001f, "software last read dt retained");

        g_inject.active = true;
        check(padScriptLoadDevice(argv[1], 2000, 1000) == count && !g_inject.active, "device arm clears software injection");
        for (int k = 0; k < count; ++k) g_padScript.rows[static_cast<size_t>(k)].dt = 0.01f + k * 0.00001f;
        for (int frame : {1000, 1700, 1999}) {
            check(!padScriptStep(frame) && g_padScript.next == 0 && !g_inject.active, "future device arm waits without injection");
            check(padScriptDt(frame, 0.5f) == 0.5f, "future device dt is GTA time");
        }
        for (int k = 0; k < count; ++k) {
            check(padScriptStep(2000 + k) == (k == count - 1), "device done exactly on final native read frame");
            check(!g_inject.active && g_padScript.aHeld == 0, "device cannot inject or request software held-A jump");
            check(padScriptDt(2000 + k, 0.5f) == 0.01f + k * 0.00001f, "device dt belongs to current native row");
        }
        check(!padScriptStep(2000 + count) && padScriptDt(2000 + count, 0.5f) == 0.5f, "completed device clock is idle");
        rejects([&]{ padScriptLoadDevice(argv[1], 1000, 1000); }, "same-frame arm rejects");
        rejects([&]{ padScriptLoadDevice(argv[1], 999, 1000); }, "past arm rejects");
        rejects([&]{ padScriptLoadDevice(argv[1], 1000, -1); }, "unreadable native frame rejects");
        rejects([&]{ padScriptLoadDevice(argv[1], INT_MAX - 1, 1000); }, "overflowing end rejects");
        padScriptLoadDevice(argv[1], 2000, 1000);
        check(!padScriptStep(2000), "first row read");
        rejects([&]{ padScriptStep(2000); }, "duplicate plugin tick rejects");
        rejects([&]{ padScriptStep(2002); }, "missing native row rejects");
        padScriptLoadDevice(argv[1], 2000, 1000);
        rejects([&]{ padScriptStep(2001); }, "late first row rejects");
        padScriptLoadDevice(argv[1], 2000, 1000);
        check(padScriptDt(2000, 0.5f) == 0.5f, "no dt column uses native frame time");
        std::printf("padscript_host: %d expanded rows, %d scheduling/input/dt checks, 0 mismatches\n", count, checks);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "padscript_host: %s\n", e.what());
        return 1;
    }
}
