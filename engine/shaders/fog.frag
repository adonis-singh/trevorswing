#version 460
#extension GL_EXT_samplerless_texture_functions : require
// Atmospheric fog over lit geometry, ported from GTA V Enhanced PS_DepthEffects (fxdb 09504 family): distance fog
// with height falloff (globalFogParams[0..2]), sun and moon tinted fog colour by view direction (globalFogParams[3],
// [4]), near/far/east colours, output blended over the HDR target with its alpha. Not reproduced: fog rays
// (globalFogRayParam, 0 here).
#include "globals.glsl"

layout(set = 2, binding = 4) uniform texture2D depthTex;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

void main() {
    float depth = texelFetch(depthTex, ivec2(gl_FragCoord.xy), 0).x;
    if (depth == 0.0) discard;  // sky has its own fog
    float viewZ = G.projParams.x / depth;
    vec3 v = eyeRay(uv) * viewZ;  // eye -> surface, world space
    float dist = length(v);
    float d = max(0.0, dist - G.globalFogParams[0].x);
    float h = (d / dist) * v.z;
    float hk = G.globalFogParams[2].z * h;
    float heightFog = G.globalFogParams[2].y *
                      (1.0 - clamp(exp2(min(1.0, ((abs(h) > 0.01 ? (1.0 - exp2(hk * -1.442695)) / hk : 1.0) * d) * G.globalFogParams[1].w) * 1.442695), 0.0, 1.0));
    vec3 dir = normalize(v);
    float moonT = exp2(log2(clamp(dot(dir, G.globalFogParams[4].xyz), 0.0, 1.0)) * G.globalFogParams[4].w);
    float sunT = exp2(log2(clamp(dot(dir, G.globalFogParams[3].xyz), 0.0, 1.0)) * G.globalFogParams[3].w);
    float hazeK = G.globalFogParams[1].y * (1.0 - heightFog);
    float farT = 1.0 - exp2((d * -1.442695) * G.globalFogParams[1].z);
    vec3 east = mix(G.globalFogColorE.xyz, G.globalFogColorMoon.xyz, moonT);
    vec3 col = (east - G.globalFogColorN.xyz + (G.globalFogColor.xyz - east) * sunT) * farT + G.globalFogColorN.xyz;
    vec3 haze = vec3(G.globalFogColor.w, G.globalFogColorE.w, G.globalFogColorN.w);
    outColor.rgb = G.globalScalars3.z * mix(col, haze, hazeK);
    outColor.a = clamp((1.0 - exp2((G.globalFogParams[1].x * 1.442695) * max(0.0, d - G.globalFogParams[2].x))) * hazeK + heightFog, 0.0, 1.0);
}
