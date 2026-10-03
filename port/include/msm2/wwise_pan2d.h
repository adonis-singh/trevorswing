// Native Wwise 2D channel panner4dc50e0, with balance4dbe2d0 and steering4dc8340.
#pragma once
#include <cstdint>
#include <span>

namespace msm2::wwise {
// Horizontal speaker configs, including LFE. Output rows have the native eight-float padding.
void Pan2D(float x,float y,float z,float center,uint8_t mode,uint32_t input,uint32_t output,
           std::span<float> matrix);
}  // namespace msm2::wwise
