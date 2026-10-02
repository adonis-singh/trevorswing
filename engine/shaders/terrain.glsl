// Layers of the terrain_cb_w_4lyr effects, shared by gbuffer.frag and reflection_gbuffer.frag (included after their
// inputs and tex()). Four layers weighted by the blend colour c: (1-g)(1-b), (1-g)b, g(1-b), gb, all times 1-r; wa
// with c saturated (albedo), wu without (normals, spec maps, wetness).
struct TerrainLayers {
    vec4 wa, wu;
    vec2 uv[4];
};

TerrainLayers terrainLayers(TerrainData t) {
    vec2 uv1 = vUv1.xy;
    vec3 c = vLocal.rgb;
    if ((t.mode & (TM_LOOKUP | TM_LOOKUP_BLEND)) != 0u) {
        vec3 l = texture(sampler2D(textures[nonuniformEXT(t.lookup)], trilinearClamp), uv1).rgb;
        c = (t.mode & TM_LOOKUP) != 0u ? l : mix(l, vLocal.rgb, vCol.a);
    }
    vec3 s = clamp(c, 0.0, 1.0);
    TerrainLayers l;
    l.wa = vec4((1.0 - s.g) * (1.0 - s.b), (1.0 - s.g) * s.b, s.g * (1.0 - s.b), s.g * s.b) * (1.0 - s.r);
    l.wu = vec4((1.0 - c.g) * (1.0 - c.b), (1.0 - c.g) * c.b, c.g * (1.0 - c.b), c.g * c.b) * (1.0 - c.r);
    vec2 uvl = (t.mode & TM_UV1) != 0u ? uv1 : vUv;
    l.uv = vec2[4](vUv, uvl, uvl, uvl);
    return l;
}

vec3 terrainAlbedo(TerrainData t, TerrainLayers l) {
    vec3 albedo = vec3(0.0);
    for (int i = 0; i < 4; i++) albedo += l.wa[i] * tex(t.diffuse[i], l.uv[i]).rgb;
    return albedo;
}

vec3 terrainNormal(TerrainData t, TerrainLayers l) {
    if ((t.mode & TM_BUMP) == 0u) return vNormal;
    vec2 b = vec2(0.0);
    for (int i = 0; i < 4; i++) b += l.wu[i] * tex(t.bump[i], l.uv[i]).xy;
    b = b * 2.0 - 1.0;
    float nz = sqrt(abs(1.0 - dot(b, b)));
    vec2 bb = b * max(0.001, t.params.z);
    return normalize(bb.y * vBinormal + nz * vNormal + bb.x * vTangent);
}
