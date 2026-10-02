#version 460
#extension GL_EXT_samplerless_texture_functions : require
// Final composite, ported from GTA V Enhanced PS_CompositeMBHighDOFExtraFX (fxdb 09492: postfx technique 1 pass 49, the
// composite GTA draws, quad.spec recordings): the HDR frame at the lens-distorted position (green and blue bicubic, red
// bilinear at a second distortion) plus the lens artefact target (bloom.frag modes 5, 6) at uv times
// mix(LensArtefactsParams0.z, .w, clamp((exposure - P0.x) * P0.y)) * LensArtefactsParams2.w (Params1.x, live 1, folded in),
// plus bloom * 0.25 * BloomParams.y / exposure (VS TEXCOORD.w), vignette, exposure, filmic
// curve blended between the bright and dark parameter sets by clamp(TonemapParams.x * ev + TonemapParams.y),
// desaturation, low/high luminance colour shift, gamma.
// Not reproduced (live cbuffer from gta_postfx_peek.py): dithering (on, +-1/255 blue noise). Off in the live frame and omitted: high DOF
// (currentDOFTechnique 1), light rays (they read their own cleared output, LIGHTING_CONSTANTS section 9), film noise (NoiseParams.z 0), scanlines, screen blur fade, motion
// blur (zero velocity for a still camera).
#include "globals.glsl"

layout(set = 0, binding = 8) uniform sampler clampSampler;
layout(set = 2, binding = 5) uniform texture2D hdrTex;
layout(set = 2, binding = 8) uniform texture2D bloomTex[14];
const uint kLensTarget = 9u;  // renderer.cpp BloomTarget kLens

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

// Lens distortion: the source position is 0.5 + (uv - 0.5) (1 + w r2 (k + kc r)), r2 with x scaled by height / width;
// w = clamp(1 - clamp(0.2 aspect - 0.4), 0.5, 1).
vec2 distort(vec2 d, vec2 kk) {
    vec2 s = textureSize(hdrTex, 0);
    float w = min(max(1.0 - clamp((s.x / s.y) * 0.2 - 0.4, 0.0, 1.0), 0.5), 1.0);
    float r2 = dot(vec2(d.x * s.y / s.x, d.y), vec2(d.x * s.y / s.x, d.y));
    return (w * r2 * (sqrt(r2) * kk.y + kk.x) + 1.0) * d;
}

// Green and blue: bicubic from five bilinear taps around the distorted position.
vec2 bicubicGB(vec2 p) {
    vec2 s = textureSize(hdrTex, 0);
    vec2 px = p * s, b = floor(px - 0.5), c = b + 0.5, f = px - c;
    vec2 f2 = f * f, f3 = f2 * f;
    vec2 w0 = f2 - (f3 + f) * 0.5, w3 = f * 0.5 * (f2 - f), w12 = 1.0 - w3 - w0;
    vec2 t12 = ((w12 - (f3 * 1.5 - f2 * 2.5 + 1.0)) / w12 + c) / s;
    vec2 t0 = (b - 0.5) / s, t3 = (b + 2.5) / s;
    float wl = w12.x * w0.y, wb = w12.y * w0.x, wc = w12.x * w12.y, wr = w12.y * w3.x, wt = w12.x * w3.y;
    vec2 sum = textureLod(sampler2D(hdrTex, clampSampler), vec2(t12.x, t0.y), 0.0).yz * wl +
               textureLod(sampler2D(hdrTex, clampSampler), vec2(t0.x, t12.y), 0.0).yz * wb +
               textureLod(sampler2D(hdrTex, clampSampler), t12, 0.0).yz * wc +
               textureLod(sampler2D(hdrTex, clampSampler), vec2(t3.x, t12.y), 0.0).yz * wr +
               textureLod(sampler2D(hdrTex, clampSampler), vec2(t12.x, t3.y), 0.0).yz * wt;
    return max(vec2(0.0), sum / (wl + wb + wc + wr + wt));
}

void main() {
    vec2 off = distort(uv - 0.5, G.DistortionParams.xy), src = off + 0.5;
    float red = texture(sampler2D(hdrTex, clampSampler), distort(off, G.DistortionParams.zw) + 0.5).x;
    vec3 bloom = texture(sampler2D(bloomTex[0], clampSampler), src).rgb / E.exposure.x;
    float lensT = clamp((E.exposure.x - G.LensArtefactsParams0.x) * G.LensArtefactsParams0.y, 0.0, 1.0);
    vec3 lens = texture(sampler2D(bloomTex[kLensTarget], clampSampler), uv).rgb * (mix(G.LensArtefactsParams0.z, G.LensArtefactsParams0.w, lensT) * G.LensArtefactsParams2.w);
    vec3 c = vec3(G.globalScalars3.w * red, bicubicGB(src)) + lens + bloom * 0.25 * G.BloomParams.y;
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
