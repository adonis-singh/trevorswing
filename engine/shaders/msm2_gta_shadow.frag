#version 460
#extension GL_EXT_samplerless_texture_functions : require
#include "gta_shadow.glsl"

// GTA hardware depth uses the same reversed-Z projection as the native hero G-buffer.
layout(std140, set=0, binding=0) uniform ShadowFrame {
    vec4 eye, right, up, forward, projection; // projection: near, reserved, jitter x/y
    mat4 cascade[4];
    vec4 params, cloud, fog;
} F;
layout(set=1, binding=0) uniform texture2D heroDepth;
layout(set=1, binding=1) uniform texture2D shadowAtlas;
layout(set=1, binding=2) uniform texture2D cloudNoise;
layout(set=2, binding=0) uniform samplerShadow compareSampler;
layout(set=2, binding=1) uniform sampler cloudSampler;
layout(location=0) out uint nativeShadow;
layout(location=0) in vec2 uv;

void main() {
    ivec2 p=ivec2(gl_FragCoord.xy), size=textureSize(heroDepth,0);
    float depth=texelFetch(heroDepth,p,0).x;
    uint packed=0;
    if(depth!=0.0) {
        float viewZ=F.projection.x/depth;
        vec2 ndc=uv*2.0-1.0+F.projection.zw;
        vec3 wp=F.eye.xyz+(F.forward.xyz+ndc.x*F.right.xyz-ndc.y*F.up.xyz)*viewZ;
        float shadow=gtaSunShadow(wp,viewZ,F.cascade,F.params,F.cloud,F.fog,
                     shadowAtlas,compareSampler,cloudNoise,cloudSampler);
        // Native DualAniso/Skin/Std read t99 bits0..21 as UNORM22 (RTFlags bit8).
        // Std also reads bits22..31 as transmission; GTA's resolve supplies no transmission component.
        packed=uint(roundEven(clamp(shadow,0.0,1.0)*4194303.0));
    }
    nativeShadow=packed;
}
