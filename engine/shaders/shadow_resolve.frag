#version 460
#extension GL_EXT_samplerless_texture_functions : require
#extension GL_EXT_nonuniform_qualifier : require
// Sun shadow resolve into GBuffer2.a, following GTA V Enhanced PS_ShadowRender_CSM_ST_CLOUDS_POISSON16_RPDB_GNORM
// (fxdb 10109): cascade chosen as the first whose shadow-space x and y are inside the cascade minus a margin,
// 4 cascades stacked vertically in one atlas, 16 Poisson taps of a bilinear depth comparison, fade at the outer
// edge of the last cascade and with distance, result squared; times the cloud shadow (cloudnoise green at world
// xy / 3500, through the gCSMSmoothStepTexture curve) and the fog shadow height term. Not reproduced: the receiver
// plane depth bias (a raster slope bias is used instead), the per-pixel dither of the cascade margin, particle
// shadows, screen-space contact shadows (off in this game configuration: lights.screenshadow.numSamples = 0).
#include "globals.glsl"

layout(set = 0, binding = 2) uniform sampler samp;
layout(set = 1, binding = 0) uniform texture2D textures[];
layout(set = 2, binding = 4) uniform texture2D depthTex;
layout(set = 2, binding = 6) uniform texture2D shadowAtlas;
layout(set = 0, binding = 4) uniform samplerShadow shadowSamp;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outGb2;

#include "gta_shadow.glsl"

void main() {
    float depth = texelFetch(depthTex, ivec2(gl_FragCoord.xy), 0).x;
    if (depth == 0.0) discard;
    float viewZ = G.projParams.x / depth;
    vec3 wp = G.camPos.xyz + eyeRay(uv) * viewZ;
    outGb2 = vec4(0.0, 0.0, 0.0, gtaSunShadow(wp, viewZ, G.shadowMat, G.shadowParams,
                    G.cloudShadowParams, G.fogShadowParams, shadowAtlas,shadowSamp,textures[uint(G.fogShadowParams.w)],samp));
}
