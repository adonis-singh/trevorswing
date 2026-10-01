#include "coronas.h"

#include <algorithm>
#include <cmath>

namespace tse {

CoronaSettings CoronaSettings::load(const Timecycle& tc, const TimecycleFrame& tf) {
    auto v = [&](const char* k) { return tc.visual(std::string("misc.coronas.") + k); };
    CoronaSettings s{};
    s.sizeScaleGlobal = v("sizeScaleGlobal"), s.intensityScaleGlobal = v("intensityScaleGlobal");
    s.screenspaceExpansion = v("screenspaceExpansion");
    s.zBiasMultiplier = v("zBiasMultiplier"), s.zBiasDistanceNear = v("zBiasDistanceNear"), s.zBiasDistanceFar = v("zBiasDistanceFar");
    s.zBiasMin = v("zBias.min"), s.zBiasMax = v("zBias.max"), s.zBiasFromFinalSizeMultiplier = v("zBias.fromFinalSizeMultiplier");
    s.occlusionSizeScale = v("occlusionSizeScale"), s.occlusionSizeMax = v("occlusionSizeMax");
    s.screenEdgeMinDistForFade = v("screenEdgeMinDistForFade");
    s.doNGCoronas = v("m_doNGCoronas"), s.layer1Multiplier = v("m_layer1Muliplier"), s.layer2Multiplier = v("m_layer2Muliplier");
    s.scaleRampUp = v("m_scaleRampUp"), s.scaleRampUpAngle = v("m_scaleRampUpAngle");
    s.dirFadeoffStart = v("dir.mult.fadeoff.start"), s.dirFadeoffDist = v("dir.mult.fadeoff.dist");
    s.baseValue = {v("baseValueR"), v("baseValueG"), v("baseValueB")};
    s.lodCoronaRange = {tc.visual("lodlight.small.corona.range"), tc.visual("lodlight.medium.corona.range"),
                        tc.visual("lodlight.large.corona.range")};
    s.lodCoronaSize = tc.visual("lodlight.corona.size");
    s.spriteBrightness = tf.kf[tc.var("sprite_brightness")];
    s.spriteSize = tf.kf[tc.var("sprite_size")];
    s.spriteScreenspaceExpansion = tf.kf[tc.var("sprite_corona_screenspace_expansion")];
    return s;
}

std::vector<CoronaQuad> coronaQuads(const std::vector<CoronaRecord>& recs, const CoronaSettings& s, Vec3 eye, Vec3 fwd, float tanHalfH,
                                    int width) {
    float expansion = s.spriteScreenspaceExpansion + s.screenspaceExpansion, perPixel = tanHalfH / static_cast<float>(width);
    constexpr float kDeg = 0.017453292f;
    float cosRamp = std::cos(s.scaleRampUpAngle * kDeg);
    bool ng = s.doNGCoronas > 0.5f;
    std::vector<CoronaQuad> out;
    out.reserve(recs.size());
    for (const CoronaRecord& r : recs) {
        if (r.flags & 8) continue;
        Vec3 d{eye.x - r.pos[0], eye.y - r.pos[1], eye.z - r.pos[2]};
        float dist = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        float fade = std::clamp((dist - s.dirFadeoffStart) / s.dirFadeoffDist, 0.0f, 1.0f);
        float intensity = r.intensity, cone = 1.0f;
        if (r.flags & 2) {
            float c = (d.x * r.dir[0] + d.y * r.dir[1] + d.z * r.dir[2]) / dist;
            auto term = [&](uint32_t deg) {
                float cs = std::cos(static_cast<float>(deg) * kDeg), t = (c - cs) / (1.0001f - cs);
                return t >= 0.0f ? std::min(1.0f, t) : 0.0f;
            };
            float f = std::clamp(term(r.flags >> 24) + term((r.flags >> 16) & 0xff), 0.0f, 1.0f);
            float a = (f - (1.0f - r.dir[3])) / r.dir[3], b = f;
            if (r.flags & 0x20) a += (1.0f - a) * fade, b += (1.0f - b) * fade;
            intensity *= s.intensityScaleGlobal * a;
            cone = b;
        }
        if (!(intensity > 0.0f)) continue;
        Vec3 p{r.pos[0] - eye.x, r.pos[1] - eye.y, r.pos[2] - eye.z};
        float z = fwd.x * p.x + fwd.y * p.y + fwd.z * p.z;
        float size = r.size * s.sizeScaleGlobal * (expansion * (1.0f - fade) * perPixel + 1.0f / (std::max(0.0f, z) + z)) * z * cone;
        float zb = r.zBias < s.zBiasMin ? s.zBiasMin : std::min(r.zBias, s.zBiasMax);
        float t = std::clamp((z - s.zBiasDistanceNear) / (s.zBiasDistanceFar - s.zBiasDistanceNear), 0.0f, 1.0f);
        float frac = ((s.zBiasMultiplier - 1.0f) * t + 1.0f) * (zb / z);
        size -= size * frac;
        if (!(size > 0.0f)) continue;
        if ((r.flags & 2) && !(r.flags & 0x100) && ng) {
            float facing = r.dir[0] * d.x + r.dir[1] * d.y + r.dir[2] * d.z;
            if (facing > 0.0f) {
                float f = std::clamp((facing / dist - cosRamp) / (1.0f - cosRamp), 0.0f, 1.0f);
                size *= s.scaleRampUp * f + (1.0f - f);
            }
        }
        // fn_b3b9b0: the first layer, and without flag 0x80 a second one rotated the other way (the rotation angles
        // follow a runtime phase; both layers are drawn unrotated)
        float layers = s.layer1Multiplier + (ng && !(r.flags & 0x80) ? s.layer2Multiplier : 0.0f);
        out.push_back({{r.pos[0] - p.x * frac, r.pos[1] - p.y * frac, r.pos[2] - p.z * frac},
                       size,
                       {static_cast<float>((r.argb >> 16) & 0xff) / 255.0f, static_cast<float>((r.argb >> 8) & 0xff) / 255.0f,
                        static_cast<float>(r.argb & 0xff) / 255.0f},
                       intensity * layers});
    }
    return out;
}

}  // namespace tse
