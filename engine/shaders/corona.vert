#version 460
#extension GL_EXT_samplerless_texture_functions : require
// Coronas, ported from GTA V Enhanced VS_corona (fxdb 00033): a camera-facing quad per corona (6 vertices per
// instance) of half size Corona.centre.w around the z-biased centre. The visible fraction is 24 scene depth taps
// (a fixed pattern of 12 pairs) in a disc of occlusionSizeScale x the quad's NDC half size, at most occlusionSizeMax x 2 /
// screen width, compared with the centre's view depth; it is averaged, faded at the screen edge (beyond
// screenEdgeMinDistForFade in NDC) and squared, and a fully hidden corona collapses to its centre. The colour also fades
// as the eye enters the quad's radius and is scaled by the fog transmittance at the vertex. GTA's second depth input
// (scaling by 1 minus a third texture behind it) is taken to be the same scene depth, so a tap is visible or hidden.
#include "globals.glsl"

struct Corona {
    vec4 centre;  // xyz centre, w half size
    vec4 colour;  // rgb colour, w intensity
};
layout(std430, set = 0, binding = 11) readonly buffer CoronaBuf { Corona c[]; } Coronas;
layout(set = 2, binding = 4) uniform texture2D depthTex;
layout(set = 2, binding = 23) uniform texture2D reflDepth;
layout(constant_id = 0) const bool kReflectionCube = false;  // a cube face: its own depth (fn_44c220 draws the coronas per face)

layout(location = 0) out vec2 vUv;
layout(location = 1) out vec3 vColour;

const vec2 kTaps[24] = vec2[](
    vec2(0.7729675769805908, -0.2221564948558807), vec2(0.5282406210899353, -0.8028475046157837),
    vec2(0.2629630863666534, -0.0752345472574234), vec2(0.8237054944038391, -0.5561876893043518),
    vec2(0.5696831941604614, 0.1210860013961792), vec2(0.3988842070102692, -0.4114170968532562),
    vec2(0.4400159120559692, 0.4879902005195618), vec2(-0.0346401594579220, 0.1763419955968857),
    vec2(-0.1203233003616333, -0.5860487818717957), vec2(0.2004656046628952, -0.6874188184738159),
    vec2(-0.2586140036582947, -0.1630803942680359), vec2(-0.6883208751678467, -0.6355559229850769),
    vec2(-0.3450860977172852, -0.8480957150459290), vec2(-0.3628126084804535, 0.6144198775291443),
    vec2(0.0617496706545353, 0.5069199204444885), vec2(0.9773163795471191, 0.2086624056100845),
    vec2(0.7894328832626343, 0.4902645945549011), vec2(-0.7023128867149353, -0.0714606195688248),
    vec2(-0.4953413903713226, 0.2338210046291351), vec2(0.1793105006217957, 0.9625846743583679),
    vec2(-0.9309750795364380, -0.3273969888687134), vec2(-0.9129849076271057, 0.2416974008083344),
    vec2(-0.2172656953334808, 0.9727082848548889), vec2(-0.6971194744110107, 0.5296692848205566));

// View depth of the scene at uv (0..1, y down); infinite for the sky.
float sceneDepth(vec2 uv) {
    ivec2 size = kReflectionCube ? textureSize(reflDepth, 0) : textureSize(depthTex, 0);
    ivec2 p = clamp(ivec2(uv * vec2(size)), ivec2(0), size - 1);
    float d = kReflectionCube ? texelFetch(reflDepth, p, 0).x : texelFetch(depthTex, p, 0).x;
    return d > 0.0 ? G.projParams.x / d : 3.4e38;
}

void main() {
    const vec2 corner[6] = vec2[](vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 0), vec2(1, 1), vec2(0, 1));
    Corona co = Coronas.c[gl_InstanceIndex];
    vec2 uv = corner[gl_VertexIndex];
    vec3 centre = co.centre.xyz;
    vec3 pos = centre + co.centre.w * ((uv.x * 2.0 - 1.0) * normalize(G.camRight.xyz) + (1.0 - uv.y * 2.0) * normalize(G.camUp.xyz));

    // occlusion: GTA's NDC has y up, uv = (x / 2 + 0.5, 0.5 - y / 2)
    vec4 cc = G.viewProj * vec4(centre, 1.0), pc = G.viewProj * vec4(pos, 1.0);
    vec2 ndc = vec2(cc.x, -cc.y) / cc.w;
    float radius = min(G.coronaParams.x * length((pc.xy - cc.xy) / cc.w), G.coronaParams.y);
    float visible = 0.0;
    for (int i = 0; i < 24; i++) {
        vec2 p = kTaps[i] * radius + ndc;
        visible += sceneDepth(vec2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5)) < cc.w ? 0.0 : 1.0;
    }
    float e = G.coronaParams.z;
    float edge = 1.0 - clamp(max(clamp(abs(ndc.x) - e, 0.0, 1.0), clamp(abs(ndc.y) - e, 0.0, 1.0)) * (1.0 / (1.0001 - e)), 0.0, 1.0);
    float occl = visible * (1.0 / 24.0) * edge;
    occl *= occl;
    if (occl <= 0.0) pos = centre;

    // near fade: inside the quad's radius, from 1 with the centre r in front to 0 with it r behind the eye
    vec3 dc = centre - G.camPos.xyz;
    float r = length(pos - centre) * 0.70710677, near = 1.0;
    if (length(dc) < r) {
        float t = -dot(dc, G.camForward.xyz);
        near = t > -r ? clamp((1.0 - t / r) * 0.5, 0.0, 1.0) : 1.0;
    }

    vec3 d = pos - G.camPos.xyz;
    float dist = length(d);
    float fd = max(0.0, dist - G.globalFogParams[0].x);
    float hz = (fd / dist) * d.z;
    float hk = G.globalFogParams[2].z * hz;
    float heightFog = G.globalFogParams[2].y *
                      (1.0 - clamp(exp2(min(1.0, ((abs(hz) > 0.01 ? (1.0 - exp2(hk * -1.442695)) / hk : 1.0) * fd) * G.globalFogParams[1].w) * 1.442695), 0.0, 1.0));
    float fog = clamp((1.0 - heightFog) * G.globalFogParams[1].y * (1.0 - exp2((G.globalFogParams[1].x * 1.442695) * max(0.0, fd - G.globalFogParams[2].x))) + heightFog, 0.0, 1.0);

    gl_Position = G.viewProj * vec4(pos, 1.0);
    vUv = uv;
    vColour = co.colour.rgb * co.colour.w * near * occl * (1.0 - fog);
}
