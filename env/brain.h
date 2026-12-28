// "AI view": what the neural network receives, remembers, decides and expects, live. Read-only.
// Also the last seconds of commands, for the engine-out strip.
#pragma once
#include "raylib.h"
#include "fx.h"

#define BRAIN_IN 56
#define BRAIN_MEM 256
#define BRAIN_HIST 600      // ticks
#define BRAIN_TRAIL 400

typedef struct {
    // Set by the program that runs the policy. NULL: no network is flying.
    const float *in, *mem, *value;
    int show;
    float mean[BRAIN_MEM], dev[BRAIN_MEM], act[BRAIN_MEM];      // each cell against its own usual range
    float last_mem[BRAIN_MEM]; int seen;
    float v[BRAIN_HIST], thr[BRAIN_HIST], steer[BRAIN_HIST]; int n;     // ring, newest at n - 1
    int fail_n;                 // n when the engine quit, 0 = no failure
    SVec trail[BRAIN_TRAIL]; int tn;
} Brain;

static Color ca(Color c, float a) { c.a = (unsigned char)(255 * s_clamp(a, 0, 1)); return c; }
static void txt(Font f, const char* s, float x, float y, float sz, float align, Color col) {
    Vector2 m = MeasureTextEx(f, s, sz, sz * 0.02f), p = {x - m.x * align, y}; DrawTextEx(f, s, p, sz, sz * 0.02f, col);
}
static const Color B_HI = {238, 240, 242, 255}, B_LO = {176, 184, 194, 255}, B_POS = {92, 214, 224, 255}, B_NEG = {255, 146, 84, 255}, B_RED = {255, 84, 70, 255}, B_OK = {126, 214, 146, 255};

static void brain_reset(Brain* b) { b->seen = b->n = b->tn = b->fail_n = 0; memset(b->dev, 0, sizeof b->dev); memset(b->act, 0, sizeof b->act); }
static float throttle_pct(float a) { return 30.0f + 35.0f * (s_clamp(a, -1, 1) + 1.0f); }

// Called once per 60 Hz tick.
static void brain_step(Brain* b, const float* cmd, SVec base, int failed) {
    int i = b->n % BRAIN_HIST;
    b->v[i] = b->value ? *b->value : 0; b->thr[i] = throttle_pct(cmd[0]); b->steer[i] = sqrtf(cmd[1] * cmd[1] + cmd[2] * cmd[2]); b->n++;
    if (failed && !b->fail_n) b->fail_n = b->n;
    if (b->n % 6 == 1) { if (b->tn == BRAIN_TRAIL) { memmove(b->trail, b->trail + 1, sizeof(SVec) * (BRAIN_TRAIL - 1)); b->tn--; } b->trail[b->tn++] = base; }
    if (!b->mem) return;
    int fresh = memcmp(b->last_mem, b->mem, sizeof b->last_mem) != 0;      // the network decides 20 times a second
    if (fresh || !b->seen) {
        memcpy(b->last_mem, b->mem, sizeof b->last_mem);
        for (int k = 0; k < BRAIN_MEM; k++) {
            float x = b->mem[k]; if (!b->seen) b->mean[k] = x;
            float d = x - b->mean[k]; b->mean[k] += d * 0.03f; b->dev[k] = fmaxf(b->dev[k] * 0.995f, fabsf(d));
        }
        b->seen = 1;
    }
    for (int k = 0; k < BRAIN_MEM; k++) { float t = b->dev[k] > 1e-5f ? (b->mem[k] - b->mean[k]) / b->dev[k] : 0; b->act[k] += (t - b->act[k]) * 0.3f; }
}

static void brain_cell(float x, float y, float s, float v) {
    float a = s_clamp(fabsf(v), 0, 1); Rectangle r = {x, y, s, s};
    DrawRectangleRounded(r, 0.25f, 3, ca(WHITE, 0.07f)); DrawRectangleRounded(r, 0.25f, 3, ca(v >= 0 ? B_POS : B_NEG, powf(a, 0.8f) * 0.95f));
}

