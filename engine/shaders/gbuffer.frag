#version 460
#extension GL_EXT_nonuniform_qualifier : require
// G-buffer fragment shader, ported from GTA V Enhanced PS_DeferredTextured* (fxdb containers 03727 default,
// 04580 normal_spec, 03969 normal, 05315 spec, 06580 decal, 05766 emissive, 05995 emissivenight, 06836
// decal_emissive_only, 06872 decal_emissivenight_only). Layout:
//   gb0 rgb albedo as sampled (gamma space; the lighting pass squares it), a decal alpha
//   gb1 rgb world normal * 0.5 + 0.5
//   gb2 r sqrt(specular intensity), g sqrt(specular exponent / 512), b fresnel, a shadow (1; cascades not yet)
//   gb3 r sqrt(natural ambient scale / 2), g sqrt(artificial ambient scale / 2), b emissive / 16, a 1
// Trees follow PS_PropFoliageDeferredNC (06105 trees, 06143 trees_normal_spec) and PS_PropFoliageDeferredLod (06122):
// alpha test on 2 * alpha * AlphaScale, normal blended towards +z by UseTreeNormals, spec intensity not squared,
// gb2.a SelfShadowing (the shadow resolve multiplies into it), gb3.a ShadowFalloff * 0.496 (< 0.5 selects the
// foliage lighting branch). Billboards (trees_lod2) follow PS_PropFoliageDeferredLod2 (06221, 06222): the same alpha
// test, normal as interpolated, gb2 (0, 1, 0.4999, 1).
// Wetness (gDynamicBakesAndWetness.z, rain) darkens albedo and raises specular as the programs above do; trees write
// none. Not reproduced: the puddle mask in GBuffer1 alpha (no puddle pass), parallax, tessellation, the
// GBuffer0 alpha flag bits, the +1 that PS_PropFoliageDeferredLod adds to albedo r and b.
#include "globals.glsl"
#include "draw.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 1) in vec4 vCol;
layout(location = 2) in vec3 vNormal;
layout(location = 3) in vec3 vTangent;
layout(location = 4) in vec3 vBinormal;
layout(location = 5) in vec3 vTint;
layout(location = 6) flat in uint vDraw;
layout(location = 7) in vec3 vUv1;
layout(location = 8) in vec4 vLocal;

layout(location = 0) out vec4 gb0;
layout(location = 1) out vec4 gb1;
layout(location = 2) out vec4 gb2;
layout(location = 3) out vec4 gb3;

layout(set = 0, binding = 2) uniform sampler samp;
layout(set = 0, binding = 13) uniform sampler trilinearClamp;
layout(set = 0, binding = 15) uniform sampler trilinearWrapClamp;  // sdiTrilinearWrapClamp: u repeats, v clamps
layout(set = 1, binding = 0) uniform texture2D textures[];

vec4 tex(uint slot) { return texture(sampler2D(textures[nonuniformEXT(slot)], samp), vUv); }
vec4 tex(uint slot, vec2 uv) { return texture(sampler2D(textures[nonuniformEXT(slot)], samp), uv); }

// The wetness every deferred program computes: the rain wetness on surfaces facing up (normal z above 0.35), times
// the natural ambient scale and 1 - globalScalars2.z.
float wetAmount(float nz, float natural) {
    return (1.0 - G.globalScalars2.z) * natural * clamp((nz - 0.35) * 1.53846156597137451171875, 0.0, 1.0) * G.gDynamicBakesAndWetness.z;
}

