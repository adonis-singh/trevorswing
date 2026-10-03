// GTA frame shader constants, shared by the renderer and same-device native hero adapters.
#pragma once
#include <array>
#include "tse/lighting.h"

namespace tse {
// engine/shaders/globals.glsl
struct Globals {
    float viewProj[16];
    float camPos[4], camRight[4], camUp[4], camForward[4], screenSize[4], projParams[4];
    Vec4f globalScalars, globalScalars2, globalScalars3;
    Vec4f gDirectionalLight, gDirectionalColour;
    Vec4f gLightNaturalAmbient0, gLightNaturalAmbient1;
    Vec4f gLightArtificialIntAmbient0, gLightArtificialIntAmbient1;
    Vec4f gLightArtificialExtAmbient0, gLightArtificialExtAmbient1;
    Vec4f gDirectionalAmbientColour;
    std::array<Vec4f, 5> globalFogParams;
    Vec4f globalFogColor, globalFogColorE, globalFogColorN, globalFogColorMoon;
    Vec4f gDynamicBakesAndWetness;
    Vec4f deferredLightParams1, deferredLightParams3;
    Vec4f TonemapParams, BrightTonemapParams0, BrightTonemapParams1, DarkTonemapParams0, DarkTonemapParams1;
    Vec4f VignettingParams, VignettingColor, ColorCorrectHighLum, ColorShiftLowLum;
    Vec4f DesaturateGamma;
    Vec4f BloomParams;
    Vec4f DistortionParams;
    Vec4f LensArtefactsParams0, LensArtefactsParams2;
    Vec4f globalFogRayParam, globalFogRayFadeParam;
    Vec4f ExposureParams0, ExposureParams1, ExposureParams2, ExposureParams3;
    float shadowMat[4][16];
    float shadowParams[4];
    Vec4f azimuthEastColor, azimuthWestColor, azimuthTransitionColor;
    Vec4f zenithColor, zenithTransitionColor, zenithConstants;
    Vec4f sunColorHdr, sunConstants;
    Vec4f skyParams, skySunDir;
    Vec4f cloudShadowParams, fogShadowParams;
    Vec4f distantLightParams0, distantLightParams1, distantLightTextures;
    Vec4f skyMoonDir, sunColor, moonColor;
    Vec4f cloudBaseMinusMidColour, cloudMidColour, cloudShadowMinusBaseColourTimesShadowStrength;
    Vec4f cloudDetailConstants, cloudConstants1, cloudConstants2, cloudConstants3, smallCloudConstants, smallCloudColorHdr;
    Vec4f effectsConstants, speedConstants, lunarCycle, noiseParams0, noiseParams1;
    Vec4f skyVariant, skyTextures;
    Vec4f sunDisc, skyStars;
    Vec4f coronaParams, coronaBase;
    Vec4f ssdoProjParams, gSSAOParams0, gSSAOParams5, ssdoResultSize, ssdoProj, ssdoParams;
    std::array<Vec4f, 3> viewInverse;
    uint32_t taaFrame[4];
    Vec4f reflection;
};

} // namespace tse
