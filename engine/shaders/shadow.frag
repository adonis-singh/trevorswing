#version 460
#extension GL_EXT_nonuniform_qualifier : require
// Shadow caster: alpha-tested materials clip like in the G-buffer pass (PS_CascadeShadows_texture_alpha).
#include "globals.glsl"
#include "draw.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 1) flat in uint vDraw;

layout(set = 0, binding = 2) uniform sampler samp;
layout(set = 1, binding = 0) uniform texture2D textures[];

void main() {
    DrawData d = draws[vDraw];
    if ((d.flags & DF_ALPHA_TEST) != 0u && d.diffuse != NO_TEX &&
        texture(sampler2D(textures[nonuniformEXT(d.diffuse)], samp), vUv).a * G.globalScalars.x <= d.alphaRef)
        discard;
}