// Panel in the box x, y, w, h. wide: three columns side by side (vertical video), else stacked.
static void brain_draw(const Brain* b, const float* cmd, int ship, Font num, Font tx, float x, float y, float w, float h, float k, int wide) {
    static const struct { const char* name; int a, n; } G[] = {{"POSITION", 0, 9}, {"SPEED", 9, 6}, {"TILT, MOTION", 15, 12}, {"ENGINES", 27, 8}, {"FUEL", 35, 1}, {"FINS, FLAPS", 36, 4}, {"TOWER ARMS", 40, 5}, {"LAST COMMAND", 45, 8}, {"CAN IT STOP?", 53, 1}, {"VEHICLE", 54, 2}};
    static const char* A[2][8] = {{"THROTTLE", "STEER X", "STEER Z", "ROLL", "ENGINES", "FINS X", "FINS Z", "FIN ROLL"}, {"THROTTLE", "STEER X", "STEER Z", "ROLL", "ENGINES", "FLAP PITCH", "FLAP ROLL", "FLAP YAW"}};
    DrawRectangleRounded(CLITERAL(Rectangle){x, y, w, h}, 0.035f, 6, CLITERAL(Color){8, 12, 18, 176}); DrawRectangleRoundedLines(CLITERAL(Rectangle){x, y, w, h}, 0.035f, 6, ca(B_POS, 0.35f));
    float p = 18 * k, X = x + p, Y = y + p * 0.8f, W = w - 2 * p; char s[64];
    txt(tx, "AI PILOT: LIVE NEURAL NETWORK", X, Y, 21 * k, 0, B_HI); DrawCircleV(CLITERAL(Vector2){x + w - p - 5 * k, Y + 11 * k}, 5 * k, B_POS); Y += 36 * k;
    float cw = wide ? (W - 2 * 22 * k) / 3 : W, gx = X, gy = Y;
    // 1. Senses
    txt(tx, "IT SENSES  56 inputs", gx, gy, 16 * k, 0, B_POS); gy += 24 * k; float lh = 19 * k, c = 11.5f * k;
    for (int g = 0; g < 10; g++) { txt(tx, G[g].name, gx, gy + 1 * k, 13.5f * k, 0, B_LO);
        for (int i = 0; i < G[g].n; i++) brain_cell(gx + 112 * k + i * (c + 2.5f * k), gy + 1 * k, c, b->in[G[g].a + i]);
        gy += lh; }
    // 2. Memory
    if (wide) { gx += cw + 22 * k; gy = Y; } else gy += 8 * k;
    txt(tx, "IT REMEMBERS  256 memory cells", gx, gy, 16 * k, 0, B_POS); gy += 24 * k;
    int cols = wide ? 16 : 32; float m = cw / cols; for (int i = 0; i < BRAIN_MEM; i++) brain_cell(gx + (i % cols) * m, gy + (i / cols) * m, m - 2 * k, b->act[i]);
    gy += m * (BRAIN_MEM / cols);
    // 3. Commands
    if (wide) { gx += cw + 22 * k; gy = Y; } else gy += 10 * k;
    txt(tx, "IT DECIDES  20 times a second", gx, gy, 16 * k, 0, B_POS); gy += 24 * k; float bx = gx + 98 * k, bw = cw - 98 * k;
    for (int i = 0; i < 8; i++) { float v = s_clamp(cmd[i], -1, 1), mid = bx + bw * 0.5f; txt(tx, A[ship][i], gx, gy + 1 * k, 13.5f * k, 0, B_LO);
        DrawRectangleRec(CLITERAL(Rectangle){bx, gy + 4 * k, bw, 8 * k}, ca(WHITE, 0.08f)); DrawRectangleRec(CLITERAL(Rectangle){v < 0 ? mid + v * bw * 0.5f : mid, gy + 4 * k, fabsf(v) * bw * 0.5f, 8 * k}, v >= 0 ? B_POS : B_NEG);
        DrawRectangleRec(CLITERAL(Rectangle){mid - 0.5f * k, gy + 1 * k, 1 * k, 14 * k}, ca(WHITE, 0.4f)); gy += lh; }
    // 4. The value head: the return it expects from here. Not a probability.
    gy += 8 * k; snprintf(s, sizeof s, "%+.2f", b->value ? *b->value : 0); txt(tx, "SCORE IT EXPECTS", gx, gy, 16 * k, 0, B_POS); txt(num, s, gx + cw, gy - 2 * k, 20 * k, 1, B_HI); gy += 26 * k;
    float gh = y + h - p - gy; int have = b->n < BRAIN_HIST ? b->n : BRAIN_HIST; if (gh < 14 * k) return;
    DrawRectangleRec(CLITERAL(Rectangle){gx, gy, cw, gh}, ca(WHITE, 0.05f)); DrawLineEx(CLITERAL(Vector2){gx, gy + gh * 0.5f}, CLITERAL(Vector2){gx + cw, gy + gh * 0.5f}, 1, ca(WHITE, 0.2f));
    Vector2 q = {0, 0}; for (int i = 0; i < have; i += 3) { Vector2 r = {gx + cw * i / BRAIN_HIST, gy + gh * (0.5f - 0.25f * s_clamp(b->v[(b->n - have + i) % BRAIN_HIST], -2, 2))}; if (i) DrawLineEx(q, r, 2 * k, B_POS); q = r; }
}

