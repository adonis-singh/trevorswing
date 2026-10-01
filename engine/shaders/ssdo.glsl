// Shared by the SSDO passes (ssdo_downscale.comp, ssdo.comp, ssdo_upscale.comp), GTA V Enhanced effect ssdo, technique
// SSDO_Compute (fn_33b970), run by fn_346e30 for SSAO technique 12. Needs globals.glsl.
layout(set = 1, binding = 0) uniform texture2D textures[];

// frame: gTemporalFrameNumber & 15 (DO) and gSSAOParams4.x (frame counter 0x142e9722c & 15, downscale and upscale),
// the noise phase; history: the SSDO history the upscale reads (it writes the other)
layout(push_constant) uniform SsdoPush { uint frame, history; } S;
const float kGolden = 1.618034;

// g_BlueNoise (blue_noise_64, fn_c01120) at p & 63
float blueNoise(uvec2 p) { return fract(texelFetch(textures[uint(G.ssdoProj.z)], ivec2(p & 63u), 0).x); }

// g_projParams.z / ((1 - d) + g_projParams.w)
float linearDepth(float d) { return G.ssdoProjParams.z / ((1.0 - d) + G.ssdoProjParams.w); }
