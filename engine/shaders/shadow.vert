#version 460
// Shadow caster: world position into one cascade of the sun shadow atlas.
#include "globals.glsl"
#include "draw.glsl"

layout(push_constant) uniform Push { uint cascade; } P;

layout(location = 0) in vec3 inPos;
layout(location = 2) in vec2 inUv0;

layout(location = 0) out vec2 vUv;
layout(location = 1) flat out uint vDraw;

void main() {
    DrawData d = draws[gl_InstanceIndex];
    vDraw = gl_InstanceIndex;
    vec3 wp = vec3(dot(d.row[0], vec4(inPos, 1)), dot(d.row[1], vec4(inPos, 1)), dot(d.row[2], vec4(inPos, 1)));
    gl_Position = G.shadowMat[P.cascade] * vec4(wp, 1);
    vUv = inUv0;
}
