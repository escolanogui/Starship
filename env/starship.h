// Tower catch: land a booster or a ship on the launch tower's arms.
// PufferLib 5.0 CPU env. One agent, one vehicle, two tasks. Design: docs/rl_design.md
#pragma once
#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

typedef float obs_t;
#include "pufferenv.h"
#include "autopilot.h"

#define OBS_SIZE 56
#define NUM_ATNS NUM_ACT
#define ACT_SIZES {1, 1, 1, 1, 1, 1, 1, 1}
#define PUF_STEPS_PER_SEC 60            // env ticks; the policy acts every action_repeat ticks
#define PUF_EVAL_SHOULD_FORWARD         // the CPU player steps one tick at a time and holds the action
#define TICK_DT (1.0f / PUF_STEPS_PER_SEC)
#ifndef SUBSTEPS
#define SUBSTEPS 2        // 120 Hz physics
#endif
#define SIM_DT (TICK_DT / SUBSTEPS)

enum { OUT_FLYING = 0, OUT_CAUGHT, OUT_CRASHED, OUT_TOWER, OUT_OVERLOAD, OUT_LOST, NUM_OUT };

// Settings: name, default. The same names are read from [env] in config/starship.ini.
#define STARSHIP_CONFIG(X) \
    X(booster_frac, 0.5f)      /* share of booster flights */ \
    X(max_steps, 5400)         /* 60 Hz ticks before the flight counts as lost */ \
    X(action_repeat, 3)        /* ticks per decision: 3 = 20 Hz */ \
    X(scripted, 0)             /* 1 = autopilot flies */ \
    X(hold_steps, 0)           /* ticks to keep showing a finished flight (viewer) */ \
    X(exam_frac, 0.2f)         /* flights from the top at full dr; only these count for perf */ \
    X(level_init, 0.0f)        /* ramp level at the start of training */ \
    X(level_up, 0.05f)         /* after a practice catch */ \
    X(level_down, 0.025f)      /* after a practice failure */ \
    X(dr, 1.0f)                /* scales everything below: 0 = clean, 1 = full */ \
    X(noise_pos, 0.15f)        /* m, fixed offset per flight; jitter is a third of it (EST) */ \
    X(noise_vel, 0.05f)        /* m/s (EST) */ \
    X(noise_att, 0.0035f)      /* rad, fixed offset per flight (EST) */ \
    X(delay_ticks, 3)          /* longest command delay, 60 Hz ticks (EST) */ \
    X(var_mass, 0.04f)         /* +- share of dry mass (EST) */ \
    X(var_thrust, 0.02f)       /* (EST) */ \
    X(var_drag, 0.10f)         /* (EST) */ \
    X(var_com, 0.4f)           /* +- m (EST) */ \
    X(var_spool, 0.20f)        /* (EST) */ \
    X(wind_min, 0.0f)          /* m/s, strongest mean wind at dr 0 */ \
    X(wind_max, 15.0f)         /* m/s at 100 m height, strongest mean wind at dr 1 */ \
    X(fail_prob, 0.05f)        /* share of flights that lose an engine */ \
    X(rew_progress, 1.0f)      /* progress score, start to seat */ \
    X(rew_catch, 0.5f)         /* any catch */ \
    X(rew_quality, 0.5f)       /* extra for a perfect one */ \
    X(cost_fail, 1.0f)         /* tower strike, crash, lost */ \
    X(cost_overload, 0.5f)     /* on the arms, but too hard */ \
    X(cost_jerk, 0.1f)         /* 40 s with every actuator always at full rate */ \
    X(cost_aim, 0.2f)          /* 18 s with the unpowered fall ending on the pad */ \
    X(cost_hover, 0.4f)        /* 5 s of hanging still within 100 m of the arms */ \
    X(max_hover, 5.0f)         /* s below 0.5 m/s near the arms, then the flight is lost */ \
    X(cost_fast, 0.3f)         /* 1.5 s of coming in too fast to stop with an engine out */

