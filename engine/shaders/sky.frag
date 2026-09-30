#version 460
#extension GL_EXT_samplerless_texture_functions : require
// Sky where no geometry was drawn. Placeholder until the sky dome (ps_sky_normal_* / vs_sky_normal_*) is ported:
// the far fog colour, in the same HDR units as the lit scene.
#include "globals.glsl"

layout(set = 2, binding = 4) uniform texture2D depthTex;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

void main() {
    if (texelFetch(depthTex, ivec2(gl_FragCoord.xy), 0).x != 0.0) discard;
    outColor = vec4(G.globalScalars3.z * G.globalFogColorN.xyz, 1.0);
}
