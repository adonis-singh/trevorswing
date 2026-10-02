#version 460
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_samplerless_texture_functions : require
// Deferred sun + ambient + emissive, ported from GTA V Enhanced PS_directional_standard (fxdb d9a02477 family, see
// data/engine/shaders_glsl/*PS_directional_standard*). Inputs are the G-buffer targets written by gbuffer.frag.
// Reproduced: GTA's specular exponent remap, Schlick-style fresnel on N.V and L.H, normalised Blinn-Phong,
// natural / artificial ambient with the push/scale on N.z and the directional ambient term, emissive, the 4-tap
// depth-aware shadow filter, the SSAO target (x) on both ambient occlusions when gb3.a > 0.5 (raytracingFlags.y 1),
// and for gb3.a <= 0.5 (trees) the SSAO and its multi-bounce fit on the ambient instead.
// The reflection is the non-ray-traced branch: the paraboloid reflection map along reflect(V, N), the mip from the
// specular exponent, sampled one mip sharper with a half-texel blue-noise jitter from mip 1 (gUmGlobalPrevTimer.z,
// the temporal dither flags, is non-zero live).
// Not reproduced (documented in docs/engine/RENDER_VERIFICATION.md): ray-traced shadows/AO/reflections, indirect
// light, interiors (stencil bit 8).
#include "globals.glsl"

layout(set = 0, binding = 13) uniform sampler trilinearClamp;
layout(set = 1, binding = 0) uniform texture2D textures[];
layout(set = 2, binding = 0) uniform texture2D gbuf0;
layout(set = 2, binding = 1) uniform texture2D gbuf1;
layout(set = 2, binding = 2) uniform texture2D gbuf2;
layout(set = 2, binding = 3) uniform texture2D gbuf3;
layout(set = 2, binding = 4) uniform texture2D depthTex;
layout(set = 2, binding = 11) uniform texture2D aoTex;
layout(set = 2, binding = 20) uniform texture2D reflMap;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

