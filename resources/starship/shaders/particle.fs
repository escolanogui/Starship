in vec2 q; in vec4 tint; in vec3 wp; flat in vec2 cell; flat in vec2 rot; flat in float size; flat in float emit;
out vec4 o;
uniform sampler2D tPuff, tDepth; uniform mat4 uViewM;
float lin(float z) { float n = uView.z, f = uView.w; return 2.0 * n * f / (f + n - (2.0 * z - 1.0) * (f - n)); }
void main() {
    vec4 t = texture(tPuff, (q * 0.5 + 0.5 + cell) * 0.5);  // xy normal, z density, w alpha
    float zp = lin(gl_FragCoord.z), zs = lin(texelFetch(tDepth, ivec2(gl_FragCoord.xy), 0).r);
    float a = t.w * tint.a * smoothstep(0.0, size * 0.6 + 0.2, zs - zp) * smoothstep(0.5, 6.0, zp) * smoothstep(-1.0, size * 0.35, wp.y);
    if (a < 0.003) discard;
    vec2 n2 = t.xy * 2.0 - 1.0; n2 = vec2(rot.x * n2.x - rot.y * n2.y, rot.y * n2.x + rot.x * n2.y);
    vec3 X = vec3(uViewM[0][0], uViewM[1][0], uViewM[2][0]), Y = vec3(uViewM[0][1], uViewM[1][1], uViewM[2][1]), Z = vec3(uViewM[0][2], uViewM[1][2], uViewM[2][2]);
    vec3 N = normalize(X * n2.x + Y * n2.y + Z * sqrt(max(1.0 - dot(n2, n2), 0.05))), V = normalize(uCam.xyz - wp);
    float wrap = max(dot(N, uSun.xyz) * 0.6 + 0.4, 0.0), fwd = pow(max(dot(-V, uSun.xyz), 0.0), 6.0);
    vec3 c = tint.rgb * (uSunCol.rgb / PI * (wrap * mix(0.55, 1.0, t.z) + 0.9 * fwd * (1.0 - t.w)) + irradiance(N) * mix(0.75, 1.0, t.z));
    vec3 f = flameLight(wp, N, 0.45) * 0.42; c += tint.rgb * (f + emit);
    o = vec4(haze(c, wp) * a, a);
}
