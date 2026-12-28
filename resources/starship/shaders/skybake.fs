// Single-scattering atmosphere, baked once per sun position. CLEAR leaves the clouds out.
in vec2 vUV; out vec4 o;
const float RE = 6371e3, RA = 6471e3;
const vec3 BR = vec3(5.8e-6, 13.5e-6, 33.1e-6), BO = vec3(0.65e-6, 1.88e-6, 0.085e-6);
float hit(vec3 p, vec3 d, float r) { float b = dot(p, d), c = dot(p, p) - r * r; return -b + sqrt(max(b * b - c, 0.0)); }
vec3 dens(vec3 p) { float h = max(length(p) - RE, 0.0); return vec3(exp(-h / 8000.0), exp(-h / 1200.0), max(0.0, 1.0 - abs(h - 25000.0) / 15000.0)); }
vec3 ext(vec3 od, float bm) { return exp(-(BR * od.x + bm * 1.1 * od.y + BO * od.z)); }
vec3 sunT(vec3 p, float bm) {
    vec3 s = uSun.xyz; float L = hit(p, s, RA), dt = L / 8.0; vec3 od = vec3(0.0);
    for (int i = 0; i < 8; i++) od += dens(p + s * (float(i) + 0.5) * dt) * dt;
    return ext(od, bm);
}
vec3 atmo(vec3 d, float bm) {
    vec3 p = vec3(0.0, RE + 20.0, 0.0); float L = hit(p, d, RA);
    float mu = dot(d, uSun.xyz), pr = 3.0 / (16.0 * PI) * (1.0 + mu * mu), g = 0.76;
    float pm = 3.0 / (8.0 * PI) * (1.0 - g * g) * (1.0 + mu * mu) / ((2.0 + g * g) * pow(1.0 + g * g - 2.0 * g * mu, 1.5));
    vec3 od = vec3(0.0), R = vec3(0.0), M = vec3(0.0); float t0 = 0.0;
    for (int i = 0; i < 28; i++) {
        float t1 = L * pow((float(i) + 1.0) / 28.0, 2.2), dt = t1 - t0; vec3 q = p + d * (t0 + 0.5 * dt); t0 = t1;
        vec3 k = dens(q) * dt; od += k * 0.5;
        vec3 T = ext(od, bm) * sunT(q, bm); od += k * 0.5;
        R += T * k.x; M += T * k.y;
    }
    // Multiple scattering, roughly: a weak isotropic share
    return 22.0 * (R * BR * (pr + 0.035) + M * bm * (pm + 0.03));
}
// Low sun: multiple scattering and ozone push the horizon to rose and the zenith to slate
// blue, which single scattering alone renders olive.
vec3 lowSun(vec3 c, vec3 u) {
    float k = smoothstep(0.32, 0.06, uSun.y), hb = exp(-asin(u.y) * 4.2), mu = dot(normalize(vec3(u.x, 0.0, u.z)), normalize(vec3(uSun.x, 0.0, uSun.z)));
    float l = dot(c, vec3(0.30, 0.55, 0.15));
    vec3 rose = l * mix(vec3(1.42, 0.86, 0.74), vec3(1.72, 0.84, 0.36), smoothstep(-0.2, 0.95, mu)), slate = l * vec3(0.62, 0.96, 1.62);
    return mix(c, mix(slate, rose, smoothstep(0.22, 0.86, hb)), k * 0.85);
}
void main() {
    vec3 d = skyDir(vUV); float bm = 21e-6 * uClouds.w;
    vec3 u = normalize(vec3(d.x, max(d.y, 0.004), d.z));
    vec3 c = lowSun(atmo(u, bm), u);
    vec3 T = sunT(vec3(0.0, RE + 4000.0, 0.0), bm);
    vec3 ad = normalize(vec3(-uSun.x, 0.5, -uSun.z)), amb = lowSun(atmo(ad, bm), ad);
#ifndef CLEAR
    c = clouds(c, u, amb, 5);
#endif
    if (uStorm.w > 0.5) { c = stormSky(u, 5); T = vec3(0.0); }
    // Below the horizon: what steel sees of marsh, water and sand
    if (d.y < 0.0) {
        vec3 g = c * vec3(0.30, 0.29, 0.25) + 22.0 * T * max(uSun.y, 0.0) * vec3(0.05, 0.045, 0.032);
        c = mix(c, g, smoothstep(0.0, -0.05, d.y));
    }
    o = vec4(max(c, 0.0), 1.0);
}
