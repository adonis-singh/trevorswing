#version 460
#extension GL_EXT_nonuniform_qualifier : require
// Sky cloud density map (PERLIN_NOISE_MAP, 512 x 512, made per frame by fn_b73a00 with sky_system draw_perlin_noise),
// ported from GTA V Enhanced ps_perlin_main (09807): three octaves of basePerlinNoise3Channel (one channel each, the
// UV scaled by noiseFrequency per octave, amplitude halved), then x and y are smoothsteps around noiseThreshold
// (y shifted by noiseDensityOffset) and z the raw sum.
#include "globals.glsl"

layout(set = 0, binding = 2) uniform sampler samp;
layout(set = 1, binding = 0) uniform texture2D textures[];

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

void main() {
    float scale = G.noiseParams0.y, freq = G.noiseParams0.x, threshold = G.noiseParams0.z, soft = G.noiseParams0.w;
    vec2 p = ((scale * (uv - 0.5)) + 0.5) * 0.0078125 + G.noiseParams1.yz;
    uint noise = uint(G.skyTextures.x);
    float sum = 0.0, amp = 1.0;
    for (int i = 0; i < 3; i++) {
        vec3 n = (texture(sampler2D(textures[noise], samp), p).xyz - 0.5) * 2.0;
        sum = n[i] * amp + sum;
        p = freq * p;
        amp *= 0.5;
    }
    float v = sum * 0.2857143 + 0.5;
    float lo = threshold - soft;
    float a = clamp((v - lo) / (soft + soft), 0.0, 1.0);
    float b = clamp((v - (G.noiseParams1.x + lo)) / (soft + soft), 0.0, 1.0);
    outColor = vec4(a * a * (3.0 - a * 2.0), b * b * (3.0 - b * 2.0), v, 0.0);
}
