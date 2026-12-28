// Air and steam around the pad: incompressible flow on a 3D grid, one pass per #define.
// Textures are stored x, z, y (slices are horizontal). Velocity is world space, m/s; its w is heat 0..1.
flat in int layer;
uniform sampler3D tVel, tFog, tPrs, tCurl, tNoise3, tSolid, tNew;
uniform vec4 uLo, uSize;    // grid corner, w cell (m); extent, w extinction at density 1 (1/m)
uniform vec4 uJet0, uJet1;  // nozzle, w exit radius; direction, w thrust (N)
uniform vec4 uStep;         // dt, time, deluge 0..1, reset
uniform vec4 uAir;          // wind; w unused
uniform vec4 uSunDir;
const float PI = 3.14159265;
vec3 tc(vec3 wp) { return ((wp - uLo.xyz) / uSize.xyz).xzy; }
ivec3 cell() { return ivec3(ivec2(gl_FragCoord.xy), layer); }
bool wall(ivec3 c) { return texelFetch(tSolid, c, 0).r > 0.5; }
bool outside(ivec3 c, ivec3 n) { return any(lessThan(c, ivec3(0))) || any(greaterThanEqual(c, n)); }

// The exhaust as a free jet that keeps its momentum: speed falls as it widens
vec4 jet(vec3 p) {          // rgb velocity, a weight
    if (uJet1.w < 1e5) return vec4(0.0);
    vec3 r = p - uJet0.xyz; float s = dot(r, uJet1.xyz); if (s < 0.0) return vec4(0.0);
    // The far end whips about, faster than the steam can settle
    float T = uStep.y; vec3 sway = vec3(sin(T * 5.3 - s * 0.05) + sin(T * 8.9 - s * 0.09 + 1.0), 0.0, sin(T * 6.1 - s * 0.06 + 2.0) + sin(T * 9.7 - s * 0.08)) * 0.035 * s;
    float R = uJet0.w + 0.11 * s, rho = length(r - uJet1.xyz * s - sway);
    float U = min(sqrt(uJet1.w / (1.2 * PI * R * R)), 150.0) * exp(-s * s / (150.0 * 150.0));
    return vec4(uJet1.xyz * U, exp(-rho * rho / (0.7 * R * R)) * smoothstep(1.0, 12.0, U));
}

