#include "tse/lighting.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

// Float32 port of engine/tools/tc_constants.py; every expression keeps the reference's operation order so that the
// two agree bit for bit (the build disables FMA contraction). Section numbers refer to docs/engine/LIGHTING_CONSTANTS.md.

namespace tse {

namespace {

constexpr int kKfFloats = 432;  // keyframe row padded to a multiple of 8 (fn_cf41d0)
constexpr float kPi = 3.1415927f, kHalfPi = 1.5707964f, kThreeHalfPi = 4.712389f, kDeg2Rad = 0.017453292f;
using V3 = std::array<float, 3>;

// float16 storage, section 2: fn_cf4480 (XML values, lower bound 0x38000001) and fn_118f00 (defaults, 0x38000000)
uint16_t f16Encode(float x, uint32_t smallLimit) {
    uint32_t b = std::bit_cast<uint32_t>(x), a = b & 0x7FFFFFFFu, mag;
    if (a >= 0x48000000u) mag = 0x7FFF;
    else if (a >= smallLimit) mag = ((b + 0x08000000u) >> 13) & 0x7FFF;
    else mag = 0;
    return static_cast<uint16_t>(((b >> 16) & 0x8000u) | mag);
}

float f16Decode(uint16_t h) {  // fn_118be0
    int32_t hs = static_cast<int16_t>(h);
    uint32_t lo = (static_cast<uint32_t>(h) << 13) & 0xFFFFu;
    uint32_t hi = static_cast<uint32_t>((hs >> 3) & 0x8FFF) + ((h & 0x7FFF) ? 0x3800u : 0u);
    return std::bit_cast<float>((hi << 16) | lo);
}

float sinF(float x) { return static_cast<float>(std::sin(static_cast<double>(x))); }
float cosF(float x) { return static_cast<float>(std::cos(static_cast<double>(x))); }
float expF(float x) { return static_cast<float>(std::exp(static_cast<double>(x))); }
float lerp(float a, float b, float t) { return (b - a) * t + a; }
float clamp01(float x) { return x < 0.0f ? 0.0f : std::min(1.0f, x); }

V3 norm3(V3 v) {
    float d = (v[0] * v[0] + v[1] * v[1]) + v[2] * v[2];
    float r = static_cast<float>(1.0 / std::sqrt(static_cast<double>(d)));
    return {v[0] * r, v[1] * r, v[2] * r};
}

V3 lerp3(V3 a, V3 b, float t) { return {lerp(a[0], b[0], t), lerp(a[1], b[1], t), lerp(a[2], b[2], t)}; }

}  // namespace

Timecycle::Timecycle(const CacheFile& tc) : tc_(tc) {
    auto defs = tc.get<fmt::TcVarDef>("tcvartable");
    for (uint32_t i = 0; i < defs.size(); i++) {
        names_.emplace_back(tc.str(defs[i].name));
        blendType_.push_back(defs[i].blend);
        index_[names_.back()] = i;
    }
    for (const auto& s : tc.get<fmt::TcSample>("samples")) samples_.emplace_back(s.hour, s.duration);
    for (const auto& v : tc.get<fmt::TcVisual>("visual"))
        if (v.valueCount == 1) visual_[tc.str(v.key)] = tc.get<float>("visualvalues")[v.valueStart];
    std::unordered_map<std::string, std::string> typeName, typeCloud;
    const std::string typePrefix = "weather.xml:/WeatherTypes[0]/Item[";
    for (const auto& kv : tc.get<std::array<uint32_t, 2>>("xmlkv")) {
        std::string k = tc.str(kv[0]);
        if (k.starts_with("time.xml:")) timeXml_[k] = tc.str(kv[1]);
        if (!k.starts_with(typePrefix)) continue;
        size_t close = k.find("]/", typePrefix.size());
        std::string item = k.substr(typePrefix.size(), close - typePrefix.size()), field = k.substr(close + 2);
        if (field == "Name[0]") typeName[item] = tc.str(kv[1]);
        if (field == "CloudSettingsName[0]") typeCloud[item] = tc.str(kv[1]);
    }
    for (const auto& [item, name] : typeName) {
        std::string up = name;
        std::transform(up.begin(), up.end(), up.begin(), [](unsigned char ch) { return std::toupper(ch); });
        cloudSettings_[up] = typeCloud.at(item);
    }
    auto modValues = tc.get<fmt::TcModValue>("modvalues");
    for (const auto& m : tc.get<fmt::TcMod>("mods")) {
        std::string name = tc.str(m.name);
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char ch) { return std::tolower(ch); });
        modByName_[name] = modByHash_[m.hash] = static_cast<uint32_t>(mods_.size());
        mods_.push_back({m.hash, m.userFlags, modValues.subspan(m.valueStart, m.valueCount)});
    }

    // keyframes, section 2: table defaults, then the weather file's values by variable name
    auto regions = tc.get<uint32_t>("regions");
    if (regions.size() != 2 || std::string_view(tc.str(regions[0])) != "GLOBAL" || std::string_view(tc.str(regions[1])) != "URBAN")
        fatal("timecycle regions are not GLOBAL, URBAN");
    std::vector<int> fileToCode;
    for (uint32_t n : tc.get<uint32_t>("tcvars")) {
        auto it = index_.find(tc.str(n));
        fileToCode.push_back(it == index_.end() ? -1 : static_cast<int>(it->second));
    }
    auto values = tc.get<float>("tcvalues");
    size_t ns = samples_.size(), nf = fileToCode.size();
    std::vector<uint16_t> defaultRow(kKfFloats, 0);
    for (size_t i = 0; i < defs.size(); i++) defaultRow[i] = f16Encode(defs[i].defaultValue, 0x38000000u);
    auto weathers = tc.get<fmt::TcWeather>("weathers");
    keyframes_.resize(weathers.size() * 2 * ns * kKfFloats);
    for (size_t w = 0; w < weathers.size(); w++) {
        std::string name = tc.str(weathers[w].name);
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char ch) { return std::toupper(ch); });
        weatherNames_.push_back(name);
        for (int r = 0; r < 2; r++)
            for (size_t s = 0; s < ns; s++) {
                std::vector<uint16_t> row = defaultRow;
                for (size_t fi = 0; fi < nf; fi++) {
                    const float* v = &values[weathers[w].valueStart + (r * nf + fi) * ns];
                    if (fileToCode[fi] < 0 || std::isnan(v[0])) continue;
                    row[fileToCode[fi]] = f16Encode(v[s], 0x38000001u);
                }
                float* out = &keyframes_[((w * 2 + r) * ns + s) * kKfFloats];
                for (int i = 0; i < kKfFloats; i++) out[i] = f16Decode(row[i]);
            }
    }
}

