in vec2 vUV; out vec4 o;
uniform sampler2D tSrc; uniform vec4 uP;    // xy source texel, z mode (0 first down, 1 down, 2 up), w radius
vec3 S(vec2 d) { return textureLod(tSrc, vUV + d * uP.xy, 0.0).rgb; }
void main() {
    if (uP.z < 1.5) {
        vec3 a = S(vec2(-1, -1)), b = S(vec2(1, -1)), c = S(vec2(-1, 1)), d = S(vec2(1, 1)), e = S(vec2(0));
        vec3 m = (a + b + c + d) * 0.125 + e * 0.125 + (S(vec2(-2, 0)) + S(vec2(2, 0)) + S(vec2(0, -2)) + S(vec2(0, 2))) * 0.09375;
        if (uP.z < 0.5) { m = min(m, vec3(60.0)); float l = max(m.r, max(m.g, m.b)); m *= smoothstep(1.2, 5.0, l); }
        o = vec4(m, 1.0);
    } else {
        float r = uP.w;
        o = vec4((S(vec2(-r, -r)) + S(vec2(r, -r)) + S(vec2(-r, r)) + S(vec2(r, r))) * 0.0625 + (S(vec2(-r, 0)) + S(vec2(r, 0)) + S(vec2(0, -r)) + S(vec2(0, r))) * 0.125 + S(vec2(0)) * 0.25, 1.0);
    }
}
