// Small OpenGL 3.3 layer beside raylib: raylib owns the window, input, meshes,
// images and text; this adds what it does not expose (multisampled float
// targets, uniform blocks, 3D textures, instancing).
#pragma once
#include "raylib.h"
#include "rlgl.h"
#include "vehicle.h"
#include <stdio.h>
#include <stdlib.h>

typedef unsigned int GLu;
typedef struct { float m[16]; } M4;     // column-major

enum {
    GLC_TRIS = 0x0004, GLC_STRIP = 0x0005, GLC_FLOAT = 0x1406, GLC_USHORT = 0x1403, GLC_UBYTE = 0x1401, GLC_UINT = 0x1405, GLC_HALF = 0x140B,
    GLC_DEPTH_TEST = 0x0B71, GLC_BLEND = 0x0BE2, GLC_CULL = 0x0B44, GLC_MSAA = 0x809D, GLC_FRONT = 0x0404, GLC_BACK = 0x0405,
    GLC_LESS = 0x0201, GLC_LEQUAL = 0x0203, GLC_ONE = 1, GLC_ZERO = 0, GLC_SRC_ALPHA = 0x0302, GLC_1_SRC_ALPHA = 0x0303,
    GLC_COLOR_BIT = 0x4000, GLC_DEPTH_BIT = 0x0100, GLC_TEX2D = 0x0DE1, GLC_TEX3D = 0x806F, GLC_TEX0 = 0x84C0,
    GLC_FB = 0x8D40, GLC_FB_READ = 0x8CA8, GLC_FB_DRAW = 0x8CA9, GLC_RB = 0x8D41, GLC_COLOR0 = 0x8CE0, GLC_DEPTH_AT = 0x8D00,
    GLC_R11G11B10F = 0x8C3A, GLC_RGBA16F = 0x881A, GLC_RGBA8 = 0x8058, GLC_RG16F = 0x822F, GLC_RG32F = 0x8230, GLC_RG = 0x8227, GLC_GS = 0x8DD9, GLC_DEPTH32F = 0x8CAC, GLC_DEPTH24 = 0x81A6,
    GLC_RGB = 0x1907, GLC_RGBA = 0x1908, GLC_DEPTH = 0x1902, GLC_NEAREST = 0x2600, GLC_LINEAR = 0x2601, GLC_LINEAR_MIP = 0x2703,
    GLC_MAG = 0x2800, GLC_MIN = 0x2801, GLC_WRAP_S = 0x2802, GLC_WRAP_T = 0x2803, GLC_WRAP_R = 0x8072, GLC_REPEAT = 0x2901, GLC_CLAMP = 0x812F,
    GLC_CMP_MODE = 0x884C, GLC_CMP_FUNC = 0x884D, GLC_CMP_REF = 0x884E, GLC_ANISO = 0x84FE,
    GLC_UBO = 0x8A11, GLC_ARRAY = 0x8892, GLC_ELEMENTS = 0x8893, GLC_DYNAMIC = 0x88E8, GLC_STATIC = 0x88E4,
    GLC_VS = 0x8B31, GLC_FS = 0x8B30, GLC_COMPILED = 0x8B81, GLC_LINKED = 0x8B82, GLC_FB_OK = 0x8CD5,
    GLC_TIME_ELAPSED = 0x88BF, GLC_QRESULT = 0x8866, GLC_QREADY = 0x8867
};

