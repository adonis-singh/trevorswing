#version 460
// Every output of MSM2's G-buffer vertex shader, interpolated, into six RGBA32F targets (msm2_gbuffer_test).
layout(location = 1) in vec4 TEXCOORD;
layout(location = 2) in vec4 TEXCOORD_1;
layout(location = 3) in vec3 TEXCOORD_2;
layout(location = 4) in vec4 TEXCOORD_3;
layout(location = 5) in vec3 TEXCOORD_5;
layout(location = 6) flat in vec3 TEXCOORD_7;
layout(location = 7) in vec3 TEXCOORD_9;
layout(location = 0) out vec4 out0;
layout(location = 1) out vec4 out1;
layout(location = 2) out vec4 out2;
layout(location = 3) out vec4 out3;
layout(location = 4) out vec4 out4;
layout(location = 5) out vec4 out5;

void main() {
  out0 = TEXCOORD;
  out1 = TEXCOORD_1;
  out2 = vec4(TEXCOORD_2, TEXCOORD_3.w);
  out3 = vec4(TEXCOORD_3.xyz, TEXCOORD_5.x);
  out4 = vec4(TEXCOORD_5.yz, TEXCOORD_7.xy);
  out5 = vec4(TEXCOORD_7.z, TEXCOORD_9);
}
