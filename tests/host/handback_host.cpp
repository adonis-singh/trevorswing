// The pause after a hand-back for a failure (handback.h): 3 s, then 10, 30 and 60 s for failures within two minutes of each other, 3 s again after a quiet two minutes.
#include <cstdio>
#include <vector>

#include "handback.h"

using namespace msm2host;

int main() {
    int fails = 0;
    const auto check = [&](bool ok, const char* what) {
        std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
        fails += !ok;
    };
    std::vector<long long> t;
    check(RecoverPause(t, 1000) == 3.0f, "the first failure: 3 s");
    check(RecoverPause(t, 1005) == 10.0f, "the second within two minutes: 10 s");
    check(RecoverPause(t, 1040) == 30.0f, "the third: 30 s");
    check(RecoverPause(t, 1100) == 60.0f, "the fourth: 60 s");
    check(RecoverPause(t, 1101) == 60.0f, "the fifth and every one after: 60 s");
    check(RecoverPause(t, 1100 + 121 + 60) == 3.0f, "after two quiet minutes: 3 s again");
    check(RecoverPause(t, 1100 + 121 + 61) == 10.0f, "and the next one counts from there: 10 s");
    std::vector<long long> loop;
    bool gave = false;
    for (int i = 0; i < 5; ++i) RecoverPause(loop, 2000 + i), gave = gave || GiveUp(loop);
    check(!gave, "five failures in a row: the mod keeps trying");
    RecoverPause(loop, 2005);
    check(GiveUp(loop), "the sixth within two minutes (a failure on every frame): the mod gives up for the session");
    std::vector<long long> spread;
    for (int i = 0; i < 8; ++i) RecoverPause(spread, 3000 + 130 * i);
    check(!GiveUp(spread), "failures two minutes apart never add up to giving up");
    std::printf("handback_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
