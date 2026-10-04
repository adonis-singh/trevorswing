// A fragment stage writes a different depth, exposing null-stage pipeline-key aliasing.
#version 460
layout(push_constant) uniform Depth { float vertexDepth; float fragmentDepth; } d;
void main() { gl_FragDepth = d.fragmentDepth; }
