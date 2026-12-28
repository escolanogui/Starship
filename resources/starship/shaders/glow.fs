// Air glow around the flame, from closest approach of the view ray to its axis.
in vec2 vUV; out vec4 o;
void main() {
    vec4 q = uInvVP * vec4(vUV * 2.0 - 1.0, 1.0, 1.0); vec3 d = normalize(q.xyz / q.w), s = vec3(0.0);
    float g = 0.0;
    for (int i = 0; i < 4; i++) {
        vec3 c = mix(uPlume0.xyz, uPlume1.xyz, 0.1 + 0.25 * float(i)) - uCam.xyz; float a = dot(c, d);
        if (a > 0.0) { vec3 k = c - d * a; g += 1.0 / (dot(k, k) + 60.0 + a * 0.02); }
    }
    o = vec4(FLAME * g * uPlume0.w * 0.010, 0.0);
}
