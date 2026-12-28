in vec2 vUV; out vec4 o;
uniform sampler2D tSrc;     // clear sky
// One jagged channel from the cloud base down to the horizon, with two forks
float channel(vec2 p, float seed, float top, float w) {
    float x = 0.0, a = 0.030;
    for (int i = 0; i < 5; i++) { x += a * (textureLod(tNoise, vec2(p.y * (2.0 * exp2(float(i)) * 0.55) + seed, seed * 0.37), 0.0).r - 0.5) * 2.0; a *= 0.55; }
    float d = abs(p.x - x);
    return (w / (d + w * 0.35) * smoothstep(w * 60.0, 0.0, d)) * step(p.y, top) * step(0.0, p.y);
}
vec3 bolt(vec3 d) {
    float az = atan(d.z, d.x) - uStorm.y; az = mod(az + PI, 2.0 * PI) - PI; vec2 p = vec2(az, asin(d.y)); if (abs(az) > 0.4) return vec3(0.0);
    float w = max(1.6 * length(vec2(dFdx(d.y), dFdy(d.y))), 0.00025), s = uStorm.z;
    float b = channel(p, s, 0.42, w);
    if (p.y < 0.16) b += 0.45 * channel(p - vec2((0.16 - p.y) * 0.55, 0.0), s + 3.1, 0.16, w * 0.6);
    if (p.y < 0.10) b += 0.35 * channel(p + vec2((0.10 - p.y) * 0.80, 0.0), s + 7.7, 0.10, w * 0.5);
    return vec3(0.72, 0.82, 1.0) * b * smoothstep(0.12, 0.7, uStorm.x) * 2.4;
}
void main() {
    vec4 p = uInvVP * vec4(vUV * 2.0 - 1.0, 1.0, 1.0);
    vec3 d = normalize(p.xyz / p.w), u = normalize(vec3(d.x, max(d.y, 0.004), d.z)), c = textureLod(tSrc, skyUV(d), 0.0).rgb;
    if (uStorm.w > 0.5) {
        c = stormSky(u, 7); float n = cfbm(u.xz / (u.y + 0.16) * 0.10, 5);
        if (d.y > -0.002) c += flashSky(d) * (0.35 + 1.3 * n) + bolt(d);
        o = vec4(c, 1.0); return;
    }
    vec3 amb = textureLod(tSrc, skyUV(normalize(vec3(-uSun.x, 0.5, -uSun.z))), 1.0).rgb;
    if (d.y > -0.002) c = clouds(c, u, amb, 7);
    float mu = dot(d, uSun.xyz);
    c += uSunCol.rgb * (smoothstep(0.99996, 0.999985, mu) * 60.0 + pow(max(mu, 0.0), 900.0) * 0.5) * step(-0.002, d.y);
    o = vec4(c, 1.0);
}
