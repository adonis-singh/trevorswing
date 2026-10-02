#version 460
// The G-buffer differential's vertex shader: both fragment programs get the varyings MSM2's VS 08 writes, from
// vertices msm2_gbuffer_test decoded on the CPU (14 floats each: position, normal, tangent + bitangent sign, uv0, uv1).
layout(set = 5, binding = 0) uniform usamplerBuffer vertices;
layout(set = 5, binding = 1, std140) uniform Camera {
  vec4 worldToView[3];  // rows: view = (dot(row, (p, 1)))
  vec4 projection;      // 1 / tan(half fov x), 1 / tan(half fov y), near, far
  vec4 previous;        // the previous frame's clip offset (x, y)
};

layout(location = 1) out vec4 TEXCOORD;            // uv0, clip distance (0 = inside), 1
layout(location = 2) out vec4 TEXCOORD_1;          // uv1, 0, 0
layout(location = 3) out vec3 TEXCOORD_2;          // world normal
layout(location = 4) out vec4 TEXCOORD_3;          // world tangent, bitangent sign
layout(location = 5) out vec3 TEXCOORD_5;          // previous clip x, y, w
layout(location = 6) flat out vec3 TEXCOORD_7;
layout(location = 7) out vec3 TEXCOORD_9;          // MatDrawCB entry + 0.125, 0, view depth offset

float F(int i) { return uintBitsToFloat(texelFetch(vertices, gl_VertexIndex * 14 + i).x); }

void main() {
  const vec4 p = vec4(F(0), F(1), F(2), 1);
  const vec3 v = vec3(dot(worldToView[0], p), dot(worldToView[1], p), dot(worldToView[2], p));
  const float near = projection.z, far = projection.w;
  gl_Position = vec4(v.x * projection.x, -v.y * projection.y, (v.z - near) * far / (far - near), v.z);
  TEXCOORD = vec4(F(10), F(11), 0, 1);
  TEXCOORD_1 = vec4(F(12), F(13), 0, 0);
  TEXCOORD_2 = vec3(F(3), F(4), F(5));
  TEXCOORD_3 = vec4(F(6), F(7), F(8), F(9));
  TEXCOORD_5 = vec3(gl_Position.xy + previous.xy * v.z, v.z);
  TEXCOORD_7 = vec3(0);
  TEXCOORD_9 = vec3(0.125, 0, 0);
}
