// Cloud layers over a clear sky. Shared by the bake (reflections, ambient, haze) and the
// visible sky, which evaluates them per pixel so long lenses stay sharp.
uniform vec4 uClouds;       // cover high, cover low, seed, haze
float cfbm(vec2 p, int oct) {
    float s = 0.0, a = 0.5;
    for (int i = 0; i < oct; i++) { s += a * textureLod(tNoise, p, 0.0).r; p = p * 2.13 + 0.37; a *= 0.5; }
    return s;
}
vec3 clouds(vec3 c, vec3 u, vec3 amb, int oct) {
    vec3 S = uSunCol.rgb; float mu = max(dot(u, uSun.xyz), 0.0);
    // High broken layer
    vec2 q = u.xz / (u.y + 0.06) * 0.055 + uClouds.z;
    q += 0.004 * textureLod(tNoise, q * 3.0, 0.0).ba;
    float n = cfbm(q, oct), lit = cfbm(q + uSun.xz * 0.012, 4);
    float a = smoothstep(1.0 - uClouds.x, 1.26 - uClouds.x, n * 1.35) * smoothstep(0.03, 0.25, u.y);
    c = mix(c, amb * 0.85 + S * (0.05 + 0.20 * pow(mu, 6.0)) * clamp(0.75 + 3.6 * (n - lit), 0.1, 2.0), a * 0.78);
    // Stratocumulus bars low over the horizon
    float az = atan(u.z, u.x) / (2.0 * PI), el = asin(u.y);
    vec2 w = vec2(az * 6.0, el * 5.5) + uClouds.z * 1.7;
    float b = cfbm(w, oct), bl = cfbm(w + vec2(0.0, 0.035), 4);
    float ba = smoothstep(1.0 - uClouds.y, 1.17 - uClouds.y, b * 1.35) * smoothstep(0.015, 0.05, el) * smoothstep(0.26, 0.08, el);
    vec3 dark = mix(c, amb, 0.45) * 0.72;
    return mix(c, dark + S * (0.018 + 0.14 * pow(mu, 5.0)) * clamp(0.5 + 6.0 * (b - bl), 0.0, 2.2), ba * 0.66);
}
// Storm: a closed, ragged deck. No sun, a paler band under it at the horizon.
vec3 stormSky(vec3 u, int oct) {
    vec2 q = u.xz / (u.y + 0.16) * 0.10 + vec2(uCam.w * 0.0012, 0.0) + uClouds.z;
    q += 0.02 * textureLod(tNoise, q * 1.7, 0.0).ba;
    float n = cfbm(q, oct), m = cfbm(q * 0.43 + 0.2, 4), belly = smoothstep(0.30, 0.68, n * 0.6 + m * 0.4);
    vec3 deck = mix(vec3(0.030, 0.036, 0.045), vec3(0.118, 0.132, 0.150), belly);
    float az = atan(u.z, u.x), shaft = smoothstep(0.35, 0.70, textureLod(tNoise, vec2((az + u.y * 0.5) / (2.0 * PI) * 2.0, 0.31 + u.y * 0.15), 4.0).r);       // distant rain
    vec3 band = mix(vec3(0.150, 0.168, 0.182), vec3(0.092, 0.104, 0.118), shaft * smoothstep(0.0, 0.03, u.y));
    return mix(band, deck, smoothstep(0.0, 0.20, u.y + 0.05 * (n - 0.5)));
}
