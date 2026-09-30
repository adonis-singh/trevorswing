#version 460
#extension GL_EXT_nonuniform_qualifier : require

struct Draw {
    vec4 row0, row1, row2;  // object-to-world, row-major 3x4
    uint texture;           // index into the texture array, 0xFFFFFFFF = untextured
    uint flags;             // renderer.cpp DrawFlag bits, tint palette row in bits 8..15
    float alphaRef;
    uint palette;           // tint palette texture index
};
layout(std430, set = 0, binding = 0) readonly buffer Draws { Draw draws[]; };

layout(push_constant) uniform PC {
    mat4 viewProj;
    vec4 camPos;
    vec4 sunDir;
} pc;

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec4 inNrm;
layout(location = 2) in vec2 inUv0;
layout(location = 3) in vec2 inUv1;
layout(location = 4) in vec4 inCol0;
layout(location = 5) in vec4 inCol1;

layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec3 vNrm;
layout(location = 2) out vec2 vUv;
layout(location = 3) out vec4 vCol0;
layout(location = 4) flat out uint vDraw;
layout(location = 5) out vec4 vCol1;

void main() {
    Draw d = draws[gl_InstanceIndex];
    vec4 p = vec4(inPos, 1.0);
    vec3 w = vec3(dot(d.row0, p), dot(d.row1, p), dot(d.row2, p));
    vec3 n = vec3(dot(d.row0.xyz, inNrm.xyz), dot(d.row1.xyz, inNrm.xyz), dot(d.row2.xyz, inNrm.xyz));
    vWorld = w;
    vNrm = n;
    vUv = inUv0;
    vCol0 = inCol0;
    vCol1 = inCol1;
    vDraw = gl_InstanceIndex;
    gl_Position = pc.viewProj * vec4(w, 1.0);
}
