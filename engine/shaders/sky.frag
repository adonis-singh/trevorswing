#version 460
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_samplerless_texture_functions : require
// Sky where no geometry was drawn, ported from GTA V Enhanced ps_sky_velocity_sun_moon_clouds (09766; the colour
// equals ps_sky_normal_sun_moon_clouds 09750). fn_b1cca0 picks the technique variant: clouds when
// sky_cloud_density_mult > density_bias, or small clouds with detail strength > 0 and density_mult > density_bias;
// sun when sky_sun_hdr >= 1e-4 and the sun is above z -0.1; moon likewise with sky_moon_iten. The variants without
// them drop the cloud coverage, the sun scattering and the moon scattering terms (skyVariant); stars as
// ps_sky_velocity_all (09767), the starfield at the second uv x 12 (skyStars). The sun and moon discs are
// skydisc.vert / skydisc.frag. Not reproduced: the sky plane.
#include "globals.glsl"

layout(constant_id = 0) const bool kReflectionCube = false;  // drawn over the whole face, no scene depth to test
layout(set = 0, binding = 2) uniform sampler samp;
layout(set = 1, binding = 0) uniform texture2D textures[];
layout(set = 2, binding = 4) uniform texture2D depthTex;
layout(set = 2, binding = 7) uniform texture2D perlinTex;

layout(location = 0) in vec4 vUv;
layout(location = 1) in vec4 vWorld;
layout(location = 2) in vec3 vSky;
layout(location = 3) in vec4 vDetail;
layout(location = 4) in vec4 vSmall;
layout(location = 5) in vec4 vFog;
layout(location = 6) in vec3 vSunDir;
layout(location = 7) in vec3 vMoonDir;
layout(location = 0) out vec4 outColor;

void main() {
    if (!kReflectionCube && texelFetch(depthTex, ivec2(gl_FragCoord.xy), 0).x != 0.0) discard;
    uint detailTex = uint(G.skyTextures.y), ditherTex = uint(G.skyTextures.z);
    vec4 m0 = texture(sampler2D(perlinTex, samp), vUv.xy);
    vec4 m1 = texture(sampler2D(perlinTex, samp), vUv.zw);
    float overlay = texture(sampler2D(textures[detailTex], samp), vDetail.zw).x - 0.5;
    vec3 n = vWorld.xyz * inversesqrt(dot(vWorld, vWorld));
    float c = dot(n, -vSunDir);
    vec4 sc = G.sunConstants;
    float glow = sc.z * ((c * c + 1.0) / exp2(log2(abs(sc.y - sc.x * c)) * 1.5));
    vec3 sky = clamp(1.0 - glow, 0.0, 1.0) * vSky + (G.sunColorHdr.xyz * clamp(glow, 0.0, 1.0)) * sc.w;

    vec4 c1 = G.cloudConstants1, c2 = G.cloudConstants2, cd = G.cloudDetailConstants, scc = G.smallCloudConstants;
    float dens = (c1.x * m0.x) * (((c2.z * overlay) * cd.z) + m1.x);
    float edgeMask = clamp(1.0 - dens * 2.0, 0.0, 1.0);
    float detail = (((texture(sampler2D(textures[detailTex], samp), vDetail.xy).x - 0.5) * m0.z) * cd.x) * edgeMask + cd.z * overlay;
    float big = detail + m0.x;
    float cover = clamp(big * c1.y - c1.z, 0.0, 1.0);
    float smallCover = clamp(((((texture(sampler2D(textures[detailTex], samp), vSmall.zw).x - 0.5) * m0.z) * scc.y) * edgeMask +
                              scc.y * (1.0 - m0.z)) * scc.z - scc.w,
                             0.0, 1.0);
    float cover2 = cover * cover * G.skyVariant.z, small2 = smallCover * smallCover * G.skyVariant.z;
    float fade = clamp(n.z * 5.0 - c1.w, 0.0, 1.0);
    float bigA = fade * cover2, smallA = fade * small2;
    float shade = detail + m1.y;
    float scatter = (smallA * 0.3) * clamp(1.0 - bigA, 0.0, 1.0) + bigA;
    vec3 withSmall = (G.smallCloudColorHdr.xyz - sky) * smallA + sky;
    float thin = clamp(1.0 - big, 0.0, 1.0);
    float sunS = ((1.0 - clamp(((1.0 - clamp(-c, 0.0, 1.0)) / G.effectsConstants.x) * 100.0, 0.0, 1.0)) * scatter) * thin;
    float moonC = 1.0 - dot(n, vMoonDir);
    float moonS = ((1.0 - clamp((moonC / G.effectsConstants.z) * 100.0, 0.0, 1.0)) * scatter) * thin;
    sunS *= sunS;
    moonS *= moonS;
    float sunI = (sunS * sunS) * G.effectsConstants.y * G.skyVariant.x;
    float moonI = ((moonS * moonS) * G.effectsConstants.w) * ((G.lunarCycle.y * 0.5) + 0.5) * G.skyVariant.y;
    vec3 cloud = (G.cloudShadowMinusBaseColourTimesShadowStrength.xyz * shade + G.cloudBaseMinusMidColour.xyz) * dens + G.cloudMidColour.xyz;
    vec3 starTex = texture(sampler2D(textures[uint(G.skyStars.y)], samp), vSmall.xy * 0.1875).xyz;
    vec3 stars = ((1.0 - scatter) * (moonC < 0.00054475 ? 0.0 : 1.0)) * clamp(starTex * 2.0 - 0.1, 0.0, 1.0) * G.skyStars.x;
    vec3 col = ((cloud * c2.w - withSmall) * bigA + withSmall) + G.sunColor.xyz * sunI + moonI * G.moonColor.xyz + stars;
    float dither = (texture(sampler2D(textures[ditherTex], samp), vSmall.xy).x - 0.5) * 1e-4;
    outColor = vec4(((col + dither) + (vFog.xyz - col) * vFog.w) * G.globalScalars3.z, clamp(vWorld.w - fade * (small2 + cover2), 0.0, 1.0));
}