float gb2Shadow(ivec2 p, float depth) {
    // average of the shadow channel over +-2 pixels with depth within 0.2 %
    float sum = texelFetch(gbuf2, p, 0).w, n = 1.0;
    ivec2 offs[4] = ivec2[](ivec2(-2, 0), ivec2(2, 0), ivec2(0, -2), ivec2(0, 2));
    for (int i = 0; i < 4; i++) {
        ivec2 q = p + offs[i];
        if (abs(texelFetch(depthTex, q, 0).x - depth) < depth * 0.002) {
            sum += texelFetch(gbuf2, q, 0).w;
            n += 1.0;
        }
    }
    return sum / n;
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    float depth = texelFetch(depthTex, p, 0).x;
    if (depth == 0.0) discard;  // sky
    vec3 albedo = texelFetch(gbuf0, p, 0).rgb;
    vec3 a2 = albedo * albedo;
    vec3 N = normalize(texelFetch(gbuf1, p, 0).xyz * 2.0 - 1.0);
    vec4 g2 = texelFetch(gbuf2, p, 0);
    vec4 g3 = texelFetch(gbuf3, p, 0);

    float specInt = clamp(g2.x * g2.x, 0.0, 1.0);
    float e = g2.y * g2.y * 512.0;
    float over = max(0.0, e - 500.0);
    float expo = (e - over) * 3.0 + over * 558.0;
    float fres = g2.z;
    float shadow = gb2Shadow(p, depth);

    bool foliage = g3.w <= 0.5;
    float reflFlag = foliage ? clamp(g3.w * 2.0, 0.0, 1.0) : clamp((g3.w - 0.5) * 2.0, 0.0, 1.0);
    float ssao = texelFetch(aoTex, p, 0).x;
    float ao = foliage ? 1.0 : ssao;
    float natA = g3.x * ao, artA = g3.y * ao;
    float nat = (natA * natA * 2.0) * (natA * natA * 2.0);
    float art = (artA * artA * 2.0) * (artA * artA * 2.0);

    vec3 V = normalize(eyeRay(uv));  // eye -> surface
    vec3 L = -G.deferredLightParams1.xyz;
    vec3 H = normalize(L - V);
    float NdotL = clamp(dot(N, L), 0.0, 1.0);
    float NdotV = clamp(dot(-V, N), 0.0, 1.0);
    float oneMinusNV = 1.0 - NdotV;
    float oneMinusLH = 1.0 - clamp(dot(H, L), 0.0, 1.0);
    float nv4 = oneMinusNV * oneMinusNV;
    nv4 *= nv4;
    float lh4 = oneMinusLH * oneMinusLH;
    lh4 *= lh4;
    float fresV = ((1.0 - fres) + oneMinusNV * fres * nv4) * specInt;
    float spec = NdotL * specInt * ((expo + 2.0) * 0.125) * exp2(log2(clamp(dot(N, H) + 1e-8, 0.0, 1.0)) * (expo + 1e-8)) *
                 ((1.0 - fres) + oneMinusLH * fres * lh4);
    float diff = (1.0 - fresV) * NdotL;

    float up = max(0.0, (G.gLightNaturalAmbient0.w + N.z) * G.gLightNaturalAmbient1.w);
    float dirAmb = clamp(dot(vec3(G.gLightArtificialIntAmbient1.w, G.gLightArtificialExtAmbient0.w, G.gLightArtificialExtAmbient1.w), N), 0.0, 1.0);
    vec3 natural = G.gLightNaturalAmbient0.xyz * up + G.gLightNaturalAmbient1.xyz + G.gDirectionalAmbientColour.xyz * dirAmb;
    vec3 artificial = G.gLightArtificialExtAmbient0.xyz * up + G.gLightArtificialExtAmbient1.xyz;  // exterior (stencil bit 8 clear)
    vec3 ambient = (1.0 - fresV) * a2 * (natural * nat + artificial * art);
    if (foliage) {
        // multi-bounce fit of ssao^4 on the albedo, times ssao (raytracingFlags.y = 1)
        float x = ssao * ssao;
        x *= x;
        ambient *= ssao * max(vec3(x), ((a2 * 2.7552 + 0.6903) + ((0.6417 - a2 * 4.7951) + x * (a2 * 2.0404 - 0.3324)) * x) * x);
    }

    vec3 emissive = g3.z * 16.0 * NdotV * a2;
    vec3 direct = shadow * G.deferredLightParams3.xyz * (spec + diff * a2);
    float reflWeight = fresV * reflFlag * reflFlag * max(nat, art) * (clamp(expo * 0.001776199, 0.0, 1.0) * 0.6816901 + 0.3183099);
    vec3 R = reflect(V, N);
    float gloss = 1.0 - clamp(expo * 0.00066666666, 0.0, 1.0), mips = G.reflection.x;
    float mip = gloss * mips < mips - 5.0 ? gloss * mips - 5.0 : gloss * gloss * 5.0 + (mips - 5.0);
    float rz = abs(R.z) + 1.0;
    vec2 ruv = vec2(R.z > 0.0 ? 0.75 - (R.x * -0.25) / rz : 0.25 - (R.x * 0.25) / rz, 0.5 - (R.y * 0.5) / rz);
    vec3 refl;
    if (mip >= 1.0) {
        float lod = max(mip - 1.0, 0.0);
        float noise = fract(texelFetch(textures[uint(G.ssdoProj.z)], p & 63, 0).x + float(G.taaFrame.x) * 1.618034) * 6.2831855;
        vec2 size = vec2(textureSize(reflMap, int(lod)));
        refl = textureLod(sampler2D(reflMap, trilinearClamp), vec2(sin(noise) * 0.5 / size.x + ruv.x, cos(noise) * 0.5 / size.y + ruv.y), lod).rgb;
    } else {
        refl = textureLod(sampler2D(reflMap, trilinearClamp), ruv, mip).rgb;
    }
    vec3 reflection = refl * reflWeight;
    outColor = vec4(G.globalScalars3.z * (direct + emissive + ambient + reflection), 1.0);
}