#define GL_FUNCS(X) \
    X(void, Enable, (GLu)) X(void, Disable, (GLu)) X(void, BlendFunc, (GLu, GLu)) X(void, DepthFunc, (GLu)) X(void, DepthMask, (unsigned char)) \
    X(void, CullFace, (GLu)) X(void, Viewport, (int, int, int, int)) X(void, Clear, (GLu)) X(void, ClearColor, (float, float, float, float)) \
    X(void, ColorMask, (unsigned char, unsigned char, unsigned char, unsigned char)) \
    X(void, GenTextures, (int, GLu*)) X(void, BindTexture, (GLu, GLu)) X(void, ActiveTexture, (GLu)) X(void, TexParameteri, (GLu, GLu, int)) \
    X(void, TexImage2D, (GLu, int, int, int, int, int, GLu, GLu, const void*)) X(void, TexImage3D, (GLu, int, int, int, int, int, int, GLu, GLu, const void*)) \
    X(void, DrawBuffers, (int, const GLu*)) \
    X(void, GenerateMipmap, (GLu)) X(void, DeleteTextures, (int, const GLu*)) \
    X(void, GenFramebuffers, (int, GLu*)) X(void, BindFramebuffer, (GLu, GLu)) X(void, FramebufferTexture2D, (GLu, GLu, GLu, GLu, int)) X(void, FramebufferTexture, (GLu, GLu, GLu, int)) \
    X(void, GenRenderbuffers, (int, GLu*)) X(void, BindRenderbuffer, (GLu, GLu)) X(void, RenderbufferStorageMultisample, (GLu, int, GLu, int, int)) \
    X(void, FramebufferRenderbuffer, (GLu, GLu, GLu, GLu)) X(GLu, CheckFramebufferStatus, (GLu)) \
    X(void, BlitFramebuffer, (int, int, int, int, int, int, int, int, GLu, GLu)) X(void, DrawBuffer, (GLu)) X(void, ReadBuffer, (GLu)) \
    X(void, DeleteFramebuffers, (int, const GLu*)) X(void, DeleteRenderbuffers, (int, const GLu*)) \
    X(void, GenVertexArrays, (int, GLu*)) X(void, BindVertexArray, (GLu)) X(void, GenBuffers, (int, GLu*)) X(void, BindBuffer, (GLu, GLu)) \
    X(void, BufferData, (GLu, long, const void*, GLu)) X(void, BufferSubData, (GLu, long, long, const void*)) X(void, BindBufferBase, (GLu, GLu, GLu)) \
    X(void, EnableVertexAttribArray, (GLu)) X(void, VertexAttribPointer, (GLu, int, GLu, unsigned char, int, const void*)) X(void, VertexAttribDivisor, (GLu, GLu)) \
    X(void, DrawArrays, (GLu, int, int)) X(void, DrawElements, (GLu, int, GLu, const void*)) \
    X(void, DrawArraysInstanced, (GLu, int, int, int)) X(void, DrawElementsInstanced, (GLu, int, GLu, const void*, int)) \
    X(GLu, CreateShader, (GLu)) X(void, ShaderSource, (GLu, int, const char* const*, const int*)) X(void, CompileShader, (GLu)) \
    X(void, GetShaderiv, (GLu, GLu, int*)) X(void, GetShaderInfoLog, (GLu, int, int*, char*)) X(GLu, CreateProgram, (void)) \
    X(void, AttachShader, (GLu, GLu)) X(void, LinkProgram, (GLu)) X(void, GetProgramiv, (GLu, GLu, int*)) X(void, GetProgramInfoLog, (GLu, int, int*, char*)) \
    X(void, UseProgram, (GLu)) X(int, GetUniformLocation, (GLu, const char*)) X(GLu, GetUniformBlockIndex, (GLu, const char*)) X(void, UniformBlockBinding, (GLu, GLu, GLu)) \
    X(void, Uniform1i, (int, int)) X(void, Uniform4f, (int, float, float, float, float)) X(void, Uniform4fv, (int, int, const float*)) X(void, UniformMatrix4fv, (int, int, unsigned char, const float*)) \
    X(void, GenQueries, (int, GLu*)) X(void, BeginQuery, (GLu, GLu)) X(void, EndQuery, (GLu)) X(void, GetQueryObjectuiv, (GLu, GLu, GLu*)) \
    X(void, Finish, (void))

#define X(ret, name, args) typedef ret (*PFN_gl##name) args; static PFN_gl##name gl_##name;
GL_FUNCS(X)
#undef X

#ifdef __cplusplus
extern "C" {
#endif
typedef void (*GLproc)(void);
extern GLproc glfwGetProcAddress(const char* name);     // from the GLFW inside libraylib.a
#ifdef __cplusplus
}
#endif

static int gl_load(void) {
    int ok = 1;
#define X(ret, name, args) gl_##name = (PFN_gl##name)glfwGetProcAddress("gl" #name); if (!gl_##name) { fprintf(stderr, "missing gl" #name "\n"); ok = 0; }
    GL_FUNCS(X)
#undef X
    return ok;
}

