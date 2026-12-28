// Ray-marched steam at half resolution, from the simulated grid (sim.fs). Two layers: behind and in front of the flame.
layout(location = 0) out vec4 oBack; layout(location = 1) out vec4 oFront;
uniform sampler2D tDepth; uniform sampler3D tFog, tLight, tVel, tNoise3;
uniform vec4 uLo, uSize;    // grid corner, w fine step (m); extent, w extinction at density 1
float lin(float z) { float n = uView.z, f = uView.w; return 2.0 * n * f / (f + n - (2.0 * z - 1.0) * (f - n)); }
float sunOpen(vec3 p) {     // tower and vehicle cast shafts through the steam
    vec3 s = (uShadowVP * vec4(p, 1.0)).xyz; vec2 e = abs(s.xy);
    return max(e.x, e.y) > 0.98 ? 1.0 : texture(tShadow, s * 0.5 + 0.5);
}
float hg(float mu, float g) { return (1.0 - g * g) / (4.0 * PI * pow(1.0 + g * g - 2.0 * g * mu, 1.5)); }
vec3 tc(vec3 p) { return ((p - uLo.xyz) / uSize.xyz).xzy; }
void main() {
    oBack = oFront = vec4(0.0);
    ivec2 px = ivec2(gl_FragCoord.xy) * 2; vec2 uv = (vec2(px) + 0.5) / uView.xy;
    vec4 q = uInvVP * vec4(uv * 2.0 - 1.0, 1.0, 1.0); vec3 d = normalize(q.xyz / q.w);
    vec3 fw = normalize((uInvVP * vec4(0, 0, 1, 1)).xyz);
    float zs = lin(texelFetch(tDepth, px, 0).r) / max(dot(d, fw), 1e-3);
    vec3 iv = 1.0 / d, a = (uLo.xyz - uCam.xyz) * iv, b = (uLo.xyz + uSize.xyz - uCam.xyz) * iv, mn = min(a, b), mx = max(a, b);
    float t0 = max(max(mn.x, max(mn.y, mn.z)), 0.0), t1 = min(min(mx.x, min(mx.y, mx.z)), zs);
    if (t1 <= t0) return;
    float tf = -1.0;        // where the ray passes the flame's axis
    if (uPlume0.w > 0.0) {
        vec3 u = uPlume1.xyz - uPlume0.xyz, w = uCam.xyz - uPlume0.xyz; float bb = dot(d, u), cc = dot(u, u), dd = dot(d, w), ee = dot(u, w);
        float s = clamp((ee - bb * dd) / max(cc - bb * bb, 1e-3), 0.0, 1.0); tf = dot(uPlume0.xyz + u * s - uCam.xyz, d);
    }
    float h = uLo.w, jit = vec4(0.125, 0.625, 0.875, 0.375)[(int(gl_FragCoord.x) & 1) + 2 * (int(gl_FragCoord.y) & 1)];   // fogup.fs averages this 2x2 pattern out
    float mu = dot(d, uSun.xyz), t = t0 + h * jit, T = uCam.w, first = -1.0;
    // Light scattered many times in water droplets: each octave penetrates deeper and forgets direction
    vec3 ph = vec3(mix(hg(mu, 0.75), hg(mu, -0.15), 0.5), 0.55 * mix(hg(mu, 0.4), hg(mu, -0.1), 0.5), 0.34 / (4.0 * PI)) * mix(1.55, 1.15, smoothstep(0.2, 0.7, uSun.y));
    vec3 up = irradiance(vec3(0, 1, 0)), side = irradiance(vec3(uSun.x, 0.1, uSun.z)) * 0.5 + irradiance(vec3(-uSun.x, 0.1, -uSun.z)) * 0.5;
    vec3 amb = mix(up, side, 0.45); amb = mix(vec3(dot(amb, vec3(0.3, 0.55, 0.15))), amb, 0.55); vec3 bounce = amb * vec3(0.42, 0.37, 0.32) + uSunCol.rgb * uSun.y * 0.05;
    // Two noise phases ride the local wind and cross-fade, so fine detail flows with the steam instead of over it
    float f0 = fract(T * 0.9), f1 = fract(T * 0.9 + 0.5), mixw = abs(f0 * 2.0 - 1.0);
    vec3 cB = vec3(0.0), cF = vec3(0.0); float tB = 1.0, tF = 1.0;
    for (int i = 0; i < 230 && t < t1; i++) {
        vec3 p = uCam.xyz + d * t, u = tc(p); vec4 l = textureLod(tLight, u, 0.0);
        if (l.b < 0.004) { t += h * 3.0; continue; }
        float st = h * (1.0 + 1.2 * (1.0 - tB * tF)); {
            vec3 v = clamp(textureLod(tVel, u, 0.0).xyz * 1.1, -30.0, 30.0);
            vec3 a0 = p - v * (f0 - 0.5), a1 = p - v * (f1 - 0.5);
            vec3 n0 = textureLod(tNoise3, a0 * 0.036, 0.0).rgb * 0.64 + textureLod(tNoise3, a0 * 0.13, 0.0).gbr * 0.36, n1 = textureLod(tNoise3, a1 * 0.036 + 0.5, 0.0).rgb * 0.64 + textureLod(tNoise3, a1 * 0.13 + 0.5, 0.0).gbr * 0.36, nv = mix(n0, n1, mixw);
            float n = nv.r; p += (nv - 0.5) * vec3(8.0, 7.0, 8.0) * smoothstep(-1.0, 7.0, p.y);     // folds below the grid's own size
            vec2 f = textureLod(tFog, tc(p), 0.0).rg; float m = f.r + f.g; if (m < 0.002) { t += st; continue; }
            // Billows: rounded lumps with sharp creases bite into the rim, and what is left is opaque almost at once
            float puff = 0.62 * abs(nv.g * 2.0 - 1.0) * 1.9 + 0.5 * abs(n * 2.0 - 1.0) * 1.5, er = smoothstep(0.0, 0.20, m - 0.10 - 0.62 * puff * (1.0 - smoothstep(0.7, 2.4, m)));
            float s = uSize.w * (0.35 + min(m, 2.0)) * er;
            if (s > 1e-5) {
                // Short taps towards the sun shape each billow; the light grid carries the rest
                float near = (textureLod(tFog, tc(p + uSun.xyz * 1.6), 0.0).r * 2.4 + textureLod(tFog, tc(p + uSun.xyz * 4.2 + vec3(0, 0.6, 0)), 0.0).r * 3.2) * uSize.w;
                float tau = 0.8 * l.r + 1.7 * near + 0.9 * puff * smoothstep(0.3, 1.2, m), open = sunOpen(p);
                vec3 c = uSunCol.rgb * dot(ph, vec3(exp(-tau) * open, exp(-tau * 0.45) * mix(0.35, 1.0, open), exp(-tau * 0.16) * mix(0.6, 1.0, open)));
                float ao = exp(-l.g * 0.7 - near * 0.22); c += amb * mix(0.13, 0.80, ao) * (1.0 - 0.45 * puff * smoothstep(0.3, 1.2, m)) + bounce * (1.0 - 0.6 * ao);
                c += flameLight(p, vec3(0, 1, 0), 1.0) * 0.34 * mix(0.35, 1.0, ao);
                c *= mix(vec3(0.95), vec3(0.74, 0.62, 0.50), f.g / m);
                float e = 1.0 - exp(-s * st); if (first < 0.0) first = t;
                if (t < tf) { cF += tF * e * c; tF *= 1.0 - e; } else { cB += tB * e * c; tB *= 1.0 - e; }
                if (tB * tF < 0.012) break;
            }
        }
        t += st;
    }
    if (first < 0.0) return;
    vec3 m = uCam.xyz + d * (first + 10.0);     // aerial haze between eye and steam
    if (tB < 1.0) { float A = 1.0 - tB; oBack = vec4(haze(cB / A, m) * A, A); }
    if (tF < 1.0) { float A = 1.0 - tF; oFront = vec4(haze(cF / A, m) * A, A); }
}
