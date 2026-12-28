// Mirror images of the tall things, found analytically instead of a second scene pass.
float boxHit(vec3 ro, vec3 rd, vec3 c, vec3 h, float soft) {
    vec2 d = normalize(rd.xz + 1e-6), r = c.xz - ro.xz;
    float along = dot(r, d), side = abs(r.x * d.y - r.y * d.x);
    if (along < 0.0) return 0.0;
    float y = ro.y + rd.y / max(length(rd.xz), 1e-4) * along;
    float s = soft * (1.0 + along * 0.002);
    return (1.0 - smoothstep(h.x - s * 0.5, h.x + s, side)) * (1.0 - smoothstep(c.y + h.y - s, c.y + h.y + s, y)) * step(c.y - h.y, y + s);
}
vec4 segGlow(vec3 ro, vec3 rd, vec3 a, vec3 b, float r) {
    vec2 d = normalize(rd.xz + 1e-6); vec3 m = mix(a, b, 0.5); vec2 q = m.xz - ro.xz;
    float along = dot(q, d); if (along < 0.0) return vec4(0.0);
    float side = abs(q.x * d.y - q.y * d.x), y = ro.y + rd.y / max(length(rd.xz), 1e-4) * along;
    float lo = min(a.y, b.y), hi = max(a.y, b.y), v = smoothstep(lo - 9.0, lo + 9.0, y) * smoothstep(hi + 9.0, hi - 9.0, y);
    return vec4(exp(-pow(side / r, 2.0)) * v, y, along, 0.0);
}
vec4 waterColor(vec3 wp, float depth) {
    vec2 p = wp.xz;
    float dist = length(uCam.xyz - wp), px = dist / uView.y, sea = smoothstep(380.0, 620.0, p.x + coast(p.y)), t = uCam.w;
    vec2 w = normalize(vec2(-0.8, 0.35));
    vec2 g = texture(tNoise, p / 31.0 + w * t * 0.035).ba + texture(tNoise, p / 13.0 - w.yx * t * 0.06).ba * 0.8 + texture(tNoise, p / 4.3 + w * t * 0.13).ba * 0.7 * clamp(0.6 / px, 0.0, 1.0);
    vec2 swell = vec2(sin(p.x * 0.16 + t * 1.1 + 4.0 * texture(tNoise, p / 420.0).r), 0.0) * 0.05 * sea * clamp(6.0 / px - 1.0, 0.0, 1.0);
    float amp = mix(0.022, 0.16, sea);
    vec3 V = normalize(uCam.xyz - wp), N = normalize(vec3(g.x * amp + swell.x, 1.0, g.y * amp));
    vec3 R = reflect(-V, N); R.y = abs(R.y) + 0.004; R = normalize(R);
    float F = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 r = sky(R, mix(1.0, 2.5, sea));
    // Reflections of tower, hull and flame
    float vis = 1.0 - 0.75 * sea;
    float tw = boxHit(wp, R, vec3(0, 73, 0), vec3(6.0, 73, 6.0), 2.0) * 0.72;
    vec3 hc = 0.5 * (uHull0.xyz + uHull1.xyz);
    tw = max(tw, boxHit(wp, R, hc, vec3(4.5, abs(uHull1.y - uHull0.y) * 0.5, 4.5), 1.5) * 0.7);
    r = mix(r, haze(vec3(0.035) + irradiance(vec3(0, 1, 0)) * 0.05, vec3(0, 70, 0)), tw * vis);
    if (uPlume0.w > 0.0) {
        vec4 s = segGlow(wp, R, uPlume0.xyz, uPlume1.xyz, uPlume1.w * 1.3 + 2.0);
        r += FLAME * s.x * min(uPlume0.w * 0.0035, 12.0) * vis;
    }
    vec3 L = uSun.xyz, H = normalize(L + V);
    vec3 body = mix(vec3(0.060, 0.058, 0.040), vec3(0.020, 0.050, 0.055), sea) * (irradiance(vec3(0, 1, 0)) + uSunCol.rgb * max(L.y, 0.0) / PI);
    vec3 c = mix(body, r, F) + uSunCol.rgb * F * min(ggx(N, H, mix(0.05, 0.13, sea)), 60.0) * 0.25 * max(L.y, 0.02) * 4.0;
    c += flameLight(wp, vec3(0, 1, 0), 0.0) * body * 0.5;
    // Surf
    float f = texture(tNoise, p / 17.0 + vec2(t * 0.02, 0)).r, wave = sin(depth * 5.5 + t * 0.7 + 6.0 * texture(tNoise, p / 160.0).r);
    float foam = sea < 0.999 && p.x > 250.0 ? smoothstep(0.62, 0.95, wave * 0.5 + f * 0.75) * smoothstep(1.7, 0.1, depth) : 0.0;
    c = mix(c, vec3(0.75) * (uSunCol.rgb * max(L.y, 0.0) / PI + irradiance(vec3(0, 1, 0))), foam * 0.8);
    float a = smoothstep(0.0, 0.16, depth);
    return vec4(c, max(a, foam));
}
