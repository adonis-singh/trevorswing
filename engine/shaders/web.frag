#version 460
#extension GL_EXT_nonuniform_qualifier : require
// MSM2's web line, G-buffer stage: gbl_webline_spline_core's G-buffer pixel shader (materialgraph program 15),
// ported line for line in GTA world space, writing the engine's G-buffer (gbuffer.frag's layout) instead of MSM2's:
//   parallax occlusion on the height map (64 - 48 * N.V steps, uv tiled by cm[2].z, cm[5].x, depth cm[3].x),
//   normal N1 from the normal map at the parallax uv (strength cm[2].w), albedo = sqrt(mix(previous frame at the
//   view-bent uv, cm[1].rgb, cm[4].w)).
// MSM2 stores N1 with roughness cm[4].y, and a second normal from the detail map (strength cm[5].y) with cm[0].w for
// its second lobe. GTA's lighting has one normal and no roughness: gb1 takes N1, gb2 GTA's Blinn-Phong terms from the
// roughness (exponent 2 / r^4 - 2, intensity 0.25, fresnel 0.98), the detail normal is dropped. Not reproduced: the
// blue-noise dither of MSM2's 7/8-bit G-buffer packing, the dissolve and clip-plane discard (0 for the hero's webs).
#include "globals.glsl"
#include "web.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec4 vTangent;
layout(location = 3) in vec3 vWorld;
layout(location = 4) flat in uint vWeb;

layout(location = 0) out vec4 gb0;
layout(location = 1) out vec4 gb1;
layout(location = 2) out vec4 gb2;
layout(location = 3) out vec4 gb3;

layout(set = 0, binding = 2) uniform sampler samp;
layout(set = 0, binding = 13) uniform sampler trilinearClamp;
layout(set = 1, binding = 0) uniform texture2D textures[];

void main() {
    WebData w = webs[vWeb];
    vec3 N = normalize(vNormal);
    vec3 T = normalize(vTangent.xyz);
    vec3 B = normalize(cross(N, T) * (vTangent.w < 0.0 ? -1.0 : 1.0));
    vec3 V = normalize(G.camPos.xyz - vWorld);
    float facing = gl_FrontFacing ? 1.0 : -1.0;
    vec3 Nf = N * facing;
    vec2 uv0 = vec2(w.cm[2].z * vUv.x, w.cm[5].x * vUv.y);

    float tv = dot(T, V), bv = dot(B, -V);
    float len = sqrt(tv * tv + bv * bv);
    float k = (1.0 / dot(Nf, V)) * len;
    float depth = w.cm[3].x * facing;
    vec2 delta = vec2(depth * tv / len * k, depth * bv / len * k);
    uint n = uint(int(64.0 - clamp(dot(V, Nf), 0.0, 1.0) * 48.0));
    float stepH = 1.0 / float(int(n));
    vec2 stepUv = delta * stepH;
    vec2 dx = dFdxCoarse(uv0), dy = dFdyCoarse(uv0);
    float hitLayer = 0.0, hitH = 0.0, prevLayer = 0.0, prevHit = 0.0;
    float hPrev = 1.0, layer = 1.0;
    vec2 uv = uv0;
    for (uint i = 0u; i < min(64u, n); ++i) {
        uv -= stepUv;
        float h = textureGrad(sampler2D(textures[nonuniformEXT(w.slots.y)], samp), uv, dx, dy).x;
        float next = layer - stepH;
        if (h > next) {
            prevHit = hPrev;
            prevLayer = layer;
            hitH = h;
            hitLayer = next;
            break;
        }
        hPrev = h;
        layer = next;
    }
    float a = prevLayer - prevHit, b = hitLayer - hitH;
    float f = 1.0 - ((a * hitLayer - prevLayer * b) / max(a - b, 9.9999999392252902907785028219223e-09));
    vec2 puv = uv0 - f * delta;

    vec2 n1 = (texture(sampler2D(textures[nonuniformEXT(w.slots.x)], samp), puv).xy * 2.0 - 1.0) * w.cm[2].w;
    vec3 N1 = normalize(T * n1.x + B * n1.y + Nf * (1.0 - dot(n1, n1)));

    vec3 I = -V;
    float d = dot(I, N1);
    vec3 R = normalize(I - (abs(d) + d) * N1);
    vec4 clip = w.prevViewProj * vec4(vWorld, 1.0);
    vec2 suv = vec2(clamp(clip.x / clip.w * 0.5 + 0.5, 0.0, 1.0), clamp(clip.y / clip.w * 0.5 + 0.5, 0.0, 1.0));
    suv += vec2(dot(normalize(G.camRight.xyz), R), dot(normalize(G.camUp.xyz), R)) * w.cm[2].y;
    vec3 behind = textureLod(sampler2D(textures[nonuniformEXT(w.slots.z)], trilinearClamp), suv, 0.0).rgb;

    float r = clamp(w.cm[4].y, 0.0, 1.0);
    float exponent = 2.0 / (r * r * r * r) - 2.0;
    gb0 = vec4(clamp(sqrt(clamp(mix(behind, w.cm[1].rgb, w.cm[4].w), 0.0, 1.0)), 0.0, 1.0), 1.0);
    gb1 = vec4(N1 * 0.5 + 0.5, 1.0);
    gb2 = vec4(sqrt(0.25), sqrt(clamp(exponent / 512.0, 0.0, 1.0)), 0.98, 1.0);
    gb3 = vec4(sqrt((G.gLightArtificialIntAmbient0.w + 1.0) * 0.5), sqrt(0.5), 0.0, 1.0);
}
