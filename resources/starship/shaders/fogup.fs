// Half-resolution fog to full resolution, weighted by depth so edges stay crisp.
in vec2 vUV; out vec4 o;
uniform sampler2D tSrc, tDepth;
float lin(float z) { float n = uView.z, f = uView.w; return 2.0 * n * f / (f + n - (2.0 * z - 1.0) * (f - n)); }
void main() {
    vec2 p = gl_FragCoord.xy * 0.5 - 0.25; ivec2 b = ivec2(floor(p)), hi = textureSize(tSrc, 0) - 1; vec2 f = p - vec2(b);
    float z = lin(texelFetch(tDepth, ivec2(gl_FragCoord.xy), 0).r), ws = 0.0; vec4 s = vec4(0.0);
    for (int y = -1; y <= 2; y++) for (int x = -1; x <= 2; x++) {      // 4x4 tent also averages out the ray jitter
        ivec2 q = clamp(b + ivec2(x, y), ivec2(0), hi); vec2 k = max(1.0 - abs(vec2(x, y) - f) * 0.5, 0.0);
        float zq = lin(texelFetch(tDepth, q * 2, 0).r), w = k.x * k.y / (0.02 + abs(min(zq, 900.0) - min(z, 900.0)) / min(z, 900.0)) + 1e-5;
        s += texelFetch(tSrc, q, 0) * w; ws += w;
    }
    o = s / ws; if (o.a < 0.002) discard;
}