uint32_t Timecycle::var(std::string_view name) const {
    auto it = index_.find(std::string(name));
    if (it == index_.end()) fatal("unknown timecycle variable " + std::string(name));
    return it->second;
}

float Timecycle::visual(std::string_view key) const {
    auto it = visual_.find(std::string(key));
    if (it == visual_.end()) fatal("unknown visualsettings key " + std::string(key));
    return it->second;
}

uint32_t Timecycle::weather(std::string_view name) const {
    std::string up(name);
    std::transform(up.begin(), up.end(), up.begin(), [](unsigned char ch) { return std::toupper(ch); });
    auto it = std::find(weatherNames_.begin(), weatherNames_.end(), up);
    if (it == weatherNames_.end()) fatal("unknown weather " + std::string(name));
    return static_cast<uint32_t>(it - weatherNames_.begin());
}

const float* Timecycle::keyframe(uint32_t w, int region, int sample) const {
    return &keyframes_[((w * 2 + region) * samples_.size() + sample) * kKfFloats];
}

const std::string& Timecycle::cloudSettings(std::string_view weather) const {
    std::string up(weather);
    std::transform(up.begin(), up.end(), up.begin(), [](unsigned char ch) { return std::toupper(ch); });
    auto it = cloudSettings_.find(up);
    if (it == cloudSettings_.end()) fatal("weather.xml has no weather type " + up);
    return it->second;
}

// Section 3: fn_cf60f0 (time pair), fn_cf4910 / fn_cf4a00 (weather), fn_cf4870 (region)
Timecycle::TimePair Timecycle::timePair(const Conditions& c) const {
    int n = static_cast<int>(samples_.size());
    float t = ((static_cast<float>(c.second) / 3600.0f) + static_cast<float>(c.hour)) + (static_cast<float>(c.minute) / 60.0f);
    t = std::min(t, 23.999f);
    std::vector<float> a{samples_[n - 1].first + -24.0f}, dur{samples_[n - 1].second};
    for (const auto& [h, d] : samples_) a.push_back(h), dur.push_back(d);
    a.push_back(samples_[0].first + 24.0f), dur.push_back(samples_[0].second);
    int j = n + 1;
    while (t < a[j]) j--;
    float start = a[j] + dur[j];
    return {j == 0 ? n - 1 : j - 1, j == n ? 0 : j, clamp01((t - start) / (a[j + 1] - start))};
}

std::vector<float> Timecycle::blend(const Conditions& c) const {
    auto [sa, sb, tt] = timePair(c);

    uint32_t w1 = weather(c.weather), w2 = weather(c.nextWeather.empty() ? c.weather : c.nextWeather);
    auto region = [&](int r) {
        std::vector<float> out(kKfFloats);
        const float *k1a = keyframe(w1, r, sa), *k1b = keyframe(w1, r, sb), *k2a = keyframe(w2, r, sa), *k2b = keyframe(w2, r, sb);
        for (int i = 0; i < kKfFloats; i++)
            out[i] = w1 == w2 ? lerp(k1a[i], k1b[i], tt) : lerp(lerp(k1a[i], k2a[i], c.weatherBlend), lerp(k1b[i], k2b[i], c.weatherBlend), tt);
        return out;
    };
    std::vector<float> out;
    if (c.region == 1.0f) {
        out = region(1);
    } else {
        out = region(0);
        if (c.region > 0.0f) {
            std::vector<float> r1 = region(1);
            for (int i = 0; i < kKfFloats; i++) out[i] = lerp(out[i], r1[i], c.region);
        }
    }
    out.resize(names_.size());
    return out;
}

