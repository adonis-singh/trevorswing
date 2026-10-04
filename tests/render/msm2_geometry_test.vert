// Controlled inputs to the installed GS. The reference variant receives independently
// projected/expanded positions; it does not replace a production character program.
#version 460
layout(set=0,binding=7,std140) uniform Source {
    vec4 original[48];
    vec4 projected[48];
    vec4 attributes[15];
    vec4 normal;
} source;
layout(location=1) out vec3 attr0;
layout(location=2) out vec3 attr1;
layout(location=3) out vec3 attr2;
layout(location=4) out vec4 attr3;
layout(location=5) out vec2 attr4;
#if REFERENCE
layout(location=6) out vec3 originalPosition;
layout(location=7) out vec3 normal;
#endif
void main() {
    uint i=uint(gl_VertexIndex),a=(i%3)*5;
    gl_Position=REFERENCE!=0?source.projected[i]:source.original[i];
    attr0=source.attributes[a].xyz;
    attr1=source.attributes[a+1].xyz;
    attr2=source.attributes[a+2].xyz;
    attr3=source.attributes[a+3];
    attr4=source.attributes[a+4].xy;
#if REFERENCE
    originalPosition=source.original[i].xyz;
    normal=source.normal.xyz;
#endif
}