// Vertical video: fewer, larger parts. s: pixels per 1/1080 of the width.
static void brain_tall(const Brain* b, const float* cmd, int ship, Font num, Font tx, float x, float y, float w, float h, float s) {
    static const char* A[2][8] = {{"THROTTLE", "STEER X", "STEER Z", "ROLL", "ENGINES", "FINS X", "FINS Z", "FIN ROLL"}, {"THROTTLE", "STEER X", "STEER Z", "ROLL", "ENGINES", "FLAP PITCH", "FLAP ROLL", "FLAP YAW"}}; char t[32];
    DrawRectangleRounded(CLITERAL(Rectangle){x, y, w, h}, 0.05f, 6, CLITERAL(Color){8, 12, 18, 190}); DrawRectangleRoundedLines(CLITERAL(Rectangle){x, y, w, h}, 0.05f, 6, ca(B_POS, 0.4f));
    float p = 22 * s, X = x + p, Y = y + 14 * s, c = (w - 2 * p) / 56;
    txt(tx, "WHAT IT SENSES", X, Y, 25 * s, 0, B_POS); txt(tx, "56 inputs", x + w - p, Y, 25 * s, 1, B_LO); Y += 31 * s; for (int i = 0; i < 56; i++) { brain_cell(X + i * c, Y, c - 2.5f * s, b->in[i]); } Y += c + 12 * s;
    float g = y + h - p - Y - 33 * s, m = g / 16, rx = X + g + 34 * s, bx = rx + 172 * s, bw = x + w - p - bx, lh = 29.5f * s;
    txt(tx, "WHAT IT REMEMBERS", X, Y, 25 * s, 0, B_POS); txt(tx, "WHAT IT DECIDES", rx, Y, 25 * s, 0, B_POS); Y += 33 * s;
    for (int i = 0; i < BRAIN_MEM; i++) brain_cell(X + (i % 16) * m, Y + (i / 16) * m, m - 2.5f * s, b->act[i]);
    for (int i = 0; i < 8; i++) { float v = s_clamp(cmd[i], -1, 1), mid = bx + bw * 0.5f, yy = Y + i * lh; txt(tx, A[ship][i], rx, yy, 24 * s, 0, B_HI);
        DrawRectangleRec(CLITERAL(Rectangle){bx, yy + 5 * s, bw, 16 * s}, ca(WHITE, 0.09f)); DrawRectangleRec(CLITERAL(Rectangle){v < 0 ? mid + v * bw * 0.5f : mid, yy + 5 * s, fabsf(v) * bw * 0.5f, 16 * s}, v >= 0 ? B_POS : B_NEG); DrawRectangleRec(CLITERAL(Rectangle){mid - s, yy + 2 * s, 2 * s, 22 * s}, ca(WHITE, 0.5f)); }
    float yy = Y + 8 * lh + 6 * s; snprintf(t, sizeof t, "%+.2f", b->value ? *b->value : 0); txt(tx, "SCORE IT EXPECTS", rx, yy, 24 * s, 0, B_POS); txt(num, t, x + w - p, yy - 5 * s, 34 * s, 1, B_HI);
}

