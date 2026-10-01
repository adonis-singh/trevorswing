#version 460
// Light volume: the faces of the light's world-space box that face away from the eye (36 vertices per instance, the
// others collapse), so every pixel the volume covers is shaded once, also with the eye inside the box. GTA draws
// sphere / cone / capsule meshes for the same pass; the fragment program's attenuation is what bounds the light.
#include "globals.glsl"
#include "light.glsl"

layout(location = 0) flat out uint lightIndex;

void main() {
    lightIndex = gl_InstanceIndex;
    vec3 lo = Lights.l[gl_InstanceIndex].boxMin.xyz, hi = Lights.l[gl_InstanceIndex].boxMax.xyz;
    int face = gl_VertexIndex / 6, corner = gl_VertexIndex % 6;
    int axis = face >> 1;
    bool maxSide = (face & 1) == 1;
    float eyeAxis = G.camPos[axis];
    if (maxSide ? eyeAxis >= hi[axis] : eyeAxis <= lo[axis]) {
        gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    const ivec2 quad[6] = ivec2[](ivec2(0, 0), ivec2(1, 0), ivec2(1, 1), ivec2(0, 0), ivec2(1, 1), ivec2(0, 1));
    vec3 p;
    p[axis] = maxSide ? hi[axis] : lo[axis];
    int u = (axis + 1) % 3, v = (axis + 2) % 3;
    p[u] = quad[corner].x == 1 ? hi[u] : lo[u];
    p[v] = quad[corner].y == 1 ? hi[v] : lo[v];
    gl_Position = G.viewProj * vec4(p, 1.0);
}
