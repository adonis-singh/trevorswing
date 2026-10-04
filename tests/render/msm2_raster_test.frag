// Separate colour makes a passed equality depth test observable even when the depth word stays unchanged.
#version 460
layout(push_constant) uniform Depth { float vertexDepth; float fragmentDepth; float instanceDepth; } d;
layout(location=0) out float colour;
void main() { gl_FragDepth=d.fragmentDepth;colour=.5; }
