const float WATER_Y = -1.0;
// Height field of the coastal flats: pad, dunes, beach, tidal lagoons.
float terrain(vec2 p, out float veg) {
    vec4 n = textureLod(tNoise, p / 2600.0 + 0.13, 0.0), k = textureLod(tNoise, p / 610.0 + 0.41, 0.0), f = textureLod(tNoise, p / 97.0, 0.0);
    // Marsh: hovering around the water line
    float h = -1.35 + 2.6 * (n.r - 0.42) + 1.5 * (k.r - 0.5) + 0.35 * (f.r - 0.5);
    float d = length(p);
    h += 0.7 * smoothstep(1500.0, 500.0, d) + 3.0 * smoothstep(2200.0, 3600.0, -p.x) + 2.2 * smoothstep(3300.0, 4700.0, abs(p.y));
    veg = smoothstep(-0.95, -0.45, h) * smoothstep(0.32, 0.52, k.r * 0.6 + f.r * 0.4 + 0.08);
    // The broad lagoon north of the site, crossed by grass bars
    float lg = smoothstep(430.0, 640.0, p.y + 120.0 * (k.r - 0.5)) * smoothstep(1650.0, 1540.0, p.y) * smoothstep(1500.0, 1000.0, abs(p.x));
    float bar = smoothstep(0.62, 0.85, sin(p.y * 0.0125 + 2.2 * n.g + 1.4 * k.r + 0.3) * 0.5 + 0.5) * smoothstep(1330.0, 1230.0, p.y);
    h = mix(h, mix(-1.75, -0.35 + 0.5 * f.r, bar), lg); veg = mix(veg, bar * smoothstep(-0.75, -0.4, h), lg);
    // Gulf side: dune ridge, beach, sea bed
    float x = p.x + 46.0 * (k.r - 0.5) + 60.0 * (n.r - 0.5) + coast(p.y);
    float dune = smoothstep(235.0, 300.0, x) * smoothstep(372.0, 335.0, x);
    h = mix(h, 0.2 + dune * (1.2 + 4.6 * k.g * f.r * 2.0), smoothstep(150.0, 260.0, x));
    veg *= smoothstep(345.0, 325.0, x);
    float b = smoothstep(345.0, 470.0, x);
    h = mix(h, -3.2, b * b * (3.0 - 2.0 * b));
    // Built-up pad
    vec2 q = max(abs(p - vec2(-46.0, 4.0)) - vec2(140.0, 113.0), 0.0);
    float pad = 1.0 - smoothstep(4.0, 34.0, length(q));
    q = max(abs(p - vec2(-20.0, -330.0)) - vec2(70.0, 60.0), 0.0);
    pad = max(pad, 1.0 - smoothstep(4.0, 34.0, length(q)));      // neighbouring pad
    // Access road running inland
    float road = (1.0 - smoothstep(7.0, 26.0, abs(p.y + 150.0 + 22.0 * sin(p.x * 0.0012)))) * step(p.x, 330.0);
    h = mix(h, 0.0, max(pad, road * 0.98));
    veg *= 1.0 - max(pad, smoothstep(0.3, 0.8, road));
    return h;
}
