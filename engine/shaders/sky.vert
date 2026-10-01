#version 460
// Sky dome, ported from GTA V Enhanced vs_sky_velocity_sun_moon_clouds (03025; the colour terms equal
// vs_sky_normal_sun_moon_clouds 03009). The skydome.ydd mesh (sky.tsc, fetched here by index from the storage buffer)
// is scaled by 20000 and centred at (camera x, camera y, horizonLevel) (fn_b1cca0). SunDirection and moonDirection
// are normalize(direction * 20000 + dome centre) (fn_b776f0).
#include "globals.glsl"

layout(std430, set = 0, binding = 7) readonly buffer SkyBuf { float v[]; } Sky;  // indexCount u32 indices, then 7 floats a vertex

layout(location = 0) out vec4 vUv;       // TEXCOORD: dome uv, dome uv shifted towards the sun
layout(location = 1) out vec4 vWorld;    // TEXCOORD_1: world position, horizon fade
layout(location = 2) out vec3 vSky;      // TEXCOORD_2: sky gradient
layout(location = 3) out vec4 vDetail;   // TEXCOORD_3: edge and overlay detail uvs
layout(location = 4) out vec4 vSmall;    // TEXCOORD_4: dither uv, small cloud uv
layout(location = 5) out vec4 vFog;      // TEXCOORD_6: fog colour, fog alpha
layout(location = 6) out vec3 vSunDir;
layout(location = 7) out vec3 vMoonDir;

const float kDomeRadius = 20000.0;

void main() {
    uint indexCount = floatBitsToUint(Sky.v[0]);
    uint vi = floatBitsToUint(Sky.v[1 + gl_VertexIndex]);
    uint b = 1 + indexCount + vi * 7;
    vec3 pos = vec3(Sky.v[b], Sky.v[b + 1], Sky.v[b + 2]);
    vec2 uv0 = vec2(Sky.v[b + 3], Sky.v[b + 4]), uv1 = vec2(Sky.v[b + 5], Sky.v[b + 6]);
    vec3 cam = G.camPos.xyz;
    float horizon = G.skyParams.y;
    vec3 centre = vec3(cam.xy, horizon);
    vec3 P = pos * kDomeRadius + centre;
    vec3 sunDir = normalize(G.skySunDir.xyz * kDomeRadius + centre);
    vSunDir = sunDir;
    vMoonDir = normalize(G.skyMoonDir.xyz * kDomeRadius + centre);
    gl_Position = G.viewProj * vec4(P, 1.0);

    // fog colour and alpha (as fog.frag), at the dome point
    vec3 v = P - cam;
    float dist = sqrt(dot(v, v));
    float d = max(0.0, dist - G.globalFogParams[0].x);
    float h = (d / dist) * v.z;
    float hk = G.globalFogParams[2].z * h;
    vec3 dir = v * inversesqrt(dot(v, v));
    float moonT = exp2(log2(clamp(dot(dir, G.globalFogParams[4].xyz), 0.0, 1.0)) * G.globalFogParams[4].w);
    float sunT = exp2(log2(clamp(dot(dir, G.globalFogParams[3].xyz), 0.0, 1.0)) * G.globalFogParams[3].w);
    float farT = 1.0 - exp2((d * -1.442695) * G.globalFogParams[1].z);
    vec3 east = mix(G.globalFogColorE.xyz, G.globalFogColorMoon.xyz, moonT);
    vFog.xyz = ((east - G.globalFogColorN.xyz) + (G.globalFogColor.xyz - east) * sunT) * farT + G.globalFogColorN.xyz;
    vFog.w = clamp(G.globalFogParams[2].y *
                   (1.0 - clamp(exp2(min(1.0, ((abs(h) > 0.01 ? (1.0 - exp2(hk * -1.442695)) / hk : 1.0) * d) * G.globalFogParams[1].w) * 1.442695), 0.0, 1.0)),
                   0.0, 1.0);

    // sky gradient
    float hz = P.z - horizon;
    float rq = inversesqrt(dot(vec3(v.xy, hz), vec3(v.xy, hz)));
    float az = sqrt(max(0.5 - (rq * v.x) * 0.5, 0.0));
    float up = abs(hz * rq);
    float atp = G.azimuthTransitionColor.w;
    vec3 azCol = az < atp ? (G.azimuthTransitionColor.xyz - G.azimuthEastColor.xyz) * (az / atp) + G.azimuthEastColor.xyz
                          : (G.azimuthWestColor.xyz - G.azimuthTransitionColor.xyz) * ((az - atp) / (1.0 - atp)) + G.azimuthTransitionColor.xyz;
    vec4 zc = G.zenithConstants;
    vec3 toZt = ((zc.z - zc.y) * az + zc.y) * (G.zenithTransitionColor.xyz - azCol);
    vec3 zt = toZt + azCol;
    float zb = clamp(clamp((up - zc.x) / (1.0 - zc.x), 0.0, 1.0) / zc.w, 0.0, 1.0);
    vSky = (up < zc.x ? (up / zc.x) * toZt + azCol : (G.zenithColor.xyz - zt) * zb + zt) * G.skyParams.x;

    float pn = inversesqrt(dot(P, P));
    vWorld = vec4(P, clamp(clamp(dot(P * pn, vec3(0.0, 0.0, 1.0)), 0.0, 1.0) * 5.0, 0.0, 1.0));

    // cloud uvs
    float offset = G.cloudConstants2.y * 0.1;
    vec2 c = uv0 * 2.0 - 1.0;
    float rim = 1.0 - dot(c, c);
    vUv = vec4(uv0, uv0.x - ((sunDir.x - rq * v.x) * offset) * rim, uv0.y - ((sunDir.y - rq * v.y) * offset) * rim);
    vec2 q = uv0 - 0.5;
    vec3 sp = G.speedConstants.xyz;
    vDetail = vec4((q + sp.z) * G.cloudDetailConstants.y, vec2(q.y + sp.y, q.x + sp.y) * G.cloudDetailConstants.w);
    vSmall = vec4(uv1 * 64.0, (q + sp.x) * G.smallCloudConstants.x);
}
