#version 460
#extension GL_EXT_nonuniform_qualifier : require
// Reflection cube G-buffer, ported from GTA V Enhanced PS_ReflectionGBuffer (fxdb 03744 default; the _tnt, emissive
// and normal_spec effects run the same program), PS_ReflectionGBufferAlphaClip (03745: alpha below 0.5 discarded),
// PS_PropFoliageReflectionGBuffer (06114 trees) and the terrain_cb_w_4lyr PS_ReflectionGBuffer (06463). Layout:
//   rt0 rgb diffuse squared (terrain: the layer blend as sampled), a (interior * 128 + natural ambient * 127) / 255
//   rt1 xy octahedral normal * 0.5 + 0.5 (the vertex normal; terrain bump-mapped), z emissive (0), w artificial ambient
// Not reproduced: the near-clip dither (gRTReflectCubeNearClip (0, 4 / 0.05), within 1.25 cm of the cube centre).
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

layout(location = 0) out vec4 rt0;
layout(location = 1) out vec4 rt1;

layout(set = 0, binding = 2) uniform sampler samp;
layout(set = 0, binding = 13) uniform sampler trilinearClamp;
layout(set = 1, binding = 0) uniform texture2D textures[];

vec4 tex(uint slot) { return texture(sampler2D(textures[nonuniformEXT(slot)], samp), vUv); }
vec4 tex(uint slot, vec2 uv) { return texture(sampler2D(textures[nonuniformEXT(slot)], samp), uv); }

#include "terrain.glsl"

vec2 octahedral(vec3 n) {
    vec2 p = n.xy / (abs(n.x) + abs(n.y) + abs(n.z));
    if (n.z < 0.0) p = (1.0 - abs(p.yx)) * vec2(p.x >= 0.0 ? 1.0 : -1.0, p.y >= 0.0 ? 1.0 : -1.0);
    return clamp(p * 0.5 + 0.5, 0.0, 1.0);
}

void write(vec3 albedo, vec3 n, float natural, float artificial) {
    rt0 = vec4(albedo, (floor(G.globalScalars2.z * 128.0) + floor(clamp(natural, 0.0, 1.0) * 127.0)) * 0.0039215688593685626983642578125);
    rt1 = vec4(octahedral(n), 0.0, clamp(artificial, 0.0, 1.0));
}

void main() {
    DrawData d = draws[vDraw];
    if ((d.flags & DF_TERRAIN) != 0u) {
        TerrainData t = terrains[d.local];
        TerrainLayers l = terrainLayers(t);
        write(terrainAlbedo(t, l), terrainNormal(t, l), vCol.r, vCol.g);
        return;
    }
    vec4 diffuse = d.diffuse != NO_TEX ? tex(d.diffuse) : vec4(1);
    if ((d.flags & DF_TREE) != 0u) {
        if (diffuse.a <= d.tree.w) discard;
        write(diffuse.rgb * diffuse.rgb, vNormal, G.globalScalars.z, G.globalScalars.y);
        return;
    }
    if ((d.flags & DF_ALPHA_TEST) != 0u && diffuse.a < 0.5) discard;
    vec3 n = dot(vNormal, vNormal) > 0.0 ? normalize(vNormal) : vec3(0, 0, 1);
    write(diffuse.rgb * diffuse.rgb, n, G.globalScalars.z * clamp(vCol.r, 0.0, 1.0), G.globalScalars.y * clamp(vCol.g, 0.0, 1.0));
}
