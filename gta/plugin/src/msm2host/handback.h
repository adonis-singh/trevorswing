// How long the host's own entries stay off after a hand-back for a failure (crash safety, docs/log/claude-robust.md): 3 s for the first, longer for ones that follow within
// two minutes (10, 30, then 60 s), so that a failure that repeats on every entry costs the player a rebuild now and then, not a hand-back loop.
#pragma once
#include <algorithm>
#include <vector>

namespace msm2host {

// `times`: the wall-clock seconds of the recent failures (kept by the caller); records `now` and returns the pause in seconds.
inline float RecoverPause(std::vector<long long>& times, long long now) {
    while (!times.empty() && now - times.front() > 120) times.erase(times.begin());
    times.push_back(now);
    static const float kPause[] = {3.0f, 10.0f, 30.0f, 60.0f};
    return kPause[std::min<size_t>(times.size(), 4) - 1];
}

// Six failures within two minutes (after RecoverPause recorded the last): the host is not the cause of one failure but fails on its own, every frame or every entry; the mod
// stays off until the game restarts (main.cpp emergencyHandBack) and says so.
inline bool GiveUp(const std::vector<long long>& times) { return times.size() >= 6; }

}  // namespace msm2host
