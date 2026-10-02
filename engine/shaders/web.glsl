// Per-web data (std430), one entry per web draw, indexed by gl_InstanceIndex (firstInstance = web index).
// Must match struct WebData in engine/src/render/renderer.cpp.
struct WebData {
    mat4 prevViewProj;  // the previous frame's world -> clip (MSM2 reprojects into its previous frame image)
    vec4 centerScale;   // xyz the tube's bounds center (MSM2 world), w the position scale (msm2::SplineTube)
    vec4 uvScale;       // xy the uv scales
    uvec4 slots;        // bindless slots: x normal map, y height map, z the previous frame's image
    vec4 cm[6];         // the material's MultiCustomMaterialCB (msm2::assets::Material constants)
};
layout(std430, set = 0, binding = 18) readonly buffer Webs { WebData webs[]; };
