// Fog colour (xyz) and alpha (w) of the sky shaders (as fog.frag) at the offset v from the camera.
vec4 skyFog(vec3 v) {
    float dist = sqrt(dot(v, v));
    float d = max(0.0, dist - G.globalFogParams[0].x);
    float h = (d / dist) * v.z;
    float hk = G.globalFogParams[2].z * h;
    vec3 dir = v * inversesqrt(dot(v, v));
    float moonT = exp2(log2(clamp(dot(dir, G.globalFogParams[4].xyz), 0.0, 1.0)) * G.globalFogParams[4].w);
    float sunT = exp2(log2(clamp(dot(dir, G.globalFogParams[3].xyz), 0.0, 1.0)) * G.globalFogParams[3].w);
    float farT = 1.0 - exp2((d * -1.442695) * G.globalFogParams[1].z);
    vec3 east = mix(G.globalFogColorE.xyz, G.globalFogColorMoon.xyz, moonT);
    return vec4(((east - G.globalFogColorN.xyz) + (G.globalFogColor.xyz - east) * sunT) * farT + G.globalFogColorN.xyz,
                clamp(G.globalFogParams[2].y *
                      (1.0 - clamp(exp2(min(1.0, ((abs(h) > 0.01 ? (1.0 - exp2(hk * -1.442695)) / hk : 1.0) * d) * G.globalFogParams[1].w) * 1.442695), 0.0, 1.0)),
                      0.0, 1.0));
}

// Fog colour (xyz, haze mixed in) and alpha (w) of PS_DepthEffects (fog.frag, before the fog rays) and
// cs_directional_cube over a surface at the offset v from the camera.
vec4 surfaceFog(vec3 v) {
    float dist = length(v);
    float d = max(0.0, dist - G.globalFogParams[0].x);
    float h = (d / dist) * v.z;
    float hk = G.globalFogParams[2].z * h;
    float heightFog = G.globalFogParams[2].y *
                      (1.0 - clamp(exp2(min(1.0, ((abs(h) > 0.01 ? (1.0 - exp2(hk * -1.442695)) / hk : 1.0) * d) * G.globalFogParams[1].w) * 1.442695), 0.0, 1.0));
    vec3 dir = normalize(v);
    float moonT = exp2(log2(clamp(dot(dir, G.globalFogParams[4].xyz), 0.0, 1.0)) * G.globalFogParams[4].w);
    float sunT = exp2(log2(clamp(dot(dir, G.globalFogParams[3].xyz), 0.0, 1.0)) * G.globalFogParams[3].w);
    float hazeK = G.globalFogParams[1].y * (1.0 - heightFog);
    float farT = 1.0 - exp2((d * -1.442695) * G.globalFogParams[1].z);
    vec3 east = mix(G.globalFogColorE.xyz, G.globalFogColorMoon.xyz, moonT);
    vec3 col = (east - G.globalFogColorN.xyz + (G.globalFogColor.xyz - east) * sunT) * farT + G.globalFogColorN.xyz;
    vec3 haze = vec3(G.globalFogColor.w, G.globalFogColorE.w, G.globalFogColorN.w);
    return vec4(mix(col, haze, hazeK),
                clamp((1.0 - exp2((G.globalFogParams[1].x * 1.442695) * max(0.0, d - G.globalFogParams[2].x))) * hazeK + heightFog, 0.0, 1.0));
}
