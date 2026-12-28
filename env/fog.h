// Pad steam: a small fluid simulation on the GPU (sim.fs), drawn by fog.fs. The exhaust enters it as a jet with the
// engines' real thrust, so the steam is blown apart by the flow and not animated by hand.
#pragma once
#include "fx.h"

enum { SIM_SOLID, SIM_CURL, SIM_VEL, SIM_DIV, SIM_JACOBI, SIM_PROJECT, SIM_CARRY, SIM_STEAM, SIM_LIGHT, NUM_SIM };
enum { V3_VEL, V3_VEL2, V3_CURL, V3_PRS, V3_PRS2, V3_SOLID, V3_LIGHT, V3_DEN, V3_DEN2, V3_DEN3, NUM_V3 };
static const float FOG_SIZE[3] = {416, 104, 416}, FOG_LO[3] = {-178, -3.25f, -208};    // m; the lowest layer is ground
#define FOG_SIGMA 0.26f         // extinction (1/m) at density 1

typedef struct {
    GLu t[NUM_V3], f[NUM_V3], p[NUM_SIM]; int u[NUM_SIM][6];
    int nx, ny, iters, reset, odd; float live, wet, time;        // live: seconds of simulation left without a source
    GLu fb, back, front; int w, h;
} Fog;

static void fog_tex(Fog* g, int i, GLu ifmt, GLu fmt, int k) {
    gl_GenTextures(1, &g->t[i]); gl_bind(TU_C, GLC_TEX3D, g->t[i]); gl_TexImage3D(GLC_TEX3D, 0, ifmt, g->nx * k, g->nx * k, g->ny * k, 0, fmt, GLC_FLOAT, NULL);
    int flt = i == V3_PRS || i == V3_PRS2 || i == V3_SOLID ? GLC_NEAREST : GLC_LINEAR;
    gl_TexParameteri(GLC_TEX3D, GLC_MIN, flt); gl_TexParameteri(GLC_TEX3D, GLC_MAG, flt); gl_TexParameteri(GLC_TEX3D, GLC_WRAP_S, GLC_CLAMP); gl_TexParameteri(GLC_TEX3D, GLC_WRAP_T, GLC_CLAMP); gl_TexParameteri(GLC_TEX3D, GLC_WRAP_R, GLC_CLAMP);
    gl_GenFramebuffers(1, &g->f[i]); gl_BindFramebuffer(GLC_FB, g->f[i]); gl_FramebufferTexture(GLC_FB, GLC_COLOR0, g->t[i], 0);
    if (gl_CheckFramebufferStatus(GLC_FB) != GLC_FB_OK) fprintf(stderr, "steam volume %d incomplete\n", i);
    gl_Viewport(0, 0, g->nx * k, g->nx * k); gl_ClearColor(0, 0, 0, 0); gl_Clear(GLC_COLOR_BIT);
}
static void fog_pass(Fog* g, int prog, int dst, int k) {
    gl_UseProgram(g->p[prog]); gl_BindFramebuffer(GLC_FB, g->f[dst]); gl_Viewport(0, 0, g->nx * k, g->nx * k); gl_DrawArraysInstanced(GLC_TRIS, 0, 3, g->ny * k);
}
static void fog_swap(Fog* g, int a, int b) { GLu t = g->t[a]; g->t[a] = g->t[b]; g->t[b] = t; t = g->f[a]; g->f[a] = g->f[b]; g->f[b] = t; }
static void fog_init(Fog* g, const char* dir, int quality, GLu vao) {
    static const int NX[3] = {80, 96, 128}, IT[3] = {14, 18, 24}; g->nx = NX[quality]; g->ny = g->nx / 4; g->iters = IT[quality]; g->reset = 1;
    static const char* def[NUM_SIM] = {"#define SOLID", "#define CURL", "#define VELOCITY", "#define DIVERGE", "#define JACOBI", "#define PROJECT", "#define CARRY", "#define STEAM", "#define LIGHT"};
    static const char* un[6] = {"uLo", "uSize", "uJet0", "uJet1", "uStep", "uAir"};
    gl_Disable(GLC_BLEND); gl_Disable(GLC_DEPTH_TEST); gl_Disable(GLC_CULL);
    for (int i = 0; i < NUM_SIM; i++) {
        g->p[i] = gl_program_gs(dir, "layer.vs", "layer.gs", "sim.fs", def[i]);
        for (int k = 0; k < 6; k++) g->u[i][k] = gl_GetUniformLocation(g->p[i], un[k]);
        gl_Uniform4f(g->u[i][0], FOG_LO[0], FOG_LO[1], FOG_LO[2], FOG_SIZE[0] / g->nx); gl_Uniform4f(g->u[i][1], FOG_SIZE[0], FOG_SIZE[1], FOG_SIZE[2], FOG_SIGMA);
    }
    fog_tex(g, V3_VEL, GLC_RGBA16F, GLC_RGBA, 1); fog_tex(g, V3_VEL2, GLC_RGBA16F, GLC_RGBA, 1); fog_tex(g, V3_CURL, GLC_RGBA16F, GLC_RGBA, 1); fog_tex(g, V3_LIGHT, GLC_RGBA16F, GLC_RGBA, 1);
    fog_tex(g, V3_PRS, GLC_RG32F, GLC_RG, 1); fog_tex(g, V3_PRS2, GLC_RG32F, GLC_RG, 1); fog_tex(g, V3_SOLID, GLC_RG16F, GLC_RG, 1);
    fog_tex(g, V3_DEN, GLC_RG16F, GLC_RG, 2); fog_tex(g, V3_DEN2, GLC_RG16F, GLC_RG, 2); fog_tex(g, V3_DEN3, GLC_RG16F, GLC_RG, 2);
    gl_BindVertexArray(vao); gl_UseProgram(g->p[SIM_SOLID]); gl_Uniform4f(g->u[SIM_SOLID][5], CATCH_X, 0, 0, 0); fog_pass(g, SIM_SOLID, V3_SOLID, 1);
    gl_bind(TU_C, GLC_TEX3D, 0); gl_BindFramebuffer(GLC_FB, 0);
}

