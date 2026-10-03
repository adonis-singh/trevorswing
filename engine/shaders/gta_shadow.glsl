const vec2 kPoisson[16] = vec2[](vec2(-0.2472118, 0.9385423), vec2(-0.5709225, 0.5764017), vec2(-0.0222682, 0.5123936),
                                 vec2(0.3676782, 0.7242927), vec2(-0.0520498, 0.0231353), vec2(-0.6927009, 0.0986332),
                                 vec2(0.3896762, 0.0689387), vec2(-0.0206472, -0.3908131), vec2(-0.3425082, -0.6995225),
                                 vec2(0.5419917, -0.3203120), vec2(0.2423947, -0.7123652), vec2(0.7647126, 0.5946360),
                                 vec2(0.9243130, -0.0516505), vec2(-0.5339736, -0.3256410), vec2(0.6769441, -0.7107530),
                                 vec2(-0.9593949, -0.2530973));

// GTA's existing CSM_ST_CLOUDS resolve, shared by the world and native hero receivers.
// Known shader gaps remain documented in shadow_resolve.frag; this bridge adds no different shadow model.
float gtaSunShadow(vec3 wp, float viewZ, mat4 shadowMat[4], vec4 shadowParams,
                   vec4 cloudParams, vec4 fogParams, texture2D atlasTexture, samplerShadow atlasSampler, texture2D cloudTexture, sampler cloudSampler) {
    float margin = 0.5 - shadowParams.x * 0.75;  // in half-extent units, as the game's 0.5 - gCSMResolution.z * 0.75
    int c = 3;
    vec3 sp;
    for (int i = 0; i < 4; i++) {
        sp = (shadowMat[i] * vec4(wp, 1)).xyz;
        if (max(abs(sp.x), abs(sp.y)) * 0.5 < margin) {
            c = i;
            break;
        }
    }
    sp = (shadowMat[c] * vec4(wp, 1)).xyz;
    vec2 base = vec2(sp.x * 0.5 + 0.5, (sp.y * 0.5 + 0.5 + float(c)) * 0.25);
    vec2 r = shadowParams.y * shadowParams.x * vec2(1.0, 0.25);
    float sum = 0.0;
    for (int i = 0; i < 16; i++) sum += texture(sampler2DShadow(atlasTexture,atlasSampler), vec3(base + kPoisson[i] * r, sp.z));

    vec3 last = (shadowMat[3] * vec4(wp, 1)).xyz;
    float edge = clamp(max(abs(last.x), abs(last.y)) * 0.5 * 15.0 - 6.3, 0.0, 1.0);
    float dist = clamp((viewZ - shadowParams.z) / (shadowParams.w - shadowParams.z), 0.0, 1.0);
    float fade = edge * dist;
    float s = fade + sum * 0.0625;

    float cloud = texture(sampler2D(cloudTexture,cloudSampler), vec2(wp.x * (1.0 / 3500.0) - cloudParams.w,
                                                                                    wp.y * (1.0 / 3500.0))).y;
    float t = clamp((cloud - cloudParams.x) / (cloudParams.y - cloudParams.x), 0.0, 1.0);
    float st = t * t * (3.0 - 2.0 * t);
    float clouds = exp2(log2((1.0 - st) * cloudParams.z + st) * 2.2);
    float height = 1.0 - fogParams.z * sqrt(clamp(fogParams.x * wp.z + fogParams.y, 0.0, 1.0));
    return clamp(s * s, 0.0, 1.0) * height * clouds;
}
