in vec2 vUV; out vec4 o;
uniform sampler2D tSrc, tBloom; uniform vec4 uP;    // exposure, bloom, vignette, grain
vec3 aces(vec3 x) {     // fitted ACES (Hill)
    x = mat3(0.59719, 0.07600, 0.02840, 0.35458, 0.90834, 0.13383, 0.04823, 0.01566, 0.83777) * x;
    x = (x * (x + 0.0245786) - 0.000090537) / (x * (0.983729 * x + 0.4329510) + 0.238081);
    return clamp(mat3(1.60475, -0.10208, -0.00327, -0.53108, 1.10813, -0.07276, -0.07367, -0.00605, 1.07602) * x, 0.0, 1.0);
}
void main() {
    vec3 c = textureLod(tSrc, vUV, 0.0).rgb;
    // Shimmer in the hot air is left out; bloom carries the flame's glare
    c = c + textureLod(tBloom, vUV, 0.0).rgb * uP.y;
    vec2 d = vUV - 0.5; c *= 1.0 - uP.z * dot(d, d);
    c = aces(c * uP.x);
    c = mix(c * 12.92, 1.055 * pow(max(c, 1e-5), vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
    c += (fract(52.9829189 * fract(dot(gl_FragCoord.xy + fract(uCam.w) * 61.0, vec2(0.06711056, 0.00583715)))) - 0.5) * uP.w;
    o = vec4(c, 1.0);
}
