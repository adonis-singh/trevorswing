#version 460
// Level 0 of the paraboloid reflection map from the reflection cube, ported from GTA V Enhanced
// PS_refMipBlurCubeToParab (shaders_init_glsl 00170) and VS_refMipBlurCubeToParabT (00040), drawn by fn_44d110
// @0x44d7b3 as two quads: the left half with TEXCOORD.z +1 (lower hemisphere), the right half with -1 (upper),
// TEXCOORD.xy -1..1 over each half (x mirrored on the right, y -1 at the top). The cube is indexed by world direction.

layout(set = 0, binding = 8) uniform sampler clampSamp;
layout(set = 2, binding = 19) uniform textureCube reflCube;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

void main() {
    bool upper = uv.x >= 0.5;
    vec2 t = vec2(upper ? 3.0 - uv.x * 4.0 : uv.x * 4.0 - 1.0, uv.y * 2.0 - 1.0);
    vec3 c = textureLod(samplerCube(reflCube, clampSamp), vec3(t * -2.0, (dot(t, t) - 1.0) * (upper ? -1.0 : 1.0)), 0.0).rgb;
    bool finite = !any(isnan(c)) && !any(isinf(c));
    outColor = vec4(finite ? c : vec3(0.0), 1.0);
}
