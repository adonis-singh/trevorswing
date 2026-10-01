#version 460
// trees_lod2 billboard into one cascade of the sun shadow atlas, ported from VS_Cascade_PropFoliageLod2 (fxdb 01281):
// as billboard.vert with the cascade's axes (rows of shadowMat: x right, y up, -z towards the sun as view z), the
// horizontal axis left unnormalised, and the quad pushed away from the sun by 0.3 * treeLod2Params.x * uv2.x.
#include "globals.glsl"
#include "draw.glsl"

layout(push_constant) uniform Push { uint cascade; } P;

layout(location = 0) in vec3 inPos;
layout(location = 2) in vec2 inCorner;
layout(location = 3) in vec2 inUv1;
layout(location = 5) in float inSize;
layout(location = 6) in float inBlend;

layout(location = 0) out vec2 vUv;
layout(location = 1) flat out uint vDraw;

void main() {
    DrawData d = draws[gl_InstanceIndex];
    vDraw = gl_InstanceIndex;
    mat4 s = G.shadowMat[P.cascade];
    vec3 r = normalize(vec3(s[0][0], s[1][0], s[2][0])), u = normalize(vec3(s[0][1], s[1][1], s[2][1]));
    vec3 z = -normalize(vec3(s[0][2], s[1][2], s[2][2]));
    vec3 h = vec3(-z.y, z.x, 0.0);
    vec2 o = inCorner * d.billboard.xy;
    vec3 p = inPos - z * (d.billboard.x * inSize * 0.3) + o.x * mix(r, h, inBlend) - o.y * mix(u, vec3(0, 0, 1), inBlend);
    vec3 q = mat3(d.row[0].xyz, d.row[1].xyz, d.row[2].xyz) * p;
    vec3 wp = vec3(dot(d.row[0], vec4(q, 1)), dot(d.row[1], vec4(q, 1)), dot(d.row[2], vec4(q, 1)));
    gl_Position = s * vec4(wp, 1);
    vUv = inUv1;
}
