in vec3 wp; out vec4 o;
float line(float x, float w, float px) { float d = abs(fract(x - 0.5) - 0.5); return 1.0 - smoothstep(w, w + px, d); }
void main() {
    vec2 p = wp.xz; float veg, h = terrain(p, veg);
    float dist = length(uCam.xyz - wp), px = dist / uView.y;
    vec4 wc = vec4(0.0);
    if (h < WATER_Y) {      // one mesh for land and water: the shoreline is exact per pixel
        wc = waterColor(vec3(wp.x, WATER_Y, wp.z), WATER_Y - h);
        if (wc.a > 0.995) { o = vec4(haze(wc.rgb, wp), 1.0); return; }
    }
    vec2 e = vec2(max(1.5, px * 2.0), 0.0); float t;
    vec3 N = normalize(vec3(h - terrain(p + e.xy, t), e.x, h - terrain(p + e.yx, t)));
    vec4 a = texture(tNoise, p / 23.0), b = texture(tNoise, p / 3.7), c = texture(tNoise, p / 210.0);
    vec3 sand = vec3(0.36, 0.29, 0.20) * (0.75 + 0.5 * a.r), mud = vec3(0.105, 0.085, 0.062) * (0.7 + 0.6 * a.r);
    vec3 grass = mix(vec3(0.050, 0.070, 0.020), vec3(0.150, 0.125, 0.050), clamp(a.r * 0.8 + c.g * 0.7 - 0.35, 0.0, 1.0)) * (0.45 + 1.1 * b.r);
    float rough = 0.95;
    vec3 alb = mix(mud, sand, smoothstep(-0.75, 0.6, h + 0.5 * (a.r - 0.5)));
    alb = mix(alb, grass, veg);
    float wet = smoothstep(-0.62, -0.95, h); alb *= 1.0 - 0.45 * wet; rough = mix(rough, 0.25, wet);
    N = normalize(N + vec3(a.b, 0.0, a.a) * (0.10 + 0.35 * veg) + vec3(b.b, 0.0, b.a) * (0.10 + 0.4 * veg) * clamp(0.5 / px, 0.0, 1.0));
    float ao = 1.0 - 0.45 * veg * (1.0 - b.r);
    // Pad: concrete near the mount, compacted gravel around it, road
    vec2 q = max(abs(p - vec2(-46.0, 4.0)) - vec2(138.0, 111.0), 0.0);
    float pad = 1.0 - smoothstep(0.0, 6.0, length(q) + 5.0 * (a.r - 0.5));
    if (pad > 0.0) {
        float core = 1.0 - smoothstep(0.0, 1.5, max(max(abs(p.x - 14.0) - 54.0, abs(p.y) - 48.0), 0.0));
        vec3 con = vec3(0.27, 0.26, 0.24) * (0.70 + 0.42 * c.r + 0.25 * (a.r - 0.5) + 0.12 * (b.r - 0.5));
        float jw = 0.008; con *= 1.0 - 0.42 * max(line(p.x / 6.1, jw, px / 6.1), line(p.y / 6.1, jw, px / 6.1)) * clamp(0.12 / px, 0.0, 1.0);
        // Scorch and wash marks spreading from the trench mouths
        vec2 r = p - vec2(20.0, 0.0); float s = exp(-pow(abs(r.x) / 17.0, 2.0)) * smoothstep(95.0, 15.0, abs(r.y));
        con = mix(con, vec3(0.075, 0.068, 0.06), 0.75 * s * (0.5 + 0.8 * texture(tNoise, vec2(p.x / 9.0, p.y / 60.0)).r));
        vec3 gr = vec3(0.24, 0.215, 0.18) * (0.6 + 0.8 * b.g) * (0.75 + 0.5 * c.r);
        float trk = smoothstep(0.55, 0.7, texture(tNoise, p / vec2(140.0, 47.0)).r); gr *= 1.0 - 0.25 * trk;
        vec3 pc = mix(gr, con, core);
        float puddle = uWind.w * core * smoothstep(0.42, 0.58, c.g * 0.4 + a.r * 0.6);
        pc *= 1.0 - 0.55 * puddle; alb = mix(alb, pc, pad); rough = mix(rough, mix(0.88, 0.07, puddle), pad);
        N = normalize(mix(N, normalize(vec3(b.b * 0.06, 1.0, b.a * 0.06) * vec3(1.0 - puddle, 1.0, 1.0 - puddle)), pad)); ao = mix(ao, 1.0, pad);
        // Contact shade under the mount and tower
        float m = length(max(abs(p - vec2(20.0, 0.0)) - vec2(9.0, 9.0), 0.0)), tw = length(max(abs(p) - 6.0, 0.0));
        ao *= mix(0.42, 1.0, smoothstep(0.0, 16.0, m)) * mix(0.5, 1.0, smoothstep(0.0, 7.0, tw));
    }
    float rd = abs(p.y + 150.0 + 22.0 * sin(p.x * 0.0012));
    if (p.x < 330.0 && rd < 9.0) {
        float asph = 1.0 - smoothstep(5.2, 5.2 + max(0.3, px), rd);
        vec3 as = vec3(0.055, 0.055, 0.057) * (0.8 + 0.5 * b.r);
        as = mix(as, vec3(0.45, 0.36, 0.08), (1.0 - smoothstep(0.10, 0.10 + px, abs(rd - 0.18))) * clamp(0.2 / px, 0.0, 1.0));
        as = mix(as, vec3(0.5), (1.0 - smoothstep(0.08, 0.08 + px, abs(rd - 4.6))) * clamp(0.2 / px, 0.0, 1.0));
        alb = mix(alb, as, asph);
    }
    vec3 V = normalize(uCam.xyz - wp), L = uSun.xyz;
    float nl = max(dot(N, L), 0.0), sh = nl > 0.0 ? shadow(wp, vec3(0, 1, 0)) : 0.0;
    vec3 col = alb * (uSunCol.rgb * nl * sh / PI + irradiance(N) * ao + flameLight(wp, N, 0.05));
    float F = 0.04 + 0.96 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    if (rough < 0.6) col += sky(reflect(-V, N), 1.0 + rough * 5.0) * F * (1.0 - rough) + flameLight(wp, N, 0.3) * F * (1.0 - rough) * 0.6;
    o = vec4(haze(mix(col, wc.rgb, wc.a), wp), 1.0);
}