// --- matrices
static M4 m4_id(void) { M4 r; memset(&r, 0, sizeof r); r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1; return r; }
static M4 m4_mul(M4 a, M4 b) {
    M4 r;
    for (int c = 0; c < 4; c++) for (int i = 0; i < 4; i++) {
        float s = 0; for (int k = 0; k < 4; k++) s += a.m[k * 4 + i] * b.m[c * 4 + k];
        r.m[c * 4 + i] = s;
    }
    return r;
}
static M4 m4_axes(SVec x, SVec y, SVec z, SVec p) {
    M4 r = m4_id();
    r.m[0] = x.x; r.m[1] = x.y; r.m[2] = x.z; r.m[4] = y.x; r.m[5] = y.y; r.m[6] = y.z;
    r.m[8] = z.x; r.m[9] = z.y; r.m[10] = z.z; r.m[12] = p.x; r.m[13] = p.y; r.m[14] = p.z; return r;
}
static M4 m4_pose(SVec p, SQuat q) { return m4_axes(sq_rot(q, sv(1, 0, 0)), sq_rot(q, sv(0, 1, 0)), sq_rot(q, sv(0, 0, 1)), p); }
static M4 m4_move(float x, float y, float z) { M4 r = m4_id(); r.m[12] = x; r.m[13] = y; r.m[14] = z; return r; }
static M4 m4_roty(float a) { return m4_axes(sv(cosf(a), 0, -sinf(a)), sv(0, 1, 0), sv(sinf(a), 0, cosf(a)), sv(0, 0, 0)); }
static M4 m4_rotx(float a) { return m4_axes(sv(1, 0, 0), sv(0, cosf(a), sinf(a)), sv(0, -sinf(a), cosf(a)), sv(0, 0, 0)); }
static M4 m4_persp(float fovy, float asp, float n, float f) {
    M4 r; memset(&r, 0, sizeof r); float t = 1.0f / tanf(fovy * 0.5f);
    r.m[0] = t / asp; r.m[5] = t; r.m[10] = -(f + n) / (f - n); r.m[11] = -1; r.m[14] = -2 * f * n / (f - n); return r;
}
static M4 m4_ortho(float h, float n, float f) {
    M4 r = m4_id(); r.m[0] = r.m[5] = 1.0f / h; r.m[10] = -2.0f / (f - n); r.m[14] = -(f + n) / (f - n); return r;
}
static M4 m4_look(SVec eye, SVec at, SVec up) {
    SVec z = sv_norm(sv_sub(eye, at)), x = sv_norm(sv_cross(up, z)), y = sv_cross(z, x);
    M4 r = m4_id();
    r.m[0] = x.x; r.m[4] = x.y; r.m[8] = x.z; r.m[1] = y.x; r.m[5] = y.y; r.m[9] = y.z; r.m[2] = z.x; r.m[6] = z.y; r.m[10] = z.z;
    r.m[12] = -sv_dot(x, eye); r.m[13] = -sv_dot(y, eye); r.m[14] = -sv_dot(z, eye); return r;
}
static M4 m4_rigid_inv(M4 a) {      // rotation + translation only
    M4 r = m4_id();
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r.m[j * 4 + i] = a.m[i * 4 + j];
    for (int i = 0; i < 3; i++) r.m[12 + i] = -(r.m[i] * a.m[12] + r.m[4 + i] * a.m[13] + r.m[8 + i] * a.m[14]);
    return r;
}
static M4 m4_inv(M4 a) {            // general, Gauss-Jordan
    float s[4][8];
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { s[i][j] = a.m[j * 4 + i]; s[i][j + 4] = i == j; }
    for (int c = 0; c < 4; c++) {
        int p = c; for (int i = c + 1; i < 4; i++) if (fabsf(s[i][c]) > fabsf(s[p][c])) p = i;
        for (int j = 0; j < 8; j++) { float t = s[c][j]; s[c][j] = s[p][j]; s[p][j] = t; }
        float d = 1.0f / s[c][c]; for (int j = 0; j < 8; j++) s[c][j] *= d;
        for (int i = 0; i < 4; i++) if (i != c) { float f = s[i][c]; for (int j = 0; j < 8; j++) s[i][j] -= f * s[c][j]; }
    }
    M4 r; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) r.m[j * 4 + i] = s[i][j + 4];
    return r;
}

