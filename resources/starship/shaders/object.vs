layout(location = 0) in vec3 aPos; layout(location = 1) in vec2 aUV; layout(location = 2) in vec3 aN; layout(location = 3) in vec4 aCol;
#ifdef INSTANCED
layout(location = 6) in vec4 aI0; layout(location = 7) in vec4 aI1; layout(location = 8) in vec4 aI2; layout(location = 9) in vec4 aI3;
#else
uniform mat4 uModel;
#endif
out vec3 wp; out vec3 op; out vec3 nrm; out vec4 col; out vec2 uv; flat out float heat;
void main() {
#ifdef INSTANCED
    mat4 M = mat4(vec4(aI0.xyz, 0), vec4(aI1.xyz, 0), vec4(aI2.xyz, 0), vec4(aI3.xyz, 1)); heat = aI3.w;
#else
    mat4 M = uModel; heat = 0.0;
#endif
    vec4 w = M * vec4(aPos, 1.0);
    wp = w.xyz; op = aPos; nrm = mat3(M) * aN; col = aCol; uv = aUV;
#ifdef DEPTH
    gl_Position = uShadowVP * w;
#else
    gl_Position = uVP * w;
#endif
}