const Timecycle::Mod& Timecycle::mod(std::string_view name) const {
    auto it = modByName_.find(std::string(name));
    if (it == modByName_.end()) fatal("unknown timecycle modifier " + std::string(name));
    return mods_[it->second];
}

// fn_cf88c0
void Timecycle::applyMod(std::vector<float>& kf, const Mod& m, float st) const {
    if (!(st > 0.0f)) return;
    float inv = 1.0f - st;
    for (const auto& e : m.values) {
        uint32_t i = var(tc_.str(e.var));
        float x = kf[i], v1 = e.v1, v2 = e.v2;
        switch (blendType_[i]) {
            case 1: kf[i] = x * inv + v1 * st; break;
            case 2: {
                float w = v2 * st;
                kf[i] = (1.0f - w) * x + w * v1;
                break;
            }
            case 3:
                if (x < v1) kf[i] = inv * x + v1 * st;
                if (x > v2) kf[i] = x * inv + v2 * st;
                break;
            case 4: kf[i] = std::max(x * inv, v1 * st); break;
            default: break;
        }
    }
}

// Section 5: fn_1c2b4a0
SunMoon Timecycle::sunMoon(const std::vector<float>& kf, const Conditions& c) const {
    auto txt = [&](const char* k) {
        auto it = timeXml_.find(std::string("time.xml:") + k);
        if (it == timeXml_.end()) fatal(std::string("time.xml has no ") + k);
        return static_cast<float>(std::stod(it->second));
    };
    float sunRoll = txt("/suninfo[0]@sun_roll") * kDeg2Rad, sunYaw = txt("/suninfo[0]@sun_yaw") * kDeg2Rad;
    float moonRoll = txt("/mooninfo[0]@moon_roll") * kDeg2Rad;
    float wobFreq = txt("/mooninfo[0]@moon_wobble_freq"), wobAmp = txt("/mooninfo[0]@moon_wobble_amp"), wobOff = txt("/mooninfo[0]@moon_wobble_offset");
    float moonDim = visual("misc.MoonDimMult");
    float h = static_cast<float>(c.hour), m = static_cast<float>(c.minute), s = static_cast<float>(c.second);
    float t = ((((s / 3600.0f) + h) + (m / 60.0f)) / 24.0f) * 24.0f;
    double days = static_cast<double>((((s / 3600.0f) + (m / 60.0f)) + h) / 24.0f) + c.daysSince2000;

    float alpha;
    if (t < 6.0f) alpha = (t / 6.0f) * kHalfPi;
    else if (t < 20.0f) alpha = ((t + -6.0f) / 14.0f) * kPi + kHalfPi;
    else alpha = ((t + -20.0f) * 0.25f) * kHalfPi + kThreeHalfPi;
    V3 axisS{0.0f, cosF(sunRoll), sinF(sunRoll)};
    float moonAx = moonRoll + sunRoll;
    V3 axisM{0.0f, cosF(moonAx), sinF(moonAx)};

    float theta = static_cast<float>((std::fmod(days, 55.0) + -27.0) / 27.0) * kPi + alpha;
    float ct = cosF(theta);
    V3 moon0{sinF(theta) - ct * axisM[0], 0.0f - ct * axisM[1], 0.0f - ct * axisM[2]};
    float f27 = static_cast<float>(std::fmod(days, 27.0));
    float wob = sinF(((f27 + f27) * kPi) * wobFreq) * wobAmp + wobOff;
    V3 cross{0.0f, -axisM[2], axisM[1]};
    V3 moon = norm3({wob * cross[0] + moon0[0], wob * cross[1] + moon0[1], wob * cross[2] + moon0[2]});

    float ca = cosF(alpha);
    V3 sun = norm3({sinF(alpha) - ca * axisS[0], 0.0f - ca * axisS[1], 0.0f - ca * axisS[2]});
    float cy = cosF(sunYaw), sy = sinF(sunYaw);
    V3 sunRot{cy * sun[0] + (-sy * sun[1]), cy * sun[1] + sy * sun[0], sun[2]};

    float override_ = kf[var("light_direction_override")];
    float ovSun = kf[var("light_direction_override_overrides_sun")] * override_;
    V3 sunOv{kf[var("sun_direction_x")], kf[var("sun_direction_y")], kf[var("sun_direction_z")]};
    V3 moonOv{kf[var("moon_direction_x")], kf[var("moon_direction_y")], kf[var("moon_direction_z")]};
    SunMoon r{};
    r.days = days;
    r.sunDir = norm3(lerp3(sunRot, sunOv, ovSun));
    r.moonDir = norm3(lerp3(moon, moonOv, ovSun));

    float sunW, moonW;
    if (t > 20.0f) {
        float x = (t + -21.5f) * 4.0f;
        sunW = x < 0.0f ? 1.0f : 1.0f - std::min(1.0f, x);
        moonW = clamp01(((t + -21.5f) + -0.25f) * 4.0f);
    } else if (t < 6.0f) {
        float x = (t + -4.5f) * 4.0f;
        sunW = clamp01(((t + -4.5f) + -0.25f) * 4.0f);
        moonW = x < 0.0f ? 1.0f : 1.0f - std::min(1.0f, x);
    } else {
        sunW = 1.0f, moonW = 0.0f;
    }
    moonW = clamp01(r.moonDir[2] / 0.1f) * moonW;

    V3 light{0.0f, 0.0f, 0.0f};
    float total = sunW * 100.0f + moonW;
    if (total > 1.1920929e-07f) {
        float ws = (sunW * 100.0f) / total, wm = moonW / total;
        V3 base, over;
        for (int i = 0; i < 3; i++) base[i] = moon[i] * wm + sunRot[i] * ws, over[i] = moonOv[i] * wm + sunOv[i] * ws;
        light = norm3(lerp3(base, over, override_));
    }
    float inten = std::max(sunW, moonW);
    float phase = f27 / 26.0f;
    float tri = std::abs(phase + -0.5f) + std::abs(phase + -0.5f);
    inten = (((moonDim * inten) - inten) * tri) * moonW + inten;
    light[2] = std::max(c.lowSun ? 0.03f : 0.33f, light[2]);
    r.lightDir = norm3(light);
    r.lightIntensity = inten, r.sunWeight = sunW, r.moonWeight = moonW;
    return r;
}

