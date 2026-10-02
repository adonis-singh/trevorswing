// MSM2's frame clock 0x315af50 (object 0xc10e640; the game clock 0xc10e6e0 advances by its +0x58): the game dt is
// the mean of the last +0x74 frame intervals, each capped at max(+0x78, 1/15 s), times the time scale +0x60 (1).
// +0x74 is 6: fitted on testset/high_swings' QPC frame intervals against its dt (0.1 ms mean error; 5 and 7 are 10x
// worse). The floor min(+0x78, 1/240 s) on the mean only binds above 240 fps and is not hosted.
#pragma once

#include <algorithm>

namespace msm2host {

class FrameClock {
public:
    // GTA's frame interval of this frame -> MSM2's game dt.
    float step(double interval) {
        for (int i = kFrames - 1; i > 0; --i) hist_[i] = hist_[i - 1];
        hist_[0] = std::min(interval, 1.0 / 15.0);
        double sum = 0;
        for (double h : hist_) sum += h;
        return static_cast<float>(sum / kFrames);
    }

private:
    static constexpr int kFrames = 6;
    double hist_[kFrames] = {};
};

}  // namespace msm2host
