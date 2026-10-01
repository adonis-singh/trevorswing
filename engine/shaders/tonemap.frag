#version 460
#extension GL_EXT_samplerless_texture_functions : require
// Final composite, ported from GTA V Enhanced PS_Composite (fxdb 09453, with VS_PassthroughComposite 02784):
// HDR * globalScalars3.w plus bloom * 0.25 * BloomParams.y / exposure (VS TEXCOORD.w), vignette, exposure, filmic
// curve blended between the bright and dark parameter sets by clamp(TonemapParams.x * ev + TonemapParams.y),
// desaturation, low/high luminance colour shift, gamma.
// Not reproduced: depth of field, light rays, lens artefacts, dithering.
#include "globals.glsl"

layout(set = 0, binding = 8) uniform sampler clampSampler;
layout(set = 2, binding = 5) uniform texture2D hdrTex;
layout(set = 2, binding = 8) uniform texture2D bloomTex[9];

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 bloom = texture(sampler2D(bloomTex[0], clampSampler), uv).rgb / E.exposure.x;
    vec3 c = G.globalScalars3.w * texelFetch(hdrTex, ivec2(gl_FragCoord.xy), 0).rgb + bloom * 0.25 * G.BloomParams.y;
    vec2 q = uv - 0.5;
    float vig = clamp(clamp(exp2(log2(1.0 - dot(q, q)) * G.VignettingParams.y) + G.VignettingParams.x, 0.0, 1.0) * G.VignettingParams.z, 0.0, 1.0);
    float t = clamp(G.TonemapParams.x * E.exposure.y + G.TonemapParams.y, 0.0, 1.0);
    vec4 p0 = mix(G.BrightTonemapParams0, G.DarkTonemapParams0, t);  // A, B, C, D
    vec3 p1 = mix(G.BrightTonemapParams1.xyz, G.DarkTonemapParams1.xyz, t);  // E, F, W
    float A = p0.x, B = p0.y, CB = p0.z * p0.y, D = p0.w, EE = p1.x, F = p1.y, W = p1.z;
    float WA = W * A, ED = EE * D, FD = F * D, EF = EE / F;
    float white = 1.0 / ((((WA + CB) * W + ED) / ((WA + B) * W + FD)) - EF);
    vec3 x = max(vec3(0.0), min((mix(G.VignettingColor.xyz, vec3(1.0), vig)) * c, vec3(65504.0)) * E.exposure.x);
    vec3 xa = x * A;
    vec3 m = clamp(((((xa + CB) * x + ED) / ((xa + B) * x + FD)) - EF) * white, 0.0, 1.0);
    float lum = dot(m, vec3(0.2125, 0.7154, 0.0721));
    vec3 d = mix(vec3(lum), m, G.DesaturateGamma.x);
    float lowT = clamp(lum / G.ColorShiftLowLum.w, 0.0, 1.0);
    vec3 shifted = mix(G.ColorShiftLowLum.xyz, G.ColorCorrectHighLum.xyz, lowT) * d;
    float highT = clamp((lum - 1.0 + G.ColorCorrectHighLum.w) / max(0.01, G.ColorCorrectHighLum.w), 0.0, 1.0);
    outColor = vec4(clamp(exp2(log2(abs(clamp(mix(shifted, d, highT), 0.0, 1.0))) * G.DesaturateGamma.y), 0.0, 1.0), 1.0);
}
