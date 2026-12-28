in vec3 wp; in vec3 op; in vec3 nrm; in vec4 col; in vec2 uv; flat in float heat;
out vec4 o;
uniform vec4 uMat;      // x part kind (0 static, 1 booster, 2 ship), y engine heat, z frost, w soot
uniform mat4 uModel2;   // rotation for object-space bumps
const int PAINT = 0, STEEL = 1, TILE = 2, CONC = 3, WHITE = 4, BELL = 5, LAMP = 6, FIN = 7;

// Distance to the edge of a hex cell and its id
vec4 hexa(vec2 p) {
    const vec2 s = vec2(1.0, 1.7320508);
    vec4 c = floor(vec4(p, p - vec2(0.5, 1.0)) / s.xyxy) + 0.5;
    vec4 h = vec4(p - c.xy * s, p - (c.zw + 0.5) * s);
    vec4 r = dot(h.xy, h.xy) < dot(h.zw, h.zw) ? vec4(h.xy, c.xy) : vec4(h.zw, c.zw + 0.5);
    vec2 a = abs(r.xy);
    return vec4(0.5 - max(dot(a, s * 0.5), a.x), r.zw, 0.0);
}

void main() {
    int m = int(col.a * 8.0);
    vec3 alb = col.rgb * col.rgb, N = normalize(nrm), V = normalize(uCam.xyz - wp);
    if (dot(N, V) < 0.0 && m == BELL) N = -N;
    float ao = clamp(uv.x, 0.0, 1.0), rough = 0.6, metal = 0.0;
    vec3 emit = vec3(0.0);
    float dist = length(uCam.xyz - wp), px = dist / uView.y;     // rough metres per pixel
    mat3 M = mat3(uModel2);

    if (m == STEEL) {
        bool flap = uMat.x > 2.5;
        float ang = flap ? 0.0 : atan(op.z, op.x), s = flap ? op.z * 1.7 + 3.0 : ang * 4.5;
        vec4 n1 = texture(tNoise, vec2(s * 0.035, op.y * 0.02)), n2 = texture(tNoise, vec2(s * 0.31, op.y * 0.013));
        metal = 1.0; rough = 0.24 + 0.16 * n1.r + 0.10 * uv.y;
        // Rolled rings: slightly different sheen each, weld line between, oil-canning
        float ring = op.y / 1.83, rid = floor(ring), rf = abs(fract(ring) - 0.5) * 2.0;
        float w = smoothstep(1.0 - max(0.035, px * 1.2), 1.0, rf);
        alb *= 0.93 + 0.10 * hash(vec2(rid, 3.0)) + 0.06 * (n2.r - 0.5);
        alb *= 1.0 - 0.33 * w * clamp(0.06 / px, 0.0, 1.0);
        vec3 T = vec3(-sin(ang), 0.0, cos(ang)), b = vec3(0.0);
        b += T * (n1.b * 0.10 + (texture(tNoise, vec2(s * 0.11, op.y * 0.09)).b) * 0.05);
        b.y += n1.a * 0.06 + 0.05 * sign(fract(ring) - 0.5) * smoothstep(0.75, 1.0, rf);
        // Stringers: corrugated bands on the booster's upper and aft barrel, ship's skirt
        float str = uMat.x < 1.5 ? smoothstep(53.8, 54.0, op.y) * smoothstep(66.9, 66.7, op.y) + smoothstep(10.2, 10.0, op.y)
                                 : smoothstep(9.6, 9.4, op.y) + smoothstep(33.9, 34.1, op.y) * smoothstep(37.7, 37.5, op.y);
        if (uMat.x > 0.5 && !flap && str > 0.0 && length(op.xz) < 4.6) {
            float f = clamp(0.10 / px, 0.0, 1.0), x = ang * 80.0;
            b += T * sin(x) * 0.55 * str * f; alb *= 1.0 - 0.18 * str * (0.5 + 0.5 * cos(x)) * f; rough += 0.12 * str * (1.0 - f);
        }
        if (uMat.x > 0.5) N = normalize(N + M * b);
        // Soot: heavy at the engine end, streaking up; frost on the tank walls
        float st = uMat.w * clamp(exp(-(op.y - 1.0) / 13.0) * 1.25 * (0.55 + 0.9 * n2.r) + 0.30 * smoothstep(0.52, 0.72, n1.r) * smoothstep(60.0, 10.0, op.y), 0.0, 0.92);
        alb = mix(alb, vec3(0.045, 0.036, 0.030), st); rough = mix(rough, 0.72, st); metal = 1.0 - 0.75 * st;
        float fr = uMat.z * smoothstep(0.40, 0.62, n1.g * 0.5 + n2.r * 0.5) * smoothstep(uMat.x < 1.5 ? 24.0 : 12.0, uMat.x < 1.5 ? 18.0 : 10.0, op.y) * smoothstep(8.0, 10.5, op.y);
        alb = mix(alb, vec3(0.70, 0.74, 0.78), fr); rough = mix(rough, 0.9, fr); metal *= 1.0 - fr;
    } else if (m == TILE) {
        // 30 cm hexagonal ceramic tiles
        float ang = atan(op.z, -op.x);
        vec2 q = uMat.x > 2.5 ? op.zy : vec2(ang * max(length(op.xz), 0.6), op.y);
        vec4 h = hexa(q / 0.30);
        float f = clamp(0.055 / px, 0.0, 1.0), gap = smoothstep(0.035, 0.075, h.x), id = hash(h.yz);
        alb *= mix(1.0, 0.75 + 0.6 * id * id + (id > 0.985 ? 1.6 : 0.0), 0.35 + 0.65 * f);
        alb *= mix(0.85, 0.25 + 0.75 * gap, f);
        rough = 0.36 + 0.2 * id * f;
        vec4 n = texture(tNoise, q * vec2(0.05, 0.018));
        alb = mix(alb, vec3(0.13, 0.10, 0.075), 0.14 * uMat.w * smoothstep(0.48, 0.75, n.r));   // re-entry staining
        N = normalize(N + (vec3(n.b, n.a, n.b)) * 0.02 + (id - 0.5) * 0.02 * f);
        if (uMat.x > 1.5 && uMat.x < 2.5) {     // white scouring that streams back from the nose; paler weld bands
            float g = texture(tNoise, vec2(ang * 2.3 + op.y * 0.012, op.y * 0.028)).g, w = smoothstep(37.0, 50.0, op.y);
            alb = mix(alb, vec3(0.50, 0.50, 0.49), 0.85 * w * smoothstep(0.66 - 0.32 * w, 0.78 - 0.24 * w, g));
            float bd = min(min(abs(op.y - 9.8), abs(op.y - 21.0)), abs(op.y - 31.0)); alb = mix(alb, vec3(0.16, 0.155, 0.15), 0.55 * smoothstep(0.55, 0.25, bd) * (0.4 + 0.9 * n.g));
        }
    } else if (m == BELL) {
        metal = 0.85; rough = 0.38; alb *= 0.8 + 0.5 * fract(op.y * 6.0) * 0.3;
        float g = max(heat, uMat.y);
        emit = vec3(1.0, 0.30, 0.07) * g * 1.1 * smoothstep(1.9, 0.0, fract(op.y * 0.29) * 3.4);
    } else if (m == LAMP) {
        emit = vec3(1.0, 0.86, 0.66) * 9.0 * (0.35 + 0.65 * smoothstep(0.35, 0.05, uSun.y));
    } else {
        // Painted steel, concrete, tanks: large-scale dirt and streaks
        vec2 q = abs(N.y) > 0.6 ? wp.xz : vec2(wp.x + wp.z, wp.y);
        vec4 n = texture(tNoise, q * 0.043), st = texture(tNoise, q * vec2(0.31, 0.021));
        float dirt = clamp(0.55 * n.r + 0.6 * st.r - 0.25, 0.0, 1.0);
        if (m == PAINT) { rough = 0.50 + 0.2 * n.g; alb *= 0.75 + 0.5 * uv.y; alb = mix(alb, vec3(0.085, 0.060, 0.045), 0.14 * smoothstep(0.6, 0.85, st.r)); }
        else if (m == FIN) { metal = 0.7; rough = 0.45; alb *= 0.8 + 0.5 * n.g; }
        else if (m == CONC) { rough = 0.9; alb *= 0.65 + 0.6 * n.r; }
        else { rough = 0.38; alb *= 1.0 - 0.38 * dirt; }
    }

    vec3 L = uSun.xyz, H = normalize(L + V), F0 = mix(vec3(0.04), alb, metal);
    float nl = max(dot(N, L), 0.0), nv = max(dot(N, V), 0.02);
    float sh = nl > 0.0 ? shadow(wp, normalize(nrm)) : 0.0;
    vec3 F = F0 + (max(vec3(1.0 - rough), F0) - F0) * pow(1.0 - nv, 5.0);
    vec3 dif = alb * (1.0 - metal);
    vec3 c = dif * (uSunCol.rgb * nl * sh / PI + irradiance(N) * ao);
    float a = rough * rough, vis = 0.25 / mix(nl * nv + 0.05, 1.0, a);
    c += uSunCol.rgb * nl * sh * F * min(ggx(N, H, a), 24.0) * vis;
    vec3 R = reflect(-V, N);
    // Reflected sky, darkened where nearby structure would block it
    vec3 env = sky(R, rough * 7.0); env = mix(env, vec3(dot(env, vec3(0.3, 0.55, 0.15))), 0.55 * metal);   // steel reads greyer than its surroundings
    c += env * F * mix(ao, 1.0, 0.15) * mix(1.0, 0.72 + 0.28 * sh, 0.6);
    vec3 fl = flameLight(wp, N, 0.12);
    c += (dif + F0 * 0.55) * fl * mix(ao, 1.0, 0.3);
    o = vec4(haze(c + emit, wp), 1.0);
}
