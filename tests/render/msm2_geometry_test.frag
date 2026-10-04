// Read every output of native GS_DefaultMaterialVoxel, including its b8-scaled normal.
#version 460
layout(location=1) in vec3 attr0;
layout(location=2) in vec3 attr1;
layout(location=3) in vec3 attr2;
layout(location=4) in vec4 attr3;
layout(location=5) in vec2 attr4;
layout(location=6) in vec3 originalPosition;
layout(location=7) in vec3 normal;
layout(location=0) out vec4 out0;
layout(location=1) out vec4 out1;
layout(location=2) out vec4 out2;
layout(location=3) out vec4 out3;
layout(location=4) out vec4 out4;
layout(location=5) out vec4 out5;
layout(location=6) out vec4 out6;
void main() {
    out0=vec4(attr0,1);out1=vec4(attr1,1);out2=vec4(attr2,1);
    out3=attr3;out4=vec4(attr4,0,1);
    out5=vec4(originalPosition,1);out6=vec4(normal,1);
}
