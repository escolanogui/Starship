// Shared by every program. One uniform block per frame.
layout(std140) uniform Frame {
    mat4 uVP;
    mat4 uShadowVP;
    mat4 uInvVP;        // camera-relative
    vec4 uCam;          // xyz eye, w time (s)
    vec4 uSun;          // xyz direction to the sun, w shadow half-extent (m)
    vec4 uSunCol;       // rgb, w ambient scale
    vec4 uPlume0;       // xyz nozzle plane, w glow intensity
    vec4 uPlume1;       // xyz flame end, w cluster radius
    vec4 uHull0;        // xyz vehicle base, w radius
    vec4 uHull1;        // xyz vehicle nose, w fog density
    vec4 uView;         // width, height, near, far
    vec4 uWind;         // xyz wind, w wetness of the pad 0..1
    vec4 uStorm;        // x lightning 0..1, y its azimuth, z its shape, w 1 in a storm
};
uniform sampler2D tSky;     // equirect radiance, mip = blur
uniform sampler2D tNoise;   // tileable: r fbm, g fbm fine, ba gradient of r
uniform sampler2DShadow tShadow;

const float PI = 3.14159265;
#define FLAME (uPlume1.w < 1.7 ? vec3(0.62, 0.50, 1.0) : vec3(1.0, 0.36, 0.09))     // ship: clean violet flame; booster: sooty

vec2 skyUV(vec3 d) {
    float e = asin(clamp(d.y, -1.0, 1.0)) / (0.5 * PI);
    return vec2(atan(d.z, d.x) / (2.0 * PI) + 0.5, 0.5 + 0.5 * sign(e) * sqrt(abs(e)));
}
vec3 skyDir(vec2 uv) {
    float s = uv.y * 2.0 - 1.0, e = sign(s) * s * s * 0.5 * PI, a = (uv.x - 0.5) * 2.0 * PI;
    return vec3(cos(e) * cos(a), sin(e), cos(e) * sin(a));
}
// Lightning lights the cloud deck, strongest around the strike
vec3 flashSky(vec3 d) {
    if (uStorm.x <= 0.0) return vec3(0.0);
    float near = max(dot(normalize(vec3(d.x, 0.0, d.z) + 1e-4), vec3(cos(uStorm.y), 0.0, sin(uStorm.y))), 0.0);
    return vec3(0.62, 0.74, 1.0) * uStorm.x * (0.10 + 0.55 * pow(near, 6.0)) * smoothstep(-0.25, 0.25, d.y);
}
vec3 sky(vec3 d, float lod) { return textureLod(tSky, skyUV(d), lod).rgb + flashSky(d); }
vec3 irradiance(vec3 n) { return (sky(normalize(n + vec3(0.0, 0.35, 0.0)), 6.0) * 0.6 + sky(vec3(0, 1, 0), 6.0) * 0.4) * uSunCol.w; }

float hash(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }

// Slow swing of the shoreline away from the site (m); mirrored by coast() in render.h
float coast(float z) { return smoothstep(1700.0, 4200.0, abs(z)) * (230.0 * sin(z * 0.00075 + 0.9) + 90.0 * sin(z * 0.0021)); }

vec3 haze(vec3 col, vec3 wp) {
    vec3 v = wp - uCam.xyz;
    float d = length(v), H = 550.0;
    v /= max(d, 1e-3);
    // Exponential-height fog, integrated along the ray
    float k = v.y * d / H;
    float t = uHull1.w * d * exp(-max(uCam.y, 0.0) / H) * (abs(k) > 1e-3 ? (1.0 - exp(-k)) / k : 1.0);
    vec3 h = normalize(vec3(v.x, max(v.y, 0.0) + 0.035, v.z));
    return mix(sky(h, 3.0), col, exp(-t));
}

float shadow(vec3 wp, vec3 n) {
    vec4 s = uShadowVP * vec4(wp + n * 0.18, 1.0);
    vec3 p = s.xyz * 0.5 + 0.5;
    vec2 e = abs(s.xy);
    float edge = max(max(e.x, e.y), abs(s.z));
    if (edge > 1.0) return 1.0;
    float r = 0.0, o = 1.1 / 2048.0;
    for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++)
        r += texture(tShadow, vec3(p.xy + vec2(i, j) * o, p.z - 0.0006));
    return mix(r / 9.0, 1.0, smoothstep(0.85, 1.0, edge));
}

// Light thrown by the flame: three points along it.
vec3 flameLight(vec3 wp, vec3 n, float wrap) {
    if (uPlume0.w <= 0.0) return vec3(0.0);
    float s = 0.0;
    for (int i = 0; i < 3; i++) {
        vec3 l = mix(uPlume0.xyz, uPlume1.xyz, 0.12 + 0.33 * float(i)) - wp;
        l.y = max(l.y, 2.0 - wp.y);
        float d2 = dot(l, l) + 30.0;
        s += max(dot(n, l) / sqrt(d2) * (1.0 - wrap) + wrap, 0.0) / d2;
    }
    return FLAME * vec3(1.0, 0.92, 0.8) * s * uPlume0.w;
}

float ggx(vec3 n, vec3 h, float a) {
    float d = max(dot(n, h), 0.0); d = d * d * (a * a - 1.0) + 1.0;
    return a * a / (PI * d * d);
}
