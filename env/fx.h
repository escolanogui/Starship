// Pooled particles: engine soot and vapour vents. Pad steam is simulated in fog.h.
#pragma once
#include "gl.h"

#define FX_MAX 3000
typedef struct { SVec p, v; float size, grow, life, age, alpha, rot, spin, drag, buoy; float r, g, b, emit; unsigned char cell; } Particle;
typedef struct { float a[4], b[4], c[4]; } ParticleGPU;
typedef struct {
    Particle p[FX_MAX]; int n, cap;
    ParticleGPU gpu[FX_MAX]; int order[FX_MAX]; float key[FX_MAX];
    float acc[8], clock; unsigned int rng;
} Fx;

static float fx_r(Fx* f) { f->rng ^= f->rng << 13; f->rng ^= f->rng >> 17; f->rng ^= f->rng << 5; return (f->rng >> 8) * (1.0f / 16777216.0f); }
static float fx_u(Fx* f, float a, float b) { return a + (b - a) * fx_r(f); }

static Particle* fx_new(Fx* f, SVec p, SVec v, float size, float grow, float life, float alpha) {
    if (f->n >= f->cap) return NULL;
    Particle* q = &f->p[f->n++];
    q->p = p; q->v = v; q->size = size; q->grow = grow; q->life = life; q->age = 0; q->alpha = alpha;
    q->rot = fx_u(f, 0, 6.28f); q->spin = fx_u(f, -0.25f, 0.25f); q->drag = 0.6f; q->buoy = 0.0f;
    q->r = q->g = q->b = 0.85f; q->emit = 0; q->cell = (unsigned char)(fx_r(f) * 4.0f); return q;
}
static int fx_due(Fx* f, int ch, float rate, float dt) { f->acc[ch] += rate * dt; int k = (int)f->acc[ch]; f->acc[ch] -= k; return k; }

typedef struct {
    int task, engines; float power;         // 0..1 of the landing group's thrust
    SVec nozzle, dir, tip, base, up, side, vel, wind;
    float height;                           // nozzle height above ground
    SVec bad; float bad_age;                // failed engine: position, s since it quit (< 0 = none)
} FxIn;

static void fx_step(Fx* f, const FxIn* in, float dt) {
    // Soot and hot vapour leaving the flame's end
    for (int k = fx_due(f, 6, in->engines ? (34.0f + 26.0f * in->power) * (in->task == TASK_BOOSTER ? 1.0f : 0.35f) : 0.0f, dt); k > 0; k--) {
        float t = fx_u(f, 0.55f, 1.0f); SVec p = sv_add(in->nozzle, sv_mul(sv_sub(in->tip, in->nozzle), t));
        p = sv_sub(p, sv_mul(in->vel, dt * fx_r(f)));
        if (p.y < 3) continue;
        Particle* q = fx_new(f, sv_add(p, sv(fx_u(f, -3, 3), fx_u(f, -3, 3), fx_u(f, -3, 3))), sv_add(sv_add(sv_mul(in->vel, 0.85f), sv_mul(in->dir, 22.0f)), sv(fx_u(f, -4, 4), fx_u(f, -3, 3), fx_u(f, -4, 4))),
                             fx_u(f, 3, 5), fx_u(f, 2.2f, 4.0f), fx_u(f, 3.5f, 7.5f), fx_u(f, 0.03f, 0.09f) / (1.0f + sv_len(in->vel) * 0.012f));
        if (q) { q->r = 0.15f; q->g = 0.155f; q->b = 0.19f; q->buoy = 1.2f; q->drag = 0.9f; }
    }
    // Cold-gas vents: small bright puffs in bursts, mostly from the skirt, curling away on the wind
    static const float VY[2][3] = {{4.0f, 9.0f, 66.0f}, {3.0f, 11.0f, 30.0f}}, RATE[3] = {60, 14, 8}; float vsp = sv_len(in->vel);
    f->clock += dt;
    for (int j = 0; j < 3; j++) for (int m = 0; m < 2; m++) {
        float s = m ? 1.0f : -1.0f, gate = sinf(f->clock * (1.3f + 0.7f * j) + 2.1f * m + j) + 0.6f * sinf(f->clock * 3.7f + 1.7f * j - m);
        for (int k = fx_due(f, j * 2 + m, gate > 0.45f ? RATE[j] * (1.6f + vsp * 0.05f) : 0, dt); k > 0; k--) {
            SVec p = sv_add(in->base, sv_add(sv_mul(in->up, VY[in->task][j]), sv_mul(in->side, s * 4.6f)));
            p = sv_sub(p, sv_mul(in->vel, dt * fx_r(f)));      // spread along the path flown this frame
            Particle* q = fx_new(f, p, sv_add(sv_mul(in->vel, 0.8f), sv_add(sv_mul(in->side, s * fx_u(f, 6, 12)), sv(fx_u(f, -3.5f, 3.5f), fx_u(f, -3.5f, 3.5f), fx_u(f, -3.5f, 3.5f)))),
                                 fx_u(f, 0.25f, 0.6f), fx_u(f, 1.0f, 3.2f), fx_u(f, 0.4f, 1.6f), fx_u(f, 0.16f, 0.42f) / (1.0f + vsp * 0.10f));
            if (q) { q->r = q->g = q->b = 0.96f; q->drag = 2.4f; q->spin *= 5; }
        }
    }
    // After shutdown the engine bay keeps steaming
    if (!in->engines && in->height < 140 && in->height > 2) for (int k = fx_due(f, 7, 22.0f, dt); k > 0; k--) {
        Particle* q = fx_new(f, sv_add(in->base, sv(fx_u(f, -3, 3), -0.5f, fx_u(f, -3, 3))), sv(fx_u(f, -1, 1), fx_u(f, -3.5f, -0.5f), fx_u(f, -1, 1)),
                             1.8f, fx_u(f, 1.1f, 2.0f), fx_u(f, 2.5f, 5.0f), fx_u(f, 0.06f, 0.16f));
        if (q) { q->buoy = 1.3f; q->drag = 0.8f; }
    }
    // A failed engine: a burst of sparks, then a dark trail that thins out
    if (in->bad_age >= 0 && in->bad_age < 9.0f) {
        if (in->bad_age < 0.30f) for (int k = 0; k < 9; k++) {
            Particle* q = fx_new(f, in->bad, sv_add(sv_mul(in->vel, 0.9f), sv(fx_u(f, -26, 26), fx_u(f, -14, 20), fx_u(f, -26, 26))), fx_u(f, 0.35f, 1.1f), 1.5f, fx_u(f, 0.4f, 1.2f), 0.9f);
            if (q) { q->r = 1.0f; q->g = 0.50f; q->b = 0.16f; q->emit = 26.0f; q->drag = 1.4f; q->buoy = -9; }
        }
        for (int k = (int)(3.0f * (1.0f - in->bad_age / 9.0f) + fx_r(f)); k > 0; k--) {
            Particle* q = fx_new(f, sv_sub(in->bad, sv_mul(in->vel, dt * fx_r(f))), sv_add(sv_mul(in->vel, 0.35f), sv(fx_u(f, -3, 3), fx_u(f, 0, 5), fx_u(f, -3, 3))), fx_u(f, 1.0f, 1.8f), fx_u(f, 2.2f, 4.2f), fx_u(f, 2.0f, 4.2f), fx_u(f, 0.30f, 0.55f) * (1.0f - in->bad_age / 9.0f));
            if (q) { q->r = q->g = q->b = 0.05f; q->buoy = 2.5f; q->drag = 1.6f; }
        }
    }
    for (int i = 0; i < f->n;) {
        Particle* q = &f->p[i];
        q->age += dt;
        if (q->age >= q->life) { *q = f->p[--f->n]; continue; }
        float k = fminf(q->drag * dt, 1.0f), ws = s_clamp((q->p.y + 2.0f) / 25.0f, 0.25f, 1.0f);
        q->v.x += (in->wind.x * ws - q->v.x) * k; q->v.z += (in->wind.z * ws - q->v.z) * k; q->v.y += (q->buoy - q->v.y) * k;
        q->p = sv_add(q->p, sv_mul(q->v, dt));
        if (q->p.y < 0.4f) { q->p.y = 0.4f; q->v.y = fabsf(q->v.y) * 0.2f; }
        q->grow *= 1.0f - 0.22f * dt; q->size += q->grow * dt; q->rot += q->spin * dt;
        i++;
    }
}

