// Renderer. Frame: shadow map -> multisampled HDR scene -> resolve -> ray-marched
// flame and particles -> bloom -> tonemap -> HUD. See docs/rendering.md.
#pragma once
#include "cameras.h"
#include "fog.h"
#include "storm.h"
#include "brain.h"

enum { MD_BOOSTER, MD_SHIP, MD_FIN, MD_FLAP_F, MD_FLAP_A, MD_ENGINE, MD_VAC, MD_TOWER, MD_CARRIAGE, MD_ARM_L, MD_ARM_R, MD_MOUNT, MD_SITE, MD_TOWN, MD_SHRUB, NUM_MODELS };
static const char* MODEL_FILE[] = {"booster", "ship", "grid_fin", "flap_fwd", "flap_aft", "engine", "engine_vac", "tower", "carriage", "arm_l", "arm_r", "mount", "site", "town", "shrub"};
enum { QUALITY_LOW, QUALITY_MED, QUALITY_HIGH };
enum { TIME_DAWN, TIME_DAY, TIME_DUSK, NUM_TIMES, TIME_STORM = NUM_TIMES };

typedef struct { M4 vp, svp, inv; float cam[4], sun[4], sun_col[4], plume0[4], plume1[4], hull0[4], hull1[4], view[4], wind[4], storm[4]; } FrameU;
typedef struct { GLu vao; int count; int indexed; } GMesh;

struct Client {
    int w, h, quality, samples, time_of_day, hud, paused, shot_seen;
    GLu ubo, p_sky, p_bake, p_clear, p_obj, p_inst, p_depth, p_depth_inst, p_ground, p_plume, p_glow, p_part, p_bloom, p_final, p_fog, p_fogup;
    int u_model, u_mat, u_model2, u_dmodel, u_imat, u_pbox, u_pmodel, u_pinv, u_pshape, u_pflow, u_pjets, u_psteps, u_view, u_bp, u_fp;
    GLu t_sky, t_clear, fb_clear, t_noise, t_noise3, t_puff, t_shadow, t_hdr, t_depth, t_bloom[6]; int bw[6], bh[6];
    GLu fb_sky, fb_shadow, fb_ms, fb_res, fb_hdr, fb_bloom[6], rb_c, rb_d;
    GLu vao_empty, vao_cube, vao_ground, vao_part, vbo_part, vbo_inst; int ground_n;
    Model model[NUM_MODELS]; GMesh mesh[NUM_MODELS]; GLu ivao[2], shrub_vao; int shrubs;
    unsigned char* noise;       // CPU copy, 512x512 RGBA
    FrameU u; Cam cam; Fx fx; Fog fog; int u_flo, u_fsize;
    float heat[16], glow, wrap, time, wet, sun_e, sun_a; SVec sun; float exposure;
    int was_task, was_tick, draws, tris; GLu q[4]; int qi; float gpu_ms, cpu_ms;
    Font f_num, f_txt; char path[256]; char caption[96];
    unsigned int* pad;
    Storm storm; Brain brain; GLu p_rain; int u_rain, u_fall, tag;
    float boom, bad_age; SVec boom_base, boom_nose; int was_out, was_failed;        // s since the vehicle blew up or an engine quit, < 0 = no
};

// ------------------------------------------------------------------ noise
static float vn_hash(int x, int y, int z, int s) {
    unsigned int h = (unsigned)x * 374761393u + (unsigned)y * 668265263u + (unsigned)z * 2147483647u + (unsigned)s * 1274126177u; h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xFFFFFF) / 16777215.0f;
}
static float vn_mix(float a, float b, float t) { return a + (b - a) * t; }
static float vnoise(float x, float y, float z, int per, int s) {
    int xi = (int)floorf(x), yi = (int)floorf(y), zi = (int)floorf(z); float fx = x - xi, fy = y - yi, fz = z - zi;
    fx = fx * fx * fx * (fx * (fx * 6 - 15) + 10); fy = fy * fy * fy * (fy * (fy * 6 - 15) + 10); fz = fz * fz * (3 - 2 * fz);
    int x0 = ((xi % per) + per) % per, x1 = (x0 + 1) % per, y0 = ((yi % per) + per) % per, y1 = (y0 + 1) % per, z0 = ((zi % per) + per) % per, z1 = (z0 + 1) % per;
    return vn_mix(vn_mix(vn_mix(vn_hash(x0, y0, z0, s), vn_hash(x1, y0, z0, s), fx), vn_mix(vn_hash(x0, y1, z0, s), vn_hash(x1, y1, z0, s), fx), fy),
                  vn_mix(vn_mix(vn_hash(x0, y0, z1, s), vn_hash(x1, y0, z1, s), fx), vn_mix(vn_hash(x0, y1, z1, s), vn_hash(x1, y1, z1, s), fx), fy), fz);
}
static float vfbm(float x, float y, float z, int per, int oct, int s) {
    float r = 0, a = 0.5f, n = 0; for (int i = 0; i < oct; i++) { r += a * vnoise(x, y, z, per, s + i); n += a; a *= 0.5f; x *= 2; y *= 2; z *= 2; per *= 2; } return r / n;
}
static unsigned char to_u8(float v) { return (unsigned char)(s_clamp(v, 0, 1) * 255.0f + 0.5f); }

static void make_noise(Client* c) {
    int N = 512; float* f = (float*)malloc(N * N * sizeof(float)); c->noise = (unsigned char*)malloc(N * N * 4);
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) f[y * N + x] = s_clamp((vfbm(x * 8.0f / N, y * 8.0f / N, 0.5f, 8, 6, 1) - 0.5f) * 1.9f + 0.5f, 0, 1);
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        unsigned char* p = c->noise + (y * N + x) * 4;
        float dx = f[y * N + (x + 1) % N] - f[y * N + (x + N - 1) % N], dy = f[((y + 1) % N) * N + x] - f[((y + N - 1) % N) * N + x];
        p[0] = to_u8(f[y * N + x]); p[1] = to_u8((vfbm(x * 32.0f / N, y * 32.0f / N, 2.5f, 32, 4, 9) - 0.5f) * 1.8f + 0.5f);
        p[2] = to_u8(0.5f - dx * 6.0f); p[3] = to_u8(0.5f - dy * 6.0f);
    }
    free(f);
    // Gradients are stored signed: SNORM is awkward for r,g, so the shader-side bias is removed with a swizzle-free trick below
    float* px = (float*)malloc(N * N * 4 * sizeof(float));
    for (int i = 0; i < N * N; i++) { px[i * 4] = c->noise[i * 4] / 255.0f; px[i * 4 + 1] = c->noise[i * 4 + 1] / 255.0f; px[i * 4 + 2] = (c->noise[i * 4 + 2] / 255.0f - 0.5f) * 2; px[i * 4 + 3] = (c->noise[i * 4 + 3] / 255.0f - 0.5f) * 2; }
    c->t_noise = gl_tex2d(N, N, GLC_RGBA16F, GLC_RGBA, GLC_FLOAT, px, GLC_LINEAR_MIP, GLC_LINEAR, GLC_REPEAT, 1);
    gl_TexParameteri(GLC_TEX2D, GLC_ANISO, 4); free(px);

    int M = 64; unsigned char* v = (unsigned char*)malloc(M * M * M * 4);
#pragma omp parallel for num_threads(4)
    for (int z = 0; z < M; z++) for (int y = 0; y < M; y++) for (int x = 0; x < M; x++) {
        unsigned char* p = v + (z * M * M + y * M + x) * 4;
        for (int k = 0; k < 3; k++) p[k] = to_u8((vfbm(x * 6.0f / M, y * 6.0f / M, z * 6.0f / M, 6, 4, 20 + k * 7) - 0.5f) * 2.0f + 0.5f);
        p[3] = 255;
    }
    gl_GenTextures(1, &c->t_noise3); gl_bind(TU_C, GLC_TEX3D, c->t_noise3);
    gl_TexImage3D(GLC_TEX3D, 0, GLC_RGBA8, M, M, M, 0, GLC_RGBA, GLC_UBYTE, v); gl_GenerateMipmap(GLC_TEX3D);
    gl_TexParameteri(GLC_TEX3D, GLC_MIN, GLC_LINEAR_MIP); gl_TexParameteri(GLC_TEX3D, GLC_MAG, GLC_LINEAR);
    gl_TexParameteri(GLC_TEX3D, GLC_WRAP_S, GLC_REPEAT); gl_TexParameteri(GLC_TEX3D, GLC_WRAP_T, GLC_REPEAT); gl_TexParameteri(GLC_TEX3D, GLC_WRAP_R, GLC_REPEAT);
    free(v);

    // Four smoke puffs: density, soft edge and a normal from the density field
    int P = 512, H = P / 2; float* d = (float*)calloc(P * P, sizeof(float)); unsigned char* pf = (unsigned char*)malloc(P * P * 4);
#pragma omp parallel for num_threads(4)
    for (int y = 0; y < P; y++) for (int x = 0; x < P; x++) {
        int cell = (y / H) * 2 + x / H; float u = (x % H + .5f) / H * 2 - 1, w = (y % H + .5f) / H * 2 - 1, r = sqrtf(u * u + w * w);
        float n = vfbm(u * 2.2f + 8, w * 2.2f + 8, cell * 3.7f, 64, 6, 40 + cell), n2 = vfbm(u * 1.1f + 8, w * 1.1f + 8, cell * 2.1f, 64, 3, 60);
        float e = 1.0f - r * (0.92f + 0.75f * (n2 - 0.35f)) + (n - 0.5f) * 1.05f;
        d[y * P + x] = s_clamp(e * 1.15f, 0, 1.2f) * s_clamp((1.0f - r) * 4.0f, 0, 1);
    }
    for (int y = 0; y < P; y++) for (int x = 0; x < P; x++) {
        unsigned char* p = pf + (y * P + x) * 4; int X0 = x > 2 ? x - 3 : 0, X1 = x < P - 3 ? x + 3 : P - 1, Y0 = y > 2 ? y - 3 : 0, Y1 = y < P - 3 ? y + 3 : P - 1;
        float u = (x % H + .5f) / H * 2 - 1, w = (y % H + .5f) / H * 2 - 1, gx = d[y * P + X0] - d[y * P + X1], gy = d[Y0 * P + x] - d[Y1 * P + x], a = d[y * P + x];
        p[0] = to_u8(0.5f + 0.5f * s_clamp(gx * 5.5f + u * 0.38f, -1, 1)); p[1] = to_u8(0.5f + 0.5f * s_clamp(gy * 5.5f + w * 0.38f, -1, 1));
        p[2] = to_u8(a); a = s_clamp(a * 1.25f, 0, 1); p[3] = to_u8(a * a * (3 - 2 * a));
    }
    c->t_puff = gl_tex2d(P, P, GLC_RGBA8, GLC_RGBA, GLC_UBYTE, pf, GLC_LINEAR_MIP, GLC_LINEAR, GLC_CLAMP, 1);
    free(d); free(pf);
}

