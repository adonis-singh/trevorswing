#pragma once
#include <cstdint>
#include <string>

namespace msm2host {

struct SelfTest {
    int count = 0;
    uint64_t hash = 0;
    float denormLen = 0;  // Len({1e-39, 0, 0}): 0 with DAZ, 1e-39 without
    std::string str() const;
};

SelfTest portSelfTest();

}  // namespace msm2host
