#version 460
// MSM2's web line tube, vertex stage: the mesh path of gbl_webline_spline_core's G-buffer program (materialgraph
// vertex shader 17, the 16-byte vertex branch) for an untransformed object, then MSM2 world -> GTA world (x, -z, y).
// Vertex (msm2::SplineTube): i16 x, y | i16 z, w3 | u32 nx10 ny10 tx10 s2 | i16 u, v; w3 low 10 bits tangent y,
// its sign the bitangent sign.
#include "globals.glsl"
#include "web.glsl"

layout(location = 0) in uvec4 inV;

layout(location = 0) out vec2 vUv;       // TEXCOORD.xy
layout(location = 1) out vec3 vNormal;   // TEXCOORD_2
layout(location = 2) out vec4 vTangent;  // TEXCOORD_3, w the bitangent sign
layout(location = 3) out vec3 vWorld;
layout(location = 4) flat out uint vWeb;

vec3 toGta(vec3 m) { return vec3(m.x, -m.z, m.y); }

int lo16(uint v) { return int(v << 16) >> 16; }
int hi16(uint v) { return int(v) >> 16; }

void main() {
    WebData w = webs[gl_InstanceIndex];
    vWeb = gl_InstanceIndex;
    vec3 p = w.centerScale.xyz + vec3(lo16(inV.x), hi16(inV.x), lo16(inV.y)) * w.centerScale.w;
    int w3 = hi16(inV.y);
    float a = float(inV.z & 1023u) * 0.000977517105638980865478515625;
    float b = float((inV.z >> 10) & 1023u) * 0.000977517105638980865478515625;
    float c = float((inV.z >> 20) & 1023u) * 0.000977517105638980865478515625;
    float s = float(inV.z >> 30) * 0.3333333432674407958984375 * 3.0;
    float nzPos = clamp(s - 1.0, 0.0, 1.0);
    float nx = a * 2.8284270763397216796875 - 1.41421353816986083984375;
    float ny = b * 2.8284270763397216796875 - 1.41421353816986083984375;
    float nd = nx * nx + ny * ny;
    float nk = sqrt(1.0 - nd * 0.25);
    float nz = abs(1.0 - nd * 0.5);
    vec3 n = vec3(nk * nx, nk * ny, nzPos < 0.5 ? -nz : nz);
    float tx = c * 2.8284270763397216796875 - 1.41421353816986083984375;
    float ty = float(abs(w3) & 1023) * 0.00276483595371246337890625 - 1.41421353816986083984375;
    float td = tx * tx + ty * ty;
    float tk = sqrt(1.0 - td * 0.25);
    float tz = abs(1.0 - td * 0.5);
    vec3 t = vec3(tx * tk, ty * tk, (s - nzPos * 2.0) < 0.5 ? -tz : tz);
    vUv = vec2(lo16(inV.w), hi16(inV.w)) * w.uvScale.xy;
    vNormal = toGta(n);
    vTangent = vec4(toGta(t), w3 >= 0 ? 1.0 : -1.0);
    vWorld = toGta(p);
    gl_Position = G.viewProj * vec4(vWorld, 1.0);
}
