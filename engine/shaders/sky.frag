#version 460
#extension GL_EXT_samplerless_texture_functions : require
// Sky where no geometry was drawn, ported from GTA V Enhanced vs_sky_normal_sun_moon (03007) and
// ps_sky_normal_sun_moon (09748) and evaluated per pixel. The game draws its dome mesh scaled by 20000 and centred at
// (camera x, camera y, horizonLevel) (fn_b1cca0); here the dome point of a pixel is where its eye ray leaves that
// sphere. Not reproduced: clouds, sun and moon discs, stars, the +-5e-5 dither noise, and interpolation across the
// dome mesh's triangles (the vertex terms are evaluated per pixel).
#include "globals.glsl"

layout(set = 2, binding = 4) uniform texture2D depthTex;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

const float kDomeRadius = 20000.0;

void main() {
    if (texelFetch(depthTex, ivec2(gl_FragCoord.xy), 0).x != 0.0) discard;
    vec3 cam = G.camPos.xyz;
    float horizon = G.skyParams.y;
    vec3 ray = normalize(eyeRay(uv));
    vec3 o = vec3(0.0, 0.0, cam.z - horizon);
    float b = dot(o, ray);
    vec3 P = cam + (-b + sqrt(b * b - (dot(o, o) - kDomeRadius * kDomeRadius))) * ray;  // dome point, world space

    // vertex shader: fog colour and alpha (as fog.frag), sky gradient
    vec3 v = P - cam;
    float dist = length(v);
    float d = max(0.0, dist - G.globalFogParams[0].x);
    float h = (d / dist) * v.z;
    float hk = G.globalFogParams[2].z * h;
    vec3 dir = v * inversesqrt(dot(v, v));
    float moonT = exp2(log2(clamp(dot(dir, G.globalFogParams[4].xyz), 0.0, 1.0)) * G.globalFogParams[4].w);
    float sunT = exp2(log2(clamp(dot(dir, G.globalFogParams[3].xyz), 0.0, 1.0)) * G.globalFogParams[3].w);
    float farT = 1.0 - exp2((d * -1.442695) * G.globalFogParams[1].z);
    vec3 east = mix(G.globalFogColorE.xyz, G.globalFogColorMoon.xyz, moonT);
    vec3 fogCol = ((east - G.globalFogColorN.xyz) + (G.globalFogColor.xyz - east) * sunT) * farT + G.globalFogColorN.xyz;
    float fogA = clamp(G.globalFogParams[2].y *
                       (1.0 - clamp(exp2(min(1.0, ((abs(h) > 0.01 ? (1.0 - exp2(hk * -1.442695)) / hk : 1.0) * d) * G.globalFogParams[1].w) * 1.442695), 0.0, 1.0)),
                       0.0, 1.0);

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
    vec3 sky = (up < zc.x ? (up / zc.x) * toZt + azCol : (G.zenithColor.xyz - zt) * zb + zt) * G.skyParams.x;
    float pn = inversesqrt(dot(P, P));
    float w = clamp(clamp(dot(P * pn, vec3(0.0, 0.0, 1.0)), 0.0, 1.0) * 5.0, 0.0, 1.0);

    // pixel shader: sun glow (Cornette-Shanks phase with sunConstants), fog
    vec3 sunDir = normalize(G.skySunDir.xyz * kDomeRadius + vec3(cam.xy, horizon));
    float r = inversesqrt(dot(vec4(P, w), vec4(P, w)));
    float c = dot(P * r, -sunDir);
    vec4 sc = G.sunConstants;
    float glow = sc.z * ((c * c + 1.0) / exp2(log2(abs(sc.y - sc.x * c)) * 1.5));
    vec3 col = clamp(1.0 - glow, 0.0, 1.0) * sky + (G.sunColorHdr.xyz * clamp(glow, 0.0, 1.0)) * sc.w;
    outColor = vec4((col + (fogCol - col) * fogA) * G.globalScalars3.z, clamp(w, 0.0, 1.0));
}
