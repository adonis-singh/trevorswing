// Linux reference for the plugin's `portcheck` command: same self-test, native msm2port build.
// gta/plugin/tools/selftest.sh builds and runs it.
#include <immintrin.h>

#include <cstdio>
#include <vector>

#include "msm2host/selftest.h"

// With an argument, also writes every game-MXCSR result as hex, one per line, to that file.
int main(int argc, char** argv) {
    msm2host::SelfTest plain = msm2host::portSelfTest();
    _mm_setcsr(_mm_getcsr() | 0x8040);
    std::vector<uint32_t> values;
    msm2host::SelfTest game = msm2host::portSelfTest(&values);
    printf("mxcsr=0x%04X game: %s host: %s\n", _mm_getcsr(), game.str().c_str(), plain.str().c_str());
    if (argc > 1) {
        FILE* f = fopen(argv[1], "w");
        for (uint32_t v : values) fprintf(f, "%08x\n", v);
        fclose(f);
    }
}
