// Practice starts: points along autopilot flights, nearest the arms first.
// Only the states are stored, never the autopilot's actions. Included by starship.h.
#pragma once

#define BANK_FLIGHTS 64
#define BANK_SNAPS 60

typedef struct { Body b; Tower t; float burn_time; } Snapshot;
typedef struct { Snapshot s[BANK_SNAPS]; int n; } BankFlight;   // s[0] = last second before contact

static BankFlight g_bank[2][BANK_FLIGHTS];
static int g_bank_ready = 0;

static void bank_build(void) {
    if (g_bank_ready) return;       // PufferLib creates envs one after another
    Env* e = (Env*)calloc(1, sizeof(Env));
    Snapshot* rec = (Snapshot*)calloc(200, sizeof(Snapshot));
    for (int task = 0; task < 2; task++) {
        int f = 0;
        for (unsigned seed = 1; f < BANK_FLIGHTS && seed < 4 * BANK_FLIGHTS; seed++) {
            memset(e, 0, sizeof(*e));
            env_defaults(e);
            e->scripted = 1; e->forced_task = task; e->exam_frac = 1.0f; e->dr = 0.0f; e->wind_min = 8.0f;
            e->rng = (seed + 1000u * task) * 2654435761u + 0x9E3779B9u;
            env_new_episode(e);
            int n = 0, done = 0;
            while (!done) {
                if (e->tick % PUF_STEPS_PER_SEC == 0 && n < 200 && !e->t.peak_load) {
                    rec[n].b = e->b; rec[n].t = e->t; rec[n].burn_time = e->burn_time; n++;
                }
                done = env_tick(e);
            }
            if (e->outcome != OUT_CAUGHT) continue;
            BankFlight* bf = &g_bank[task][f++];
            bf->n = n < BANK_SNAPS ? n : BANK_SNAPS;
            for (int i = 0; i < bf->n; i++) bf->s[i] = rec[n - 1 - i];
        }
    }
    free(rec); free(e);
    g_bank_ready = 1;
}

// Start from a snapshot, as far back as the level allows. Returns 0 if there is none.
static int bank_start(Env* env) {
    if (!g_bank_ready) return 0;
    const BankFlight* f = &g_bank[env->task][(int)(env_rand(env) * BANK_FLIGHTS)];
    if (f->n == 0) return 0;
    int k = (int)(env_rand(env) * (env->level[env->task] * (f->n - 1) + 1.0f));
    const Snapshot* s = &f->s[k < f->n ? k : f->n - 1];
    env->b = s->b; env->t = s->t; env->burn_time = s->burn_time;
    Body* b = &env->b;
    // Nudge it off the autopilot's path, less so close to the arms
    float h = fmaxf(env_pin(env).y - env->t.y, 0.0f), j = fminf(0.2f + 0.03f * h, 15.0f), sp = 0.1f + 0.03f * sv_len(b->vel);
    b->pos = sv_add(b->pos, sv(env_uni(env, -j, j), env_uni(env, 0, j), env_uni(env, -j, j)));
    b->vel = sv_add(b->vel, sv(env_uni(env, -sp, sp), env_uni(env, -sp, sp), env_uni(env, -sp, sp)));
    float a = fminf(0.005f + 0.0005f * h, 0.05f);
    b->q = sq_norm(sq_mul(b->q, sq_mul(sq_axis(sv(1, 0, 0), env_uni(env, -a, a)), sq_axis(sv(0, 0, 1), env_uni(env, -a, a)))));
    b->prop *= env_uni(env, 0.92f, 1.05f);
    return 1;
}

static void level_update(Env* env) {
    if (env->exam) return;
    float* l = &env->level[env->task];
    *l = s_clamp(*l + (env->outcome == OUT_CAUGHT ? env->level_up : -env->level_down), 0.0f, 1.0f);
}
