#version 460
#extension GL_EXT_nonuniform_qualifier : require
// G-buffer fragment shader, ported from GTA V Enhanced PS_DeferredTextured* (fxdb containers 03727 default,
// 04580 normal_spec, 03969 normal, 05315 spec, 06580 decal, 05766 emissive, 05995 emissivenight). Layout:
//   gb0 rgb albedo as sampled (gamma space; the lighting pass squares it), a decal alpha
//   gb1 rgb world normal * 0.5 + 0.5
//   gb2 r sqrt(specular intensity), g sqrt(specular exponent / 512), b fresnel, a shadow (1; cascades not yet)
//   gb3 r sqrt(natural ambient scale / 2), g sqrt(artificial ambient scale / 2), b emissive / 16, a 1
// Trees follow PS_PropFoliageDeferredNC (06105 trees, 06143 trees_normal_spec) and PS_PropFoliageDeferredLod (06122):
// alpha test on 2 * alpha * AlphaScale, normal blended towards +z by UseTreeNormals, spec intensity not squared,
// gb2.a SelfShadowing (the shadow resolve multiplies into it), gb3.a ShadowFalloff * 0.496 (< 0.5 selects the
// foliage lighting branch). Billboards (trees_lod2) follow PS_PropFoliageDeferredLod2 (06221, 06222): the same alpha
// test, normal as interpolated, gb2 (0, 1, 0.4999, 1).
// Not reproduced: wetness (rain), parallax, detail maps, tessellation, the GBuffer0 alpha flag bits, the +1 that
// PS_PropFoliageDeferredLod adds to albedo r and b.
#include "globals.glsl"
#include "draw.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 1) in vec4 vCol;
layout(location = 2) in vec3 vNormal;
layout(location = 3) in vec3 vTangent;
layout(location = 4) in vec3 vBinormal;
layout(location = 5) in vec3 vTint;
layout(location = 6) flat in uint vDraw;

layout(location = 0) out vec4 gb0;
layout(location = 1) out vec4 gb1;
layout(location = 2) out vec4 gb2;
layout(location = 3) out vec4 gb3;

layout(set = 0, binding = 2) uniform sampler samp;
layout(set = 1, binding = 0) uniform texture2D textures[];

vec4 tex(uint slot) { return texture(sampler2D(textures[nonuniformEXT(slot)], samp), vUv); }

void main() {
    DrawData d = draws[vDraw];
    vec4 diffuse = d.diffuse != NO_TEX ? tex(d.diffuse) : vec4(1);
    if ((d.flags & DF_ALPHA_TEST) != 0u && diffuse.a * G.globalScalars.x <= d.alphaRef) discard;  // gAlphaRefVec0.x
    vec3 albedo = (d.flags & DF_CPV) != 0u ? vCol.rgb : diffuse.rgb * vTint;
    if ((d.flags & DF_BILLBOARD) != 0u) {
        if (diffuse.a * 2.0 * G.globalScalars.x * d.tree.z <= d.tree.w) discard;
        gb0 = vec4(albedo, 1.0);
        gb1 = vec4(vNormal * 0.5 + 0.5, 0.0);
        gb2 = vec4(0.0, 1.0, 0.4999, 1.0);
        gb3 = vec4(sqrt(vCol.r * 0.5 * G.globalScalars.z),
                   sqrt(vCol.g * 0.5 * G.globalScalars.y * clamp(G.globalScalars2.z + G.gDirectionalAmbientColour.w, 0.0, 1.0)), 0.0,
                   d.shadowFalloff * 0.496078431);
        return;
    }
    if ((d.flags & DF_TREE) != 0u) {
        if (diffuse.a * 2.0 * G.globalScalars.x * d.tree.z <= d.tree.w) discard;
        vec3 tn = normalize(vNormal);
        if (d.bump != NO_TEX) {
            vec2 b = tex(d.bump).xy * 2.0 - 1.0;
            vec2 bb = max(0.001, d.specParams.w) * b;
            tn = normalize(bb.y * vBinormal + sqrt(abs(1.0 - dot(b, b))) * vNormal + bb.x * vTangent);
        }
        gb0 = vec4(albedo, 1.0);
        gb1 = vec4(mix(vec3(0, 0, 1), tn, d.tree.y) * 0.5 + 0.5, 0.0);
        gb2 = vec4(0.0, 0.0, 0.0, d.tree.x);
        if (d.spec != NO_TEX) {
            vec4 s = tex(d.spec);
            gb2.xyz = vec3(dot(s.rgb, d.specMask.xyz) * 4.0 * d.specParams.x, sqrt(s.a * 0.001953125 * d.specParams.y), d.specParams.z);
        }
        gb3 = vec4(sqrt(vCol.r * 0.5 * G.globalScalars.z),
                   sqrt(vCol.g * 0.5 * G.globalScalars.y * clamp(G.globalScalars2.z + G.gDirectionalAmbientColour.w, 0.0, 1.0)), 0.0,
                   d.shadowFalloff * 0.496078431);
        return;
    }

    vec3 n;
    if (d.bump != NO_TEX) {
        vec2 b = tex(d.bump).xy * 2.0 - 1.0;
        float nz = sqrt(abs(1.0 - dot(b, b)));
        vec2 bb = max(0.001, d.specParams.w) * b;
        n = normalize(bb.y * vBinormal + nz * vNormal + bb.x * vTangent);
    } else {
        n = normalize(vNormal);
    }

    float specInt = 0.0, falloff = 0.0, fresnel = 0.98;
    if ((d.flags & DF_SPEC_PARAMS) != 0u) {
        if (d.spec != NO_TEX) {
            vec4 s = tex(d.spec);
            specInt = d.specParams.x * dot(vec3(s.r * s.r, s.g * s.g, s.b), d.specMask.xyz);
            falloff = s.a * 0.001953125 * d.specParams.y;
        } else {
            specInt = d.specParams.x;
            falloff = d.specParams.y * 0.001953125;
        }
        fresnel = d.specParams.z;
    }

    float alpha = (d.flags & DF_DECAL) != 0u ? diffuse.a * vCol.a * G.globalScalars.x : 1.0;
    gb0 = vec4(albedo, alpha);
    gb1 = vec4(n * 0.5 + 0.5, alpha);
    gb2 = vec4(sqrt(specInt), sqrt(falloff), fresnel, alpha);

    float emissive = 0.0;
    if ((d.flags & DF_EMISSIVE) != 0u) {
        emissive = vCol.b * 0.0625 * diffuse.a * d.specMask.w * G.globalScalars.w;
        if ((d.flags & DF_EMISSIVE_NIGHT) != 0u) emissive *= G.globalScalars2.y;
    }
    gb3 = vec4(sqrt((G.gLightArtificialIntAmbient0.w + G.globalScalars.z * vCol.r) * 0.5), sqrt(vCol.g * 0.5 * G.globalScalars.y),
               clamp(emissive, 0.0, 1.0), 1.0);
}