struct Log {
    float n, episode_return, episode_length;
    float task_n[2], level[2];                          // practice flights
    float exam_n[2], caught[2], quality[2];             // exam flights
    float tower_strike, crashed, overload, lost;
    float travel[2];                                    // mean change of a command per decision, exam flights
    // exam catches only
    float load[2], centre[2], tilt[2], prop[2];
    float burn[2], first_step[2], last_step[2], offset100[2], lean[2], speed67[2], hover[2];
};

typedef struct Client Client;

struct Env {
    Client* client;
    Agent agents[1];
    int num_agents;
    int tag;
    int boundary_reached;
    unsigned int rng;
    int tick_frames_left;       // ticks until the next decision
    int ticks_per_step;         // ticks per puf_step: a whole decision when training, 1 when watching
    Log log;

#define X(name, def) float name;
    STARSHIP_CONFIG(X)
#undef X

    // ramp
    float level[2];
    int exam;                   // this flight counts for perf
    float diff;                 // conditions this flight, 0..1

    // episode
    int task, forced_task;      // forced_task: -1 random, else fixed
    int outcome, tick, settled, hold;
    float burn_time, time;
    Vehicle v, nominal;         // actual vehicle, and the one the flight computer assumes
    Body b;
    Tower t;
    Wind wind;
    Contact ct;
    Autopilot ap;
    float cmd[NUM_ACT], prev_cmd[NUM_ACT];
    float wind_scale;           // growth with height, refreshed every decision
    int delay;                  // ticks before a new command takes effect
    int fail_engine;            // index + 1, 0 = none
    float fail_time;            // burn time at which it quits
    SVec bias_pos;
    SQuat bias_att;

    // reward
    float phi, last_act[7];
    float r_tick;               // costs since the last puf_step
    float ep_return, ep_progress, ep_jerk, ep_hover, ep_fast, cmd_travel, hover, ep_aim, ep_end;

    // measured against the real flights, never rewarded
    float quality, q_load, q_centre, q_tilt;
    float first_step, last_step, offset100, lean, speed67;
    int last_stage;
};

static inline float env_rand(Env* env) {    // xorshift, [0, 1)
    unsigned int x = env->rng ? env->rng : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    env->rng = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}
static inline float env_uni(Env* env, float a, float b) { return a + (b - a) * env_rand(env); }
static inline float env_noise(Env* env) { return (env_rand(env) + env_rand(env) - 1.0f) * 2.45f; }  // about unit variance
static inline SVec env_noise3(Env* env, float s) {
    float x = env_noise(env), y = env_noise(env), z = env_noise(env);
    return sv(x * s, y * s, z * s);
}
static inline SVec env_pin(const Env* env) { return sv_add(env->b.pos, sv_mul(sq_up(env->b.q), env->v.pin_y - env->b.com)); }

#include "task.h"

// Conditions of this flight, all scaled by its difficulty.
static void env_vary(Env* env) {
    float d = env->diff;
    Vehicle* v = &env->v;
    v->dry_mass *= 1.0f + d * env->var_mass * env_uni(env, -1, 1);
    v->thrust *= 1.0f + d * env->var_thrust * env_uni(env, -1, 1);
    v->cd_axial *= 1.0f + d * env->var_drag * env_uni(env, -1, 1);
    v->cd_side *= 1.0f + d * env->var_drag * env_uni(env, -1, 1);
    v->com_dry += d * env->var_com * env_uni(env, -1, 1);
    v->spool_tau *= 1.0f + d * env->var_spool * env_uni(env, -1, 1);
    env->delay = (int)(d * env->delay_ticks * env_rand(env) + 0.5f);
    env->bias_pos = env_noise3(env, d * env->noise_pos);
    SVec tilt = env_noise3(env, d * env->noise_att);
    env->bias_att = sq_axis(sv_norm(tilt), sv_len(tilt));
    float wa = env_uni(env, 0, 2 * S_PI);
    float ws = (env->wind_min + (env->wind_max - env->wind_min) * d) * env_rand(env);
    env->wind.mean = sv(ws * cosf(wa), 0, ws * sinf(wa));
    env->wind.gust = sv(0, 0, 0);
    int fails = env_rand(env) < d * env->fail_prob;
    int engine = 1 + (int)(env_rand(env) * (env->task == TASK_BOOSTER ? 13 : 3));
    env->fail_time = env_uni(env, 0.0f, 25.0f);
    env->fail_engine = fails ? engine : 0;
}

