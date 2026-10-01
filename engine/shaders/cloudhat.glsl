// Cloud hat draws: one record per drawn geometry with fn_b28e90's clouds_locals constants (renderer.cpp HatDraw).
struct HatDraw {
    vec4 world[3];  // rows of the camera-relative world matrix
    vec4 skyColor, eastMinusWest, west, sunDir, sunColor, cloudColor, ambient, bounce;
    vec4 densityShiftScale, scatter, piercing, scaleDFA, wrap, animCombine, animSculpt, animBlendWeights;
    vec4 uvOffset[2];
    vec4 rescaleUV12;          // gRescaleUV1, gRescaleUV2
    vec4 rescaleUV3UVOffset1;  // gRescaleUV3, gUVOffset1
    vec4 uvOffset23;           // gUVOffset2, gUVOffset3
    vec4 animScale12;          // cloudLayerAnimScale1, cloudLayerAnimScale2
    vec4 animScale3Soft;       // cloudLayerAnimScale3, gSoftParticleRange, effect (uint bits)
    uvec4 tex0;                // Density, Normal, DetailDensity, DetailNormal bindless slots
    uvec4 tex1;                // DetailDensity2, DetailNormal2, first index, vertex offset
};

layout(std430, set = 0, binding = 9) readonly buffer HatMesh { uint v[]; } Mesh;  // index count, u32 indices, 16 floats a vertex
layout(std430, set = 0, binding = 10) readonly buffer HatDraws { HatDraw d[]; } Hats;

// cloudhats.tsc effects: clouds_fast, clouds_anim, clouds_animsoft, clouds_soft, clouds_altitude
bool hatInfinite(uint e) { return e <= 1u; }
bool hatAnim(uint e) { return e == 1u || e == 2u || e == 4u; }
bool hatSoft(uint e) { return e >= 2u; }
