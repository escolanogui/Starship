// Raindrops as short streaks in a box that travels with the camera; no vertex data.
uniform vec4 uRain, uFall;      // how far the rain has moved, w box size (m); fall velocity, w drops
out vec2 q; flat out float fade; out float vz;
float h1(float n) { return fract(sin(n * 12.9898) * 43758.5453); }
void main() {
    float i = float(gl_InstanceID), L = uRain.w; vec3 h = vec3(h1(i + 0.1), h1(i + 17.3), h1(i + 41.7));
    vec3 f = normalize((uInvVP * vec4(0, 0, 1, 1)).xyz), c = uCam.xyz + f * L * 0.5;
    vec3 p = c + (fract(h + (uRain.xyz - c) / L) - 0.5) * L;
    vec3 dir = normalize(uFall.xyz), to = p - uCam.xyz; float d = length(to), len = L * 0.028 * (0.6 + 0.8 * h.x);
    vec3 side = normalize(cross(dir, to)); float w = d * 0.0008;
    q = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
    p += side * q.x * w + dir * q.y * len;
    fade = smoothstep(0.03, 0.12, d / L) * smoothstep(1.0, 0.6, d / L); vz = dot(p - uCam.xyz, f);
    gl_Position = uVP * vec4(p, 1.0);
}
