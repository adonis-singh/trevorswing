#include "tse/lighting.h"

#include <algorithm>
#include <cmath>

namespace tse {

Timecycle::Timecycle(const CacheFile& tc)
    : tc_(tc),
      samples_(tc.get<fmt::TcSample>("samples")),
      weathers_(tc.get<fmt::TcWeather>("weathers")),
      values_(tc.get<float>("tcvalues")) {
    struct VarName { uint32_t name; };
    auto vars = tc.get<VarName>("tcvars");
    for (uint32_t i = 0; i < vars.size(); i++) vars_[tc.str(vars[i].name)] = i;
    auto vis = tc.get<fmt::TcVisual>("visual");
    auto vv = tc.get<float>("visualvalues");
    for (const auto& v : vis)
        if (v.valueCount == 1) visual_[tc.str(v.key)] = vv[v.valueStart];
}

uint32_t Timecycle::var(std::string_view name) const {
    auto it = vars_.find(std::string(name));
    if (it == vars_.end()) fatal("unknown timecycle variable " + std::string(name));
    return it->second;
}

float Timecycle::visual(std::string_view key) const {
    auto it = visual_.find(std::string(key));
    if (it == visual_.end()) fatal("unknown visualsettings key " + std::string(key));
    return it->second;
}

std::vector<float> Timecycle::keyframe(std::string_view weather, int region, int sample) const {
    auto w = std::find_if(weathers_.begin(), weathers_.end(), [&](const fmt::TcWeather& x) { return weather == tc_.str(x.name); });
    if (w == weathers_.end()) fatal("unknown weather " + std::string(weather));
    size_t nv = vars_.size(), ns = samples_.size();
    std::vector<float> out(nv);
    for (size_t v = 0; v < nv; v++) out[v] = values_[w->valueStart + (region * nv + v) * ns + sample];
    return out;
}

std::vector<float> Timecycle::sample(const Conditions& c) const {
    // keyframes k0 <= hour < k1, wrapping from the last keyframe to the first of the next day
    int n = static_cast<int>(samples_.size()), k0 = n - 1;
    for (int i = 0; i < n; i++)
        if (samples_[i].hour <= c.hour) k0 = i;
    int k1 = (k0 + 1) % n;
    float h0 = samples_[k0].hour, h1 = samples_[k1].hour + (k1 == 0 ? 24.0f : 0.0f), h = c.hour < h0 ? c.hour + 24.0f : c.hour;
    float tT = (h - h0) / (h1 - h0);
    std::string next = c.nextWeather.empty() ? c.weather : c.nextWeather;
    std::vector<float> out(vars_.size());
    std::vector<float> r[2][2][2];  // [region][keyframe][weather]
    for (int reg = 0; reg < 2; reg++)
        for (int k = 0; k < 2; k++) {
            r[reg][k][0] = keyframe(c.weather, reg, k ? k1 : k0);
            r[reg][k][1] = keyframe(next, reg, k ? k1 : k0);
        }
    auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };
    for (size_t v = 0; v < out.size(); v++) {
        float reg[2];
        for (int g = 0; g < 2; g++) {
            float a = lerp(r[g][0][0][v], r[g][0][1][v], c.weatherBlend);
            float b = lerp(r[g][1][0][v], r[g][1][1][v], c.weatherBlend);
            reg[g] = lerp(a, b, tT);
        }
        out[v] = lerp(reg[0], reg[1], c.region);
    }
    return out;
}