static void env_start_top(Env* env) {
    Body* b = &env->b;
    b->prop = env->v.landing_prop * env_uni(env, 0.95f, 1.05f);
    body_mass(&env->v, b);
    if (env->task == TASK_BOOSTER) {
        b->pos = sv(CATCH_X + env_uni(env, 90, 240), env_uni(env, 2900, 3300), env_uni(env, -90, 90));
        b->vel = sv(env_uni(env, -18, -4), env_uni(env, -315, -285), env_uni(env, -6, 6));
        b->q = sq_mul(sq_axis(sv(0, 0, 1), env_uni(env, -0.05f, 0.05f)), sq_axis(sv(1, 0, 0), env_uni(env, -0.05f, 0.05f)));
    } else {
        b->pos = sv(CATCH_X + env_uni(env, 245, 300), env_uni(env, 1150, 1350), env_uni(env, -40, 40));
        b->vel = sv(env_uni(env, -8, 4), env_uni(env, -72, -64), env_uni(env, -4, 4));
        b->q = sq_axis(sv(0, 0, 1), S_PI * 0.5f + env_uni(env, -0.05f, 0.05f));
    }
}

static int bank_start(Env* env);    // curriculum.h

static void env_new_episode(Env* env) {
    env->task = env->forced_task >= 0 ? env->forced_task
              : (env_rand(env) < env->booster_frac ? TASK_BOOSTER : TASK_SHIP);
    env->exam = env_rand(env) < env->exam_frac;
    env->diff = env->dr * (env->exam ? 1.0f : env->level[env->task] * env_rand(env));
    env->nominal = env->v = vehicle_get(env->task);
    memset(&env->b, 0, sizeof(env->b));
    memset(&env->ct, 0, sizeof(env->ct));
    memset(env->cmd, 0, sizeof(env->cmd));
    memset(env->prev_cmd, 0, sizeof(env->prev_cmd));
    tower_reset(&env->t);
    autopilot_reset(&env->ap);
    env->outcome = OUT_FLYING;
    env->tick = env->settled = env->hold = env->tick_frames_left = 0;
    env->burn_time = env->time = 0.0f;
    env->quality = env->q_load = env->q_centre = env->q_tilt = 0.0f;
    env->first_step = env->last_step = env->offset100 = env->lean = env->speed67 = 0.0f;

    env_vary(env);
    if (env->exam || !bank_start(env)) env_start_top(env);
    body_mass(&env->v, &env->b);
    env->last_stage = env->b.stage;
    reward_reset(env);
}

static void env_log_episode(Env* env) {
    Log* l = &env->log;
    int k = env->task, c = env->outcome == OUT_CAUGHT;
    l->n += 1;
    l->episode_return += env->ep_return;
    l->episode_length += env->tick / env->action_repeat;
    if (!env->exam) { l->task_n[k] += 1; l->level[k] += env->level[k]; return; }
    l->exam_n[k] += 1;
    l->travel[k] += env->cmd_travel * env->action_repeat / (env->tick > 0 ? env->tick : 1);
    l->tower_strike += env->outcome == OUT_TOWER;
    l->crashed += env->outcome == OUT_CRASHED;
    l->overload += env->outcome == OUT_OVERLOAD;
    l->lost += env->outcome == OUT_LOST;
    if (!c) return;
    l->caught[k] += 1; l->quality[k] += env->quality;
    l->load[k] += env->q_load; l->centre[k] += env->q_centre; l->tilt[k] += env->q_tilt;
    l->prop[k] += env->b.prop / env->nominal.landing_prop;
    l->burn[k] += env->burn_time; l->first_step[k] += env->first_step; l->last_step[k] += env->last_step;
    l->offset100[k] += env->offset100; l->lean[k] += env->lean; l->speed67[k] += env->speed67;
    l->hover[k] += env->hover;
}

