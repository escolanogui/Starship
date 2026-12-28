layout(location = 0) in vec4 aA;    // position, size
layout(location = 1) in vec4 aB;    // rgb tint, alpha
layout(location = 2) in vec4 aC;    // rotation, atlas cell, stretch, -
uniform mat4 uViewM;
out vec2 q; out vec4 tint; out vec3 wp; flat out vec2 cell; flat out vec2 rot; flat out float size; flat out float emit;
void main() {
    q = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
    float c = cos(aC.x), s = sin(aC.x); rot = vec2(c, s);
    vec3 X = vec3(uViewM[0][0], uViewM[1][0], uViewM[2][0]), Y = vec3(uViewM[0][1], uViewM[1][1], uViewM[2][1]);
    vec2 r = vec2(c * q.x - s * q.y, s * q.x + c * q.y) * aA.w;
    wp = aA.xyz + X * r.x + Y * r.y; tint = aB; size = aA.w; emit = aC.w;
    cell = vec2(mod(aC.y, 2.0), floor(aC.y / 2.0));
    gl_Position = uVP * vec4(wp, 1.0);
}
