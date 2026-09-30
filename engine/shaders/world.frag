#version 460
#extension GL_EXT_nonuniform_qualifier : require

// Placeholder lighting (not GTA's): Lambert sun + hemispheric ambient + distance fog.
// GTA's lighting model and timecycle-driven parameters are Phase 2 part 2 (docs/engine/ARCHITECTURE.md).

struct Draw {
    vec4 row0, row1, row2;
    uint texture;
    uint flags;
    float alphaRef;
    uint pad;
};
layout(std430, set = 0, binding = 0) readonly buffer Draws { Draw draws[]; };
layout(set = 0, binding = 1) uniform sampler samp;
layout(set = 0, binding = 2) uniform texture2D textures[];

layout(push_constant) uniform PC {
    mat4 viewProj;
    vec4 camPos;
    vec4 sunDir;
} pc;

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNrm;
layout(location = 2) in vec2 vUv;
layout(location = 3) in vec4 vCol0;
layout(location = 4) flat in uint vDraw;

layout(location = 0) out vec4 outColor;

void main() {
    Draw d = draws[vDraw];
    vec4 albedo = vec4(0.6, 0.6, 0.6, 1.0);
    if (d.texture != 0xFFFFFFFFu) albedo = texture(sampler2D(textures[nonuniformEXT(d.texture)], samp), vUv);
    if ((d.flags & 1u) != 0u && albedo.a < d.alphaRef) discard;
    vec3 base = pow(albedo.rgb, vec3(2.2));

    vec3 n = normalize(vNrm);
    vec3 v = normalize(pc.camPos.xyz - vWorld);
    if (dot(n, v) < 0.0) n = -n;
    vec3 sunCol = vec3(1.0, 0.96, 0.88) * 2.4;
    vec3 skyAmb = mix(vec3(0.20, 0.19, 0.17), vec3(0.42, 0.52, 0.68), n.z * 0.5 + 0.5);
    float ndl = max(dot(n, pc.sunDir.xyz), 0.0);
    vec3 lit = base * (sunCol * ndl * 0.55 + skyAmb * 1.1);

    float dist = length(pc.camPos.xyz - vWorld);
    float fog = 1.0 - exp(-dist * 0.00045);
    vec3 fogCol = vec3(0.62, 0.70, 0.80);
    outColor = vec4(mix(lit, fogCol, fog), albedo.a);
}