// fn_c59ab0 adds each ymap box through fn_cf72c0: percentage * 0.01 (+0x24), 1 / range or 1 for range 0 (+0x2c), the
// start hour (+0x30), end hour + 1 mod 24 or the start hour when they are equal (+0x34); boxes of StreetLighting,
// StreetLightingtraffic and StreetLightingJunction (0xa502c509, 0x77f1bf19, 0x2d909e01) and of unknown modifiers are
// not added. fn_cf5db0 weighs a box by its distance to the camera and the clock; each modifier keeps its largest weight.
std::vector<float> Timecycle::boxWeights(std::span<const fmt::TcModBox> boxes, float x, float y, float z, const Conditions& c) const {
    std::vector<float> w(mods_.size(), 0.0f);
    const float p[3] = {x, y, z};
    int next = (c.hour + 1) % 24;
    float frac = static_cast<float>(c.minute * 60 + c.second) / 3600.0f;
    for (const auto& b : boxes) {
        if (b.hash == 0xa502c509u || b.hash == 0x77f1bf19u || b.hash == 0x2d909e01u) continue;
        auto it = modByHash_.find(b.hash);
        if (it == modByHash_.end()) continue;
        int s = static_cast<int>(b.startHour), e = b.endHour == b.startHour ? s : static_cast<int>((b.endHour + 1) % 24);
        float t = s == e          ? 1.0f
                  : next == s     ? frac
                  : e == c.hour   ? 1.0f - frac
                  : s < e         ? (s <= c.hour && c.hour <= e ? 1.0f : 0.0f)
                                  : (s <= c.hour || e > c.hour ? 1.0f : 0.0f);
        float d[3];
        for (int i = 0; i < 3; i++) d[i] = std::max(0.0f, std::fabs(p[i] - (b.min[i] + b.max[i]) * 0.5f) + (b.max[i] - b.min[i]) * -0.5f);
        float invRange = b.range == 0.0f ? 1.0f : 1.0f / b.range;
        float v = (1.0f - std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) * invRange) * t * (b.percentage * 0.01f);
        if (v > 0.0f) w[it->second] = std::max(w[it->second], v);
    }
    return w;
}

// Section 4: fn_1c25a80 in order (no interior, cutscene or script modifiers), then fn_1c28fd0
TimecycleFrame Timecycle::update(const Conditions& c) const {
    TimecycleFrame f;
    f.kf = blend(c);
    // step 1, world box modifiers in modifier order, skipping those with userFlags & 3 (0x1c2609b..0x1c260d0)
    for (size_t i = 0; i < c.boxWeights.size(); i++)
        if (!(mods_[i].userFlags & 3)) applyMod(f.kf, mods_[i], c.boxWeights[i]);
    f.sm = sunMoon(f.kf, c);
    TimePair tp = timePair(c);
    float h0 = samples_[tp.a].first, h1 = tp.a != 0 && tp.b == 0 ? 24.0f : samples_[tp.b].first;
    f.cloudTime = h0 + (h1 - h0) * tp.t;
    applyMod(f.kf, mod("nextgen"), visual("misc.NextGenModifier"));
    auto& kf = f.kf;
    auto K = [&](const char* n) -> float& { return kf[var(n)]; };
    float hs = visual("misc.Multiplier.heightStart"), he = visual("misc.Multiplier.heightEnd");
    float hf = clamp01((c.camZ - hs) * (1.0f / (he - hs)));
    K("fog_near_col_a") = (((visual("misc.Multiplier.nearFogMultiplier") + -1.0f) * hf) + 1.0f) * K("fog_near_col_a");
    K("far_clip") = (((visual("misc.Multiplier.farClipMultiplier") + -1.0f) * hf) + 1.0f) * K("far_clip");
    float dof = visual("misc.DOFBlurMultiplier.HD");
    K("dof_blur_mid") = (dof * K("dof_blur_mid")) * visual("misc.CrossPMultiplier.MidBlur");
    K("dof_blur_far") = (dof * K("dof_blur_far")) * visual("misc.CrossPMultiplier.Farblur");
    K("light_ped_rim_mult") = visual("misc.CrossPMultiplier.RimLight") * K("light_ped_rim_mult");
    K("sky_hdr") = visual("misc.CrossPMultiplier.SkyMultiplier") * K("sky_hdr");
    K("postfx_desaturation") = visual("misc.CrossPMultiplier.Desaturation") * K("postfx_desaturation");
    return f;
}

