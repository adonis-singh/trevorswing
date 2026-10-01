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

const vec2 kPoisson[16] = vec2[](vec2(-0.2472118, 0.9385423), vec2(-0.5709225, 0.5764017), vec2(-0.0222682, 0.5123936),
                                 vec2(0.3676782, 0.7242927), vec2(-0.0520498, 0.0231353), vec2(-0.6927009, 0.0986332),
                                 vec2(0.3896762, 0.0689387), vec2(-0.0206472, -0.3908131), vec2(-0.3425082, -0.6995225),
                                 vec2(0.5419917, -0.3203120), vec2(0.2423947, -0.7123652), vec2(0.7647126, 0.5946360),
                                 vec2(0.9243130, -0.0516505), vec2(-0.5339736, -0.3256410), vec2(0.6769441, -0.7107530),
                                 vec2(-0.9593949, -0.2530973));

void main() {
    float depth = texelFetch(depthTex, ivec2(gl_FragCoord.xy), 0).x;
    if (depth == 0.0) discard;
    float viewZ = G.projParams.x / depth;
    vec3 wp = G.camPos.xyz + eyeRay(uv) * viewZ;

    float margin = 0.5 - G.shadowParams.x * 0.75;  // in half-extent units, as the game's 0.5 - gCSMResolution.z * 0.75
    int c = 3;
    vec3 sp;
    for (int i = 0; i < 4; i++) {
        sp = (G.shadowMat[i] * vec4(wp, 1)).xyz;
        if (max(abs(sp.x), abs(sp.y)) * 0.5 < margin) {
            c = i;
            break;
        }
    }
    sp = (G.shadowMat[c] * vec4(wp, 1)).xyz;
    vec2 base = vec2(sp.x * 0.5 + 0.5, (sp.y * 0.5 + 0.5 + float(c)) * 0.25);
    vec2 r = G.shadowParams.y * G.shadowParams.x * vec2(1.0, 0.25);
    float sum = 0.0;
    for (int i = 0; i < 16; i++) sum += texture(sampler2DShadow(shadowAtlas, shadowSamp), vec3(base + kPoisson[i] * r, sp.z));

    vec3 last = (G.shadowMat[3] * vec4(wp, 1)).xyz;
    float edge = clamp(max(abs(last.x), abs(last.y)) * 0.5 * 15.0 - 6.3, 0.0, 1.0);
    float dist = clamp((viewZ - G.shadowParams.z) / (G.shadowParams.w - G.shadowParams.z), 0.0, 1.0);
    float fade = edge * dist;
    float s = fade + sum * 0.0625;

    float cloud = texture(sampler2D(textures[uint(G.fogShadowParams.w)], samp), vec2(wp.x * (1.0 / 3500.0) - G.cloudShadowParams.w,
                                                                                    wp.y * (1.0 / 3500.0))).y;
    float t = clamp((cloud - G.cloudShadowParams.x) / (G.cloudShadowParams.y - G.cloudShadowParams.x), 0.0, 1.0);
    float st = t * t * (3.0 - 2.0 * t);
    float clouds = exp2(log2((1.0 - st) * G.cloudShadowParams.z + st) * 2.2);
    float height = 1.0 - G.fogShadowParams.z * sqrt(clamp(G.fogShadowParams.x * wp.z + G.fogShadowParams.y, 0.0, 1.0));
    outGb2 = vec4(0.0, 0.0, 0.0, clamp(s * s, 0.0, 1.0) * height * clouds);
}