static float noise_at(const Client* c, float u, float v, int ch) {
    u = (u - floorf(u)) * 512 - 0.5f; v = (v - floorf(v)) * 512 - 0.5f; int x = (int)floorf(u), y = (int)floorf(v); float fx = u - x, fy = v - y;
#define NP(X, Y) (c->noise[((((Y) + 512) & 511) * 512 + (((X) + 512) & 511)) * 4 + ch] / 255.0f)
    return vn_mix(vn_mix(NP(x, y), NP(x + 1, y), fx), vn_mix(NP(x, y + 1), NP(x + 1, y + 1), fx), fy);
#undef NP
}
static float sstep(float a, float b, float x) { x = s_clamp((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
// Must match terrain.glsl (natural ground only; used to scatter scrub).
static float coast(float z) { return sstep(1700, 4200, fabsf(z)) * (230 * sinf(z * .00075f + .9f) + 90 * sinf(z * .0021f)); }
static float ground_at(const Client* c, float x, float z, float* veg) {
    float n = noise_at(c, x / 2600 + .13f, z / 2600 + .13f, 0), k = noise_at(c, x / 610 + .41f, z / 610 + .41f, 0), kg = noise_at(c, x / 610 + .41f, z / 610 + .41f, 1), f = noise_at(c, x / 97, z / 97, 0);
    float h = -1.35f + 2.6f * (n - .42f) + 1.5f * (k - .5f) + .35f * (f - .5f);
    h += .7f * sstep(1500, 500, sqrtf(x * x + z * z)) + 3 * sstep(2200, 3600, -x) + 2.2f * sstep(3300, 4700, fabsf(z));
    *veg = sstep(-.95f, -.45f, h) * sstep(.32f, .52f, k * .6f + f * .4f + .08f);
    float lg = sstep(430, 640, z + 120 * (k - .5f)) * sstep(1650, 1540, z) * sstep(1500, 1000, fabsf(x)), ng = noise_at(c, x / 2600 + .13f, z / 2600 + .13f, 1);
    float bar = sstep(.62f, .85f, sinf(z * .0125f + 2.2f * ng + 1.4f * k + .3f) * .5f + .5f) * sstep(1330, 1230, z);
    h = vn_mix(h, vn_mix(-1.75f, -.35f + .5f * f, bar), lg); *veg = vn_mix(*veg, bar * sstep(-.75f, -.4f, h), lg);
    float X = x + 46 * (k - .5f) + 60 * (n - .5f) + coast(z), dune = sstep(235, 300, X) * sstep(372, 335, X);
    h = vn_mix(h, .2f + dune * (1.2f + 9.2f * kg * f), sstep(150, 260, X)); *veg *= sstep(345, 325, X);
    float b = sstep(345, 470, X); h = vn_mix(h, -3.2f, b);
    float qx = fmaxf(fabsf(x + 46) - 140, 0), qz = fmaxf(fabsf(z - 4) - 113, 0), pad = 1 - sstep(4, 34, sqrtf(qx * qx + qz * qz));
    qx = fmaxf(fabsf(x + 20) - 70, 0); qz = fmaxf(fabsf(z + 330) - 60, 0); pad = fmaxf(pad, 1 - sstep(4, 34, sqrtf(qx * qx + qz * qz)));
    float road = x < 330 ? 1 - sstep(7, 26, fabsf(z + 150 + 22 * sinf(x * .0012f))) : 0;
    *veg *= 1 - fmaxf(pad, sstep(.3f, .8f, road)); return vn_mix(h, 0, fmaxf(pad, road * .98f));
}

// ------------------------------------------------------------------ setup
static void set4(float* d, float a, float b, float c, float e) { d[0] = a; d[1] = b; d[2] = c; d[3] = e; }
static void frame_upload(Client* c) { gl_BindBuffer(GLC_UBO, c->ubo); gl_BufferSubData(GLC_UBO, 0, sizeof(FrameU), &c->u); }
static void full_tri(Client* c) { gl_BindVertexArray(c->vao_empty); gl_DrawArrays(GLC_TRIS, 0, 3); c->draws++; }

static void set_sun(Client* c, int tod) {
    static const float P[NUM_TIMES + 1][8] = {   // elevation, azimuth (deg), haze, cloud high, cloud low, ambient, exposure, fog
        {6.5f, 28, 2.6f, 0.40f, 0.42f, 1.0f, 1.05f, 1.25e-4f}, {38, 118, 0.7f, 0.34f, 0.36f, 1.0f, 0.56f, 0.45e-4f}, {2.2f, 205, 2.2f, 0.52f, 0.50f, 1.0f, 2.1f, 1.1e-4f},
        {26, 118, 1.0f, 0.50f, 0.50f, 1.0f, 1.9f, 2.6e-4f}};
    const float* p = P[tod]; float e = p[0] * DEG2RAD, a = p[1] * DEG2RAD; c->time_of_day = tod;
    c->sun = sv(cosf(e) * cosf(a), sinf(e), cosf(e) * sinf(a)); c->exposure = p[6];
    float m = 1.0f / (sinf(e) + 0.15f * powf(p[0] + 3.885f, -1.253f)), mie = 0.0277f * p[2];
    static const float tr[3] = {0.0464f + 0.0098f, 0.108f + 0.028f, 0.265f + 0.0013f};
    for (int i = 0; i < 3; i++) c->u.sun_col[i] = 22.0f * expf(-m * (tr[i] + mie));
    // Camera white balance: a low sun is recorded paler than it is
    float lum = 0.3f * c->u.sun_col[0] + 0.55f * c->u.sun_col[1] + 0.15f * c->u.sun_col[2], wb = 0.42f * s_clamp((14.0f - p[0]) / 8.0f, 0, 1);
    for (int i = 0; i < 3; i++) c->u.sun_col[i] += (lum - c->u.sun_col[i]) * wb;
    if (tod == TIME_STORM) for (int i = 0; i < 3; i++) c->u.sun_col[i] *= 0.012f;    // what gets through the deck
    if (tod != TIME_STORM) c->storm.on = 0; else if (!c->storm.on) storm_start(&c->storm);
    set4(c->u.storm, 0, 0, 0, tod == TIME_STORM);
    c->u.sun_col[3] = p[5]; c->u.hull1[3] = p[7]; set4(c->u.sun, c->sun.x, c->sun.y, c->sun.z, 110);
    frame_upload(c);
    gl_BindFramebuffer(GLC_FB, c->fb_sky); gl_Viewport(0, 0, 1024, 512); gl_Disable(GLC_DEPTH_TEST); gl_Disable(GLC_BLEND);
    gl_bind(TU_NOISE, GLC_TEX2D, c->t_noise); GLu pr[3] = {c->p_sky, c->p_clear, c->p_bake};
    for (int i = 0; i < 3; i++) { gl_UseProgram(pr[i]); gl_Uniform4f(gl_GetUniformLocation(pr[i], "uClouds"), p[3], p[4], 0.31f + tod * 0.37f, p[2]); }
    gl_BindFramebuffer(GLC_FB, c->fb_clear); gl_UseProgram(c->p_clear); full_tri(c); gl_BindFramebuffer(GLC_FB, c->fb_sky); gl_UseProgram(c->p_bake);
    full_tri(c); gl_bind(TU_SKY, GLC_TEX2D, c->t_sky); gl_GenerateMipmap(GLC_TEX2D); gl_BindFramebuffer(GLC_FB, 0);
}

static GLu make_fb(GLu color, GLu depth) {
    GLu f; gl_GenFramebuffers(1, &f); gl_BindFramebuffer(GLC_FB, f);
    if (color) gl_FramebufferTexture2D(GLC_FB, GLC_COLOR0, GLC_TEX2D, color, 0); else { gl_DrawBuffer(0); gl_ReadBuffer(0); }
    if (depth) gl_FramebufferTexture2D(GLC_FB, GLC_DEPTH_AT, GLC_TEX2D, depth, 0);
    if (gl_CheckFramebufferStatus(GLC_FB) != GLC_FB_OK) fprintf(stderr, "framebuffer incomplete\n");
    return f;
}
static void make_targets(Client* c, int w, int h) {
    if (c->fb_ms) {
        GLu t[2] = {c->t_hdr, c->t_depth}, f[3] = {c->fb_ms, c->fb_res, c->fb_hdr}, r[2] = {c->rb_c, c->rb_d};
        gl_DeleteTextures(2, t); gl_DeleteTextures(1, &c->fog.back); gl_DeleteTextures(1, &c->fog.front); gl_DeleteFramebuffers(1, &c->fog.fb); gl_DeleteTextures(6, c->t_bloom); gl_DeleteFramebuffers(3, f); gl_DeleteFramebuffers(6, c->fb_bloom); gl_DeleteRenderbuffers(2, r);
    }
    c->w = w; c->h = h;
    c->t_hdr = gl_tex2d(w, h, GLC_RGBA16F, GLC_RGBA, GLC_FLOAT, NULL, GLC_LINEAR, GLC_LINEAR, GLC_CLAMP, 0);
    c->t_depth = gl_tex2d(w, h, GLC_DEPTH32F, GLC_DEPTH, GLC_FLOAT, NULL, GLC_NEAREST, GLC_NEAREST, GLC_CLAMP, 0);
    Fog* g = &c->fog; g->w = w / 2 > 1 ? w / 2 : 1; g->h = h / 2 > 1 ? h / 2 : 1;
    g->back = gl_tex2d(g->w, g->h, GLC_RGBA16F, GLC_RGBA, GLC_FLOAT, NULL, GLC_NEAREST, GLC_NEAREST, GLC_CLAMP, 0); g->front = gl_tex2d(g->w, g->h, GLC_RGBA16F, GLC_RGBA, GLC_FLOAT, NULL, GLC_NEAREST, GLC_NEAREST, GLC_CLAMP, 0);
    g->fb = make_fb(g->back, 0); gl_BindFramebuffer(GLC_FB, g->fb); gl_FramebufferTexture2D(GLC_FB, GLC_COLOR0 + 1, GLC_TEX2D, g->front, 0); GLu two[2] = {GLC_COLOR0, GLC_COLOR0 + 1}; gl_DrawBuffers(2, two);
    c->fb_res = make_fb(c->t_hdr, c->t_depth); c->fb_hdr = make_fb(c->t_hdr, 0);
    gl_GenRenderbuffers(1, &c->rb_c); gl_BindRenderbuffer(GLC_RB, c->rb_c); gl_RenderbufferStorageMultisample(GLC_RB, c->samples, GLC_RGBA16F, w, h);
    gl_GenRenderbuffers(1, &c->rb_d); gl_BindRenderbuffer(GLC_RB, c->rb_d); gl_RenderbufferStorageMultisample(GLC_RB, c->samples, GLC_DEPTH32F, w, h);
    gl_GenFramebuffers(1, &c->fb_ms); gl_BindFramebuffer(GLC_FB, c->fb_ms);
    gl_FramebufferRenderbuffer(GLC_FB, GLC_COLOR0, GLC_RB, c->rb_c); gl_FramebufferRenderbuffer(GLC_FB, GLC_DEPTH_AT, GLC_RB, c->rb_d);
    if (gl_CheckFramebufferStatus(GLC_FB) != GLC_FB_OK) fprintf(stderr, "multisample target incomplete\n");
    for (int i = 0; i < 6; i++) {
        w = w > 2 ? w / 2 : 1; h = h > 2 ? h / 2 : 1; c->bw[i] = w; c->bh[i] = h;
        c->t_bloom[i] = gl_tex2d(w, h, GLC_R11G11B10F, GLC_RGB, GLC_FLOAT, NULL, GLC_LINEAR, GLC_LINEAR, GLC_CLAMP, 0); c->fb_bloom[i] = make_fb(c->t_bloom[i], 0);
    }
    gl_BindFramebuffer(GLC_FB, 0);
}

static GLu inst_vao(const Mesh* m, GLu ibuf, int off) {
    GLu v; gl_GenVertexArrays(1, &v); gl_BindVertexArray(v);
    static const int comp[4] = {3, 2, 3, 4};
    for (int i = 0; i < 4; i++) { gl_BindBuffer(GLC_ARRAY, m->vboId[i]); gl_EnableVertexAttribArray(i); gl_VertexAttribPointer(i, comp[i], i == 3 ? GLC_UBYTE : GLC_FLOAT, i == 3, 0, 0); }
    gl_BindBuffer(GLC_ARRAY, ibuf);
    for (int i = 0; i < 4; i++) { gl_EnableVertexAttribArray(6 + i); gl_VertexAttribPointer(6 + i, 4, GLC_FLOAT, 0, 64, (void*)(size_t)(off + i * 16)); gl_VertexAttribDivisor(6 + i, 1); }
    if (m->indices) gl_BindBuffer(GLC_ELEMENTS, m->vboId[6]);
    gl_BindVertexArray(0); return v;
}

static void make_ground(Client* c) {
    int S = 128, Rn = 96, nv = 0, ni = 0; float* v = (float*)malloc((S * Rn + 1) * 12); unsigned int* ix = (unsigned int*)malloc(S * Rn * 6 * 4);
    v[0] = v[1] = v[2] = 0; nv = 1;
    for (int r = 0; r < Rn; r++) { float t = (r + 1) / (float)Rn, R = 22000.0f * (0.022f * t + 0.978f * powf(t, 6.0f)); if (r == Rn - 1) R = 60000;
        for (int s = 0; s < S; s++) { float a = (s + (r & 1) * .5f) / S * 2 * PI; v[nv * 3] = cosf(a) * R; v[nv * 3 + 1] = 0; v[nv * 3 + 2] = sinf(a) * R; nv++; } }
    for (int r = 0; r < Rn; r++) for (int s = 0; s < S; s++) {
        int a = 1 + r * S + s, b = 1 + r * S + (s + 1) % S;
        if (r == 0) { ix[ni++] = 0; ix[ni++] = b; ix[ni++] = a; }
        else { int d = a - S, e = b - S; ix[ni++] = d; ix[ni++] = e; ix[ni++] = a; ix[ni++] = a; ix[ni++] = e; ix[ni++] = b; }
    }
    GLu b[2]; gl_GenVertexArrays(1, &c->vao_ground); gl_BindVertexArray(c->vao_ground); gl_GenBuffers(2, b);
    gl_BindBuffer(GLC_ARRAY, b[0]); gl_BufferData(GLC_ARRAY, nv * 12, v, GLC_STATIC); gl_EnableVertexAttribArray(0); gl_VertexAttribPointer(0, 3, GLC_FLOAT, 0, 0, 0);
    gl_BindBuffer(GLC_ELEMENTS, b[1]); gl_BufferData(GLC_ELEMENTS, ni * 4, ix, GLC_STATIC); gl_BindVertexArray(0); c->ground_n = ni; free(v); free(ix);
}

static Client* make_client(void) {
    Client* c = (Client*)calloc(1, sizeof(Client));
    const char* q = getenv("STARSHIP_QUALITY"); c->quality = q ? (q[0] == 'l' ? QUALITY_LOW : q[0] == 'm' ? QUALITY_MED : QUALITY_HIGH) : QUALITY_HIGH;
    if (!IsWindowReady()) {
        const char* s = getenv("STARSHIP_SIZE"); int w = 1600, h = 900; if (s) sscanf(s, "%dx%d", &w, &h);
        SetTraceLogLevel(LOG_WARNING); SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT); InitWindow(w, h, "Starship tower catch"); SetTargetFPS(60);
    }
    if (!gl_load()) exit(1);
    snprintf(c->path, sizeof c->path, "resources/starship");
    rlDrawRenderBatchActive();
    char sh[300]; snprintf(sh, sizeof sh, "%s/shaders", c->path);
    c->p_sky = gl_program(sh, "common.glsl+fullscreen.vs", "common.glsl+clouds.glsl+sky.fs", ""); c->p_bake = gl_program(sh, "common.glsl+fullscreen.vs", "common.glsl+clouds.glsl+skybake.fs", ""); c->p_clear = gl_program(sh, "common.glsl+fullscreen.vs", "common.glsl+clouds.glsl+skybake.fs", "#define CLEAR");
    c->p_obj = gl_program(sh, "common.glsl+object.vs", "common.glsl+object.fs", ""); c->p_inst = gl_program(sh, "common.glsl+object.vs", "common.glsl+object.fs", "#define INSTANCED");
    c->p_depth = gl_program(sh, "common.glsl+object.vs", "depth.fs", "#define DEPTH"); c->p_depth_inst = gl_program(sh, "common.glsl+object.vs", "depth.fs", "#define DEPTH\n#define INSTANCED");
    c->p_ground = gl_program(sh, "common.glsl+terrain.glsl+ground.vs", "common.glsl+terrain.glsl+water.glsl+ground.fs", "");
    c->p_plume = gl_program(sh, "common.glsl+plume.vs", "common.glsl+plume.fs", ""); c->p_glow = gl_program(sh, "common.glsl+fullscreen.vs", "common.glsl+glow.fs", "");
    c->p_part = gl_program(sh, "common.glsl+particle.vs", "common.glsl+particle.fs", ""); c->p_bloom = gl_program(sh, "fullscreen.vs", "bloom.fs", ""); c->p_final = gl_program(sh, "common.glsl+fullscreen.vs", "common.glsl+final.fs", "");
#define U(p, n) gl_GetUniformLocation(c->p, n)
    c->u_model = U(p_obj, "uModel"); c->u_mat = U(p_obj, "uMat"); c->u_model2 = U(p_obj, "uModel2"); c->u_dmodel = U(p_depth, "uModel"); c->u_imat = U(p_inst, "uMat");
    c->u_pbox = U(p_plume, "uBox"); c->u_pmodel = U(p_plume, "uModel"); c->u_pinv = U(p_plume, "uInv"); c->u_pshape = U(p_plume, "uShape"); c->u_pflow = U(p_plume, "uFlow"); c->u_psteps = U(p_plume, "uSteps"); c->u_pjets = U(p_plume, "uJets");
    c->p_fog = gl_program(sh, "common.glsl+fullscreen.vs", "common.glsl+fog.fs", ""); c->p_fogup = gl_program(sh, "common.glsl+fullscreen.vs", "common.glsl+fogup.fs", ""); c->u_flo = U(p_fog, "uLo"); c->u_fsize = U(p_fog, "uSize");
    c->p_rain = gl_program(sh, "common.glsl+rain.vs", "common.glsl+rain.fs", ""); c->u_rain = U(p_rain, "uRain"); c->u_fall = U(p_rain, "uFall");
    c->u_view = U(p_part, "uViewM"); c->u_bp = U(p_bloom, "uP"); c->u_fp = U(p_final, "uP");
#undef U
    gl_GenBuffers(1, &c->ubo); gl_BindBuffer(GLC_UBO, c->ubo); gl_BufferData(GLC_UBO, sizeof(FrameU), NULL, GLC_DYNAMIC); gl_BindBufferBase(GLC_UBO, 0, c->ubo);
    gl_GenVertexArrays(1, &c->vao_empty); gl_GenQueries(4, c->q);
    make_noise(c);
    fog_init(&c->fog, sh, c->quality, c->vao_empty);
    for (int i = 0; i < NUM_MODELS; i++) {
        char p[320]; snprintf(p, sizeof p, "%s/%s.glb", c->path, MODEL_FILE[i]);
        c->model[i] = LoadModel(p); Mesh* m = &c->model[i].meshes[0];
        if (c->model[i].meshCount != 1) fprintf(stderr, "%s: %d meshes\n", p, c->model[i].meshCount);
        c->mesh[i].vao = m->vaoId; c->mesh[i].count = m->indices ? m->triangleCount * 3 : m->vertexCount; c->mesh[i].indexed = m->indices != NULL;
    }
    gl_GenBuffers(1, &c->vbo_inst); gl_BindBuffer(GLC_ARRAY, c->vbo_inst); gl_BufferData(GLC_ARRAY, 16 * 64, NULL, GLC_DYNAMIC);
    c->ivao[0] = inst_vao(&c->model[MD_ENGINE].meshes[0], c->vbo_inst, 0); c->ivao[1] = inst_vao(&c->model[MD_VAC].meshes[0], c->vbo_inst, 13 * 64);
    {   // cube for the flame volume
        static const float k[36 * 3] = {-1,-1,-1, 1,1,-1, 1,-1,-1, -1,-1,-1, -1,1,-1, 1,1,-1,  -1,-1,1, 1,-1,1, 1,1,1, -1,-1,1, 1,1,1, -1,1,1,
            -1,-1,-1, -1,-1,1, -1,1,1, -1,-1,-1, -1,1,1, -1,1,-1,  1,-1,-1, 1,1,1, 1,-1,1, 1,-1,-1, 1,1,-1, 1,1,1,
            -1,-1,-1, 1,-1,-1, 1,-1,1, -1,-1,-1, 1,-1,1, -1,-1,1,  -1,1,-1, 1,1,1, 1,1,-1, -1,1,-1, -1,1,1, 1,1,1};
        GLu b; gl_GenVertexArrays(1, &c->vao_cube); gl_BindVertexArray(c->vao_cube); gl_GenBuffers(1, &b); gl_BindBuffer(GLC_ARRAY, b); gl_BufferData(GLC_ARRAY, sizeof k, k, GLC_STATIC);
        gl_EnableVertexAttribArray(0); gl_VertexAttribPointer(0, 3, GLC_FLOAT, 0, 0, 0);
        gl_GenVertexArrays(1, &c->vao_part); gl_BindVertexArray(c->vao_part); gl_GenBuffers(1, &c->vbo_part); gl_BindBuffer(GLC_ARRAY, c->vbo_part); gl_BufferData(GLC_ARRAY, FX_MAX * sizeof(ParticleGPU), NULL, GLC_DYNAMIC);
        for (int i = 0; i < 3; i++) { gl_EnableVertexAttribArray(i); gl_VertexAttribPointer(i, 4, GLC_FLOAT, 0, sizeof(ParticleGPU), (void*)(size_t)(i * 16)); gl_VertexAttribDivisor(i, 1); }
        gl_BindVertexArray(0);
    }
    make_ground(c);
    {   // scrub on the dunes and marsh, denser near the cameras
        static const int NS[3] = {200, 360, 540}; int want = NS[c->quality], n = 0; float* d = (float*)malloc((want + 1) * 64); unsigned int r = 12345;
        for (int tries = 0; tries < want * 60 && n < want; tries++) {
#define RN ((r = r * 1664525u + 1013904223u) >> 8) * (1.0f / 16777216.0f)
            float a = RN, b = RN, e = RN, x, z, veg;
            if (e < 0.4f) { x = 120 + (a - .5f) * 420; z = 1330 - b * 420; } else { x = -350 + a * 720; z = -330 + b * 700; }
            float h = ground_at(c, x, z, &veg), s = 0.9f + 1.5f * (RN), an = 6.28f * (RN); if (veg < 0.55f || h < -0.8f) continue;
            float* m = d + n++ * 16; M4 M = m4_mul(m4_move(x, h - .05f, z), m4_roty(an)); memcpy(m, M.m, 64); for (int i = 0; i < 12; i++) m[i] *= s;
#undef RN
        }
        GLu b; gl_GenBuffers(1, &b); gl_BindBuffer(GLC_ARRAY, b); gl_BufferData(GLC_ARRAY, n * 64 + 64, d, GLC_STATIC); c->shrubs = n; free(d);
        for (int i = 0; i < 1; i++) c->shrub_vao = inst_vao(&c->model[MD_SHRUB].meshes[0], b, 0);
    }
    c->t_sky = gl_tex2d(1024, 512, GLC_RGBA16F, GLC_RGBA, GLC_FLOAT, NULL, GLC_LINEAR_MIP, GLC_LINEAR, GLC_REPEAT, 0); gl_TexParameteri(GLC_TEX2D, GLC_WRAP_T, GLC_CLAMP); c->fb_sky = make_fb(c->t_sky, 0);
    c->t_clear = gl_tex2d(1024, 512, GLC_RGBA16F, GLC_RGBA, GLC_FLOAT, NULL, GLC_LINEAR, GLC_LINEAR, GLC_REPEAT, 0); gl_TexParameteri(GLC_TEX2D, GLC_WRAP_T, GLC_CLAMP); c->fb_clear = make_fb(c->t_clear, 0);
    c->t_shadow = gl_tex2d(2048, 2048, GLC_DEPTH32F, GLC_DEPTH, GLC_FLOAT, NULL, GLC_LINEAR, GLC_LINEAR, GLC_CLAMP, 0);
    gl_TexParameteri(GLC_TEX2D, GLC_CMP_MODE, GLC_CMP_REF); gl_TexParameteri(GLC_TEX2D, GLC_CMP_FUNC, GLC_LEQUAL); c->fb_shadow = make_fb(0, c->t_shadow);
    c->samples = c->quality == QUALITY_LOW ? 2 : 4;
    make_targets(c, GetRenderWidth(), GetRenderHeight());
    set_sun(c, TIME_DAWN);
    static const int CAP[3] = {900, 1800, FX_MAX}; c->fx.cap = CAP[c->quality]; c->fx.rng = 77; c->hud = 1; c->cam.zoom = 1; c->was_task = -1; c->boom = c->bad_age = -1;
    char f[320]; snprintf(f, sizeof f, "%s/JetBrainsMono-SemiBold.ttf", c->path); int cp[96]; for (int i = 0; i < 95; i++) cp[i] = 32 + i; cp[95] = 0xB0; c->f_num = LoadFontEx(f, 64, cp, 96); snprintf(f, sizeof f, "%s/Roboto-Regular.ttf", c->path); c->f_txt = LoadFontEx(f, 40, NULL, 0);
    SetTextureFilter(c->f_num.texture, TEXTURE_FILTER_BILINEAR); SetTextureFilter(c->f_txt.texture, TEXTURE_FILTER_BILINEAR);
    return c;
}

// ------------------------------------------------------------------ scene
typedef struct { int model; M4 m; float kind, heat, frost, soot; } Item;

static void draw_mesh(Client* c, int i) {
    gl_BindVertexArray(c->mesh[i].vao);
    if (c->mesh[i].indexed) gl_DrawElements(GLC_TRIS, c->mesh[i].count, GLC_USHORT, 0); else gl_DrawArrays(GLC_TRIS, 0, c->mesh[i].count);
    c->draws++; c->tris += c->mesh[i].count / 3;
}
static void draw_inst(Client* c, int i, GLu vao, int n) {
    if (n < 1) return; gl_BindVertexArray(vao);
    if (c->mesh[i].indexed) gl_DrawElementsInstanced(GLC_TRIS, c->mesh[i].count, GLC_USHORT, 0, n); else gl_DrawArraysInstanced(GLC_TRIS, 0, c->mesh[i].count, n);
    c->draws++; c->tris += c->mesh[i].count / 3 * n;
}

static int build_items(const Env* e, Item* it) {
    int n = 0; const Body* b = &e->b; M4 H = m4_pose(body_point(b, sv(0, 0, 0)), b->q);
#define PUT(M_, K, HT, FR, SO) do { it[n].model = M_; it[n].kind = K; it[n].heat = HT; it[n].frost = FR; it[n].soot = SO; n++; } while (0)
    if (e->task == TASK_BOOSTER) {
        it[n].m = H; PUT(MD_BOOSTER, 1, 0, 0.55f, 0.95f);
        static const float A[3] = {-PI / 2, PI / 2, PI};
        for (int i = 0; i < 3; i++) {
            float d = 0.35f * (i == 0 ? b->fin[0] : i == 1 ? -b->fin[0] : b->fin[1]) + 0.2f * b->fin[2], a = A[i];
            it[n].m = m4_mul(H, m4_mul(m4_mul(m4_roty(a), m4_move(4.6f, e->v.fin_y, 0)), m4_rotx(d))); PUT(MD_FIN, 0, 0, 0, 0);
        }
    } else {
        it[n].m = H; PUT(MD_SHIP, 2, 0, 0.35f, 0.75f);
        for (int i = 0; i < 4; i++) {
            float s = i & 1 ? -1.0f : 1.0f, ext = 0.5f + 0.5f * b->fin[i], fwd = i < 2, t = fwd ? 1.42f : 1.69f, r = fwd ? 3.98f : 4.62f;
            M4 S = m4_id(); S.m[10] = s;
            M4 m = m4_mul(m4_move(r * cosf(t), fwd ? e->v.fin_y : 7.4f, r * sinf(t)), m4_mul(m4_roty(PI / 2 - t + (1 - ext) * 1.15f), m4_rotx(fwd ? -0.155f : 0.0f)));
            it[n].m = m4_mul(H, m4_mul(S, m)); PUT(fwd ? MD_FLAP_F : MD_FLAP_A, 3, 0, 0, 0.6f);
        }
    }
    it[n].m = m4_id(); PUT(MD_TOWER, 0, 0, 0, 0);
    it[n].m = m4_move(0, e->t.y, 0); PUT(MD_CARRIAGE, 0, 0, 0, 0);
    it[n].m = m4_mul(m4_move(ARM_PIVOT_X, e->t.y, ARM_PIVOT_Z), m4_roty(-e->t.angle[0])); PUT(MD_ARM_L, 0, 0, 0, 0);
    it[n].m = m4_mul(m4_move(ARM_PIVOT_X, e->t.y, -ARM_PIVOT_Z), m4_roty(e->t.angle[1])); PUT(MD_ARM_R, 0, 0, 0, 0);
    it[n].m = m4_move(CATCH_X, 0, 0); PUT(MD_MOUNT, 0, 0, 0, 0);
    it[n].m = m4_id(); PUT(MD_SITE, 0, 0, 0, 0);
    // Neighbouring pad, arms stowed low, and the far production site
    it[n].m = m4_move(-30, 0, -330); PUT(MD_TOWER, 9, 0, 0, 0);
    it[n].m = m4_move(-30, 38, -330); PUT(MD_CARRIAGE, 9, 0, 0, 0);
    it[n].m = m4_move(-30 + ARM_PIVOT_X, 38, -330 + ARM_PIVOT_Z); PUT(MD_ARM_L, 9, 0, 0, 0);
    it[n].m = m4_move(-30 + ARM_PIVOT_X, 38, -330 - ARM_PIVOT_Z); PUT(MD_ARM_R, 9, 0, 0, 0);
    it[n].m = m4_move(-2900, 0, 260); PUT(MD_TOWN, 9, 0, 0, 0);
#undef PUT
    return n;
}

// Engine transforms: [0..12] sea-level bells, [13..15] vacuum bells
static int build_engines(Client* c, const Env* e, float out[16][16], float dt) {
    const Body* b = &e->b; M4 H = m4_pose(body_point(b, sv(0, 0, 0)), b->q);
    int bst = e->task == TASK_BOOSTER, nsl = bst ? 13 : 3; float thr = b->engines ? b->spool / fmaxf(b->live, 1) : 0;
    float sx = sinf(b->gim[0]), sz = sinf(b->gim[1]); SVec y = sv(sx, sqrtf(fmaxf(1 - sx * sx - sz * sz, 0)), sz), x = sv_norm(sv_cross(y, sv(0, 0, 1)));
    for (int i = 0; i < 16; i++) {
        int lit = engine_lit(!bst, b->engines, i, b->failed);
        c->heat[i] = s_approach(c->heat[i], lit ? 0.5f + 0.5f * thr : 0, dt * (lit ? 3.0f : 0.35f));
        float a, r; M4 m;
        if (i < 3) { a = 2 * PI * i / 3 + 0.52f; r = 1.02f; } else if (i < 13) { a = 2 * PI * (i - 3) / 10; r = 2.42f; } else { a = 2 * PI * (i - 13) / 3 + 0.52f + PI / 3; r = 2.95f; }
        if (i < 13) m = m4_mul(m4_mul(H, m4_axes(x, y, sv_cross(x, y), sv(cosf(a) * r, 2.25f, sinf(a) * r))), m4_move(0, -1.9f, 0));
        else m = m4_mul(H, m4_move(cosf(a) * r, 0.42f, sinf(a) * r));
        memcpy(out[i], m.m, 64); out[i][15] = c->heat[i];
    }
    return nsl;
}

static void hud_draw(Client* c, Env* e);

static void client_input(Client* c, Env* e) {
    if (IsKeyPressed(KEY_ESCAPE)) { CloseWindow(); exit(0); }
    for (int i = 0; i < NUM_CAMS; i++) if (IsKeyPressed(KEY_ZERO + i)) c->cam.mode = i;
    if (IsKeyPressed(KEY_C)) c->cam.mode = (c->cam.mode + 1) % NUM_CAMS;
    if (IsKeyPressed(KEY_T)) set_sun(c, (c->time_of_day + 1) % NUM_TIMES);
    if (IsKeyPressed(KEY_W)) set_sun(c, c->storm.on ? TIME_DAY : TIME_STORM);
    if (IsKeyPressed(KEY_B)) c->brain.show = !c->brain.show;
    if (IsKeyPressed(KEY_H)) c->hud = (c->hud + 1) % 3;
    if (IsKeyPressed(KEY_F)) ToggleBorderlessWindowed();
    float w = GetMouseWheelMove(); if (w != 0) c->cam.zoom = s_clamp(c->cam.zoom * (1 - 0.08f * w), 0.3f, 2.0f);
    (void)e;
}

void puf_render(Env* env) {
    if (!env->client) env->client = make_client();
    Client* c = env->client;
    if (WindowShouldClose()) { CloseWindow(); exit(0); }
    client_input(c, env);
    double t0 = GetTime(); c->draws = c->tris = 0;
    if (GetRenderWidth() != c->w || GetRenderHeight() != c->h) make_targets(c, GetRenderWidth(), GetRenderHeight());
    float dt = 1.0f / PUF_STEPS_PER_SEC * env->ticks_per_step; c->time += dt;
    const Body* b = &env->b; const Vehicle* v = &env->v;
    if (env->task != c->was_task || env->tick < c->was_tick) { c->cam.shot = CAM_AUTO; c->cam.t_shot = 0; c->fx.n = 0; c->fog.reset = 1; c->wrap = c->glow = 0; memset(c->heat, 0, sizeof c->heat); c->boom = c->bad_age = -1; c->was_out = OUT_FLYING; c->was_failed = 0; brain_reset(&c->brain); }
    c->was_task = env->task; c->was_tick = env->tick;

    // --- things that go wrong: seen here, decided by the env
    if (c->boom >= 0) c->boom += dt;
    if (c->bad_age >= 0) c->bad_age += dt;
    if (env->outcome != c->was_out && (env->outcome == OUT_CRASHED || env->outcome == OUT_TOWER)) { c->boom = 0; c->boom_base = body_point(b, sv(0, 0, 0)); c->boom_nose = body_point(b, sv(0, v->length, 0)); fx_explode(&c->fx, c->boom_base, c->boom_nose, b->vel); }
    c->was_out = env->outcome;
    int quit = b->failed && !c->was_failed && c->heat[b->failed - 1] > 0.3f; c->was_failed = b->failed; if (quit) c->bad_age = 0;     // an idle engine fails unseen
    brain_step(&c->brain, env->cmd, body_point(b, sv(0, v->length * 0.5f, 0)), c->bad_age >= 0);

    // --- flame geometry
    SVec base = body_point(b, sv(0, 0, 0)), nose = body_point(b, sv(0, v->length, 0)), up = sq_rot(b->q, sv(0, 1, 0));
    float sx = sinf(b->gim[0]), sz = sinf(b->gim[1]);
    SVec td = sq_rot(b->q, sv(sx, sqrtf(fmaxf(1 - sx * sx - sz * sz, 0)), sz)), dir = sv_mul(td, -1);
    float mn = b->thrust / 1e6f, sp = sv_len(b->vel);
    int ship = env->task == TASK_SHIP; float R = b->engines >= 13 ? 3.3f : b->engines >= 5 ? 2.4f : ship ? 1.6f : 1.95f;
    float L = mn > 0.05f ? (ship ? 40.0f + 3.0f * mn : 30.0f + 11.0f * powf(mn, 0.52f)) * (1.0f - 0.30f * s_clamp(sp / 300.0f, 0, 1)) : 0;
    c->wrap += (s_clamp((sp - 70.0f) / 170.0f, 0, 1) * s_clamp(-sv_dot(sv_norm(b->vel), up), 0, 1) - c->wrap) * fminf(dt * 4, 1);
    if (c->boom >= 0) { L = 0; base = c->boom_base; nose = c->boom_nose; }
    SVec noz = sv_add(base, sv_mul(up, 0.5f)); float reach = L;
    if (dir.y < -0.1f) reach = fminf(L, (noz.y - 1.0f) / -dir.y);
    SVec tip = sv_add(noz, sv_mul(dir, reach));
    float flick = 0.93f + 0.07f * sinf(c->time * 71) * sinf(c->time * 43.0f);
    c->glow = L > 0 ? (ship ? 60.0f : 330.0f) * powf(mn, 0.85f) * flick : 0;     // the ship's clean flame throws little light
    if (c->boom >= 0) { c->glow = 2600.0f * expf(-c->boom * 1.5f) * flick; noz = base; tip = nose; R = 5.0f; }

    // --- particles
    FxIn fi; memset(&fi, 0, sizeof fi);
    fi.task = env->task; fi.engines = b->thrust > 1e5f ? b->engines ? b->engines : 1 : 0; fi.power = s_clamp(mn / 10.0f, 0, 1); fi.nozzle = noz; fi.dir = dir; fi.tip = tip; fi.base = base; fi.up = up;
    fi.side = sq_rot(b->q, sv(0, 0, 1)); fi.vel = b->vel; fi.wind = sv_add(env->wind.mean, env->wind.gust); fi.height = base.y;
    if (c->boom >= 0) { fi.engines = 0; fi.height = 1e4f; fi.base.y = -1e4f; fi.vel = sv(0, 0, 0); }      // no vents, no engine-bay steam
    fi.bad_age = c->boom >= 0 ? -1 : c->bad_age; if (c->bad_age >= 0) { float px, pz; engine_pos(b->failed - 1, &px, &pz); fi.bad = body_point(b, sv(px, 0.3f, pz)); }
    fx_step(&c->fx, &fi, dt);
    if (c->storm.on) c->wet = 1; else c->wet = s_approach(c->wet, fi.engines && base.y < 400 ? 1.0f : 0.25f, dt * 0.12f);

    // --- camera
    CamIn ci; ci.base = base; ci.nose = nose; ci.mid = body_point(b, sv(0, v->length * .5f, 0)); ci.pin = body_point(b, sv(0, v->pin_y, 0)); ci.vel = b->vel; ci.up = up; ci.fx = sq_rot(b->q, sv(1, 0, 0)); ci.fz = fi.side;
    ci.len = v->length; ci.h = ci.pin.y - env->t.y; ci.thrust = b->thrust; ci.task = env->task; ci.engines = b->engines; ci.phase = env->ap.phase; ci.done = env->outcome != OUT_FLYING; ci.boom = c->boom; ci.tall = c->h > c->w;
    if (c->boom >= 0) { ci.base = base; ci.nose = nose; ci.mid = sv_mul(sv_add(base, nose), 0.5f); ci.vel = sv(0, 0, 0); }
    if (!env->scripted) ci.phase = env->ct.touched[0] && env->ct.touched[1] ? 2 : 1;
    cam_update(&c->cam, &ci, dt, c->time);
    Cam* cm = &c->cam; float farp = 60000.0f; SVec fwd = sv_norm(sv_sub(cm->at, cm->eye));
    int split = c->h > c->w && c->brain.show && c->brain.mem && c->hud; if (split) cm->fov = fminf(cm->fov * 1.45f, 2.0f);
    M4 P = m4_persp(cm->fov, (float)c->w / c->h, cm->nearp, farp), V = m4_look(cm->eye, cm->at, cm->up); if (split) P.m[9] = -0.42f;     // vertical video: the scene sits above the AI panel
    M4 Vr = m4_look(sv(0, 0, 0), fwd, cm->up);
    FrameU* u = &c->u; u->vp = m4_mul(P, V); u->inv = m4_inv(m4_mul(P, Vr));

    // --- shadow frustum: the tower zone, or the vehicle alone while it is high
    SVec sc = base.y < 330 ? sv(10, 78, 0) : ci.mid; float sh = base.y < 330 ? 112.0f : v->length * 0.62f;
    M4 SV = m4_look(sv_add(sc, sv_mul(c->sun, 400)), sc, sv(0, 1, 0)); u->svp = m4_mul(m4_ortho(sh, 100, 900), SV);
    set4(u->cam, cm->eye.x, cm->eye.y, cm->eye.z, c->time); set4(u->sun, c->sun.x, c->sun.y, c->sun.z, sh);
    set4(u->plume0, noz.x, noz.y, noz.z, c->glow); set4(u->plume1, tip.x, tip.y, tip.z, R); set4(u->hull0, base.x, base.y, base.z, v->radius); set4(u->hull1, nose.x, nose.y, nose.z, u->hull1[3]);
    set4(u->view, c->w, c->h, cm->nearp, farp); set4(u->wind, fi.wind.x, fi.wind.y, fi.wind.z, c->wet);
    SVec air = sv_mul(fi.wind, env->wind_scale > 0 ? env->wind_scale : 1); storm_step(&c->storm, fwd, 2 * atanf(tanf(cm->fov * 0.5f) * c->w / c->h), air, dt);
    set4(u->storm, c->storm.flash, c->storm.azimuth, c->storm.seed, c->storm.on);

    // --- draw lists
    Item it[24]; int n = build_items(env, it), gone = c->boom > 0.10f; if (gone) { int k = 0; while (it[k].model != MD_TOWER) k++; memmove(it, it + k, (n - k) * sizeof(Item)); n -= k; }
    float eng[16][16]; int nsl = build_engines(c, env, eng, dt);
    rlDrawRenderBatchActive();
    gl_BeginQuery(GLC_TIME_ELAPSED, c->q[c->qi & 3]);
    frame_upload(c); gl_BindBufferBase(GLC_UBO, 0, c->ubo); gl_BindBuffer(GLC_ARRAY, c->vbo_inst); gl_BufferSubData(GLC_ARRAY, 0, sizeof eng, eng);
    gl_Disable(GLC_BLEND); gl_Enable(GLC_DEPTH_TEST); gl_DepthMask(1); gl_DepthFunc(GLC_LEQUAL); gl_Disable(GLC_CULL);

    gl_BindFramebuffer(GLC_FB, c->fb_shadow); gl_Viewport(0, 0, 2048, 2048); gl_Clear(GLC_DEPTH_BIT); gl_UseProgram(c->p_depth);
    for (int i = 0; i < n; i++) if (it[i].kind != 9 && !(base.y >= 330 && it[i].kind == 0 && it[i].model >= MD_TOWER)) { gl_UniformMatrix4fv(c->u_dmodel, 1, 0, it[i].m.m); draw_mesh(c, it[i].model); }

    gl_BindFramebuffer(GLC_FB, c->fb_ms); gl_Viewport(0, 0, c->w, c->h); gl_Clear(GLC_DEPTH_BIT);
    gl_bind(TU_SKY, GLC_TEX2D, c->t_sky); gl_bind(TU_NOISE, GLC_TEX2D, c->t_noise); gl_bind(TU_SHADOW, GLC_TEX2D, c->t_shadow);
    gl_UseProgram(c->p_obj);
    for (int i = 0; i < n; i++) {
        gl_UniformMatrix4fv(c->u_model, 1, 0, it[i].m.m); gl_UniformMatrix4fv(c->u_model2, 1, 0, it[i].m.m);
        gl_Uniform4f(c->u_mat, it[i].kind == 9 ? 0 : it[i].kind, it[i].heat, it[i].frost, it[i].soot); draw_mesh(c, it[i].model);
    }
    gl_UseProgram(c->p_inst); gl_Uniform4f(c->u_imat, 0, 0, 0, 0);
    if (!gone) draw_inst(c, MD_ENGINE, c->ivao[0], nsl); if (!gone && env->task == TASK_SHIP) draw_inst(c, MD_VAC, c->ivao[1], 3);
    draw_inst(c, MD_SHRUB, c->shrub_vao, c->shrubs);
    gl_UseProgram(c->p_ground); gl_BindVertexArray(c->vao_ground); gl_DrawElements(GLC_TRIS, c->ground_n, GLC_UINT, 0); c->draws++; c->tris += c->ground_n / 3;
    gl_UseProgram(c->p_sky); gl_bind(TU_A, GLC_TEX2D, c->t_clear); gl_DepthMask(0); full_tri(c);

    // --- resolve, then everything soft
    gl_BindFramebuffer(GLC_FB_READ, c->fb_ms); gl_BindFramebuffer(GLC_FB_DRAW, c->fb_res);
    gl_BlitFramebuffer(0, 0, c->w, c->h, 0, 0, c->w, c->h, GLC_COLOR_BIT | GLC_DEPTH_BIT, GLC_NEAREST);
    gl_BindFramebuffer(GLC_FB, c->fb_hdr); gl_Disable(GLC_DEPTH_TEST); gl_Enable(GLC_BLEND); gl_BlendFunc(GLC_ONE, GLC_1_SRC_ALPHA);
    gl_bind(TU_B, GLC_TEX2D, c->t_depth);
    Fog* g = &c->fog; FogIn gi; gi.nozzle = noz; gi.dir = dir; gi.wind = fi.wind; gi.sun = c->sun; gi.radius = R; gi.thrust = c->boom >= 0 ? 0 : b->thrust; gi.height = base.y; gi.dt = dt;
    c->draws += fog_step(g, &gi, c->t_noise3, c->vao_empty); int steam = g->live > 0;
    gl_bind(TU_B, GLC_TEX2D, c->t_depth);
    if (steam) {
        gl_BindFramebuffer(GLC_FB, g->fb); gl_Viewport(0, 0, g->w, g->h); gl_Disable(GLC_BLEND); gl_UseProgram(c->p_fog);
        gl_bind(TU_A, GLC_TEX3D, g->t[V3_DEN]); gl_bind(TU_C, GLC_TEX3D, c->t_noise3); gl_bind(TU_D, GLC_TEX3D, g->t[V3_LIGHT]); gl_bind(TU_E, GLC_TEX3D, g->t[V3_VEL]);
        gl_Uniform4f(c->u_flo, FOG_LO[0], FOG_LO[1], FOG_LO[2], FOG_SIZE[0] / g->nx * 0.5f); gl_Uniform4f(c->u_fsize, FOG_SIZE[0], FOG_SIZE[1], FOG_SIZE[2], FOG_SIGMA); full_tri(c);
        gl_bind(TU_A, GLC_TEX3D, 0); gl_bind(TU_D, GLC_TEX3D, 0); gl_bind(TU_E, GLC_TEX3D, 0);
    }
    gl_BindFramebuffer(GLC_FB, c->fb_hdr); gl_Viewport(0, 0, c->w, c->h); gl_Enable(GLC_BLEND);
    if (steam) { gl_UseProgram(c->p_fogup); gl_bind(TU_A, GLC_TEX2D, g->back); full_tri(c); }
    int np = fx_pack(&c->fx, cm->eye, fwd);
    gl_BindBuffer(GLC_ARRAY, c->vbo_part); gl_BufferSubData(GLC_ARRAY, 0, np * sizeof(ParticleGPU), c->fx.gpu);
    for (int pass = 0; pass < 2; pass++) {
        // Flame between the smoke behind it and the smoke in front: split at the flame's depth
        float dp = sv_dot(sv_sub(sv_mul(sv_add(noz, tip), 0.5f), cm->eye), fwd); int k = 0; while (k < np && c->fx.key[c->fx.order[k]] > dp) k++;
        if (L <= 0) k = np;
        int a = pass ? k : 0, m = pass ? np - k : k;
        if (m > 0) {
            gl_UseProgram(c->p_part); gl_bind(TU_C, GLC_TEX2D, c->t_puff); gl_UniformMatrix4fv(c->u_view, 1, 0, V.m); gl_BindVertexArray(c->vao_part); gl_BindBuffer(GLC_ARRAY, c->vbo_part);
            for (int i = 0; i < 3; i++) gl_VertexAttribPointer(i, 4, GLC_FLOAT, 0, sizeof(ParticleGPU), (void*)(size_t)(a * sizeof(ParticleGPU) + i * 16));
            gl_DrawArraysInstanced(GLC_STRIP, 0, 4, m); c->draws++; c->tris += m * 2;
        }
        if (pass == 0 && L > 0) {
            SVec y = td, x = sv_norm(sv_cross(y, sv(0, 0, 1))), z = sv_cross(x, y); M4 M = m4_axes(x, y, z, noz); M4 Mi = m4_rigid_inv(M);
            SVec rel = sv_sub(fi.wind, b->vel); SVec fl = sv(sv_dot(rel, x), sv_dot(rel, y), sv_dot(rel, z));
            static const int ST[3] = {20, 32, 48};
            gl_UseProgram(c->p_plume); gl_Uniform4f(c->u_pbox, ship ? 6.0f : R * (2.0f + c->wrap) + 5.0f, 0.2f, -L * 1.15f, 0); gl_UniformMatrix4fv(c->u_pmodel, 1, 0, M.m); gl_UniformMatrix4fv(c->u_pinv, 1, 0, Mi.m);
            gl_Uniform4f(c->u_pshape, R, L, s_clamp(mn / (2.45f * fmaxf(b->engines, 1)), 0, 1), c->wrap); gl_Uniform4f(c->u_pflow, s_clamp(fl.x, -40, 40) * 0.1f, fl.y, s_clamp(fl.z, -40, 40) * 0.1f, b->engines); gl_Uniform1i(c->u_psteps, ST[c->quality]);
            float jets[12] = {0};   // the ship's engines burn as separate jets
            if (ship) for (int i = 0; i < 3; i++) { SVec o = sq_rot(b->q, sv(cosf(2 * PI * i / 3 + 0.52f) * 1.02f, 0, sinf(2 * PI * i / 3 + 0.52f) * 1.02f)); jets[i * 4] = sv_dot(o, x); jets[i * 4 + 2] = sv_dot(o, z); jets[i * 4 + 3] = engine_lit(1, b->engines ? b->engines : 1, i, b->failed); }
            gl_Uniform4fv(c->u_pjets, 3, jets);
            gl_bind(TU_C, GLC_TEX3D, c->t_noise3); gl_Enable(GLC_CULL); gl_CullFace(GLC_FRONT); gl_BindVertexArray(c->vao_cube); gl_DrawArrays(GLC_TRIS, 0, 36); c->draws++; c->tris += 12; gl_Disable(GLC_CULL); gl_CullFace(GLC_BACK);
            gl_UseProgram(c->p_glow); gl_BlendFunc(GLC_ONE, GLC_ONE); full_tri(c); gl_BlendFunc(GLC_ONE, GLC_1_SRC_ALPHA);
        }
    }
    if (c->boom >= 0 && c->boom < 4) { gl_UseProgram(c->p_glow); gl_BlendFunc(GLC_ONE, GLC_ONE); full_tri(c); gl_BlendFunc(GLC_ONE, GLC_1_SRC_ALPHA); }
    gl_bind(TU_C, GLC_TEX3D, 0);
    if (steam && L > 0) { gl_UseProgram(c->p_fogup); gl_bind(TU_A, GLC_TEX2D, g->front); full_tri(c); }

    if (c->storm.on) {      // the box of rain grows with the lens so a long shot is not empty
        float box = exp2f(roundf(log2f(s_clamp(22.0f / cm->fov, 20, 400)))); static const int DROPS[3] = {3000, 6000, 9000};
        gl_UseProgram(c->p_rain); gl_bind(TU_B, GLC_TEX2D, c->t_depth); gl_Uniform4f(c->u_rain, c->storm.rain.x, c->storm.rain.y, c->storm.rain.z, box); gl_Uniform4f(c->u_fall, air.x, -9, air.z, 0);
        gl_BindVertexArray(c->vao_empty); gl_DrawArraysInstanced(GLC_STRIP, 0, 4, DROPS[c->quality]); c->draws++; c->tris += DROPS[c->quality] * 2;
    }

    // --- bloom and tonemap
    gl_Disable(GLC_BLEND); gl_UseProgram(c->p_bloom); int lv = c->quality == QUALITY_LOW ? 5 : 6;
    for (int i = 0; i < lv; i++) { gl_BindFramebuffer(GLC_FB, c->fb_bloom[i]); gl_Viewport(0, 0, c->bw[i], c->bh[i]); gl_bind(TU_A, GLC_TEX2D, i ? c->t_bloom[i - 1] : c->t_hdr);
        gl_Uniform4f(c->u_bp, 1.0f / (i ? c->bw[i - 1] : c->w), 1.0f / (i ? c->bh[i - 1] : c->h), i ? 1 : 0, 1); full_tri(c); }
    gl_Enable(GLC_BLEND); gl_BlendFunc(GLC_ONE, GLC_ONE);
    for (int i = lv - 2; i >= 0; i--) { gl_BindFramebuffer(GLC_FB, c->fb_bloom[i]); gl_Viewport(0, 0, c->bw[i], c->bh[i]); gl_bind(TU_A, GLC_TEX2D, c->t_bloom[i + 1]);
        gl_Uniform4f(c->u_bp, 1.0f / c->bw[i + 1], 1.0f / c->bh[i + 1], 2, 1); full_tri(c); }
    gl_Disable(GLC_BLEND); gl_BindFramebuffer(GLC_FB, 0); gl_Viewport(0, 0, c->w, c->h); gl_UseProgram(c->p_final);
    gl_bind(TU_A, GLC_TEX2D, c->t_hdr); gl_bind(TU_B, GLC_TEX2D, c->t_bloom[0]); gl_Uniform4f(c->u_fp, c->exposure, 0.030f, 0.35f, 0.012f); full_tri(c);
    gl_EndQuery(GLC_TIME_ELAPSED); c->qi++;
    if (c->qi > 4) { GLu ok = 0, ns = 0; gl_GetQueryObjectuiv(c->q[c->qi & 3], GLC_QREADY, &ok); if (ok) { gl_GetQueryObjectuiv(c->q[c->qi & 3], GLC_QRESULT, &ns); c->gpu_ms += (ns * 1e-6f - c->gpu_ms) * 0.1f; } }

    // --- hand the state back to raylib
    for (int i = 5; i >= 0; i--) gl_bind(i, GLC_TEX2D, 0);
    gl_UseProgram(0); gl_BindVertexArray(0); gl_BindBuffer(GLC_ARRAY, 0); gl_DepthMask(1); gl_Enable(GLC_BLEND); gl_BlendFunc(GLC_SRC_ALPHA, GLC_1_SRC_ALPHA);
    c->cpu_ms += ((float)(GetTime() - t0) * 1e3f - c->cpu_ms) * 0.1f;
    BeginDrawing();
    if (c->hud) hud_draw(c, env);
    EndDrawing();
}

void puf_close(Env* env) { if (env->client) { free(env->client->noise); free(env->client); env->client = NULL; if (IsWindowReady()) CloseWindow(); } }

// ------------------------------------------------------------------ HUD
static const char* hud_phase(const Env* e) {
    float up = sq_up(e->b.q).y;
    return e->outcome == OUT_CAUGHT ? "CAUGHT" : e->outcome != OUT_FLYING ? "LOST" : e->ct.touched[0] && e->ct.touched[1] ? "ON THE ARMS" : e->b.engines ? (e->task == TASK_SHIP && up < 0.9f ? "FLIP" : "LANDING BURN") : e->task == TASK_SHIP ? "BELLY FLOP" : "DESCENT";
}
// Engines, seen from below. r: radius of the dial.
static void hud_engines(const Client* c, const Env* e, float ex, float ey, float r) {
    Color lo = {196, 202, 210, 255}, am = {255, 164, 74, 255}; float k = r / 46; DrawCircleLinesV(CLITERAL(Vector2){ex, ey}, r, ca(lo, 0.5f));
    int bst = e->task == TASK_BOOSTER, n = bst ? 33 : 6;
    for (int i = 0; i < n; i++) {
        float a, q, sz = bst ? 4.2f * k : 7.5f * k, h = 0;
        if (i < 3) { a = 2 * PI * i / 3 + .52f; q = bst ? .20f : .27f; h = c->heat[i]; }
        else if (!bst) { a = 2 * PI * (i - 3) / 3 + .52f + PI / 3; q = .62f; sz = 12 * k; }
        else if (i < 13) { a = 2 * PI * (i - 3) / 10; q = .52f; h = c->heat[i]; } else { a = 2 * PI * (i - 12.5f) / 20; q = .84f; }
        Vector2 p = {ex + cosf(a) * q * r, ey + sinf(a) * q * r};
        if (e->b.failed == i + 1) { DrawCircleV(p, sz * 1.9f, ca(B_RED, 0.30f)); DrawCircleV(p, sz * 1.15f, B_RED); }
        else if (h > 0.45f && c->boom < 0) { DrawCircleV(p, sz * 1.5f, ca(am, 0.25f)); DrawCircleV(p, sz, am); } else DrawCircleLinesV(p, sz, ca(lo, 0.7f));
    }
}
// Wind at the vehicle, as the camera sees it: right = blowing to the right, up = away from the camera.
static void hud_wind(const Client* c, const Env* e, float x, float y, float r) {
    SVec w = sv_mul(sv_add(e->wind.mean, e->wind.gust), e->wind_scale), f = sv_sub(c->cam.at, c->cam.eye); f.y = 0; f = sv_norm(f); float k = r / 46, sp = sv_len(w); char s[32];
    Vector2 d = {-f.z * w.x + f.x * w.z, -(f.x * w.x + f.z * w.z)}; float l = sqrtf(d.x * d.x + d.y * d.y); if (l > 0.01f) { d.x /= l; d.y /= l; }
    DrawCircleV(CLITERAL(Vector2){x, y}, r, ca(BLACK, 0.35f)); DrawCircleLinesV(CLITERAL(Vector2){x, y}, r, ca(B_LO, 0.6f));
    float m = r * (0.35f + 0.6f * s_clamp(sp / 20, 0, 1)); Vector2 a = {x - d.x * m * 0.8f, y - d.y * m * 0.8f}, b = {x + d.x * m * 0.8f, y + d.y * m * 0.8f}, n = {-d.y, d.x}; float hw = 9 * k;
    DrawLineEx(a, b, 4 * k, B_POS); DrawLineEx(b, CLITERAL(Vector2){b.x - d.x * hw * 1.5f + n.x * hw, b.y - d.y * hw * 1.5f + n.y * hw}, 4 * k, B_POS); DrawLineEx(b, CLITERAL(Vector2){b.x - d.x * hw * 1.5f - n.x * hw, b.y - d.y * hw * 1.5f - n.y * hw}, 4 * k, B_POS);
    snprintf(s, sizeof s, "%.0f km/h", sp * 3.6f); txt(c->f_num, s, x, y + r + 6 * k, 19 * k, 0.5f, B_HI); txt(c->f_txt, "WIND", x, y - r - 21 * k, 15 * k, 0.5f, B_LO);
}
static int hud_project(const Client* c, SVec p, Vector2* o) {
    const float* m = c->u.vp.m; float w = m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15]; if (w < 1) return 0;
    o->x = (0.5f + 0.5f * (m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12]) / w) * GetScreenWidth(); o->y = (0.5f - 0.5f * (m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13]) / w) * GetScreenHeight(); return 1;
}
static void hud_arrow(const Client* c, SVec a, SVec d, float len, const char* name, Color col, float k) {
    Vector2 p, q; if (sv_len(d) < 1e-4f || !hud_project(c, a, &p) || !hud_project(c, sv_add(a, sv_mul(sv_norm(d), len)), &q)) return;
    float x = q.x - p.x, y = q.y - p.y, l = sqrtf(x * x + y * y); if (l < 8 * k || l > 4000) return;
    x /= l; y /= l; float h = 11 * k; DrawLineEx(p, q, 3 * k, col); DrawTriangle(CLITERAL(Vector2){q.x + x * h, q.y + y * h}, CLITERAL(Vector2){q.x + y * h * 0.6f, q.y - x * h * 0.6f}, CLITERAL(Vector2){q.x - y * h * 0.6f, q.y + x * h * 0.6f}, col); DrawTriangle(CLITERAL(Vector2){q.x + x * h, q.y + y * h}, CLITERAL(Vector2){q.x - y * h * 0.6f, q.y + x * h * 0.6f}, CLITERAL(Vector2){q.x + y * h * 0.6f, q.y - x * h * 0.6f}, col);
    txt(c->f_txt, name, q.x + x * 16 * k + 6 * k, q.y + y * 16 * k - 8 * k, 17 * k, x < -0.3f ? 1 : 0, col);
}
// Flight path, thrust and wind drawn into the scene
static void hud_scene(const Client* c, const Env* e, float k) {
    const Brain* r = &c->brain; const Body* b = &e->b; if (c->boom >= 0 || c->cam.shot == CAM_ONBOARD || c->cam.shot == CAM_ARMS) return;
    Vector2 p, q; int ok = 0; for (int i = 0; i < r->tn; i++) { int o = hud_project(c, r->trail[i], &q); if (o && ok && fabsf(q.x - p.x) + fabsf(q.y - p.y) < 2000) DrawLineEx(p, q, 2 * k, ca(B_POS, 0.15f + 0.6f * i / r->tn)); ok = o; p = q; }
    if (e->outcome != OUT_FLYING) return;
    float L = e->v.length; SVec mid = body_point(b, sv(0, L * 0.5f, 0)), top = body_point(b, sv(0, L * 0.8f, 0)), dir = sq_rot(b->q, sv(sinf(b->gim[0]), 1, sinf(b->gim[1])));
    if (b->thrust > 1e5f) hud_arrow(c, body_point(b, sv(5.5f, 1, 0)), dir, L * (0.25f + 0.5f * s_clamp(b->thrust / (3 * e->v.thrust), 0, 1)), "THRUST", B_NEG, k);
    SVec w = sv_mul(sv_add(e->wind.mean, e->wind.gust), e->wind_scale); if (sv_len(w) > 0.5f) hud_arrow(c, top, w, L * (0.15f + 0.03f * sv_len(w)), "WIND", B_POS, k); (void)mid;
}
// Vertical video: clear of the title and buttons that Shorts draws over the picture
static void hud_tall(Client* c, Env* e) {
    float W = GetScreenWidth(), H = GetScreenHeight(), k = W / 1080.0f * 1.5f, y = H * 0.722f; const Body* b = &e->b; char s[48]; int split = c->brain.show && c->brain.mem;
    DrawRectangleGradientV(0, (int)(H * 0.60f), (int)W, (int)(H * 0.40f), ca(BLACK, 0), ca(BLACK, 0.72f));
    Color pc = e->outcome == OUT_CAUGHT ? B_OK : e->outcome != OUT_FLYING ? B_RED : B_HI; txt(c->f_num, hud_phase(e), 48 * W / 1080, y, 30 * k, 0, pc);
    SVec pin = c->boom >= 0 ? sv(0, c->boom_base.y + e->v.pin_y, 0) : body_point(b, sv(0, e->v.pin_y, 0)); float to = pin.y - e->t.y; static const char* nm[3] = {"SPEED", "TO ARMS", "FUEL"}; static const char* un[3] = {"km/h", "m", "t"}; float val[3] = {sv_len(b->vel) * 3.6f, fabsf(to) < 0.5f ? 0 : to, b->prop / 1e3f};
    if (c->boom >= 0) val[0] = 0;
    for (int i = 0; i < 3; i++) { float x = (48 + 300 * i) * W / 1080; txt(c->f_txt, nm[i], x, y + 44 * k, 17 * k, 0, B_LO); snprintf(s, sizeof s, "%.0f", val[i]); txt(c->f_num, s, x, y + 62 * k, 36 * k, 0, B_HI); float w = MeasureTextEx(c->f_num, s, 36 * k, 36 * k * 0.02f).x; txt(c->f_txt, un[i], x + w + 6 * k, y + 77 * k, 17 * k, 0, B_LO); }
    float dx = W - 105 * W / 1080, dy = H * (split ? 0.235f : 0.31f); hud_engines(c, e, dx, dy, 46 * k); if (c->storm.on) hud_wind(c, e, dx, dy + 150 * k, 46 * k);
    if (split) brain_tall(&c->brain, e->cmd, e->task, c->f_num, c->f_txt, 40 * W / 1080, H * 0.462f, 892 * W / 1080, H * 0.247f, W / 1080);
    else if (c->bad_age >= 0) fail_draw(&c->brain, c->brain.mem != NULL, b->failed, c->f_num, c->f_txt, 40 * W / 1080, H * 0.555f, 892 * W / 1080, H * 0.150f, W / 1080 * 1.45f);
}
static void hud_draw(Client* c, Env* e) {
    if (c->tag) { float u = fminf(GetScreenWidth(), GetScreenHeight()) / 1080.0f, ty = GetScreenHeight() > GetScreenWidth() ? 150 * u : 34 * u; txt(c->f_num, "SIMULATION", 48 * u + 1.5f * u, ty + 1.5f * u, 30 * u, 0, ca(BLACK, 0.55f)); txt(c->f_num, "SIMULATION", 48 * u, ty, 30 * u, 0, ca(B_HI, 0.92f)); }
    if (c->brain.show && c->brain.mem) hud_scene(c, e, fminf(GetScreenWidth(), GetScreenHeight()) / 900.0f);
    if (GetScreenHeight() > GetScreenWidth()) { hud_tall(c, e); return; }
    float W = GetScreenWidth(), H = GetScreenHeight(), k = fminf(H / 900.0f, W / 1400.0f); const Body* b = &e->b;
    Color hi = {238, 240, 242, 255}, lo = {196, 202, 210, 255}, am = {255, 164, 74, 255}; char s[96];
    DrawRectangleGradientV(0, (int)(H - 150 * k), (int)W, (int)(150 * k), ca(BLACK, 0), ca(BLACK, 0.70f));
    float y = H - 74 * k; SVec up = sq_rot(b->q, sv(0, 1, 0)), base = c->boom >= 0 ? c->boom_base : body_point(b, sv(0, 0, 0)), pin = c->boom >= 0 ? sv_add(base, sv(0, e->v.pin_y, 0)) : body_point(b, sv(0, e->v.pin_y, 0));
    float X[5] = {56 * k, 226 * k, 396 * k, 566 * k, 736 * k};
    static const char* nm[4] = {"SPEED", "ALTITUDE", "TO ARMS", "PROPELLANT"}; char v[4][32]; static const char* un[4] = {"km/h", "m", "m", "t"};
    snprintf(v[0], 32, "%.0f", c->boom >= 0 ? 0 : sv_len(b->vel) * 3.6f); snprintf(v[1], 32, "%.0f", fmaxf(base.y, 0)); snprintf(v[2], 32, "%.1f", fabsf(pin.y - e->t.y) < 0.05f ? 0.0f : pin.y - e->t.y); snprintf(v[3], 32, "%.1f", b->prop / 1e3f);
    for (int i = 0; i < 4; i++) { txt(c->f_txt, nm[i], X[i], y - 20 * k, 17 * k, 0, lo); txt(c->f_num, v[i], X[i], y, 34 * k, 0, hi);
        float w = MeasureTextEx(c->f_num, v[i], 34 * k, 34 * k * 0.02f).x; txt(c->f_txt, un[i], X[i] + w + 6 * k, y + 14 * k, 16 * k, 0, lo); }
    float ey = H - 74 * k; hud_engines(c, e, W - 96 * k, ey, 46 * k);
    if (c->storm.on) hud_wind(c, e, W - 370 * k, ey, 40 * k);
    if (c->brain.show && c->brain.mem) brain_draw(&c->brain, e->cmd, e->task, c->f_num, c->f_txt, W - 372 * k, 24 * k, 348 * k, H - 200 * k, k * 0.98f, 0);
    if (c->bad_age >= 0) fail_draw(&c->brain, c->brain.mem != NULL, b->failed, c->f_num, c->f_txt, 40 * k, H - 340 * k, 470 * k, 180 * k, k);
    // Attitude: side view, tower side on the left
    float ax = W - 214 * k, len = 42 * k; Vector2 A = {ax - up.x * len, ey + up.y * len}, B = {ax + up.x * len, ey - up.y * len};
    DrawLineEx(CLITERAL(Vector2){ax, ey - 46 * k}, CLITERAL(Vector2){ax, ey + 46 * k}, 1, ca(lo, 0.35f)); DrawLineEx(A, B, 7 * k, hi); DrawCircleV(B, 3.5f * k, hi); if (b->engines) DrawCircleV(A, 6 * k, am);
    snprintf(s, sizeof s, "%.0f\u00b0", acosf(s_clamp(up.y, -1, 1)) * RAD2DEG); txt(c->f_num, s, ax - 60 * k, ey - 9 * k, 18 * k, 1, lo);
    // Phase
    const char* ph = hud_phase(e);
    txt(c->f_txt, e->task == TASK_BOOSTER ? "BOOSTER CATCH" : "SHIP CATCH", W * 0.5f + 150 * k, y - 20 * k, 17 * k, 0, lo); txt(c->f_num, ph, W * 0.5f + 150 * k, y + 4 * k, 26 * k, 0, e->outcome == OUT_CAUGHT ? CLITERAL(Color){126, 214, 146, 255} : e->outcome != OUT_FLYING ? CLITERAL(Color){240, 104, 88, 255} : hi);
    if (c->hud == 2) {
        snprintf(s, sizeof s, "%d fps  gpu %.2f ms  cpu %.2f ms  %d draws  %dk tris  %d particles", GetFPS(), c->gpu_ms, c->cpu_ms, c->draws, c->tris / 1000, c->fx.n); txt(c->f_num, s, 20 * k, 16 * k, 16 * k, 0, hi);
        snprintf(s, sizeof s, "camera %s (0-%d)  time T  hud H  full screen F", CAM_NAME[c->cam.shot], NUM_CAMS - 1); txt(c->f_num, s, 20 * k, 38 * k, 16 * k, 0, lo);
        snprintf(s, sizeof s, "reward %+.3f   progress %+.3f  jerk %+.3f  aim %+.3f  hover %+.3f  fast %+.3f  end %+.3f", e->ep_return, e->ep_progress, e->ep_jerk, e->ep_aim, e->ep_hover, e->ep_fast, e->ep_end); txt(c->f_num, s, 20 * k, 60 * k, 16 * k, 0, hi);
        snprintf(s, sizeof s, "conditions %.2f  %s  level %.2f  engine %s", e->diff, e->exam ? "exam" : "practice", e->level[e->task], b->failed ? "FAILED" : "ok"); txt(c->f_num, s, 20 * k, 82 * k, 16 * k, 0, b->failed ? am : lo);
    }
}
