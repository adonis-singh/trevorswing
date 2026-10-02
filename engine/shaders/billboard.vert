#version 460
// trees_lod2 billboards, ported from VS_PropFoliageDeferredLod2 (fxdb 01275). Each vertex moves from the tree position
// by its corner offset (vertex layout in cache_format.h) times treeLod2Params, along the camera right and up axes
// blended by uv3.x towards the horizontal axis normal to the view and world up. GTA applies the entity rotation
// transposed (gWorld) and then again (gWorldViewProj), so of the entity matrix only translation and scale remain.
// Normal: treeLod2Normal blended towards the vertex normal by UseTreeNormals; ambient occlusion from vertex colour r/g.
#include "globals.glsl"
#include "draw.glsl"

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec4 inNrm;
layout(location = 2) in vec2 inCorner;
layout(location = 3) in vec2 inUv1;
layout(location = 4) in vec4 inCol0;
layout(location = 6) in float inBlend;

layout(location = 0) out vec2 vUv;
layout(location = 1) out vec4 vCol;
layout(location = 2) out vec3 vNormal;
layout(location = 3) out vec3 vTangent;
layout(location = 4) out vec3 vBinormal;
layout(location = 5) out vec3 vTint;
layout(location = 6) flat out uint vDraw;
layout(location = 7) out vec3 vTerrainUv;
layout(location = 8) out vec4 vTerrain;

void main() {
    DrawData d = draws[gl_InstanceIndex];
    vDraw = gl_InstanceIndex;
    vec3 r = normalize(G.camRight.xyz), u = normalize(G.camUp.xyz), z = -G.camForward.xyz;
    vec3 h = vec3(-z.y, z.x, 0.0) * inversesqrt(z.x * z.x + z.y * z.y);
    vec2 o = inCorner * d.billboard.xy;
    vec3 p = inPos + o.x * mix(r, h, inBlend) - o.y * mix(u, vec3(0, 0, 1), inBlend);
    vec3 q = mat3(d.row[0].xyz, d.row[1].xyz, d.row[2].xyz) * p;
    vec3 wp = vec3(dot(d.row[0], vec4(q, 1)), dot(d.row[1], vec4(q, 1)), dot(d.row[2], vec4(q, 1)));
    gl_Position = G.viewProj * vec4(wp, 1);

    vNormal = mix(d.billboardNormal.xyz, normalize(inNrm.xyz), d.tree.y);
    vTangent = vec3(0);
    vBinormal = vec3(0);
    vCol = inCol0;
    vUv = inUv1;
    vTerrainUv = vec3(0);
    vTerrain = vec4(0);
    vTint = vec3(1);
}