float urbanWeight(float x, float y, float z) {
    static constexpr float kBoxes[5][6] = {
        {-1747.18f, -3506.0f, 0.0f, 1264.28f, 619.43f, 500.0f},      {-2517.75f, -3347.34f, 0.0f, -1713.27f, -133.549f, 271.342f},
        {-2017.02f, -282.304f, 0.0f, 417.0f, 1085.0f, 271.342f},     {1254.0f, -2489.4f, 0.0f, 1444.0f, -197.25f, 267.59f},
        {1254.0f, -196.606f, 0.0f, 1756.21f, 112.971f, 267.59f},
    };
    const float p[3] = {x, y, z};
    float w = 0.0f;
    for (const auto& b : kBoxes) {
        float d[3];
        for (int i = 0; i < 3; i++)
            d[i] = std::max(0.0f, std::fabs(p[i] - (b[i] + b[i + 3]) * 0.5f) + (b[i + 3] - b[i]) * -0.5f);
        w = std::max(w, 1.0f - std::sqrt(d[2] * d[2] + d[1] * d[1] + d[0] * d[0]) * (1.0f / 750.0f));
    }
    return w;
}

LightingConstants lightingConstants(const Timecycle& tc, const TimecycleFrame& f, const Conditions& c) {
    auto k = [&](const std::string& n) { return f.kf[tc.var(n)]; };
    auto rgb = [&](const std::string& p, float s, float w) { return Vec4f{s * k(p + "_r"), s * k(p + "_g"), s * k(p + "_b"), w}; };
    const SunMoon& sm = f.sm;
    LightingConstants L{};

    // section 6: fn_3f3510, fn_3fd790, fn_3fe660, fn_3820e0
    V3 v = sm.lightDir;
    float I = sm.lightIntensity;
    float natUp = k("light_natural_amb_up_intensity") * k("light_natural_amb_up_intensity_mult");
    float wrap = k("light_amb_down_wrap"), bounce = k("light_directional_amb_bounce_enabled");
    V3 d{v[0], v[1], v[2] + ((-2.0f * v[2]) * bounce)};
    V3 col{k("light_dir_col_r"), k("light_dir_col_g"), k("light_dir_col_b")};
    float dirI = k("light_dir_mult") * I;
    if (dirI < 1e-6f || (col[0] < 1e-6f && col[1] < 1e-6f && col[2] < 1e-6f)) dirI = 0.0f;
    float ambI = (k("light_directional_amb_intensity") * k("light_directional_amb_intensity_mult")) * I;
    L.gDirectionalLight = {-v[0], -v[1], -v[2], k("reflection_tweak_directional")};
    L.gDirectionalColour = {col[0] * dirI, col[1] * dirI, col[2] * dirI, 0.0f};
    L.gLightNaturalAmbient0 = rgb("light_natural_amb_down_col", k("light_natural_amb_down_intensity"), wrap);
    L.gLightNaturalAmbient1 = rgb("light_natural_amb_up_col", natUp, 1.0f / (1.0f + wrap));
    L.gLightArtificialIntAmbient0 = rgb("light_artificial_int_down_col", k("light_artificial_int_down_intensity"), k("light_natural_push"));
    L.gLightArtificialIntAmbient1 = rgb("light_artificial_int_up_col", k("light_artificial_int_up_intensity"), d[0]);
    L.gLightArtificialExtAmbient0 = rgb("light_artificial_ext_down_col", k("light_artificial_ext_down_intensity"), d[1]);
    L.gLightArtificialExtAmbient1 = rgb("light_artificial_ext_up_col", k("light_artificial_ext_up_intensity"), d[2]);
    L.gDirectionalAmbientColour = rgb("light_directional_amb_col", ambI, k("light_ambient_bake_ramp"));

    // section 7
    L.globalScalars2 = {0.0f, 0.0f, 0.0f, k("light_ped_rim_mult")};
    L.globalScalars3 = {1.0f, 1.0f, 1.0f, 1.0f};
    L.gGlobalFogIntensity = k("fogray_intensity");
    float ao = k("light_amb_occ_mult");
    L.gAmbientOcclusionEffect = {ao, ao * k("light_amb_occ_mult_ped"), k("light_amb_occ_mult_veh") * ao, k("light_amb_occ_mult_prop")};

    // section 8: fn_1c29910, fn_c05d90, fn_c06200. globalFogParams[0].zw (projection depth of fog_start, thread
    // flag) are not determined; the fog shader port does not read them.
    float fogStart = k("fog_start"), fogEnd = std::max(k("far_clip"), fogStart);
    float falloff = k("fog_falloff") / 1000.0f;
    float H = expF(std::min((c.camZ - k("fog_base_height")) * -falloff, 20.0f));
    float hazeD = k("fog_haze_density") / 10000.0f, hazeA = k("fog_haze_alpha");
    L.globalFogParams[0] = {fogStart, fogEnd, 0.0f, 0.0f};
    L.globalFogParams[1] = {-hazeD, hazeA, k("fog_horizon_tint_scale") / fogEnd, -std::min(1.0f, (k("fog_density") / 10000.0f) * H)};
    L.globalFogParams[2] = {k("fog_haze_start"), k("fog_alpha"), falloff, clamp01(1.0f - expF(hazeD * fogEnd)) * hazeA};
    L.globalFogParams[3] = {sm.sunDir[0], sm.sunDir[1], sm.sunDir[2], k("fog_sun_lighting_calc_pow")};
    L.globalFogParams[4] = {sm.moonDir[0], sm.moonDir[1], sm.moonDir[2], k("fog_moon_lighting_calc_pow")};
    float hdr = k("fog_hdr");
    auto c3 = [&](const std::string& p, float s) { return V3{k(p + "_r") * s, k(p + "_g") * s, k(p + "_b") * s}; };
    V3 cSun = c3("fog_col", hdr), cMoon = c3("fog_moon_col", hdr), cEast = c3("fog_east_col", hdr), cNear = c3("fog_near_col", hdr);
    V3 haze = c3("fog_haze_col", 1.0f * k("fog_haze_hdr"));
    float p = static_cast<float>(std::pow(static_cast<double>(clamp01(H)), static_cast<double>(0.3f)));
    V3 e2 = lerp3(cEast, cNear, p), s2 = lerp3(e2, cSun, std::max(sm.moonWeight, sm.sunWeight));
    L.globalFogColor = {s2[0], s2[1], s2[2], haze[0]};
    L.globalFogColorE = {e2[0], e2[1], e2[2], haze[1]};
    L.globalFogColorN = {cNear[0], cNear[1], cNear[2], haze[2]};
    L.globalFogColorMoon = {cMoon[0], cMoon[1], cMoon[2], 0.0f};
    L.fogHeightFactor = H;

    // section 9: fn_2e06b0 tonemap source selection, fn_2c5b60
    auto tcSet = [&](const std::string& sfx, Vec4f& p0, Vec4f& p1) {
        auto g = [&](char ch) { return k(std::string("postfx_tonemap_filmic_") + ch + sfx); };
        p0 = {g('a'), g('b'), g('c'), g('d')}, p1 = {g('e'), g('f'), g('w'), 0.0f};
        return k(std::string("postfx_tonemap_filmic_exposure_") + (sfx.empty() ? "dark" : "bright"));
    };
    auto visSet = [&](const std::string& which, Vec4f& p0, Vec4f& p1) {
        auto g = [&](char ch) { return tc.visual("Tonemapping." + which + ".filmic." + ch); };
        p0 = {g('A'), g('B'), g('C'), g('D')}, p1 = {g('E'), g('F'), g('W'), 0.0f};
        return tc.visual("Tonemapping." + which + ".filmic.exposure");
    };
    float od = k("postfx_tonemap_filmic_override_dark"), ob = k("postfx_tonemap_filmic_override_bright");
    float ed = visSet("dark", L.DarkTonemapParams0, L.DarkTonemapParams1);
    float eb = visSet("bright", L.BrightTonemapParams0, L.BrightTonemapParams1);
    if (od > 0.0f || ob > 0.0f) {
        if (ob <= 0.0f && od > 0.0f) eb = tcSet("", L.BrightTonemapParams0, L.BrightTonemapParams1);
        ed = tcSet("", L.DarkTonemapParams0, L.DarkTonemapParams1);
        if (od > 0.0f && ob > 0.0f) eb = tcSet("_bright", L.BrightTonemapParams0, L.BrightTonemapParams1);
    }
    float delta = ed == eb ? 1.0f : ed - eb;
    L.TonemapParams = {1.0f / delta, -eb / delta, 0.0f, 0.0f};

    // section 10: fn_1c2cd60 (frame -> sky table), fn_b73f70 (zenithConstants, sunConstants), fn_b75d00 / fn_b78570
    // (upload, colours as intensity * c * c)
    auto sq = [&](const std::string& p, float inten, float w) {
        auto e = [&](const char* ch) { return (inten * k(p + ch)) * k(p + ch); };
        return Vec4f{e("_r"), e("_g"), e("_b"), w};
    };
    L.azimuthEastColor = sq("sky_azimuth_east_col", k("sky_azimuth_east_col_inten"), 0.0f);
    L.azimuthWestColor = sq("sky_azimuth_west_col", k("sky_azimuth_west_col_inten"), 0.0f);
    L.azimuthTransitionColor = sq("sky_azimuth_transition_col", k("sky_azimuth_transition_col_inten"), k("sky_azimuth_transition_position"));
    L.zenithColor = sq("sky_zenith_col", k("sky_zenith_col_inten"), 0.0f);
    L.zenithTransitionColor = sq("sky_zenith_transition_col", k("sky_zenith_transition_col_inten"), 0.0f);
    L.zenithConstants = {k("sky_zenith_transition_position"), k("sky_zenith_transition_east_blend"), k("sky_zenith_transition_west_blend"),
                         1.0f - k("sky_zenith_blend_start")};
    L.hdrIntensity = k("sky_hdr");
    float sunHdr = k("sky_sun_hdr");
    auto sunSq = [&](const char* ch) { return (k(std::string("sky_sun_col") + ch) * k(std::string("sky_sun_col") + ch)) * sunHdr; };
    L.sunColorHdr = {sunSq("_r"), sunSq("_g"), sunSq("_b"), 0.0f};
    auto discSq = [&](const char* ch) { return (k(std::string("sky_sun_disc_col") + ch) * k(std::string("sky_sun_disc_col") + ch)) * sunHdr; };
    L.sunDiscColorHdr = {discSq("_r"), discSq("_g"), discSq("_b"), 0.0f};
    L.moonIntensity = k("sky_moon_iten");
    float g = -0.49f - k("sky_sun_miephase") * 0.5f, g2 = g * g;
    L.sunConstants = {g + g, g2 + 1.0f, (((1.0f - g2) / (g2 + 2.0f)) * 1.5f) * (k("sky_sun_miescatter") / 1000.0f), k("sky_sun_mie_intensity_mult")};

    // Clouds: fn_1c2cd60 and fn_1c2d2c0 copy colours as (r, g, b, r), fn_b73f70 derives the cloud terms, fn_b75d00 uploads
    // cloudMidColour, sunColor and moonColor squared (fn_b78370) and the rest as stored (s = 1 in the main pass).
    auto rgbr = [&](const std::string& p) { return Vec4f{k(p + "_r"), k(p + "_g"), k(p + "_b"), k(p + "_r")}; };
    auto sq4 = [](Vec4f v) { return Vec4f{v[0] * v[0], v[1] * v[1], v[2] * v[2], v[3] * v[3]}; };
    Vec4f base = sq4(rgbr("sky_cloud_base_col")), shadow = sq4(rgbr("sky_cloud_shadow_col"));
    L.cloudMidColour = sq4(rgbr("sky_cloud_mid_col"));
    float shadowStrength = k("sky_cloud_shadow_strength"), cloudHdr = k("sky_cloud_hdr");
    Vec4f small = rgbr("sky_small_cloud_col");
    for (int i = 0; i < 4; i++) {
        L.cloudShadowMinusBaseColourTimesShadowStrength[i] = (shadow[i] - base[i]) * shadowStrength;
        L.cloudBaseMinusMidColour[i] = base[i] - L.cloudMidColour[i];
        L.smallCloudColorHdr[i] = cloudHdr * small[i];
    }
    L.sunColor = sq4(rgbr("sky_sun_col"));
    L.moonColor = sq4(rgbr("sky_moon_col"));
    L.cloudDetailConstants = {k("sky_cloud_edge_strength"), tc.visual("cloudgen.edge.detail.scale"), k("sky_cloud_overall_strength"),
                              tc.visual("cloudgen.overlay.detail.scale")};
    L.cloudConstants1 = {k("sky_cloud_base_strength"), k("sky_cloud_density_mult"), k("sky_cloud_density_bias"), k("sky_cloud_fadeout")};
    L.cloudConstants2 = {shadowStrength, k("sky_cloud_offset"), k("sky_cloud_overall_color"), cloudHdr};
    L.cloudConstants3 = {k("sky_cloud_dither_strength") * 0.0009765625f, 0.0f, 0.0f, 0.0f};
    L.smallCloudConstants = {k("sky_small_cloud_detail_scale"), k("sky_small_cloud_detail_strength"), k("sky_small_cloud_density_mult"),
                             k("sky_small_cloud_density_bias")};
    L.effectsConstants = {k("sky_sun_influence_radius"), k("sky_sun_scatter_inten"), k("sky_moon_influence_radius"), k("sky_moon_scatter_inten")};
    L.noiseParams0 = {k("sky_cloud_gen_frequency"), k("sky_cloud_gen_scale"), k("sky_cloud_gen_threshold"), k("sky_cloud_gen_softness")};
    L.noiseParams1 = {k("sky_cloud_gen_density_offset"), c.noisePhase[0], c.noisePhase[1], 0.0f};
    // speedConstants = fmod(t * cloud.speed.{small, overall, edge} / 11 + 0.5, 1); lunarCycle from the phase
    // p = fmod(t, 27) / 26 (the frame's override at +0x724 is negative), a = 5.6 p - 2.9: (-sin a, cos a, 0, sin a)
    float t = static_cast<float>(f.sm.days);
    auto speed = [&](const char* key) { return std::fmod((tc.visual(key) * t) / 11.0f + 0.5f, 1.0f); };
    L.speedConstants = {speed("cloud.speed.small"), speed("cloud.speed.overall"), speed("cloud.speed.edge"), speed("cloud.speed.small")};
    float a = (std::fmod(t, 27.0f) / 26.0f) * 5.6000004f + -2.9f;
    L.lunarCycle = {-std::sin(a), std::cos(a), 0.0f, std::sin(a)};

    // Not traced (section 11); values chosen here are inferred:
    // globalScalars: alpha, artificial ambient, natural ambient and emissive scales, 1 = unscaled.
    L.globalScalars = {1.0f, 1.0f, 1.0f, 1.0f};
    // globalScalars2.y: night emissive switch, from the vehicle light times in visualsettings.
    float hour = static_cast<float>(c.hour) + static_cast<float>(c.minute) / 60.0f;
    L.globalScalars2[1] = (hour < tc.visual("vehicle.lights.sunrise") || hour > tc.visual("vehicle.lights.sunset")) ? 1.0f : 0.0f;
    // ExposureParams: visualsettings Exposure.curve (scale, power, offset) plus the timecycle exposure offset and range.
    L.ExposureParams0 = {tc.visual("Exposure.curve.scale"), tc.visual("Exposure.curve.power"), tc.visual("Exposure.curve.offset"), k("postfx_exposure")};
    L.ExposureParams1 = {k("postfx_exposure_min"), k("postfx_exposure_max"), 0.0f, 0.0f};
    // postfx colour terms straight from the timecycle. fn_2ebd10 @0x2f4956 builds VignettingParams from vars 112..114
    // (.w is unused by the composite).
    float vr = k("postfx_vignetting_radius");
    L.VignettingParams = {1.0f - k("postfx_vignetting_intensity"), vr, (vr - 1.0f) * k("postfx_vignetting_contrast") + 1.0f, 0.0f};
    L.VignettingColor = rgb("postfx_vignetting_col", 1.0f, 0.0f);
    L.ColorCorrectHighLum = rgb("postfx_correct_col", 1.0f, k("postfx_correct_cutoff"));
    L.ColorShiftLowLum = rgb("postfx_shift_col", 1.0f, k("postfx_shift_cutoff"));
    // fn_2e06b0 @0x2e2616 writes 1 / [.data 0x2884d84] (2.36) to postfx block +0x94, uploaded as Gamma (live 0.42373).
    L.DesaturateGamma = {k("postfx_desaturation"), 1.0f / 2.36f, 0.0f, 0.0f};
    // fn_3fc2c0 uploads gDynamicBakesAndWetness.z = clamp(CWeather wetness, 0, 1) (0 in interiors); .xy, the dynamic
    // bake range the ped programs read, are not traced.
    L.gDynamicBakesAndWetness = {0.0f, 0.0f, std::clamp(c.wetness, 0.0f, 1.0f), 0.0f};
    // fn_2e06b0 copies timecycle vars 197..200 (frame 0x14481bff4) to the postfx block +0x3c0, uploaded as DistortionParams.
    L.DistortionParams = {k("lens_dist_coeff"), k("lens_dist_cube_coeff"), k("chrom_aberration_coeff"), k("chrom_aberration_coeff2")};
    // fn_2ebd10 @0x2f396f: (exposure min, 1 / (|max - min| + 1e-6), postfx block +0x3f4, +0x3f8); fn_2e06b0 @0x2e2821
    // fills +0x3f0..+0x3f8 from vars 201..203 (frame 0x14481c004). Params2.w = +0x3f0.
    float emin = k("postfx_exposure_min"), emax = k("postfx_exposure_max");
    L.LensArtefactsParams0 = {emin, 1.0f / (std::fabs(emax - emin) + 1e-6f), k("lens_artefacts_min_exp_intensity"),
                              k("lens_artefacts_max_exp_intensity")};
    L.LensArtefactsParams2 = {0.0f, 0.0f, 0.0f, k("lens_artefacts_intensity")};
    // fn_2e7100 uploads globalFogRayParam = (postfx block +8, 0, +4, 0); +8 is fogray_intensity (live 0.914 at 08:00,
    // 0.948 at 13:00), +4 read 1. globalFogRayFadeParam = (+0x14, 1 / (+0x18 - +0x14), 1/300, -8/3): +0x14 and +0x18
    // are not traced; the values are the live ones, the same in every peeked shot (gta_postfx_peek recordings 10-02).
    L.globalFogRayParam = {k("fogray_intensity"), 0.0f, 1.0f, 0.0f};
    L.globalFogRayFadeParam = {1988.5255f, 2.7340709e-05f, 1.0f / 300.0f, -8.0f / 3.0f};
    // fn_2c8530: (x, z) maps the bright pass threshold +- width / 2 to 0..1; y is the composite's bloom intensity
    float thresh = k("postfx_bright_pass_thresh"), width = k("postfx_bright_pass_thresh_width");
    L.BloomParams = {thresh, k("postfx_intensity_bloom"), 1.0f, 0.0f};
    if (width > 0.0f) {
        float h = width * 0.5f;
        L.BloomParams[0] = std::max(0.0f, thresh - h);
        L.BloomParams[2] = 1.0f / (std::max(0.0f, h + thresh) - L.BloomParams[0]);
    }
    return L;
}

}  // namespace tse