static void env_decide(Env* env) {
    memcpy(env->prev_cmd, env->cmd, sizeof(env->cmd));
    if (env->scripted) {
        autopilot(&env->ap, env->task, &env->v, &env->b, &env->t, &env->ct, TICK_DT * env->action_repeat, env->cmd);
    } else if (env->agents[0].actions) {
        memcpy(env->cmd, env->agents[0].actions, sizeof(env->cmd));
    }
    for (int i = 0; i < NUM_ACT; i++) env->cmd[i] = s_clamp(env->cmd[i], -1.0f, 1.0f);
    for (int i = 0; i < NUM_ACT; i++) env->cmd_travel += fabsf(env->cmd[i] - env->prev_cmd[i]) / NUM_ACT;
    env->wind_scale = powf(s_clamp(env->b.pos.y, 10.0f, 1000.0f) * 0.01f, 0.15f);
}

// Advance one 60 Hz tick. Returns 1 when the outcome is decided.
static int env_tick(Env* env) {
    if (env->tick_frames_left <= 0) { env_decide(env); env->tick_frames_left = (int)env->action_repeat; }
    int since = (int)env->action_repeat - env->tick_frames_left--;
    const float* act = since < env->delay ? env->prev_cmd : env->cmd;
    // Gusts: first-order noise around the mean. Wind grows with height.
    float g = 0.35f * sv_len(env->wind.mean);
    env->wind.gust.x += (-0.4f * env->wind.gust.x + g * 1.5f * env_uni(env, -1, 1)) * TICK_DT * 3.0f;
    env->wind.gust.z += (-0.4f * env->wind.gust.z + g * 1.5f * env_uni(env, -1, 1)) * TICK_DT * 3.0f;
    SVec w = sv_mul(sv_add(env->wind.mean, env->wind.gust), env->wind_scale);
    if (env->fail_engine && env->burn_time >= env->fail_time) env->b.failed = env->fail_engine;
    for (int i = 0; i < SUBSTEPS; i++) {
        tower_step(&env->t, env_pin(env), sq_up(env->b.q), env->b.vel, SIM_DT);
        body_substep(&env->v, &env->b, &env->t, act, w, SIM_DT, &env->ct);
    }
    env->tick++;
    env->time += TICK_DT;
    if (env->b.engines) env->burn_time += TICK_DT;
    if (env->outcome != OUT_FLYING) return 1;

    reward_tick(env);
    const Body* b = &env->b;
    int both = env->ct.touched[0] && env->ct.touched[1];
    float hold = env->t.load[0] + env->t.load[1], weight = b->mass * S_G;
    if (env->t.peak_load > 5.0f * weight) env->outcome = OUT_OVERLOAD;
    else if (env->ct.body_hit) env->outcome = OUT_TOWER;
    else if (env->ct.ground_hit) env->outcome = OUT_CRASHED;
    else if (fabsf(b->pos.x) > 900 || fabsf(b->pos.z) > 900 || b->pos.y > 4000 || env->tick >= env->max_steps
             || env->hover > env->max_hover || !(b->pos.y == b->pos.y)) env->outcome = OUT_LOST;
    else {
        int still = both && !b->engines && sv_len(b->vel) < 0.4f && hold > 0.6f * weight;
        env->settled = still ? env->settled + 1 : 0;
        if (env->settled >= PUF_STEPS_PER_SEC) env->outcome = OUT_CAUGHT;
    }
    return env->outcome != OUT_FLYING;
}

// Settings from the table above. Tools use this; puf_init then reads the ini.
static void env_defaults(Env* env) {
#define X(name, def) env->name = def;
    STARSHIP_CONFIG(X)
#undef X
    env->num_agents = 1;
    env->forced_task = -1;
    env->ticks_per_step = (int)env->action_repeat;
}

#include "curriculum.h"

void puf_reset(Env* env) {
    env_new_episode(env);
    if (env->agents[0].rewards) env->agents[0].rewards[0] = 0.0f;
    if (env->agents[0].terminals) env->agents[0].terminals[0] = 0.0f;
    env_observe(env);
}

