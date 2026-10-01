#version 460
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_samplerless_texture_functions : require
// Cloud hats, ported from GTA V Enhanced PSCloudsVertScatterPiercing: 09828 (clouds_fast), 09820 (clouds_anim),
// 09824 (clouds_animsoft), 09841 (clouds_soft), 09814 (clouds_altitude; 09824 with the detail sampler for density and
// normal, here one sampler for all). Blended over the HDR target by alpha; fragments behind the scene depth are
// dropped (GTA's depth test). The soft variants fade with the view distance to the scene behind over
// gSoftParticleRange.
#include "globals.glsl"
#include "cloudhat.glsl"

layout(set = 0, binding = 2) uniform sampler samp;
layout(set = 1, binding = 0) uniform texture2D textures[];
layout(set = 2, binding = 4) uniform texture2D depthTex;

layout(location = 0) in vec4 vView;
layout(location = 1) in vec4 vNormal;
layout(location = 2) in vec4 vTangent;
layout(location = 3) in vec4 vBinormal;
layout(location = 4) in vec2 vUv1;
layout(location = 5) in vec4 vUv23;
layout(location = 6) in float vViewZ;
layout(location = 7) in vec4 vPierce;
layout(location = 8) in vec3 vScatter;
layout(location = 9) in vec4 vFog;
layout(location = 10) flat in uint vDraw;
layout(location = 0) out vec4 outColor;

vec4 tex(uint slot, vec2 uv) { return texture(sampler2D(textures[nonuniformEXT(slot)], samp), uv); }

vec3 unpackNormal(vec4 t) {
    vec2 xy = t.xy * 2.0 - 1.0;
    return vec3(xy, sqrt(clamp(1.0 - dot(xy, xy), 0.0, 1.0)));
}

void main() {
    float depth = texelFetch(depthTex, ivec2(gl_FragCoord.xy), 0).x;
    if (gl_FragCoord.z < depth) discard;
    HatDraw d = Hats.d[vDraw];
    uint e = floatBitsToUint(d.animScale3Soft.w);

    vec3 tn;
    float density;
    if (hatAnim(e)) {
        float t0 = tex(d.tex0.x, vUv1).y, t1 = tex(d.tex0.z, vUv23.xy).y, t2 = tex(d.tex1.x, vUv23.zw).y;
        vec3 n0 = unpackNormal(tex(d.tex0.y, vUv1)), n1 = unpackNormal(tex(d.tex0.w, vUv23.xy)), n2 = unpackNormal(tex(d.tex1.y, vUv23.zw));
        vec3 w = d.animBlendWeights.xyz * (1.0 - vec3(t0 * t0, t1 * t1, t2 * t2));
        vec3 wc = w * d.animCombine.xyz;
        float dm = max(wc.x, max(wc.y, wc.z)) * vTangent.w;
        tn = normalize(wc.x * n0 + wc.y * n1 + wc.z * n2);
        float sculpt = ((d.animSculpt.x * w.x + vBinormal.w) + d.animSculpt.y * w.y) + d.animSculpt.z * w.z;
        density = clamp(((dm - sculpt * (1.0 - dm)) - d.densityShiftScale.x) * d.densityShiftScale.y, 0.0, 1.0);
    } else {
        tn = unpackNormal(tex(d.tex0.y, vUv1));
        density = clamp(((1.0 - tex(d.tex0.x, vUv1).y) - d.densityShiftScale.x) * d.densityShiftScale.y, 0.0, 1.0);
    }
    vec3 n = tn.x * vTangent.xyz + tn.y * vBinormal.xyz + tn.z * vNormal.xyz;

    float east = clamp(n.x * 0.5 + 0.5, 0.0, 1.0);
    float bounce = clamp(0.2 - n.z * 0.8, 0.0, 1.0);
    float sky = clamp(n.z * 0.5714286 + 0.4285714, 0.0, 1.0);
    float wrap = clamp(d.wrap.x * dot(n, d.sunDir.xyz) + d.wrap.y, 0.0, 1.0);
    float thick = clamp((1.0 - d.piercing.w) + d.piercing.w * (1.0 - density), 0.0, 1.0);
    float pn = d.piercing.z * clamp(dot(n, vPierce.xyz), 0.0, 1.0);
    float pierce = (thick * vPierce.w) * ((pn + vPierce.w) - pn * vPierce.w);
    vec3 fill = ((east * d.eastMinusWest.xyz + d.west.xyz) + bounce * d.bounce.xyz) + sky * d.skyColor.xyz;
    vec3 lit = (((d.sunColor.xyz * wrap) * d.scaleDFA.x + fill * d.scaleDFA.y) + d.scaleDFA.z * d.ambient.xyz) * d.cloudColor.xyz +
               thick * vScatter + (d.piercing.y * d.sunColor.xyz) * pierce;
    outColor.rgb = (lit * vFog.w + vFog.xyz) * G.globalScalars3.z;
    outColor.a = density * vNormal.w;
    if (hatSoft(e)) {
        float range = d.animScale3Soft.z;
        outColor.a *= clamp((depth == 0.0 ? range : G.projParams.x / depth - vViewZ) / range, 0.0, 1.0);
    }
}
