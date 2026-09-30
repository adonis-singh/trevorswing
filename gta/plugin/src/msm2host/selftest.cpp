// Port self-test: evaluates msm2port functions on a fixed input table and hashes the result bits. Portable (no
// GTA dependency): the plugin runs it in game under GameMxcsr (`portcheck` command) and
// gta/plugin/tools/selftest_main.cpp runs it on Linux with ts::set_game_mxcsr(); equal hashes show the Windows
// build of the port produces the same bits inside GTA as the tested Linux build.
#include "selftest.h"

#include <cstdio>
#include <cstring>

#include "msm2/math.h"

namespace msm2host {

SelfTest portSelfTest(std::vector<uint32_t>* values) {
    static const float xs[] = {0.0f, 1e-39f, -1e-39f, 1e-30f, 0.1f, 0.5f, 0.999f, 1.0f, 1.5f, 3.14159f, -2.5f, 10.0f,
                               123.456f, -77.7f, 1e-6f, 6.2831855f};
    SelfTest t;
    uint64_t h = 1469598103934665603ull;
    auto add = [&](float v) {
        uint32_t b;
        std::memcpy(&b, &v, 4);
        if (values) values->push_back(b);
        for (int i = 0; i < 4; ++i) h = (h ^ ((b >> (8 * i)) & 0xff)) * 1099511628211ull;
        ++t.count;
    };
    for (float x : xs) {
        for (float y : xs) {
            add(msm2::Atan2(y, x));
            add(msm2::Len({x, y, 0.25f}));
            add(msm2::crt_powf(msm2::fabs_bits(x), y));
        }
        add(msm2::Acos(x > 1 || x < -1 ? 0.3f : x));
        add(msm2::Sin(x));
        add(msm2::Cos(x));
        add(msm2::WrapPi(x * 3));
        add(msm2::crt_expf(x));
        msm2::Vec3 n = msm2::Norm({x, 1.0f, -x});
        add(n.x), add(n.y), add(n.z);
    }
    t.hash = h;
    t.denormLen = msm2::Len({1e-39f, 0, 0});
    return t;
}

std::string SelfTest::str() const {
    char buf[160];
    snprintf(buf, sizeof buf, "values=%d hash=%016llx denorm_len=%a", count, static_cast<unsigned long long>(hash),
             denormLen);
    return buf;
}

}  // namespace msm2host
