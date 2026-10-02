#version 460
// The TAA output (PS_Temporal 09643) for a static camera: the mean of taa.comp's reconstructions over the jitter
// cycle, out of the tonemapped space by 1 / (1 - luma x exposure); NaN to 0 as the shader does.
#include "globals.glsl"

layout(set = 2, binding = 17, rgba32f) uniform readonly image2D taaAcc;
layout(location = 0) out vec4 outColor;

void main() {
    vec4 a = imageLoad(taaAcc, ivec2(gl_FragCoord.xy));
    vec3 t = a.rgb / a.w;
    vec3 c = t / (1.0 - dot(vec3(0.2125, 0.7154, 0.0721), t) * E.exposure.x);
    outColor = vec4(any(isnan(c)) ? vec3(0.0) : c, 1.0);
}
