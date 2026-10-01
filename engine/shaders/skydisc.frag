#version 460
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_samplerless_texture_functions : require
// Moon and sun discs, ported from GTA V Enhanced ps_moon (09800) and ps_sun (09803). Blended src * dest alpha + dst
// (sky + 0x65c), so the sky's alpha (visibility minus cloud cover) weights them; drawn on sky pixels only (the
// stencil test of sky + 0x660).
#include "globals.glsl"

layout(set = 0, binding = 2) uniform sampler samp;
layout(set = 1, binding = 0) uniform texture2D textures[];
layout(set = 2, binding = 4) uniform texture2D depthTex;

layout(location = 0) in vec2 vUv;
layout(location = 1) in vec4 vFog;
layout(location = 2) flat in uint vSun;
layout(location = 0) out vec4 outColor;

void main() {
    if (texelFetch(depthTex, ivec2(gl_FragCoord.xy), 0).x != 0.0) discard;
    if (vSun == 1u) {
        vec3 disc = G.sunDisc.xyz;
        outColor = vec4(((vFog.xyz - disc) * vFog.w + disc) * G.globalScalars3.z, 1.0);
        return;
    }
    vec4 tex = texture(sampler2D(textures[uint(G.skyTextures.w)], samp), vUv);
    vec2 q = (vUv - 0.5) * 2.0;
    vec3 n = normalize(vec3(q.x, sqrt(max(1.0 - dot(q, q), 0.001)), q.y));
    float phase = max(0.0, dot(n, normalize(G.lunarCycle.xyz)));
    outColor = vec4(tex.xyz * vFog.w * tex.w * phase * G.moonColor.xyz * G.sunDisc.w * G.globalScalars3.z, 1.0);
}