// The vehicle is lost: fireball along the hull, then black smoke.
static void fx_explode(Fx* f, SVec base, SVec nose, SVec vel) {
    f->n = 0;       // room for the burst
    for (int i = 0; i < 420; i++) {
        float t = fx_r(f), a = fx_u(f, 0, 6.28f), v = fx_u(f, 3, 34) * (i % 3 ? 1.0f : 0.45f), up = fx_u(f, -0.3f, 1.0f); int smoke = i % 3 == 0;
        Particle* q = fx_new(f, sv_add(sv_add(base, sv_mul(sv_sub(nose, base), t)), sv(fx_u(f, -4, 4), fx_u(f, -2, 4), fx_u(f, -4, 4))), sv_add(sv_mul(vel, 0.12f), sv(cosf(a) * v, up * v, sinf(a) * v)),
                             fx_u(f, 3, 8), fx_u(f, 4, 10), smoke ? fx_u(f, 4, 9) : fx_u(f, 1.0f, 3.2f), smoke ? 0.75f : 0.9f);
        if (!q) break;
        q->drag = 1.1f; q->buoy = smoke ? 6.0f : 9.0f;
        if (smoke) { q->r = q->g = q->b = 0.045f; q->emit = 1.5f; } else { q->r = 1.0f; q->g = fx_u(f, 0.26f, 0.5f); q->b = 0.08f; q->emit = fx_u(f, 6, 20); }
    }
}

static const float* fx_keys;
static int fx_cmp(const void* a, const void* b) { float d = fx_keys[*(const int*)b] - fx_keys[*(const int*)a]; return d > 0 ? 1 : (d < 0 ? -1 : 0); }
static int fx_pack(Fx* f, SVec eye, SVec fwd) {
    int n = 0;
    for (int i = 0; i < f->n; i++) { float d = sv_dot(sv_sub(f->p[i].p, eye), fwd); if (d > -f->p[i].size) { f->key[i] = d; f->order[n++] = i; } }
    fx_keys = f->key; qsort(f->order, n, sizeof(int), fx_cmp);
    for (int i = 0; i < n; i++) {
        const Particle* q = &f->p[f->order[i]]; ParticleGPU* g = &f->gpu[i]; float t = q->age / q->life;
        float a = q->alpha * fminf(q->age * 3.5f, 1.0f) * (1.0f - t) * (1.0f - t * 0.5f) * 1.25f;
        g->a[0] = q->p.x; g->a[1] = q->p.y; g->a[2] = q->p.z; g->a[3] = q->size;
        g->b[0] = q->r; g->b[1] = q->g; g->b[2] = q->b; g->b[3] = s_clamp(a, 0, 1);
        g->c[0] = q->rot; g->c[1] = q->cell; g->c[2] = 0; g->c[3] = q->emit * (1.0f - t) * (1.0f - t);
    }
    return n;
}
