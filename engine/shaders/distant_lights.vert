#version 460
// LOD light sprites, ported from GTA V Enhanced VS_DistantLights3d (fxdb 00049): a camera-facing quad per light (6
// vertices per instance), grown with view depth so it never falls below the minimum size, brightness divided by the
// size squared, times the global fog transmittance, raised up to 16x from 500 m to 2500 m, and hidden nearer than the
// sprite distance of the light's category. Not reproduced: the clip plane (none is set for the main view) and
// refMipBlurParams (0 for the main view).
#include "globals.glsl"

struct Sprite {
    vec4 pos;  // xyz position, w near distance
    uint rgba, pad0, pad1, pad2;
};
layout(std430, set = 0, binding = 6) readonly buffer SpriteBuf { Sprite s[]; } Sprites;

layout(location = 0) out vec4 vUvPos;  // xy corner, zw world xy
layout(location = 1) out vec4 vColW;   // rgb colour, w view depth

void main() {
    const vec2 corner[6] = vec2[](vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 0), vec2(1, 1), vec2(0, 1));
    Sprite sp = Sprites.s[gl_InstanceIndex];
    vec2 uv = corner[gl_VertexIndex];
    vec4 col = unpackUnorm4x8(sp.rgba);
    vec2 h = G.distantLightParams0.x * (uv - 0.5);
    vec3 d = sp.pos.xyz - G.camPos.xyz;
    float s = max(1.0, dot(d, G.camForward.xyz) * G.distantLightParams1.x);
    float dist = length(d);
    float fd = max(0.0, dist - G.globalFogParams[0].x);
    float hz = (fd / dist) * d.z;
    float hk = G.globalFogParams[2].z * hz;
    float heightFog = G.globalFogParams[2].y *
                      (1.0 - clamp(exp2(min(1.0, ((abs(hz) > 0.01 ? (1.0 - exp2(hk * -1.442695)) / hk : 1.0) * fd) * G.globalFogParams[1].w) * 1.442695), 0.0, 1.0));
    float fog = clamp((1.0 - heightFog) * G.globalFogParams[1].y * (1.0 - exp2((G.globalFogParams[1].x * 1.442695) * max(0.0, fd - G.globalFogParams[2].x))) + heightFog, 0.0, 1.0);
    float vis = (1.0 - fog) * (float(dist - sp.pos.w >= 0.0) / (s * s));
    float on = float(vis > 0.0);
    vec3 p = sp.pos.xyz + (s * (normalize(G.camUp.xyz) * h.y + normalize(G.camRight.xyz) * h.x)) * on;
    gl_Position = G.viewProj * vec4(p, 1.0);
    float boost = clamp((dist - 500.0) * 0.0005, 0.0, 1.0) * 15.0 + 1.0;
    vUvPos = vec4(uv, sp.pos.xy);
    vColW = vec4(G.distantLightParams0.w * col.a * col.rgb * vis * boost, gl_Position.w);
}
