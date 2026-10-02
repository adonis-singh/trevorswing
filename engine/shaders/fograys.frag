#version 460
#extension GL_EXT_samplerless_texture_functions : require
// Sun visibility along the view ray at half resolution, ported from GTA V Enhanced PS_FogRays (fxdb 09516, postfx
// technique 1 pass 73; pass 74 PS_FogRaysHigh only at PostFX quality 3): the nearest depth of the 2x2 full-resolution
// block, 8 single-tap comparisons in the sun cascades at (t0 + k) / 9 of the eye-to-surface offset, t0 a 3x3 ordered
// dither plus hash noise beyond 800 m, the mean faded to 1 with distance (globalFogRayFadeParam.y). x the visibility,
// y the linear depth for fog.frag's depth-aware upsample. Sky texels (no depth) are 1 at the far end.
#include "globals.glsl"

layout(set = 2, binding = 4) uniform texture2D depthTex;
layout(set = 2, binding = 6) uniform texture2D shadowAtlas;
layout(set = 0, binding = 4) uniform samplerShadow shadowSamp;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outRays;

float visibility(vec3 wp, float margin) {
    for (int c = 0; c < 4; c++) {
        vec3 sp = (G.shadowMat[c] * vec4(wp, 1)).xyz;
        if (max(abs(sp.x), abs(sp.y)) * 0.5 < margin)
            return texture(sampler2DShadow(shadowAtlas, shadowSamp), vec3(sp.x * 0.5 + 0.5, (sp.y * 0.5 + 0.5 + float(c)) * 0.25, sp.z));
    }
    return 1.0;
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy) * 2;
    float depth = max(max(texelFetch(depthTex, p, 0).x, texelFetch(depthTex, p + ivec2(1, 0), 0).x),
                      max(texelFetch(depthTex, p + ivec2(0, 1), 0).x, texelFetch(depthTex, p + ivec2(1, 1), 0).x));
    if (depth == 0.0) {
        outRays = vec4(1.0, 1.0e30, 0.0, 0.0);
        return;
    }
    float viewZ = G.projParams.x / depth;
    vec3 v = eyeRay(uv) * viewZ;
    float dist = length(v);
    float dither = (fract(gl_FragCoord.y * (1.0 / 3.0)) * 9.0 + fract(gl_FragCoord.x * (1.0 / 3.0)) * 3.0) * (1.0 / 9.0);
    float noise = (fract(sin(dot(uv, vec2(25.9796009063720703125, 156.46600341796875))) * 43758.546875) * 2.0 - 1.0) * 0.5 *
                  clamp(G.globalFogRayFadeParam.z * dist + G.globalFogRayFadeParam.w, 0.0, 1.0);
    vec3 step = v * (1.0 / 9.0);
    float margin = 0.5 - G.shadowParams.x * 0.75;
    float sum = 0.0;
    for (int k = 0; k < 8; k++) sum += visibility(G.camPos.xyz + step * (dither + noise + float(k)), margin);
    float fade = clamp(G.globalFogRayFadeParam.y * dist, 0.0, 1.0);
    outRays = vec4(sum * 0.125 * (1.0 - fade) + fade, viewZ, 0.0, 0.0);
}
