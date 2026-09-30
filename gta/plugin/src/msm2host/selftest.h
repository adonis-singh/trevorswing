#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace msm2host {

struct SelfTest {
    int count = 0;
    uint64_t hash = 0;
    float denormLen = 0;  // Len({1e-39, 0, 0}): 0 with DAZ, 1e-39 without
    std::string str() const;
};

// values (optional): every result bit pattern, in evaluation order.
SelfTest portSelfTest(std::vector<uint32_t>* values = nullptr);

}  // namespace msm2host
