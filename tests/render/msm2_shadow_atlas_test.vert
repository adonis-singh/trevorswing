// Fullscreen triangle for independent atlas region/load/store/depth-stage checks.
#version 460
layout(push_constant) uniform Depth { float vertexDepth; float fragmentDepth; } d;
void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    gl_Position = vec4(p * 2 - 1, d.vertexDepth, 1);
}
