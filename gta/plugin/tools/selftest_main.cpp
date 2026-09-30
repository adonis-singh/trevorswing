// Linux reference for the plugin's `portcheck` command: same self-test, native msm2port build.
// gta/plugin/tools/selftest.sh builds and runs it.
#include <immintrin.h>

#include <cstdio>

#include "msm2host/selftest.h"

int main() {
    msm2host::SelfTest plain = msm2host::portSelfTest();
    _mm_setcsr(_mm_getcsr() | 0x8040);
    msm2host::SelfTest game = msm2host::portSelfTest();
    printf("game: %s host: %s\n", game.str().c_str(), plain.str().c_str());
}