// --- programs. Files live in <dir>; "a+b" concatenates sources.
static char* gl_source(const char* dir, const char* list, const char* defs) {
    size_t cap = 1 << 16, len = 0; char* out = (char*)malloc(cap); char name[64], path[512];
    len += snprintf(out, cap, "#version 330 core\n%s\n", defs);
    while (*list) {
        int k = 0; while (*list && *list != '+' && k < 63) name[k++] = *list++;
        name[k] = 0; if (*list == '+') list++;
        snprintf(path, sizeof path, "%s/%s", dir, name);
        char* t = LoadFileText(path);
        if (!t) { fprintf(stderr, "cannot read %s\n", path); exit(1); }
        len += snprintf(out + len, cap - len, "#line 1\n%s\n", t);
        UnloadFileText(t);
    }
    return out;
}
static GLu gl_stage(GLu type, const char* dir, const char* list, const char* defs) {
    char* src = gl_source(dir, list, defs); const char* s = src; GLu h = gl_CreateShader(type); int ok; char log[2048];
    gl_ShaderSource(h, 1, &s, NULL); gl_CompileShader(h); gl_GetShaderiv(h, GLC_COMPILED, &ok);
    if (!ok) { gl_GetShaderInfoLog(h, sizeof log, NULL, log); fprintf(stderr, "shader %s [%s]:\n%s\n", list, defs, log); exit(1); }
    free(src); return h;
}
enum { TU_SKY, TU_NOISE, TU_SHADOW, TU_A, TU_B, TU_C, TU_D, TU_E, TU_F, TU_G };     // fixed texture units
static GLu gl_program_gs(const char* dir, const char* vs, const char* gs, const char* fs, const char* defs) {
    GLu p = gl_CreateProgram(); int ok; char log[2048];
    gl_AttachShader(p, gl_stage(GLC_VS, dir, vs, defs)); if (gs) gl_AttachShader(p, gl_stage(GLC_GS, dir, gs, defs)); gl_AttachShader(p, gl_stage(GLC_FS, dir, fs, defs));
    gl_LinkProgram(p); gl_GetProgramiv(p, GLC_LINKED, &ok);
    if (!ok) { gl_GetProgramInfoLog(p, sizeof log, NULL, log); fprintf(stderr, "link %s: %s\n", fs, log); exit(1); }
    GLu b = gl_GetUniformBlockIndex(p, "Frame"); if (b != 0xFFFFFFFFu) gl_UniformBlockBinding(p, b, 0);
    gl_UseProgram(p);
    static const char* nm[] = {"tSky", "tNoise", "tShadow", "tSrc", "tDepth", "tPuff", "tNoise3", "tBloom", "tFog", "tPrs", "tCurl", "tLight", "tVel", "tSolid", "tNew"};
    static const int un[] = {TU_SKY, TU_NOISE, TU_SHADOW, TU_A, TU_B, TU_C, TU_C, TU_B, TU_A, TU_B, TU_D, TU_D, TU_E, TU_F, TU_G};
    for (int i = 0; i < 15; i++) { int l = gl_GetUniformLocation(p, nm[i]); if (l >= 0) gl_Uniform1i(l, un[i]); }
    return p;
}
static GLu gl_program(const char* dir, const char* vs, const char* fs, const char* defs) { return gl_program_gs(dir, vs, NULL, fs, defs); }
static void gl_bind(int unit, GLu target, GLu tex) { gl_ActiveTexture(GLC_TEX0 + unit); gl_BindTexture(target, tex); }
static GLu gl_tex2d(int w, int h, GLu ifmt, GLu fmt, GLu type, const void* px, GLu minf, GLu magf, GLu wrap, int mips) {
    GLu t; gl_GenTextures(1, &t); gl_bind(TU_C, GLC_TEX2D, t);
    gl_TexImage2D(GLC_TEX2D, 0, ifmt, w, h, 0, fmt, type, px);
    if (mips) gl_GenerateMipmap(GLC_TEX2D);
    gl_TexParameteri(GLC_TEX2D, GLC_MIN, minf); gl_TexParameteri(GLC_TEX2D, GLC_MAG, magf);
    gl_TexParameteri(GLC_TEX2D, GLC_WRAP_S, wrap); gl_TexParameteri(GLC_TEX2D, GLC_WRAP_T, wrap);
    return t;
}
