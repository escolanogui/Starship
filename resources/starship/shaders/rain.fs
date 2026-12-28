in vec2 q; flat in float fade; in float vz; out vec4 o;
uniform sampler2D tDepth;
float lin(float z) { float n = uView.z, f = uView.w; return 2.0 * n * f / (f + n - (2.0 * z - 1.0) * (f - n)); }
void main() {
    if (vz < uView.z || vz > lin(texelFetch(tDepth, ivec2(gl_FragCoord.xy), 0).r)) discard;
    float a = fade * (1.0 - q.x * q.x) * (1.0 - abs(q.y)) * 0.34;
    vec3 c = irradiance(vec3(0, 1, 0)) * 1.5 + vec3(0.02) + FLAME * min(uPlume0.w * 0.00012, 0.05);
    o = vec4(c * a, a);
}
