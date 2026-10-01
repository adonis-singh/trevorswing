#version 460
// Cloud hats, ported from GTA V Enhanced VSCloudsVertScatterPiercing: 03071 (= 03072, clouds_fast and clouds_anim:
// depth at the far plane), 03075 (= 03085, clouds_animsoft and clouds_soft), 03068 (clouds_altitude: layer uvs offset
// by gUVOffset[1].zw instead of the animation offsets). Clip space is the engine's (G.viewProj of the camera-relative
// position plus the camera), so the finite variants need no depth clamp.
#include "globals.glsl"
#include "cloudhat.glsl"

layout(location = 0) out vec4 vView;      // TEXCOORD_1: direction from the camera, distance
layout(location = 1) out vec4 vNormal;    // TEXCOORD_1_1: world normal, COLOR.w
layout(location = 2) out vec4 vTangent;   // TEXCOORD_2: world tangent, COLOR.y
layout(location = 3) out vec4 vBinormal;  // TEXCOORD_3: world binormal, COLOR.z
layout(location = 4) out vec2 vUv1;       // TEXCOORD_4
layout(location = 5) out vec4 vUv23;      // TEXCOORD_5
layout(location = 6) out float vViewZ;    // TEXCOORD_6.w
layout(location = 7) out vec4 vPierce;    // TEXCOORD_7: view direction off the sun axis, piercing term
layout(location = 8) out vec3 vScatter;   // TEXCOORD_8
layout(location = 9) out vec4 vFog;       // TEXCOORD_9
layout(location = 10) flat out uint vDraw;

void main() {
    HatDraw d = Hats.d[gl_InstanceIndex];
    vDraw = gl_InstanceIndex;
    uint e = floatBitsToUint(d.animScale3Soft.w);
    uint indexCount = Mesh.v[0];
    uint b = 1u + indexCount + (Mesh.v[1u + d.tex1.z + gl_VertexIndex] + d.tex1.w) * 16u;
    vec3 pos = uintBitsToFloat(uvec3(Mesh.v[b], Mesh.v[b + 1u], Mesh.v[b + 2u]));
    vec4 col = uintBitsToFloat(uvec4(Mesh.v[b + 3u], Mesh.v[b + 4u], Mesh.v[b + 5u], Mesh.v[b + 6u]));
    vec3 nrm = uintBitsToFloat(uvec3(Mesh.v[b + 7u], Mesh.v[b + 8u], Mesh.v[b + 9u]));
    vec2 uv = uintBitsToFloat(uvec2(Mesh.v[b + 10u], Mesh.v[b + 11u]));
    vec4 tan = uintBitsToFloat(uvec4(Mesh.v[b + 12u], Mesh.v[b + 13u], Mesh.v[b + 14u], Mesh.v[b + 15u]));
    mat3 R = transpose(mat3(d.world[0].xyz, d.world[1].xyz, d.world[2].xyz));
    vec3 p = R * pos + vec3(d.world[0].w, d.world[1].w, d.world[2].w);

    vec4 clip = G.viewProj * vec4(p + G.camPos.xyz, 1.0);
    gl_Position = vec4(clip.xy, hatInfinite(e) ? 0.0 : clip.z, clip.w);
    vViewZ = clip.w;

    float dist = sqrt(dot(p, p));
    vec3 dir = p / dist;
    vView = vec4(dir, dist);
    vec3 bin = cross(tan.xyz, nrm) * tan.w;
    vNormal = vec4(normalize(R * nrm), col.w);
    vTangent = vec4(normalize(R * tan.xyz), col.y);
    vBinormal = vec4(normalize(R * bin), col.z);

    vec2 uv1 = d.rescaleUV12.xy * uv + d.rescaleUV3UVOffset1.zw;
    vec2 uv2 = d.rescaleUV12.zw * uv + d.uvOffset23.xy;
    vec2 uv3 = d.rescaleUV3UVOffset1.xy * uv + d.uvOffset23.zw;
    if (e == 4u) {
        vUv1 = uv1 + d.uvOffset[1].zw + clamp(d.uvOffset[0].xy - 1000.0, 0.0, 1.0);
        vUv23 = vec4(uv2 + d.uvOffset[1].zw, uv3 + d.uvOffset[1].zw);
    } else {
        vUv1 = uv1 + d.animScale12.xy * d.uvOffset[0].xy;
        vUv23 = vec4(uv2 + d.animScale12.zw * d.uvOffset[0].zw, uv3 + d.animScale3Soft.xy * d.uvOffset[1].xy);
    }

    float c = dot(dir, d.sunDir.xyz);
    float phase = d.scatter.z * ((c * c + 1.0) / exp2(log2(abs((d.scatter.y + 1.0) - (c * 2.0) * d.scatter.x)) * 1.5));
    vec3 off = -dir - d.sunDir.xyz * dot(-dir, d.sunDir.xyz);
    vPierce = vec4(off * inversesqrt(dot(off, off)), exp2(log2(abs(clamp(c, 0.0, 1.0))) * d.piercing.x));
    vScatter = phase * d.sunColor.xyz * d.scatter.w;

    // fog (as sky.vert), raised to at least 1 - COLOR.x, with the haze colour (fog colour w components) by
    // globalFogParams[2].w (1 - COLOR.x)
    float fade = 1.0 - col.x;
    float fd = max(0.0, dist - G.globalFogParams[0].x);
    float h = (fd / dist) * p.z;
    float hk = G.globalFogParams[2].z * h;
    float moonT = exp2(log2(clamp(dot(dir, G.globalFogParams[4].xyz), 0.0, 1.0)) * G.globalFogParams[4].w);
    float sunT = exp2(log2(clamp(dot(dir, G.globalFogParams[3].xyz), 0.0, 1.0)) * G.globalFogParams[3].w);
    float farT = 1.0 - exp2((fd * -1.442695) * G.globalFogParams[1].z);
    vec3 east = mix(G.globalFogColorE.xyz, G.globalFogColorMoon.xyz, moonT);
    float fogA = max(clamp(G.globalFogParams[2].y *
                               (1.0 - clamp(exp2(min(1.0, ((abs(h) > 0.01 ? (1.0 - exp2(hk * -1.442695)) / hk : 1.0) * fd) * G.globalFogParams[1].w) * 1.442695), 0.0, 1.0)),
                           0.0, 1.0),
                     fade);
    float haze = G.globalFogParams[2].w * fade;
    vec3 fogCol = ((east - G.globalFogColorN.xyz) + (G.globalFogColor.xyz - east) * sunT) * farT + G.globalFogColorN.xyz;
    vFog = vec4((1.0 - haze) * fogA * fogCol + vec3(G.globalFogColor.w, G.globalFogColorE.w, G.globalFogColorN.w) * haze, (1.0 - haze) * (1.0 - fogA));
}
