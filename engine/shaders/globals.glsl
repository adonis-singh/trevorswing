// Per-frame constants (std140). Members named after GTA V's shader globals mirror the game's cbuffer members of the
// same name (lighting_globals, misc_globals, g_more_stuff, lighting_locals); their values come from
// tse::LightingConstants (engine/src/core/lighting.cpp). Must match struct Globals in engine/src/render/renderer.cpp.
layout(std140, set = 0, binding = 0) uniform Globals {
    mat4 viewProj;       // world -> clip, reversed-Z infinite perspective, Vulkan clip space
    vec4 camPos;         // xyz eye position
    vec4 camRight;       // xyz * tan(hfov/2)
    vec4 camUp;          // xyz * tan(vfov/2)
    vec4 camForward;     // xyz unit view direction
    vec4 screenSize;     // w, h, 1/w, 1/h of the render targets
    vec4 projParams;     // x near plane (depth = near / viewZ), zw the TAA jitter: NDC offset (y down) of each pixel's sample

    vec4 globalScalars, globalScalars2, globalScalars3;
    vec4 gDirectionalLight, gDirectionalColour;
    vec4 gLightNaturalAmbient0, gLightNaturalAmbient1;
    vec4 gLightArtificialIntAmbient0, gLightArtificialIntAmbient1;
    vec4 gLightArtificialExtAmbient0, gLightArtificialExtAmbient1;
    vec4 gDirectionalAmbientColour;
    vec4 globalFogParams[5];
    vec4 globalFogColor, globalFogColorE, globalFogColorN, globalFogColorMoon;
    vec4 gDynamicBakesAndWetness;
    vec4 deferredLightParams1;  // lighting_locals.deferredLightParams[1]: xyz light direction (light travels along it)
    vec4 deferredLightParams3;  // lighting_locals.deferredLightParams[3]: xyz light colour times intensity
    // postfx_cbuffer members used by the composite
    vec4 TonemapParams, BrightTonemapParams0, BrightTonemapParams1, DarkTonemapParams0, DarkTonemapParams1;
    vec4 VignettingParams, VignettingColor, ColorCorrectHighLum, ColorShiftLowLum;
    vec4 DesaturateGamma;       // x Desaturate, y Gamma
    vec4 BloomParams;
    vec4 DistortionParams;      // xy lens distortion k, k cube (green, blue, bloom); zw the red channel's
    vec4 LensArtefactsParams0;  // x exposure min, y 1 / exposure range, zw lens artefact weight at min / max exposure
    vec4 LensArtefactsParams2;  // w lens_artefacts_intensity
    vec4 globalFogRayParam;     // x fog ray intensity
    vec4 globalFogRayFadeParam; // y fade to 1 per m, zw noise ramp with distance (fograys.frag)
    vec4 ExposureParams0, ExposureParams1, ExposureParams2, ExposureParams3;
    // cascaded sun shadows: world -> cascade clip (x, y in -1..1 with y down as in the atlas, z 0 at the sun end)
    mat4 shadowMat[4];
    vec4 shadowParams;          // x 1 / cascade resolution, y filter radius in texels, z fade start, w fade end (m from eye)
    // sky_system_locals members used by sky.frag
    vec4 azimuthEastColor, azimuthWestColor, azimuthTransitionColor;  // azimuthTransitionColor.w azimuthTransitionPosition
    vec4 zenithColor, zenithTransitionColor, zenithConstants;
    vec4 sunColorHdr, sunConstants;
    vec4 skyParams;             // x hdrIntensity, y horizonLevel, z sun disc radius, w moon disc radius
    vec4 skySunDir;             // xyz timecycle sun direction (sunPosition = skySunDir * 20000 + dome centre)
    // cloud shadows of the CSM_ST_CLOUDS resolve: x smoothstep start, y end, z unclouded-to-clouded floor
    // (gCSMSmoothStepTexture), w gCSMShadowParams.w (u offset of cloudnoise)
    vec4 cloudShadowParams;
    // gCSMShaderVars_shared[3]: x -1 / fog_shadow_falloff, y 1 + fog_shadow_base_height / falloff, z fog_shadow_amount;
    // w bindless slot of cloudnoise
    vec4 fogShadowParams;
    // LOD light sprites (fn_b405d0's im_cbuffer): GeneralParams0 (x sprite size, w intensity; y is per sprite),
    // GeneralParams1 (x size growth with view depth, y flicker floor, z twinkle phase, w twinkle floor), and the
    // bindless slots of distant_light (x) and waternoise (y)
    vec4 distantLightParams0, distantLightParams1, distantLightTextures;
    // sky_system_locals cloud terms (sky.vert, sky.frag, perlin.frag); skyMoonDir xyz timecycle moon direction;
    // noiseParams0 (noiseFrequency, noiseScale, noiseThreshold, noiseSoftness), noiseParams1 (noiseDensityOffset,
    // noisePhase.xy); skyVariant x sun, y moon, z clouds (1 when fn_b1cca0's technique variant has them);
    // skyTextures bindless slots of basePerlinNoise3Channel, NOISE16_p, dither, moon-new
    vec4 skyMoonDir, sunColor, moonColor;
    vec4 cloudBaseMinusMidColour, cloudMidColour, cloudShadowMinusBaseColourTimesShadowStrength;
    vec4 cloudDetailConstants, cloudConstants1, cloudConstants2, cloudConstants3, smallCloudConstants, smallCloudColorHdr;
    vec4 effectsConstants, speedConstants, lunarCycle, noiseParams0, noiseParams1;
    vec4 skyVariant, skyTextures;
    vec4 sunDisc;               // xyz sunDiscColorHdr, w moonIntensity; disc radii are disc size * 250 (skyParams.zw)
    vec4 skyStars;              // x starfieldIntensity (0 when the variant has no stars), y bindless slot of starfield
    // coronas (fn_b22640's im_cbuffer): x occlusionSizeScale, y occlusionSizeMax x 2 / screen width (GeneralParams0),
    // z screenEdgeMinDistForFade (refMipBlurParams.x), w bindless slot of corona; coronaBase xyz baseValueRGB
    vec4 coronaParams, coronaBase;
    // SSDO (ssdo_locals of fn_346e30, fn_34e540, fn_34f620): g_projParams (x, y tan(fov/2), z -near, w -1);
    // gSSAOParams0 (x ssao_inten / 4, z, w ssdo.screen_space_width_min/max); gSSAOParams5 (x SSDO resolution scale,
    // y ssdo.obscurance_normalizer_exterior, z, w ssdo.obscurance_radius_min/max); ssdoResultSize
    // cs_gSSAOResultTextureSize; ssdoProj (x gProj[0].x, y gProj[1].y, z bindless slot of blue_noise_64); ssdoParams
    // (x the upscale's gSSAOParams0.x, ssdo.upscale_dither_radius; y screen texels per SSDO texel; z gSSAOParams4.y,
    // ssdo.temporal_blend_taa_on); viewInverse
    // gViewInverse rows (right, up, back)
    vec4 ssdoProjParams, gSSAOParams0, gSSAOParams5, ssdoResultSize, ssdoProj, ssdoParams;
    vec4 viewInverse[3];
    uvec4 taaFrame;  // x: the frame of the TAA jitter cycle, 1..8 (gTemporalFrameNumber)
    vec4 reflection;  // x gReflectionMipCount (fn_362bf0: the reflection map's mip count)
} G;

// Exposure written by exposure.comp (PS_CalculateExposure): x = exp2(ev), y = ev, z = target ev, w = scene luminance.
#ifndef EXPOSURE_ACCESS
#define EXPOSURE_ACCESS readonly
#endif
layout(std430, set = 0, binding = 3) EXPOSURE_ACCESS buffer ExposureBuf { vec4 exposure; } E;

// World-space direction from the eye through a pixel's jittered sample (uv of the pixel centre, 0..1, y down), not
// normalised.
vec3 eyeRay(vec2 uv) {
    vec2 ndc = uv * 2.0 - 1.0 + G.projParams.zw;
    return G.camForward.xyz + ndc.x * G.camRight.xyz - ndc.y * G.camUp.xyz;
}