#ifdef SOLID
out vec4 o;
void main() {   // ground, launch mount and its two-way deflector, tower foot
    vec3 p = uLo.xyz + (vec3(gl_FragCoord.xy, float(layer) + 0.5) * uLo.w).xzy, m = p - vec3(uAir.x, 0.0, 0.0); vec2 a = abs(m.xz);
    float s = p.y < 0.0 ? 1.0 : 0.0;
    if (max(a.x, a.y) < 12.0 && length(m.xz) > 5.6 && p.y > 13.5 && p.y < 19.5) s = 1.0;
    if (a.x < 7.6 && p.y < 9.0 * exp(-a.y * a.y / 60.0)) s = 1.0;
    if (abs(a.x - 9.6) < 2.0 && a.y < 13.5 && p.y < 5.0) s = 1.0;
    if (abs(a.x - 9.6) < 2.0 && abs(a.y - 8.4) < 2.0 && p.y < 14.0) s = 1.0;
    o = vec4(s);
}
#endif
#ifdef CURL
out vec4 o;
vec3 V(ivec3 d) { ivec3 n = textureSize(tVel, 0); return texelFetch(tVel, clamp(cell() + d, ivec3(0), n - 1), 0).xyz; }
void main() {
    vec3 x = V(ivec3(1, 0, 0)) - V(ivec3(-1, 0, 0)), z = V(ivec3(0, 1, 0)) - V(ivec3(0, -1, 0)), y = V(ivec3(0, 0, 1)) - V(ivec3(0, 0, -1));
    vec3 c = vec3(y.z - z.y, z.x - x.z, x.y - y.x) * 0.5 / uLo.w; o = vec4(c, length(c));
}
#endif
#ifdef VELOCITY
out vec4 o;
void main() {
    ivec3 c = cell(), n = textureSize(tVel, 0); vec3 uv = (vec3(c) + 0.5) / vec3(n), p = uLo.xyz + uv.xzy * uSize.xyz; float dt = uStep.x;
    vec3 wind = uAir.xyz * (0.35 + 0.65 * smoothstep(0.0, 45.0, p.y));
    if (uStep.w > 0.5) { o = vec4(wind, 0.0); return; }
    if (wall(c)) { o = vec4(0.0); return; }
    vec3 v0 = texture(tVel, uv).xyz; v0 = texture(tVel, uv - (0.5 * dt * v0 / uSize.xyz).xzy).xyz;
    vec3 q = uv - (dt * v0 / uSize.xyz).xzy; vec4 v = texture(tVel, q);
    // Vorticity confinement returns the eddies the grid smears out
    vec3 e = 1.0 / vec3(n); vec4 w = texture(tCurl, q);
    vec3 g = vec3(texture(tCurl, q + vec3(e.x, 0, 0)).w - texture(tCurl, q - vec3(e.x, 0, 0)).w, texture(tCurl, q + vec3(0, 0, e.z)).w - texture(tCurl, q - vec3(0, 0, e.z)).w, texture(tCurl, q + vec3(0, e.y, 0)).w - texture(tCurl, q - vec3(0, e.y, 0)).w);
    v.xyz += dt * 0.72 * uLo.w * cross(g / (length(g) + 1e-3), w.xyz) * min(1.0, 14.0 / (w.w + 1e-3));
    float d = texture(tFog, uv).r;
    if (uJet1.w > 1e5) v.w = max(v.w, 0.36 * smoothstep(105.0, 55.0, uJet0.y) * smoothstep(0.8, 2.0, d) * smoothstep(60.0, 25.0, length(p.xz - vec2(20.0, 0.0))) * smoothstep(26.0, 6.0, p.y));   // the steam itself is hot where it is made
    // Hot steam climbs, wet spray sinks; unresolved gusts stir whatever moves
    v.y += dt * (34.0 * v.w - 0.6 * min(d, 1.5));
    vec3 k = texture(tNoise3, p.xzy * 0.014 + vec3(0.13, 0.31, 0.7) * uStep.y * 0.30).rgb - 0.5, k3 = texture(tNoise3, p.xzy * 0.043 - vec3(0.31, 0.17, 0.5) * uStep.y * 0.6).rgb - 0.5;
    v.xyz += dt * (k + k3) * (11.0 * min(d, 1.0) + 2.4 * length(v.xyz - wind));
    v.w *= exp(-dt * 0.10);
    vec2 b = min(uv.xy, 1.0 - uv.xy); float rim = 1.0 - smoothstep(0.0, 0.07, min(min(b.x, b.y), 1.0 - uv.z));
    v.xyz = mix(v.xyz, wind, 1.0 - exp(-dt * (0.05 + 0.012 * length(v.xyz - wind) + 4.0 * rim)));
    vec4 j = jet(p);
    if (j.a > 1e-3) {
        // Lumpy core: the jet hits in bursts, which is what sheds the rolling eddies
        vec3 m = texture(tNoise3, (p - j.xyz * uStep.y * 0.45).xzy * 0.028).rgb - 0.5; float a = j.a * (1.0 - exp(-dt * 26.0)) * smoothstep(0.0, 9.0, p.y);
        v.xyz = mix(v.xyz, j.xyz * (1.0 + 0.9 * m.x) + length(j.xyz) * 0.45 * vec3(m.y, 0.0, m.z), a); v.w = max(v.w, j.a * smoothstep(20.0, 110.0, length(j.xyz)) * 0.9);
    }
    // Deluge pushed out of both trench mouths
    vec3 t = p - vec3(20.0, 0.0, 0.0); float mouth = uStep.z * smoothstep(12.0, 7.0, abs(t.x)) * smoothstep(6.0, 12.0, abs(t.z)) * smoothstep(34.0, 24.0, abs(t.z)) * smoothstep(9.0, 4.0, p.y);
    v.z += dt * mouth * sign(t.z) * 26.0 * (1.0 + 2.0 * k.x); v.y += dt * mouth * 9.0; v.w = max(v.w, 0.06 * mouth);
    float l = length(v.xyz); v.xyz *= min(1.0, 170.0 / max(l, 1e-3)); o = v;
}
#endif
#ifdef DIVERGE
out vec4 o;     // r pressure (last frame's as first guess), g divergence
vec3 V(ivec3 c, ivec3 n) { if (outside(c, n)) { if (c.z < 0) return vec3(0.0); return texelFetch(tNew, clamp(c, ivec3(0), n - 1), 0).xyz; } return wall(c) ? vec3(0.0) : texelFetch(tNew, c, 0).xyz; }
void main() {
    ivec3 c = cell(), n = textureSize(tNew, 0); if (wall(c)) { o = vec4(0.0); return; }
    float d = 0.5 * (V(c + ivec3(1, 0, 0), n).x - V(c - ivec3(1, 0, 0), n).x + V(c + ivec3(0, 1, 0), n).z - V(c - ivec3(0, 1, 0), n).z + V(c + ivec3(0, 0, 1), n).y - V(c - ivec3(0, 0, 1), n).y);
    o = vec4(uStep.w > 0.5 ? 0.0 : texelFetch(tPrs, c, 0).r * 0.96, d, 0.0, 0.0);
}
#endif
#if defined(JACOBI) || defined(PROJECT)
float P(ivec3 c, ivec3 n, float here) { if (c.z < 0) return here; if (outside(c, n)) return 0.0; return wall(c) ? here : texelFetch(tPrs, c, 0).r; }
#endif
#ifdef JACOBI
out vec4 o;
void main() {
    ivec3 c = cell(), n = textureSize(tPrs, 0); vec2 h = texelFetch(tPrs, c, 0).rg;
    float s = P(c + ivec3(1, 0, 0), n, h.r) + P(c - ivec3(1, 0, 0), n, h.r) + P(c + ivec3(0, 1, 0), n, h.r) + P(c - ivec3(0, 1, 0), n, h.r) + P(c + ivec3(0, 0, 1), n, h.r) + P(c - ivec3(0, 0, 1), n, h.r);
    o = vec4((s - h.g) / 6.0, h.g, 0.0, 0.0);
}
#endif
#ifdef PROJECT
out vec4 o;
void main() {
    ivec3 c = cell(), n = textureSize(tPrs, 0); if (wall(c)) { o = vec4(0.0); return; }
    float h = texelFetch(tPrs, c, 0).r; vec4 v = texelFetch(tNew, c, 0);
    v.x -= 0.5 * (P(c + ivec3(1, 0, 0), n, h) - P(c - ivec3(1, 0, 0), n, h)); v.z -= 0.5 * (P(c + ivec3(0, 1, 0), n, h) - P(c - ivec3(0, 1, 0), n, h)); v.y -= 0.5 * (P(c + ivec3(0, 0, 1), n, h) - P(c - ivec3(0, 0, 1), n, h));
    o = v;
}
#endif
#if defined(CARRY) || defined(STEAM)
// Eddies below the velocity grid: noise stirred in proportion to the local shear
vec3 flow(vec3 uv) {
    vec3 v = texture(tVel, uv).xyz, p = uLo.xyz + uv.xzy * uSize.xyz; float w = min(texture(tCurl, uv).w, 12.0);
    vec3 k = texture(tNoise3, p.xzy * 0.06 + uStep.y * vec3(0.05, -0.04, 0.09)).rgb - 0.5;
    return v + k * uLo.w * w * 1.0;
}
vec3 back(vec3 uv, float dt) { vec3 v = flow(uv); v = texture(tVel, uv - (0.5 * dt * v / uSize.xyz).xzy).xyz * 0.5 + v * 0.5; return (dt * v / uSize.xyz).xzy; }
#endif
#ifdef CARRY
out vec4 o;
void main() { vec3 uv = (vec3(cell()) + 0.5) / vec3(textureSize(tFog, 0)); o = texture(tFog, uv - back(uv, uStep.x)); }
#endif
#ifdef STEAM
out vec4 o;     // r steam, g dust. MacCormack step: second-order, so billows keep their edges
void main() {
    if (uStep.w > 0.5) { o = vec4(0.0); return; }
    ivec3 c = cell(), n = textureSize(tFog, 0); vec3 uv = (vec3(c) + 0.5) / vec3(n), b = back(uv, uStep.x), q = uv - b; float dt = uStep.x;
    vec2 f = texelFetch(tNew, c, 0).rg, d = f + 0.5 * (texelFetch(tFog, c, 0).rg - texture(tNew, uv + b).rg);
    ivec3 i = ivec3(floor(q * vec3(n) - 0.5)); vec2 lo = vec2(1e9), hi = vec2(-1e9);
    for (int k = 0; k < 8; k++) { vec2 s = texelFetch(tFog, clamp(i + ivec3(k & 1, (k >> 1) & 1, k >> 2), ivec3(0), n - 1), 0).rg; lo = min(lo, s); hi = max(hi, s); }
    d = any(lessThan(d, lo)) || any(greaterThan(d, hi)) ? clamp(d, lo, hi) : d;
    vec3 p = uLo.xyz + uv.xzy * uSize.xyz, t = p - vec3(20.0, 0.0, 0.0); vec3 v = texture(tVel, uv).xyz; float T = uStep.y;
    vec3 k = texture(tNoise3, p.xzy * 0.045 + vec3(0.0, 0.0, -T * 0.5)).rgb, k2 = texture(tNoise3, p.xzy * 0.013 + T * vec3(0.11, -0.07, 0.17)).rgb;
    float puff = smoothstep(0.42, 0.72, k.r * 0.55 + k2.g * 0.55);
    // Deluge steam from the trench mouths and round the mount
    float a = abs(t.z), src = smoothstep(13.0, 8.0, abs(t.x)) * smoothstep(5.0, 11.0, a) * smoothstep(36.0, 26.0, a) + 0.5 * smoothstep(24.0, 15.0, length(t.xz)) * smoothstep(8.0, 13.0, length(t.xz));
    d.r += dt * uStep.z * src * smoothstep(8.0, 3.0, p.y) * (0.35 + 0.65 * puff) * 9.0 * max(2.4 - d.r, 0.0);
    // Mist that settles over the wetted apron
    d.r += dt * uStep.z * smoothstep(115.0, 45.0, length(t.xz) * (0.75 + 0.6 * k2.b)) * smoothstep(8.0, 1.5, p.y) * smoothstep(0.32, 0.66, k2.r * 0.6 + k.b * 0.4) * 0.7 * max(0.40 - d.r, 0.0);
    // Blast along the ground lifts water near the pad and dust farther out
    float sp = length(v.xz), lift = smoothstep(12.0, 48.0, sp) * smoothstep(13.0, 3.0, p.y) * smoothstep(0.38, 0.62, k.r * 0.6 + k2.g * 0.4), r = length(t.xz);
    // Nothing condenses right under the jet: it digs a clear hole and piles the steam up around it
    float hole = 1.0; if (uJet1.w > 1e5 && uJet1.y < -0.2) { vec2 c0 = uJet0.xz - uJet1.xz * uJet0.y / uJet1.y - p.xz; float R = uJet0.w + 0.11 * uJet0.y + 9.0; hole = smoothstep(0.7, 1.5, length(c0) / R); }
    lift *= hole; d.r *= exp(-dt * 5.0 * (1.0 - hole) * smoothstep(25.0, 70.0, length(v)));
    d.r += dt * lift * smoothstep(85.0, 35.0, r) * 16.0 * max(3.2 - d.r, 0.0);
    d.g += dt * lift * smoothstep(28.0, 60.0, r) * smoothstep(150.0, 90.0, r) * 0.5 * max(0.6 - d.g, 0.0);
    float boil = uJet1.w > 1e5 ? smoothstep(75.0, 20.0, uJet0.y - 55.0) * hole * smoothstep(62.0, 24.0, length(t.xz)) * smoothstep(11.0, 3.0, p.y) : 0.0;
    d.r += dt * uStep.z * boil * (0.3 + 0.7 * puff) * 2.6 * max(2.6 - d.r, 0.0);
    // The hot core dries the steam; thin steam evaporates first, so edges stay defined
    vec4 j = jet(p); d.r *= exp(-dt * 9.0 * j.a * smoothstep(40.0, 110.0, length(j.xyz)));
    d *= exp(-dt * vec2(0.012, 0.09)); d -= dt * vec2(0.022, 0.006);
    vec2 e = min(uv.xy, 1.0 - uv.xy); d *= mix(exp(-dt * 5.0), 1.0, smoothstep(0.0, 0.08, min(min(e.x, e.y), 1.0 - uv.z)));
    o = vec4(p.y < 0.0 ? vec2(0.0) : max(d, 0.0), 0.0, 0.0);
}
#endif
#ifdef LIGHT
out vec4 o;     // r optical depth to the sun, g to the sky, b densest value nearby (for skipping), a unused
float D(vec3 p) { vec3 u = tc(p); if (any(lessThan(u, vec3(0.0))) || any(greaterThan(u, vec3(1.0)))) return 0.0; vec2 d = textureLod(tFog, u, 0.0).rg; return d.r + d.g; }
void main() {
    vec3 p = uLo.xyz + (vec3(gl_FragCoord.xy, float(layer) + 0.5) * uLo.w).xzy; float s = 0.0, a = 0.0, t = uLo.w * 0.4, m = D(p);
    for (int i = 0; i < 14; i++) { float st = uLo.w * (0.8 + 0.22 * float(i)); s += D(p + uSunDir.xyz * (t + 0.5 * st)) * st; t += st; }
    for (int k = 0; k < 5; k++) { vec3 d = k == 4 ? vec3(0, 1, 0) : normalize(vec3(k < 2 ? float(k * 2 - 1) : 0.0, 0.75, k >= 2 ? float(k * 2 - 5) : 0.0)); a += (D(p + d * 3.0) * 5.0 + D(p + d * 9.0) * 8.0 + D(p + d * 20.0) * 14.0) * 0.2; }
    for (int k = 0; k < 8; k++) m = max(m, D(p + uLo.w * (vec3(k & 1, (k >> 1) & 1, k >> 2) * 2.0 - 1.0)));
    for (int k = 0; k < 6; k++) { vec3 d = vec3(0.0); d[k / 2] = (k & 1) == 0 ? uLo.w : -uLo.w; m = max(m, D(p + d)); }
    o = vec4(s * uSize.w, a * uSize.w, m, 0.0);
}
#endif
