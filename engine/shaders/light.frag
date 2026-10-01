#version 460
#extension GL_EXT_samplerless_texture_functions : require
// Deferred point, spot and capsule lights, ported from GTA V Enhanced PS_pointCM_exterior (09968), PS_spotCM_exterior
// (09889) and PS_capsule_standard (10004) in data/engine/shaders_glsl, added into the HDR target after the sun.
// Reproduced: attenuation clamp(1 - d^2 / r^2) remapped by the falloff exponent, the spot cone term, the capsule's
// closest point on its segment, the culling plane, the sun's specular exponent remap and fresnel terms with the
// specular fade. Not reproduced: SSAO (1), the screen-space shadow march (taken only when deferredLightParams[8].x > 0;
// 0x142888670 is 0), the interior stencil test (every pixel is exterior here), shadow-casting lights (flag 0x40).
#include "globals.glsl"
#include "light.glsl"

layout(set = 2, binding = 0) uniform texture2D gbuf0;
layout(set = 2, binding = 1) uniform texture2D gbuf1;
layout(set = 2, binding = 2) uniform texture2D gbuf2;
layout(set = 2, binding = 4) uniform texture2D depthTex;

layout(location = 0) flat in uint lightIndex;
layout(location = 0) out vec4 outColor;

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    float depth = texelFetch(depthTex, px, 0).x;
    if (depth == 0.0) discard;  // sky
    vec4 p[14] = Lights.l[lightIndex].p;
    vec3 ray = eyeRay(gl_FragCoord.xy * G.screenSize.zw);
    vec3 P = G.camPos.xyz + ray * (G.projParams.x / depth);
    vec3 V = normalize(ray);  // eye -> surface

    int type = int(p[4].x);
    vec3 Lv = p[0].xyz - P;
    if (type == 4) Lv += (clamp(dot(P - p[0].xyz, p[1].xyz) / p[5].x, 0.0, 1.0) * p[5].x) * p[1].xyz;
    float d2 = dot(Lv, Lv);
    vec3 L = Lv * inversesqrt(d2);
    float att = clamp(1.0 - d2 * p[4].z, 0.0, 1.0);
    float f = att / (att * (1.0 - p[7].x) + p[7].x);
    if (type == 2) f *= clamp(dot(L, -p[1].xyz) * p[5].w + p[5].z, 0.0, 1.0);
    f *= float(dot(vec4(P, 1.0), p[6]) >= 0.0);
    if (f < 1e-6) discard;

    vec3 albedo = texelFetch(gbuf0, px, 0).rgb;
    vec3 N = normalize(texelFetch(gbuf1, px, 0).xyz * 2.0 - 1.0);
    vec4 g2 = texelFetch(gbuf2, px, 0);
    float specInt = clamp(g2.x * g2.x, 0.0, 1.0);
    float e = g2.y * g2.y * 512.0;
    float over = max(0.0, e - 500.0);
    float expo = (e - over) * 3.0 + over * 558.0;
    float fres = g2.z;

    vec3 H = normalize(L - V);
    float NdotL = clamp(dot(N, L), 0.0, 1.0);
    float nv = 1.0 - clamp(dot(-V, N), 0.0, 1.0);
    float lh = 1.0 - clamp(dot(H, L), 0.0, 1.0);
    float nv4 = nv * nv;
    nv4 *= nv4;
    float lh4 = lh * lh;
    lh4 *= lh4;
    float diff = (1.0 - ((1.0 - fres) + nv * fres * nv4) * specInt) * NdotL;
    float spec = specInt * p[8].z * NdotL * ((expo + 2.0) * 0.125) * exp2(log2(clamp(dot(N, H) + 1e-8, 0.0, 1.0)) * (expo + 1e-8)) *
                 ((1.0 - fres) + lh * fres * lh4);
    // shadow / AO blend (_447 - ao^2) * [8].y + ao^2 is 1 with ao = 1 and no screen-space shadow
    outColor = vec4(p[3].w * p[3].rgb * f * G.globalScalars3.z * (spec + albedo * albedo * diff), 0.0);
}