// PS_TexturedDeferred of the terrain_cb_w_4lyr effects (pass 0): 06456 (4lyr, _spec), 06471 (_lod), 06475 (_2tex),
// 06485 (_2tex_blend), 06529 (_2tex_blend_lod), 06533 (_cm), 06554 (_cm_tnt), 06461 (_pxm, _spec_pxm), 06466
// (_pxm_spm), 06503 (_2tex_blend_pxm), 06511 (_2tex_blend_pxm_spm), 06546 (_cm_pxm_tnt). Four layers weighted by the
// blend colour c: (1-g)(1-b), (1-g)b, g(1-b), gb, all times 1-r (albedo with c saturated, normals and spec maps
// without); wetness per layer from materialWetnessMultiplier with the unsaturated weights. Parallax (within 20 m of the parallax centre)
// is not ported; the _pxm effects are as with POMFlags.x 1.
void terrain(DrawData d) {
    TerrainData t = terrains[d.local];
    vec2 uv1 = vUv1.xy;
    vec3 c = vLocal.rgb;
    if ((t.mode & (TM_LOOKUP | TM_LOOKUP_BLEND)) != 0u) {
        vec3 l = texture(sampler2D(textures[nonuniformEXT(t.lookup)], trilinearClamp), uv1).rgb;
        c = (t.mode & TM_LOOKUP) != 0u ? l : mix(l, vLocal.rgb, vCol.a);
    }
    vec3 s = clamp(c, 0.0, 1.0);
    vec4 wa = vec4((1.0 - s.g) * (1.0 - s.b), (1.0 - s.g) * s.b, s.g * (1.0 - s.b), s.g * s.b) * (1.0 - s.r);
    vec4 wu = vec4((1.0 - c.g) * (1.0 - c.b), (1.0 - c.g) * c.b, c.g * (1.0 - c.b), c.g * c.b) * (1.0 - c.r);
    vec2 uvl = (t.mode & TM_UV1) != 0u ? uv1 : vUv;
    vec2 uv[4] = vec2[4](vUv, uvl, uvl, uvl);

    vec3 albedo = vec3(0.0);
    for (int i = 0; i < 4; i++) albedo += wa[i] * tex(t.diffuse[i], uv[i]).rgb;

    vec3 n = vNormal;
    if ((t.mode & TM_BUMP) != 0u) {
        vec2 b = vec2(0.0);
        for (int i = 0; i < 4; i++) b += wu[i] * tex(t.bump[i], uv[i]).xy;
        b = b * 2.0 - 1.0;
        float nz = sqrt(abs(1.0 - dot(b, b)));
        vec2 bb = b * max(0.001, t.params.z);
        n = normalize(bb.y * vBinormal + nz * vNormal + bb.x * vTangent);
    }

    float specInt = t.params.x * t.params.x, falloff = t.params.y * 0.001953125;
    if ((t.mode & TM_SPEC_MAP) != 0u) {
        float h = 0.0;
        for (int i = 0; i < 4; i++) h += wu[i] * tex(t.height[i], uv[i]).y;
        float q = h * h - 1.0;
        specInt = (q * t.specMap.z + 1.0) * t.specMap.x;
        falloff = t.specMap.y * 0.001953125 * (q * t.specMap.w + 1.0);
    }

    float shadow = clamp(vLocal.w - 0.5 + dot(albedo, vec3(1.275, 4.2924, 0.4326)), 0.0, 1.0);
    if ((t.mode & TM_PARALLAX) != 0u) shadow = mix(1.0, shadow, clamp((vUv1.z * 0.05 - 0.8) * 5.0, 0.0, 1.0));

    float w = wetAmount(normalize(n).z, vCol.r), mw = dot(t.wetness, wu);
    albedo *= 1.0 - (0.5 - specInt * 0.25) * (1.0 - mw) * w;
    specInt += w * mw * max(0.0, 0.5 - specInt);
    falloff += w * mw * max(0.0, 0.48828125 - falloff);

    gb0 = vec4(albedo * vTint, 1.0);
    gb1 = vec4(n * 0.5 + 0.5, 1.0);
    gb2 = vec4(sqrt(specInt), sqrt(falloff), 0.98, shadow);
    gb3 = vec4(sqrt((G.gLightArtificialIntAmbient0.w + vCol.r) * 0.5), sqrt(vCol.g * 0.5), 0.0, 1.0);
}

// The temporal dither of PS_FurDeferredTextured with gTemporalDitherEnableFlags 0xbeefb (bits 19 and 9; read live at
// 0x142ed26a4 by gta_lights_peek, uploaded by fn_c07680) and gStippleAlpha 0: interleaved gradient noise, offset per
// TAA frame
float furDither() {
    float o = float(G.taaFrame.x & 63u) * 5.588237762451171875;
    return fract(fract((o + gl_FragCoord.x) * 0.067110560834407806396484375 + (o + gl_FragCoord.y) * 0.005837149918079376220703125) * 52.98291778564453125);
}

// PS_FurDeferredTextured_Zero..Seven of grass_fur (06079..06086) and grass_fur_mask (06087..06094), one shell layer:
// discarded by the distance fade (dithered from furAlphaDistance.x to .y, none beyond), clipped on its mask channel
// against furAlphaClip, albedo darkened towards the base layers by furShadow. The player's feet (gPlayerL/
// RFootPos, uv push within 0.19 m) are not near the oracle cameras.
void fur(DrawData d) {
    FurData f = furs[d.local];
    uint layer = (d.flags >> 24) & 7u;
    float far2 = f.alphaDistance.y * f.alphaDistance.y, r = 1.0 / (far2 - f.alphaDistance.x * f.alphaDistance.x);
    float fade = clamp(vUv1.z * -r + far2 * r, 0.0, 1.0);
    if (furDither() > fade) discard;
    float strength = vCol.a;
    if ((d.flags & DF_FUR_MASK) != 0u) strength *= tex(f.furMask, vUv1.xy).x;
    vec4 m = tex(f.mask[layer / 2u], vUv * f.uvScales.y);
    if (strength * ((layer & 1u) != 0u ? m.a : m.g) < clamp(strength * 2.0, 0.0, 1.0) * (vLocal.w - 0.01) + 0.01) discard;

    vec3 albedo = tex(d.diffuse, vUv * f.uvScales.x).rgb * ((vLocal.z - f.layerParams.w) * fade * strength + f.layerParams.w);
    if ((d.flags & DF_FUR_MASK) != 0u) albedo *= tex(f.diffuseHf, vLocal.xy * f.uvScales.w).rgb;
    vec2 b = texture(sampler2D(textures[nonuniformEXT(d.bump)], trilinearWrapClamp), vUv * f.uvScales.z).xy * 2.0 - 1.0;
    vec2 bb = max(0.001, d.specParams.w) * b;
    vec3 n = normalize(bb.y * vBinormal + sqrt(abs(1.0 - dot(b, b))) * vNormal + bb.x * vTangent);
    vec4 s = texture(sampler2D(textures[nonuniformEXT(d.spec)], trilinearClamp), vUv * f.uvScales.x);
    float specInt = d.specParams.x * dot(vec3(s.r * s.r, s.g * s.g, s.b), d.specMask.xyz), falloff = s.a * 0.001953125 * d.specParams.y;

    float w = wetAmount(n.z, G.globalScalars.z * vCol.r), mw = d.wetness * 9.9999999747524270787835121154785e-07;
    float wm = w * (mw + 0.60000002384185791015625), c = clamp(specInt + 0.4, 0.0, 1.0);
    albedo *= 1.0 - (0.5 - specInt * 0.25) * (0.39999997615814208984375 - mw) * w;

    gb0 = vec4(albedo, 1.0);
    gb1 = vec4(n * 0.5 + 0.5, clamp(vNormal.z * 128.0 - 127.0, 0.0, 1.0));
    gb2 = vec4(sqrt(wm * max(0.0, c * 0.5 - specInt) + specInt), sqrt(wm * max(0.0, c * 0.48828125 - falloff) + falloff),
               max(0.0, 0.97 - d.specParams.z) * wm + d.specParams.z, 1.0);
    gb3 = vec4(sqrt((G.gLightArtificialIntAmbient0.w + G.globalScalars.z * vCol.r) * 0.5), sqrt(vCol.g * 0.5 * G.globalScalars.y), 0.0, 1.0);
}