// Throttle and steering around the moment an engine quit, from the commands really given.
static void fail_draw(const Brain* b, int pilot_ai, int engine, Font num, Font tx, float x, float y, float w, float h, float k) {
    if (!b->fail_n) return;
    int since = b->n - b->fail_n, PRE = 60, POST = 180; if (since > 420) return;
    float a = s_clamp((420 - since) / 40.0f, 0, 1); char s[64];
    DrawRectangleRounded(CLITERAL(Rectangle){x, y, w, h}, 0.06f, 6, ca(CLITERAL(Color){22, 8, 8, 255}, 0.74f * a)); DrawRectangleRoundedLines(CLITERAL(Rectangle){x, y, w, h}, 0.06f, 6, ca(B_RED, 0.8f * a));
    float p = 16 * k; snprintf(s, sizeof s, "ENGINE %d OUT", engine); txt(num, s, x + p, y + p * 0.7f, 30 * k, 0, ca(B_RED, a));
    txt(tx, pilot_ai ? "HOW THE AI REACTS" : "HOW THE AUTOPILOT REACTS", x + p, y + p * 0.7f + 36 * k, 16 * k, 0, ca(B_HI, a));
    float gy = y + p * 0.7f + 62 * k, gh = (y + h - p * 0.8f - gy) * 0.5f - 5 * k, lx = x + p + 92 * k, gw = w - 2 * p - 92 * k - 62 * k;
    for (int r = 0; r < 2; r++) {
        const float* d = r ? b->steer : b->thr; float hi = r ? 1.42f : 100, lo = r ? 0 : 30, y0 = gy + r * (gh + 10 * k); Color col = r ? B_NEG : B_POS;
        txt(tx, r ? "STEERING" : "THROTTLE", x + p, y0 + gh * 0.5f - 8 * k, 15 * k, 0, ca(B_LO, a)); DrawRectangleRec(CLITERAL(Rectangle){lx, y0, gw, gh}, ca(WHITE, 0.06f * a));
        Vector2 q = {0, 0}; int first = 1; float v = 0;
        for (int i = -PRE; i <= POST && i <= since - 1; i++) { int j = b->fail_n - 1 + i; if (j < 0 || j < b->n - BRAIN_HIST || j >= b->n) continue; v = d[j % BRAIN_HIST];
            Vector2 t = {lx + gw * (i + PRE) / (PRE + POST), y0 + gh * (1 - s_clamp((v - lo) / (hi - lo), 0, 1))}; if (!first) DrawLineEx(q, t, 2.5f * k, ca(col, a)); q = t; first = 0; }
        float now = d[(b->n - 1) % BRAIN_HIST]; snprintf(s, sizeof s, r ? "%.0f%%" : "%.0f%%", r ? now / 1.4142f * 100 : now); txt(num, s, x + w - p, y0 + gh * 0.5f - 11 * k, 20 * k, 1, ca(B_HI, a));
        float fx = lx + gw * PRE / (PRE + POST); DrawLineEx(CLITERAL(Vector2){fx, y0}, CLITERAL(Vector2){fx, y0 + gh}, 2 * k, ca(B_RED, a));
    }
}