typedef struct { SVec nozzle, dir, wind, sun; float radius, thrust, height, dt; } FogIn;

static int fog_step(Fog* g, const FogIn* in, GLu noise3, GLu vao) {     // returns draws made
    int burn = in->thrust > 1e5f; float wet = burn ? s_clamp((420.0f - in->height) / 160.0f, 0, 1) : 0;
    g->wet += (wet - g->wet) * fminf(in->dt * 0.8f, 1); if (g->reset) { g->wet = 0; g->live = 0; }
    if (g->wet > 0.02f) g->live = 70; else g->live -= in->dt;
    if (g->live <= 0 && !g->reset) return 0;
    g->time = fmodf(g->time + in->dt, 1000.0f);
    gl_BindVertexArray(vao); gl_Disable(GLC_BLEND); gl_bind(TU_C, GLC_TEX3D, noise3); gl_bind(TU_F, GLC_TEX3D, g->t[V3_SOLID]);
    static const int used[4] = {SIM_VEL, SIM_DIV, SIM_CARRY, SIM_STEAM};
    for (int i = 0; i < 4; i++) {
        const int* u = g->u[used[i]]; gl_UseProgram(g->p[used[i]]); gl_Uniform4f(u[2], in->nozzle.x, in->nozzle.y, in->nozzle.z, in->radius); gl_Uniform4f(u[3], in->dir.x, in->dir.y, in->dir.z, burn ? in->thrust : 0);
        gl_Uniform4f(u[4], used[i] == SIM_VEL ? in->dt * 2 : in->dt, g->time, g->wet, g->reset); gl_Uniform4f(u[5], in->wind.x, 0, in->wind.z, 0);
    }
    // Steam moves every frame; the air flow and the light take turns, each at half rate
    int air = g->reset || !g->odd, lit = g->reset || g->odd, n = 2 + lit; g->odd = !g->odd;
    gl_UseProgram(g->p[SIM_LIGHT]); gl_Uniform4f(gl_GetUniformLocation(g->p[SIM_LIGHT], "uSunDir"), in->sun.x, in->sun.y, in->sun.z, 0);
    gl_bind(TU_A, GLC_TEX3D, g->t[V3_DEN]);
    if (air) {
        n += 4 + g->iters; gl_bind(TU_E, GLC_TEX3D, g->t[V3_VEL]); gl_bind(TU_D, GLC_TEX3D, 0); fog_pass(g, SIM_CURL, V3_CURL, 1);
        gl_bind(TU_D, GLC_TEX3D, g->t[V3_CURL]); fog_pass(g, SIM_VEL, V3_VEL2, 1);
        gl_bind(TU_G, GLC_TEX3D, g->t[V3_VEL2]); gl_bind(TU_B, GLC_TEX3D, g->t[V3_PRS]); fog_pass(g, SIM_DIV, V3_PRS2, 1); fog_swap(g, V3_PRS, V3_PRS2);
        for (int i = 0; i < g->iters; i++) { gl_bind(TU_B, GLC_TEX3D, g->t[V3_PRS]); fog_pass(g, SIM_JACOBI, V3_PRS2, 1); fog_swap(g, V3_PRS, V3_PRS2); }
        gl_bind(TU_B, GLC_TEX3D, g->t[V3_PRS]); gl_bind(TU_E, GLC_TEX3D, 0); fog_pass(g, SIM_PROJECT, V3_VEL, 1);
    }
    gl_bind(TU_D, GLC_TEX3D, g->t[V3_CURL]);
    gl_bind(TU_E, GLC_TEX3D, g->t[V3_VEL]); gl_bind(TU_G, GLC_TEX3D, 0); fog_pass(g, SIM_CARRY, V3_DEN2, 2);
    gl_bind(TU_G, GLC_TEX3D, g->t[V3_DEN2]); fog_pass(g, SIM_STEAM, V3_DEN3, 2); fog_swap(g, V3_DEN, V3_DEN3);
    if (lit) { gl_bind(TU_A, GLC_TEX3D, g->t[V3_DEN]); fog_pass(g, SIM_LIGHT, V3_LIGHT, 1); }
    for (int i = TU_A; i <= TU_G; i++) gl_bind(i, GLC_TEX3D, 0);
    g->reset = 0; return n;
}
