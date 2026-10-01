#version 460
#extension GL_EXT_nonuniform_qualifier : require
// Shadow caster: alpha-tested materials clip like in the G-buffer pass (PS_CascadeShadows_texture_alpha); tree effects
// clip at 2 * alpha - 0.3529 < gAlphaTestRef (PS_CascadeShadows_texture, fxdb 06119 / 06207 / 06227). gAlphaTestRef is
// not read from the game yet: 0.
#include "globals.glsl"
#include "draw.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 1) flat in uint vDraw;

layout(set = 0, binding = 2) uniform sampler samp;
layout(set = 1, binding = 0) uniform texture2D textures[];

const float kAlphaTestRef = 0.0;

void main() {
    DrawData d = draws[vDraw];
    bool tree = (d.flags & (DF_TREE | DF_BILLBOARD)) != 0u;
    if (d.diffuse == NO_TEX || (!tree && (d.flags & DF_ALPHA_TEST) == 0u)) return;
    float a = texture(sampler2D(textures[nonuniformEXT(d.diffuse)], samp), vUv).a * G.globalScalars.x;
    if (tree ? a * 2.0 - 0.3529411852 < kAlphaTestRef : a <= d.alphaRef) discard;
}