LightingConstants lightingConstants(const Timecycle& tc, const Conditions& c) {
    std::vector<float> s = tc.sample(c);
    auto v = [&](std::string_view n) { return s[tc.var(n)]; };
    auto col = [&](const std::string& p, float mult) {
        return Vec4f{v(p + "_r") * mult, v(p + "_g") * mult, v(p + "_b") * mult, 0.0f};
    };
    LightingConstants L{};

    // inferred: sun path east (+x) to west through the south, rising 6:00, setting 20:00; to be replaced by the
    // game's sun position (CTimeCycle update, see docs/engine/LIGHTING_CONSTANTS.md)
    float a = (c.hour - 6.0f) / 14.0f * 3.14159265f;
    float elev = std::sin(a) * 1.0f, horiz = std::cos(a);
    float sx = horiz, sy = -0.35f * std::sqrt(std::max(0.0f, 1.0f - horiz * horiz)), sz = elev;
    float len = std::sqrt(sx * sx + sy * sy + sz * sz);
    L.lightDirection = {-sx / len, -sy / len, -sz / len, 0.0f};
    L.lightColour = col("light_dir_col", v("light_dir_mult"));

    // inferred ambient ramps: t = (N.z + wrap) / (1 + wrap) between down and up colours
    float wrap = v("light_amb_down_wrap");
    Vec4f nDown = col("light_natural_amb_down_col", v("light_natural_amb_down_intensity"));
    Vec4f nUp = col("light_natural_amb_up_col", v("light_natural_amb_up_intensity") * v("light_natural_amb_up_intensity_mult"));
    Vec4f eDown = col("light_artificial_ext_down_col", v("light_artificial_ext_down_intensity"));
    Vec4f eUp = col("light_artificial_ext_up_col", v("light_artificial_ext_up_intensity"));
    Vec4f iDown = col("light_artificial_int_down_col", v("light_artificial_int_down_intensity"));
    Vec4f iUp = col("light_artificial_int_up_col", v("light_artificial_int_up_intensity"));
    for (int i = 0; i < 3; i++) {
        L.gLightNaturalAmbient0[i] = nUp[i] - nDown[i];
        L.gLightNaturalAmbient1[i] = nDown[i];
        L.gLightArtificialExtAmbient0[i] = eUp[i] - eDown[i];
        L.gLightArtificialExtAmbient1[i] = eDown[i];
        L.gLightArtificialIntAmbient0[i] = iUp[i] - iDown[i];
        L.gLightArtificialIntAmbient1[i] = iDown[i];
    }
    L.gLightNaturalAmbient0[3] = wrap;
    L.gLightNaturalAmbient1[3] = 1.0f / (1.0f + wrap);
    // inferred: directional (bounce) ambient from the side facing away from the sun, horizontal
    L.gDirectionalAmbientColour = col("light_directional_amb_col", v("light_directional_amb_intensity") * v("light_directional_amb_intensity_mult"));
    L.gDirectionalAmbientColour[3] = 1.0f;
    float hx = L.lightDirection[0], hy = L.lightDirection[1], hl = std::max(1e-6f, std::sqrt(hx * hx + hy * hy));
    L.gLightArtificialIntAmbient1[3] = hx / hl;
    L.gLightArtificialExtAmbient0[3] = hy / hl;
    L.gLightArtificialExtAmbient1[3] = 0.0f;
    // inferred: vertex ambient occlusion fully applied
    L.gLightArtificialIntAmbient0[3] = 1.0f - v("light_amb_occ_mult");
    L.globalScalars = {1.0f, 1.0f, v("light_amb_occ_mult"), 1.0f};
    float night = (c.hour < tc.visual("vehicle.lights.sunrise") || c.hour > tc.visual("vehicle.lights.sunset")) ? 1.0f : 0.0f;
    L.globalScalars2 = {0.0f, night, 0.0f, 0.0f};
    L.globalScalars3 = {0.0f, 0.0f, 1.0f, 1.0f};

    // fog off until the game's mapping is ported
    L.globalFogParams = {};
    L.globalFogColor = col("fog_col", 1.0f);
    L.globalFogColorE = col("fog_east_col", 1.0f);
    L.globalFogColorN = col("fog_near_col", 1.0f);
    L.globalFogColorMoon = col("fog_moon_col", 1.0f);

    // exposure: visualsettings Exposure.curve (scale, power, offset) plus the timecycle exposure offset
    L.ExposureParams0 = {tc.visual("Exposure.curve.scale"), tc.visual("Exposure.curve.power"), tc.visual("Exposure.curve.offset"), v("postfx_exposure")};
    L.ExposureParams1 = {v("postfx_exposure_min"), v("postfx_exposure_max"), 0.0f, 0.0f};

    // filmic curves: timecycle override when set, visualsettings otherwise
    auto curve = [&](const char* which, const std::string& sfx, Vec4f& p0, Vec4f& p1) -> float {
        bool ov = v(std::string("postfx_tonemap_filmic_override_") + which) > 0.5f;
        auto get = [&](const char* k) {
            return ov ? v(std::string("postfx_tonemap_filmic_") + k + sfx) : tc.visual(std::string("Tonemapping.") + which + ".filmic." + (char)std::toupper(k[0]));
        };
        p0 = {get("a"), get("b"), get("c"), get("d")};
        p1 = {get("e"), get("f"), get("w"), 0.0f};
        return ov ? v(std::string("postfx_tonemap_filmic_exposure_") + which) : tc.visual(std::string("Tonemapping.") + which + ".filmic.exposure");
    };
    float eBright = curve("bright", "_bright", L.BrightTonemapParams0, L.BrightTonemapParams1);
    float eDark = curve("dark", "", L.DarkTonemapParams0, L.DarkTonemapParams1);
    L.TonemapParams = {1.0f / (eDark - eBright), -eBright / (eDark - eBright), 0.0f, 0.0f};

    L.VignettingParams = {1.0f, 1.0f, 1.0f, 0.0f};  // inferred: vignette off
    L.VignettingColor = col("postfx_vignetting_col", 1.0f);
    L.ColorCorrectHighLum = col("postfx_correct_col", 1.0f);
    L.ColorCorrectHighLum[3] = v("postfx_correct_cutoff");
    L.ColorShiftLowLum = col("postfx_shift_col", 1.0f);
    L.ColorShiftLowLum[3] = v("postfx_shift_cutoff");
    L.DesaturateGamma = {v("postfx_desaturation"), 1.0f / 2.2f, 0.0f, 0.0f};
    return L;
}

}  // namespace tse
