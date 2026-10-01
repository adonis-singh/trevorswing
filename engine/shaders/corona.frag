#version 460
#extension GL_EXT_nonuniform_qualifier : require
// Coronas, ported from GTA V Enhanced PS_corona (fxdb 00164), added to the HDR target: corona.r^4 x colour, plus
// baseValueRGB where the texture is at least 1/255, times globalScalars3.z.
#include "globals.glsl"

layout(set = 0, binding = 2) uniform sampler samp;
layout(set = 1, binding = 0) uniform texture2D textures[];

layout(location = 0) in vec2 vUv;
layout(location = 1) in vec3 vColour;
layout(location = 0) out vec4 outColor;

void main() {
    float r = texture(sampler2D(textures[uint(G.coronaParams.w)], samp), vUv).x;
    float on = r >= 0.003921569 ? 1.0 : 0.0;
    float r2 = r * r;
    outColor = vec4((r2 * r2 * vColour + on * G.coronaBase.xyz) * G.globalScalars3.z, on);
}