void puf_step(Env* env) {
    Agent* ag = &env->agents[0];
    ag->terminals[0] = 0.0f;
    int done = 0;
    for (int i = 0; i < env->ticks_per_step && !done; i++) done = env_tick(env);
    ag->rewards[0] = env->hold ? 0.0f : reward_collect(env);
    if (done) {
        // The viewer keeps the scene alive for a moment; training resets at once.
        if (env->hold == 0) { env_log_episode(env); level_update(env); }
        if (env->hold++ >= env->hold_steps) {
            ag->terminals[0] = 1.0f;
            env_new_episode(env);
        }
    }
    if (env->tick_frames_left <= 0) env_observe(env);
}

void puf_init(Env* env, Dict* kwargs) {
    env_defaults(env);
#define X(name, def) env->name = dict_get(kwargs, #name);
    STARSHIP_CONFIG(X)
#undef X
    env->action_repeat = fmaxf(1.0f, roundf(env->action_repeat));
#ifdef PUFFERCPU_EVAL_MAIN
    env->ticks_per_step = 1;
#else
    env->ticks_per_step = (int)env->action_repeat;
#endif
    env->level[0] = env->level[1] = env->level_init;
    env->agents[0].policy = 0;
    env->agents[0].action_mask = NULL;
    env->rng = env->rng * 2654435761u + 0x9E3779B9u;
    bank_build();
}

static inline float log_ratio(float a, float b) { return b > 0.0f ? a / b : 0.0f; }

void puf_log(Log* l, Dict* out) {
    static float perf = 0.0f, score = 0.0f;     // kept when a log window has no exam flight
    float ex = l->exam_n[0] + l->exam_n[1], p = 0, s = 0; int m = 0;
    for (int k = 0; k < 2; k++) if (l->exam_n[k] > 0) { p += l->caught[k] / l->exam_n[k]; s += l->quality[k] / l->exam_n[k]; m++; }
    if (m) { perf = p / m; score = s / m; }
    dict_set(out, "perf", perf);                // exam catch rate, mean of the two tasks
    dict_set(out, "score", score);              // same, weighted by catch quality
    dict_set(out, "episode_return", l->episode_return);
    dict_set(out, "episode_length", l->episode_length);
    dict_set(out, "tower_strike", log_ratio(l->tower_strike, ex));
    dict_set(out, "crashed", log_ratio(l->crashed, ex));
    dict_set(out, "overload", log_ratio(l->overload, ex));
    dict_set(out, "lost", log_ratio(l->lost, ex));
    dict_set(out, "exam_frac", ex);
#define TASK_KEYS(k, T) \
    dict_set(out, T "/level", log_ratio(l->level[k], l->task_n[k])); \
    dict_set(out, T "/caught", log_ratio(l->caught[k], l->exam_n[k])); \
    dict_set(out, T "/cmd_change", log_ratio(l->travel[k], l->exam_n[k])); \
    dict_set(out, T "/load_g", log_ratio(l->load[k], l->caught[k])); \
    dict_set(out, T "/off_centre_m", log_ratio(l->centre[k], l->caught[k])); \
    dict_set(out, T "/tilt_deg", log_ratio(l->tilt[k], l->caught[k])); \
    dict_set(out, T "/prop_left", log_ratio(l->prop[k], l->caught[k])); \
    dict_set(out, T "/burn_s", log_ratio(l->burn[k], l->caught[k])); \
    dict_set(out, T "/first_step_s", log_ratio(l->first_step[k], l->caught[k])); \
    dict_set(out, T "/last_step_s", log_ratio(l->last_step[k], l->caught[k])); \
    dict_set(out, T "/offset_100m", log_ratio(l->offset100[k], l->caught[k])); \
    dict_set(out, T "/lean_deg", log_ratio(l->lean[k], l->caught[k])); \
    dict_set(out, T "/speed_67m", log_ratio(l->speed67[k], l->caught[k])); \
    dict_set(out, T "/hover_s", log_ratio(l->hover[k], l->caught[k]))
    TASK_KEYS(0, "booster");
    TASK_KEYS(1, "ship");
#undef TASK_KEYS
    dict_set(out, "n", l->n);
}

#ifdef STARSHIP_HEADLESS
void puf_render(Env* env) {}
void puf_close(Env* env) {}
#else
#include "render.h"
#endif
