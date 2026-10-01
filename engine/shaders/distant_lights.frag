#version 460
#extension GL_EXT_samplerless_texture_functions : require
#extension GL_EXT_nonuniform_qualifier : require
// LOD light sprites, ported from GTA V Enhanced PS_DistantLights (fxdb 00187), added to the HDR target:
// distant_light.r^4 x colour x two waternoise twinkle terms at the world position (flicker at xy + phase, twinkle at
// xy / 512 + phase), times globalScalars3.z. Behind the scene depth GTA scales by 1 minus a second screen texture
// (fn_b405d0 0x144158a78, not identified); here such fragments are dropped, as for an opaque occluder.
#include "globals.glsl"

layout(set = 0, binding = 2) uniform sampler samp;
layout(set = 1, binding = 0) uniform texture2D textures[];
layout(set = 2, binding = 4) uniform texture2D depthTex;

layout(location = 0) in vec4 vUvPos;
layout(location = 1) in vec4 vColW;
layout(location = 0) out vec4 outColor;

void main() {
    float depth = texelFetch(depthTex, ivec2(gl_FragCoord.xy), 0).x;
    if (depth > 0.0 && vColW.w > G.projParams.x / depth) discard;
    uint noise = uint(G.distantLightTextures.y);
    float flicker = texture(sampler2D(textures[noise], samp), G.distantLightParams1.zz + vUvPos.zw).y * (1.0 - G.distantLightParams1.y) +
                    G.distantLightParams1.y;
    float twinkle = texture(sampler2D(textures[noise], samp), G.distantLightParams1.zz + vUvPos.zw * 0.001953125).y * (1.0 - G.distantLightParams1.w) +
                    G.distantLightParams1.w;
    float r = texture(sampler2D(textures[uint(G.distantLightTextures.x)], samp), vUvPos.xy).x;
    float r2 = r * r;
    outColor = vec4(r2 * r2 * (vColW.rgb * flicker * twinkle) * G.globalScalars3.z, 1.0);
}
