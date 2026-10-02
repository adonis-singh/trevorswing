#version 460
#extension GL_EXT_samplerless_texture_functions : require
// Reflection cube lighting of one face, ported from GTA V Enhanced deferred_cube cs_directional_cube (fxdb 12224):
// the reflection G-buffer (reflection_gbuffer.frag) lit by the sun (N.L x gDirectionalColour x (1 - interior) x
// natural^4 x gDirectionalLight.w, reflection_tweak_directional; no shadow, no specular), the local lights on exterior
// texels (diffuse only, each clamped to luminance 200), and the natural and artificial ambient of lighting_globals
// (rows 43-49) by natural^2 and artificial^2, times albedo, then the fog of rows 50-58 from the cube centre. Sky texels
// (depth 0) keep the sky pass's colour. GTA culls the lights per 16 x 16 tile, which drops only lights that add 0
// here. The emissive term is 0 (gReflectionTweaks.w stays 0: fn_bff6d0 initialises it to (1, 1, 1, 0) and
// its setter at 0xc062c0 has no caller), as is G-buffer z for every ported reflection program.
#include "globals.glsl"
#include "skyfog.glsl"

layout(set = 2, binding = 21) uniform texture2D reflGb0;
layout(set = 2, binding = 22) uniform texture2D reflGb1;
layout(set = 2, binding = 23) uniform texture2D reflDepth;
layout(push_constant) uniform Push { layout(offset = 16) uint face; };
layout(std430, set = 0, binding = 17) readonly buffer CubeLights { uint count; uint w[]; } Cube;  // tse::CubeLight, 15 words

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

// (sc, tc, ma) per face, Vulkan's cube face selection; renderer.cpp's faceAxes
const vec3 kFaceAxes[18] = vec3[18](vec3(0, 0, -1), vec3(0, -1, 0), vec3(1, 0, 0), vec3(0, 0, 1), vec3(0, -1, 0), vec3(-1, 0, 0),
                                    vec3(1, 0, 0), vec3(0, 0, 1), vec3(0, 1, 0), vec3(1, 0, 0), vec3(0, 0, -1), vec3(0, -1, 0),
                                    vec3(1, 0, 0), vec3(0, -1, 0), vec3(0, 0, 1), vec3(-1, 0, 0), vec3(0, -1, 0), vec3(0, 0, -1));

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    float depth = texelFetch(reflDepth, p, 0).x;
    if (depth == 0.0) discard;
    vec4 g0 = texelFetch(reflGb0, p, 0), g1 = texelFetch(reflGb1, p, 0);
    vec2 ndc = uv * 2.0 - 1.0;
    vec3 v = (G.projParams.x / depth) * (ndc.x * kFaceAxes[face * 3u] + ndc.y * kFaceAxes[face * 3u + 1u] + kFaceAxes[face * 3u + 2u]);

    float packed = roundEven(g0.w * 255.0);
    float interior = floor(packed * 0.0078125);
    float natural = floor(packed - interior * 128.0) * 0.0078740157186985015869140625;
    vec2 e = g1.xy * 2.0 - 1.0;
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(e.yx)) * vec2(e.x >= 0.0 ? 1.0 : -1.0, e.y >= 0.0 ? 1.0 : -1.0);
    n = normalize(n);

    float nat2 = natural * natural, art2 = g1.w * g1.w;
    vec3 sun = G.gDirectionalColour.rgb * ((1.0 - interior) * nat2 * nat2 * G.gDirectionalLight.w * clamp(dot(n, -G.gDirectionalLight.xyz), 0.0, 1.0));
    float up = max(0.0, (G.gLightNaturalAmbient0.w + n.z) * G.gLightNaturalAmbient1.w);
    float bounce = clamp(dot(vec3(G.gLightArtificialIntAmbient1.w, G.gLightArtificialExtAmbient0.w, G.gLightArtificialExtAmbient1.w), n), 0.0, 1.0);
    vec3 artificial = (G.gLightArtificialIntAmbient0.rgb * up + G.gLightArtificialIntAmbient1.rgb) * interior +
                      (G.gLightArtificialExtAmbient0.rgb * up + G.gLightArtificialExtAmbient1.rgb) * (1.0 - interior);
    vec3 ambient = G.gLightNaturalAmbient0.rgb * up + G.gLightNaturalAmbient1.rgb + G.gDirectionalAmbientColour.rgb * bounce;
    vec3 local = vec3(0.0);
    vec3 P = G.camPos.xyz + v;
    if (interior == 0.0) {
        for (uint i = 0u; i < Cube.count; i++) {
            uint b = i * 15u;
            if ((Cube.w[b + 14u] & 2u) == 0u) continue;
            vec3 lp = uintBitsToFloat(uvec3(Cube.w[b], Cube.w[b + 1u], Cube.w[b + 2u]));
            vec3 ld = uintBitsToFloat(uvec3(Cube.w[b + 4u], Cube.w[b + 5u], Cube.w[b + 6u]));
            vec3 lc = uintBitsToFloat(uvec3(Cube.w[b + 8u], Cube.w[b + 9u], Cube.w[b + 10u]));
            float invR2 = uintBitsToFloat(Cube.w[b + 3u]), k = uintBitsToFloat(Cube.w[b + 7u]), len = uintBitsToFloat(Cube.w[b + 11u]);
            if (len != 0.0) lp += clamp(dot(P - lp, ld) / (len + 0.0001), 0.0, 1.0) * len * ld;
            vec3 d = lp - P;
            vec3 l = normalize(d + 1e-6);
            float a = clamp(1.0 - dot(d, d) * invR2, 0.0, 1.0);
            a = a / (a * (1.0 - k) + k);
            float cone = clamp(dot(l, -ld) * uintBitsToFloat(Cube.w[b + 12u]) + uintBitsToFloat(Cube.w[b + 13u]), 0.0, 1.0);
            vec3 c = lc * (a * cone * clamp(dot(l, n), 0.0, 1.0));
            local += c * clamp(200.0 / dot(c, vec3(0.3, 0.59, 0.11)), 0.0, 1.0);
        }
    }
    vec3 lit = (sun + local + artificial * art2 + ambient * nat2) * g0.rgb;
    vec4 fog = surfaceFog(v);
    outColor = vec4(mix(lit, fog.rgb, fog.a), 1.0);
}