void main() {
    DrawData d = draws[vDraw];
    if ((d.flags & DF_TERRAIN) != 0u) {
        terrain(d);
        return;
    }
    if ((d.flags & DF_FUR) != 0u) {
        fur(d);
        return;
    }
    vec4 diffuse = d.diffuse != NO_TEX ? tex(d.diffuse) : vec4(1);
    // PS_DeferredTextured of decal_emissive_only (06836) and decal_emissivenight_only (06872, alpha and emissive times
    // the night switch); the pipeline keeps only gb0.rgb and gb3.b
    if ((d.flags & DF_EMISSIVE_DECAL) != 0u) {
        float night = (d.flags & DF_EMISSIVE_NIGHT) != 0u ? G.globalScalars2.y : 1.0;
        float a = diffuse.a * vCol.a * G.globalScalars.x * night;
        float wet = G.globalScalars.z * vCol.r * (1.0 - G.globalScalars2.z) * G.gDynamicBakesAndWetness.z;
        gb0 = vec4((1.0 - wet * 0.5) * diffuse.rgb, a);
        gb1 = vec4(0.0);
        gb2 = vec4(sqrt(wet * 0.5), sqrt(wet * 0.48828125), 0.0, 0.0);
        float lum = dot(diffuse.rgb, vec3(0.2125000059604644775390625, 0.7153999805450439453125, 0.07209999859333038330078125));
        gb3 = vec4(0.0, 0.0, clamp(vCol.b * 0.0625 * diffuse.a * d.specMask.w * G.globalScalars.w * night * lum, 0.0, 1.0), a);
        return;
    }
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

    // *_detail effects (03879 default_detail, 04221 normal_detail, 04926 normal_spec_detail, 04515
    // normal_diffspec_detail_dpm_tnt): detail taps at detailSettings.zw and 3.17 times that, masked by the spec map
    // alpha (diffuse alpha for diffspec, 1 without a spec map), scale albedo and spec intensity and add to the bump
    float detailScale = 1.0;
    vec2 detailBump = vec2(0.0);
    if ((d.flags & DF_DETAIL) != 0u) {
        float mask = (d.flags & DF_DETAIL_DIFFUSE_MASK) != 0u ? diffuse.a : d.spec != NO_TEX ? tex(d.spec).a : 1.0;
        vec2 t = tex(d.detail, vUv * d.detailSettings.zw).xy - 1.0 + tex(d.detail, vUv * 3.17 * d.detailSettings.zw).xy;
        detailScale = 1.0 - d.detailSettings.x * mask * t.x;
        detailBump = d.detailSettings.y * mask * t;
        albedo *= detailScale;
    }

    vec3 n;
    if (d.bump != NO_TEX) {
        vec2 b = (tex(d.bump).xy + detailBump) * 2.0 - 1.0;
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
        specInt *= detailScale;
        fresnel = d.specParams.z;
    }
    float w = wetAmount(n.z, G.globalScalars.z * vCol.r), wm = w * d.wetness;
    albedo *= 1.0 - (0.5 - specInt * 0.25) * w;
    if ((d.flags & DF_SPEC_PARAMS) != 0u) {
        float c = clamp(specInt + 0.4, 0.0, 1.0);
        specInt += wm * max(0.0, c * 0.5 - specInt);
        falloff += wm * max(0.0, c * 0.48828125 - falloff);
        fresnel += max(0.0, 0.97 - fresnel) * wm;
    } else {
        specInt = wm * 0.5;
        falloff = wm * 0.48828125;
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
