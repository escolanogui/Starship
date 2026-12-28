// Ray-marched exhaust. Opaque depth is read from the resolved scene.
in vec3 wp; out vec4 o;
uniform sampler2D tDepth; uniform sampler3D tNoise3;
uniform mat4 uInv;      // world -> plume frame
uniform vec4 uBox, uShape;  // uShape: cluster radius, flame length, power 0..1, wrap 0..1
uniform vec4 uFlow;     // xyz sideways flow in plume frame, w engine count
uniform int uSteps;
uniform vec4 uJets[3]; // ship only: xz of each lit nozzle in the plume frame, w 1 if lit
float lin(float z) { float n = uView.z, f = uView.w; return 2.0 * n * f / (f + n - (2.0 * z - 1.0) * (f - n)); }

void main() {
    vec3 rd = wp - uCam.xyz; float tb = length(rd); rd /= tb;
    vec3 fw = normalize((uInvVP * vec4(0, 0, 1, 1)).xyz);
    float zs = lin(texelFetch(tDepth, ivec2(gl_FragCoord.xy), 0).r) / max(dot(rd, fw), 1e-3);
    vec3 ro = (uInv * vec4(uCam.xyz, 1.0)).xyz, d = mat3(uInv) * rd;
    // Clip to the box
    vec3 lo = vec3(-uBox.x, uBox.z, -uBox.x), hi = vec3(uBox.x, uBox.y, uBox.x), iv = 1.0 / d;
    vec3 a = (lo - ro) * iv, b = (hi - ro) * iv, mn = min(a, b), mx = max(a, b);
    float t0 = max(max(mn.x, max(mn.y, mn.z)), 0.0), t1 = min(min(mx.x, min(mx.y, mx.z)), zs);
    if (t1 <= t0) discard;
    float R = uShape.x, L = uShape.y, P = uShape.z, W = uShape.w, T = uCam.w;
    float dt = (t1 - t0) / float(uSteps), t = t0 + dt * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    vec3 acc = vec3(0.0); float tr = 1.0;
    for (int i = 0; i < uSteps; i++, t += dt) {
        vec3 p = ro + d * t; float s = -p.y, k = max(s / L, 0.0), wy = uCam.y + rd.y * t;     // s: metres downstream
        if (wy < 0.0 || k > 1.15 || s < 0.0) continue;
        p.xz -= uFlow.xz * s * abs(s) * 0.0004;              // bend with the crosswind
        vec3 q = vec3(p.x, p.y + T * 95.0, p.z);
        vec3 n = texture(tNoise3, q * vec3(0.055, 0.022, 0.055)).rgb, n2 = texture(tNoise3, q * vec3(0.19, 0.075, 0.19) + 0.3).rgb;
        if (uJets[0].w + uJets[1].w + uJets[2].w > 0.5) {
            // Clean methane flame: one thin violet jet per engine, see-through, with a chain of shock cones; pink where it breaks up
            float fray = smoothstep(0.35, 1.0, k), den = 0.0, dia = 0.0, disc = 0.0;
            vec2 wob = (n.rg - 0.5) * (0.5 + 5.0 * fray) * smoothstep(0.05, 0.6, k);
            for (int e = 0; e < 3; e++) if (uJets[e].w > 0.5) {
                float rho = length(p.xz - uJets[e].xz * (1.0 + 0.012 * s) - wob), r = 0.62 + 0.030 * s * (1.0 + 0.6 * fray);
                float x = rho / r; den += exp(-x * x * 1.5) * 0.62 / r;
                float cell = 3.7, f = fract(s / cell - 0.25); // each cone points upstream and ends in a bright disc
                dia += smoothstep(0.62 * f + 0.05, 0.62 * f - 0.22, x) * smoothstep(0.30, 0.95, f) * smoothstep(1.0, 0.97, f) * exp(-s / 13.0) * step(cell * 0.25, s);
                disc += smoothstep(0.62, 0.40, rho) * smoothstep(0.9, 0.1, s);
            }
            float end = 1.0 - smoothstep(0.45 + 0.5 * n.b, 0.80 + 0.35 * n.b, k), lump = mix(1.0, 0.45 + 1.1 * n2.r, 0.35 + 0.65 * fray);
            den *= end * lump; dia *= end * end * smoothstep(0.75, 0.35, k);
            vec3 c = mix(vec3(0.50, 0.42, 1.0), vec3(1.0, 0.40, 0.36), smoothstep(0.30, 0.95, k + 0.35 * (n.g - 0.5)));
            c = mix(c, vec3(0.95, 0.60, 0.80), 0.45 * exp(-s * 0.35));
            vec3 em = (c * den * 1.15 * (1.0 + 0.5 * fray) + vec3(0.80, 0.78, 1.0) * dia * 3.6) * (0.55 + 0.45 * P) + vec3(1.0, 0.96, 0.92) * disc * 26.0;
            float ab = 1.0 - exp(-den * 0.14 * dt);
            acc += tr * em * dt; tr *= 1.0 - ab;
            continue;
        }
        // Booster: the jets merge into one narrow, sooty column that keeps its width and ends in torn shreds
        float gnd = smoothstep(16.0, 0.0, wy), turb = smoothstep(0.05, 0.6, k) + W;
        p.xz -= (n.rb - 0.5) * 7.0 * smoothstep(0.15, 1.0, k) * (1.0 + W);
        float r = R * (0.80 + 0.20 * smoothstep(0.0, 0.05, k)) + 0.016 * s; r *= 1.0 + 2.2 * gnd * gnd + W * 0.55 * smoothstep(0.0, 0.25, k);
        r *= 1.0 - 0.80 * smoothstep(0.50, 1.10, k + 0.5 * (n.g - 0.5));
        float e = 1.0 - length(p.xz) / max(r * (1.0 + turb * ((n.r - 0.5) * 0.7 + (n2.r - 0.5) * 1.1)), 0.05), den = smoothstep(0.0, 0.40, e);
        den *= 1.0 - smoothstep(0.70 + 0.4 * (n2.g - 0.5), 1.05, k + 0.3 * (n2.b - 0.5));
        if (den <= 0.0) continue;
        float core = smoothstep(0.10, 0.80, e), cell = R * 1.6 + 1.2, dia = pow(max(0.0, cos(s / cell * PI)), 6.0) * exp(-s / (cell * 2.6)) * core;
        float heat = clamp(0.50 + 0.42 * core + 0.35 * (n2.g - 0.5) - 0.62 * smoothstep(0.25, 1.05, k), 0.0, 1.0);
        vec3 c = mix(vec3(0.90, 0.17, 0.02), vec3(1.0, 0.43, 0.09), smoothstep(0.08, 0.42, heat));
        c = mix(c, vec3(1.0, 0.78, 0.44), smoothstep(0.45, 0.92, heat));
        c = mix(c, vec3(1.0, 0.62, 0.55), 0.60 * (1.0 - smoothstep(0.02, 0.35, k)));       // pinkish before the soot starts to burn
        vec3 em = c * den * (2.6 + 11.0 * heat * heat) * (0.55 + 0.45 * P) + vec3(1.0, 0.82, 0.68) * dia * 16.0;
        float ab = 1.0 - exp(-den * mix(0.35, 0.75, core) * dt * 1.4);
        acc += tr * em * ab; tr *= 1.0 - ab * 0.85;
        if (tr < 0.02) break;
    }
    o = vec4(acc * exp(-uHull1.w * t0 * 0.5), 1.0 - tr);
}
