#version 460
// Moon (instance 0) and sun (instance 1) discs, ported from GTA V Enhanced vs_moon (03059) and vs_sun (03061).
// fn_b1cca0 draws each as an immediate-mode fan: the centre (uv 0.5, 0.5), then ring points k = 0..88 at the angle
// of entry 2k mod 176 of its 176-step sin / cos table, position (r cos, 0, r sin), uv (cos, sin) * 0.5 + 0.5, with
// an identity world matrix. Here the fan is a list of 88 triangles. The shaders turn the disc plane to face the
// camera around the disc position, direction * 20000 + (camera x, camera y, horizonLevel) (fn_b776f0).
#include "globals.glsl"
#include "skyfog.glsl"

layout(location = 0) out vec2 vUv;
layout(location = 1) out vec4 vFog;    // sun: fog colour, fog alpha; moon: w visibility
layout(location = 2) flat out uint vSun;

void main() {
    uint t = uint(gl_VertexIndex) / 3u, c = uint(gl_VertexIndex) % 3u;
    vec3 pos = vec3(0.0);
    vec2 uv = vec2(0.5);
    if (c != 0u) {
        float a = float((2u * (t + c - 1u)) % 176u) * (6.2831853 / 176.0);
        float r = gl_InstanceIndex == 1 ? G.skyParams.z : G.skyParams.w;
        pos = vec3(r * cos(a), 0.0, r * sin(a));
        uv = vec2(cos(a), sin(a)) * 0.5 + 0.5;
    }
    vec3 cam = G.camPos.xyz;
    vec3 centre = vec3(cam.xy, G.skyParams.y);
    vec3 S = (gl_InstanceIndex == 1 ? G.skySunDir.xyz : G.skyMoonDir.xyz) * 20000.0 + centre;
    vec3 d = normalize(cam - S);
    vec2 r = normalize(vec2(-d.y, d.x));
    vec3 P = S + vec3(pos.x * r.x + pos.y * d.x - pos.z * (d.z * r.y),
                      pos.x * r.y + pos.y * d.y + pos.z * (r.x * d.z),
                      pos.y * d.z + pos.z * (r.y * d.x - r.x * d.y));
    gl_Position = G.viewProj * vec4(P, 1.0);
    vec3 v = P - cam;
    vec4 fog = skyFog(v * (inversesqrt(dot(v, v)) * 25000.0));
    vSun = uint(gl_InstanceIndex);
    if (gl_InstanceIndex == 1) {
        vUv = uv;
        vFog = fog;
    } else {
        vUv = vec2(uv.x, 1.0 - uv.y);
        vFog = vec4(0.0, 0.0, 0.0, clamp(clamp(normalize(P).z, 0.0, 1.0) * 5.0, 0.0, 1.0) * clamp(1.0 - fog.w, 0.0, 1.0));
    }
}
