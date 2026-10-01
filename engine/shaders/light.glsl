// Scene lights (tse::DeferredLight, engine/src/render/lights.h): GTA's lighting_locals.deferredLightParams[0..13] per
// light (fn_3820e0 + fn_3dca50), then the box the volume is drawn over.
//   [0] position (capsule: segment start)   [1] direction      [3] colour, w intensity
//   [4] type (1 point, 2 spot, 4 capsule), radius, 1 / radius^2   [5] spot cone / capsule extent
//   [6] culling plane                        [7] x falloff exponent   [8] y shadow fade, z specular fade
struct SceneLight {
    vec4 p[14];
    vec4 boxMin, boxMax;
};
layout(std430, set = 0, binding = 5) readonly buffer LightBuf { SceneLight l[]; } Lights;
