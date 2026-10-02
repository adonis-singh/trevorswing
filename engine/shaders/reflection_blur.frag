#version 460
// Paraboloid reflection map level i from level i - 1, ported from GTA V Enhanced PS_refMipBlur_1, _3, _5 and _N
// (shaders_init_glsl 00171, 00173, 00175, 00177; one program per tap count, the same arithmetic): the mean of n x n
// bilinear taps one source texel apart around the texel, a tap outside its hemisphere's disc (r^2 >= 1) taken from the
// other hemisphere at (-x, y) / r^2. refMipBlurParams of fn_44d110: (0, n, 1, 2^i / (2 S)), S the map height.

layout(set = 0, binding = 13) uniform sampler trilinearClamp;
layout(set = 2, binding = 20) uniform texture2D reflMap;
layout(push_constant) uniform BlurPush {
    layout(offset = 16) vec4 refMipBlurParams;
    uint srcMip;
} P;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

void main() {
    bool upper = uv.x >= 0.5;
    float centre = upper ? 0.75 : 0.25, other = upper ? 0.25 : 0.75;
    uint n = uint(int(P.refMipBlurParams.y));
    float w = P.refMipBlurParams.w, half_ = (float(int(n)) - 1.0) * 0.5;
    vec3 sum = vec3(0.0);
    for (uint j = 0u; j < n; j++) {
        for (uint i = 0u; i < n; i++) {
            float x = ((uv.x - centre) + (w * 0.5) * (float(int(i)) - half_)) * 4.0;
            float y = ((uv.y - 0.5) + (float(int(j)) - half_) * w) * 2.0;
            float r2 = dot(vec2(x, y), vec2(x, y));
            vec3 q = r2 >= 1.0 ? vec3(-(x / r2), y / r2, other) : vec3(x, y, centre);
            sum += textureLod(sampler2D(reflMap, trilinearClamp), vec2(q.z + q.x * 0.25, q.y * 0.5 + 0.5), float(P.srcMip)).rgb;
        }
    }
    outColor = vec4(sum / float(int(n * n)), 1.0);
}
