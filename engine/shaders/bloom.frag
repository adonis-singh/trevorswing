#version 460
#extension GL_EXT_samplerless_texture_functions : require
// GTA V Enhanced bloom chain (fn_2e99f0, fn_2d5d70) and lens artefacts (fn_296960), one pass per draw:
// mode 0 PS_CalcBloom0 (09521): 3x3 box of the HDR target at TexelSize, masked by
//        clamp((mean(exposure * c / W) - BloomParams.x) * BloomParams.z) with W the filmic white point (Filmic0.w = 1/W)
// mode 1 PS_DownSampleBloom (09529): one bilinear tap
// mode 2, 3 PS_GaussBlur9x9_H / _V (09539, 09540): 5 linear taps at BloomTexelSize = 1 / source size
// mode 4 PS_BloomComposite (09541): BloomParams.w * tex
// mode 5 PS_LensArtefacts (09557): a ghost, the source at (1 - offset) + (uv - offset) * scale times colour, intensity
//        and the squared fade along one axis
// mode 6 PS_LightStreaksBlurLow / Med / High (09559-09561): q.z taps i along the streak direction at the source's
//        texel size, weighted (1 - i / n)^2, times 4 / n, the colour and the unclamped squared fade
#include "globals.glsl"

layout(set = 0, binding = 8) uniform sampler clampSampler;
layout(set = 2, binding = 5) uniform texture2D hdrTex;
layout(set = 2, binding = 8) uniform texture2D bloomTex[14];

layout(push_constant) uniform Push {
    layout(offset = 16) vec4 p;  // xy TexelSize of the HDR target (output pixels), z BloomParams.w
    uvec4 q;                     // x source in bloomTex, y mode, z streak taps
    vec4 a;                      // LensArtefactsParams0 (xy scale, zw offset); the streak direction in xy
    vec4 b;                      // LensArtefactsParams1 (x intensity, y > 0 fades along y, z fade start, w fade end)
    vec4 c;                      // LensArtefactsParams2 / LightStreaksColorShift0
} P;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

const float kOffset[3] = float[](0.0, 1.3846199512481689453125, 3.230770111083984375);
const float kWeight[3] = float[](0.22702999413013458251953125, 0.316219985485076904296875, 0.070270001888275146484375);

vec4 src(vec2 at) { return texture(sampler2D(bloomTex[P.q.x], clampSampler), at); }

float lensFade() {
    float f = (P.b.w - P.b.z) * 2.0 * (P.b.y > 0.0 ? abs(uv.y - 0.5) : abs(uv.x - 0.5)) + P.b.z;
    return f * f;
}

void main() {
    uint mode = P.q.y;
    if (mode == 0u) {
        vec3 c = vec3(0.0);
        for (int y = -1; y <= 1; y++)
            for (int x = -1; x <= 1; x++) c += texture(sampler2D(hdrTex, clampSampler), uv + vec2(x, y) * P.p.xy).rgb * 0.111111111938953399658203125;
        float t = clamp(G.TonemapParams.x * E.exposure.y + G.TonemapParams.y, 0.0, 1.0);
        float white = mix(G.BrightTonemapParams1.z, G.DarkTonemapParams1.z, t);
        float avg = max(1e-9, dot(E.exposure.x * c / white, vec3(0.333333313465118408203125)));
        float m = clamp((avg - G.BloomParams.x) * G.BloomParams.z, 0.0, 1.0);
        bvec3 bad = bvec3(uvec3(isnan(c)) | uvec3(isinf(c)));
        outColor = vec4(mix(m * max(c, 0.0), vec3(0.0), bad), 0.0);
    } else if (mode == 1u) {
        outColor = src(uv);
    } else if (mode == 4u) {
        outColor = vec4(P.p.z * src(uv).rgb, 0.0);
    } else if (mode == 5u) {
        vec2 at = (1.0 - P.a.zw) + (uv - P.a.zw) * P.a.xy;
        outColor = vec4(P.c.rgb * min(src(at).rgb, vec3(65504.0)) * (P.b.x * clamp(lensFade(), 0.0, 1.0)), 0.0);
    } else if (mode == 6u) {
        float n = float(P.q.z), inv = 1.0 / n;
        vec2 step = P.a.xy / vec2(textureSize(bloomTex[P.q.x], 0));
        vec3 s = vec3(0.0);
        for (uint i = 0u; i < P.q.z; i++) {
            float w = 1.0 - float(i) * inv;
            s += src(uv + step * float(i)).rgb * (w * w);
        }
        outColor = vec4(P.c.rgb * (s * (4.0 / n)) * lensFade(), 1.0);
    } else {
        vec2 step = (mode == 2u ? vec2(1.0, 0.0) : vec2(0.0, 1.0)) / vec2(textureSize(bloomTex[P.q.x], 0));
        vec4 s = src(uv) * kWeight[0];
        for (int i = 1; i < 3; i++) s += (src(uv + step * kOffset[i]) + src(uv - step * kOffset[i])) * kWeight[i];
        outColor = s;
    }
}
