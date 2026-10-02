#version 460
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_samplerless_texture_functions : require
// G-buffer vertex shader, ported from GTA V Enhanced VS_TransformD (e.g. fxdb container 00419, normal_spec):
// world normal/tangent/binormal, and vertex colour R/G (natural/artificial ambient occlusion) scaled with distance.
// Trees follow VS_PropFoliageDeferred (01151) and VS_PropFoliageDeferredLod (01252): ambient occlusion from vertex
// colour A (LOD: R natural, G artificial) without the distance scale; wind and micro-movement are not reproduced.
#include "globals.glsl"
#include "draw.glsl"

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec4 inNrm;
layout(location = 2) in vec2 inUv0;
layout(location = 3) in vec2 inUv1;
layout(location = 4) in vec4 inCol0;
layout(location = 5) in vec4 inCol1;
layout(location = 6) in vec4 inTan;

layout(location = 0) out vec2 vUv;
layout(location = 1) out vec4 vCol;      // COLOR_1: r/g ambient occlusion, b tint column / emissive, a alpha
layout(location = 2) out vec3 vNormal;   // TEXCOORD_1
layout(location = 3) out vec3 vTangent;  // TEXCOORD_4
layout(location = 4) out vec3 vBinormal; // TEXCOORD_5
layout(location = 5) out vec3 vTint;     // palette colour (COLOR_1_1 of the _tnt vertex shaders), 1 without a palette
layout(location = 6) flat out uint vDraw;
layout(location = 7) out vec3 vTerrainUv;  // terrain: uv1, z the distance from 8 m ahead of the eye (TEXCOORD_8)
layout(location = 8) out vec4 vTerrain;  // terrain: colour 1 rgb (COLOR_2), w the self-shadow term (TEXCOORD_2.w)

layout(set = 1, binding = 0) uniform texture2D textures[];

void main() {
    DrawData d = draws[gl_InstanceIndex];
    vDraw = gl_InstanceIndex;
    mat3 m = mat3(d.row[0].xyz, d.row[1].xyz, d.row[2].xyz);  // m[i] = row i
    vec3 wp = vec3(dot(d.row[0], vec4(inPos, 1)), dot(d.row[1], vec4(inPos, 1)), dot(d.row[2], vec4(inPos, 1)));
    gl_Position = G.viewProj * vec4(wp, 1);

    vec3 n = dot(inNrm.xyz, inNrm.xyz) < 0.1 ? vec3(0, 0, 1) : inNrm.xyz;
    vec3 wn = normalize(vec3(dot(m[0], n), dot(m[1], n), dot(m[2], n)));
    vec3 wt = vec3(dot(m[0], inTan.xyz), dot(m[1], inTan.xyz), dot(m[2], inTan.xyz));
    vNormal = wn;
    vTangent = wt;
    vBinormal = cross(wt, wn) * inTan.w;

    vec4 c = (d.flags & DF_TINT1) != 0u ? vec4(inCol0.rg, inCol1.b, inCol0.a) : inCol0;
    vec3 toEye = G.camPos.xyz - wp;
    float fade = clamp(dot(toEye, toEye) * 4.0e-6, 0.0, 1.0);
    float k = G.gDirectionalAmbientColour.w - 1.0;
    vCol.r = clamp((k * clamp(fade - G.globalScalars2.z, 0.0, 1.0) + 1.0) * inCol0.r, 0.0, 1.0);
    vCol.g = clamp((k * clamp((1.0 - fade) - G.globalScalars2.z, 0.0, 1.0) + 1.0) * inCol0.g, 0.0, 1.0);
    vCol.b = inCol0.b;
    vCol.a = inCol0.a;
    if ((d.flags & DF_TREE) != 0u) vCol.rg = (d.flags & DF_TREE_LOD) != 0u ? inCol0.rg : inCol0.aa;
    vUv = inUv0;
    vTerrainUv = vec3(inUv1, distance(G.camPos.xyz + 8.0 * G.camForward.xyz, wp));
    // VS_TransformDeferred of the terrain_cb_w_4lyr effects (01440, 01491): layer weights from colour 1, the self
    // shadow (saturate(n . -L) - bumpSelfShadowAmount) x 9
    vTerrain = vec4(0);
    if ((d.flags & DF_TERRAIN) != 0u)
        vTerrain = vec4(inCol1.rgb, (clamp(dot(wn, -G.gDirectionalLight.xyz), 0.0, 1.0) - terrains[d.terrain].params.w) * 9.0);

    vTint = vec3(1);
    if ((d.flags & (DF_TINT0 | DF_TINT1)) != 0u) {
        ivec2 size = textureSize(textures[nonuniformEXT(d.palette)], 0);
        int col = clamp(int(round(c.b * 255.0)), 0, size.x - 1);
        int row = clamp(int((d.flags >> 16) & 255u), 0, size.y - 1);
        vTint = texelFetch(textures[nonuniformEXT(d.palette)], ivec2(col, row), 0).rgb;
    }
}
