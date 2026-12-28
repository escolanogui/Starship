// What the policy sees and what it is paid for. Included by starship.h.
#pragma once

// Net braking the lit engines can give (or all of them before ignition), m/s^2.
static inline float brake_avail(const Vehicle* v, const Body* b) {
    int n = b->burned ? b->live : v->group[v->top];
    return b->prop > 0.0f ? n * v->thrust / (v->dry_mass + b->prop) - S_G : -S_G;
}

static void env_observe(Env* env) {
    float* o = env->agents[0].observations;
    if (!o) return;
    const Body* b = &env->b;
    const Vehicle* v = &env->nominal;
    float d = env->diff;
    // Navigation errors
    SVec p = sv_sub(env_pin(env), sv(CATCH_X, env->t.y, 0));
    SVec vel = b->vel;
    SQuat q = b->q;
    if (d > 0.0f) {
        p = sv_add(p, sv_add(env->bias_pos, env_noise3(env, d * env->noise_pos * 0.33f)));
        vel = sv_add(vel, env_noise3(env, d * env->noise_vel));
        q = sq_mul(q, env->bias_att);
    }
    SVec up = sq_up(q), fx = sq_rot(q, sv(1, 0, 0)), imu = sq_unrot(b->q, b->force);
    int k = 0;
    // Three scales, so the final metre is as visible as the first kilometre
    o[k++] = p.x / 300.0f; o[k++] = p.y / 1500.0f; o[k++] = p.z / 300.0f;
    o[k++] = s_tanh(p.x / 25.0f); o[k++] = s_tanh(p.y / 50.0f); o[k++] = s_tanh(p.z / 25.0f);
    o[k++] = s_tanh(p.x / 3.0f); o[k++] = s_tanh(p.y / 5.0f); o[k++] = s_tanh(p.z / 3.0f);
    o[k++] = vel.x / 40.0f; o[k++] = vel.y / 150.0f; o[k++] = vel.z / 40.0f;
    o[k++] = s_tanh(vel.x / 4.0f); o[k++] = s_tanh(vel.y / 8.0f); o[k++] = s_tanh(vel.z / 4.0f);
    o[k++] = up.x; o[k++] = up.y; o[k++] = up.z;
    o[k++] = fx.x; o[k++] = fx.y; o[k++] = fx.z;
    o[k++] = s_tanh(b->omega.x * 4.0f); o[k++] = s_tanh(b->omega.y * 4.0f); o[k++] = s_tanh(b->omega.z * 4.0f);
    o[k++] = s_tanh(imu.x / 5.0f); o[k++] = s_tanh(imu.y / 20.0f); o[k++] = s_tanh(imu.z / 5.0f);
    o[k++] = b->stage / (float)v->top;
    o[k++] = b->thrust / (v->group[v->top] * v->thrust);
    o[k++] = b->seq;
    o[k++] = !b->burned ? -1.0f : b->dwell / SEQ_DWELL;     // -1 = ignition still available
    o[k++] = b->failed ? 1.0f : 0.0f;
    o[k++] = b->gim[0] / v->gimbal_max; o[k++] = b->gim[1] / v->gimbal_max; o[k++] = b->gim[2] / ROLL_MAX;
    o[k++] = b->prop / v->landing_prop;
    for (int i = 0; i < 4; i++) o[k++] = b->fin[i];
    o[k++] = env->t.angle[0] / ARM_OPEN; o[k++] = env->t.angle[1] / ARM_OPEN;
    o[k++] = (float)env->t.closing;
    o[k++] = (float)env->ct.touched[0]; o[k++] = (float)env->ct.touched[1];
    for (int i = 0; i < NUM_ACT; i++) o[k++] = env->cmd[i];
    float down = s_max(-vel.y, 0.0f);
    o[k++] = s_tanh(down * down / (2.0f * s_max(p.y, 0.5f)) / s_max(brake_avail(v, b), 0.5f));
    o[k++] = env->task == TASK_BOOSTER ? 1.0f : 0.0f;
    o[k++] = env->task == TASK_SHIP ? 1.0f : 0.0f;
    assert(k == OBS_SIZE);
    for (int i = 0; i < OBS_SIZE; i++) o[i] = s_clamp(o[i], -4.0f, 4.0f);   // only runaway flights get here
}

// How good is this state, 0..1. Paid as differences, so only net progress counts.
static float reward_phi(const Env* env) {
    const Body* b = &env->b;
    SVec d = sv_sub(env_pin(env), sv(CATCH_X, env->t.y, 0));
    float h = d.y;
    // Closeness on a log scale. Below the rails there is no way back up between closed arms.
    float dy = h > -0.5f ? h : (h + 0.5f) * 6.0f - 0.5f;
    float dist = sqrtf(d.x * d.x + dy * dy + d.z * d.z);
    float close = s_clamp(1.0f - logf(1.0f + dist / 5.0f) / 6.5525f, 0.0f, 1.0f);      // ln(1 + 3500 / 5)
    // Can it still stop with the engines it has?
    float down = s_max(-b->vel.y, 0.0f);
    float limit = sqrtf(2.0f * s_max(brake_avail(&env->v, b), 0.5f) * s_max(h, 0.0f) + 4.0f);
    float stop = expf(-2.0f * s_max(down / limit - 1.0f, 0.0f));
    // Near the arms: upright, pins across the rails
    float near = s_clamp((100.0f - h) / 50.0f, 0.0f, 1.0f);
    float up = sq_up(b->q).y, pins = sq_rot(b->q, sv(0, 0, 1)).z;
    float pose = s_clamp(2.0f * up - 1.0f, 0.0f, 1.0f) * pins * pins;
    return close * stop * (1.0f - 0.4f * near * (1.0f - pose));
}

static inline void actuators(const Body* b, const Vehicle* v, float* a) {
    a[0] = b->gim[0] / v->gimbal_max; a[1] = b->gim[1] / v->gimbal_max; a[2] = b->gim[2] / ROLL_MAX;
    for (int i = 0; i < 4; i++) a[3 + i] = b->fin[i];
}

static void reward_reset(Env* env) {
    env->phi = reward_phi(env);
    env->r_tick = env->ep_return = env->ep_progress = env->ep_jerk = env->ep_hover = env->ep_fast = env->hover = env->cmd_travel = env->ep_aim = env->ep_end = 0.0f;
    actuators(&env->b, &env->v, env->last_act);
}

// Costs and flight measurements, every 60 Hz tick.
static void reward_tick(Env* env) {
    const Body* b = &env->b;
    float a[7], travel = 0.0f, most = (2.0f / env->v.gimbal_max + 1.0f / ROLL_MAX) * env->v.gimbal_rate * TICK_DT
                                    + (env->task == TASK_SHIP ? 4.0f : 3.0f) * 3.0f * TICK_DT;
    actuators(b, &env->v, a);
    for (int i = 0; i < 7; i++) { travel += fabsf(a[i] - env->last_act[i]); env->last_act[i] = a[i]; }
    float jerk = env->cost_jerk * travel / most * TICK_DT / 40.0f;

    // Where it would come down if every engine quit now. Above 100 m that must not be the pad.
    SVec d = sv_sub(env_pin(env), sv(CATCH_X, env->t.y, 0));
    float aim = 0.0f, low = b->pos.y - b->com;
    if (d.y > 100.0f) {
        float t = (b->vel.y + sqrtf(b->vel.y * b->vel.y + 2.0f * S_G * s_max(low, 0.0f))) / S_G;
        float x = b->pos.x + b->vel.x * t, z = b->pos.z + b->vel.z * t;
        if (x > -25.0f && x < CATCH_X + 25.0f && fabsf(z) < 25.0f) aim = env->cost_aim * TICK_DT / 18.0f;
    }
    jerk = s_min(jerk, env->cost_jerk + env->ep_jerk);      // neither can exceed its setting in one flight
    aim = s_min(aim, env->cost_aim + env->ep_aim);
    // Near the arms it must keep sinking, but no faster than it could still stop if an engine quit
    // on the small landing group: 1 s to react, then braking on what is left.
    float fall = -b->vel.y, dy = fall * TICK_DT, hover = 0.0f, fast = 0.0f;
    if (d.y < 100.0f && !(env->ct.touched[0] && env->ct.touched[1])) {
        hover = env->cost_hover * s_clamp(1.0f - fall / 0.8f, 0.0f, 2.0f) * TICK_DT / 5.0f;
        int n = (env->task == TASK_BOOSTER ? 3 : 2) - 1;
        float a = s_max(n * env->nominal.thrust / b->mass - S_G, 1.0f), v = s_max(fall, 0.0f);
        fast = env->cost_fast * s_clamp((v + v * v / (2.0f * a) - s_max(d.y, 2.0f)) / 20.0f, 0.0f, 1.0f) * TICK_DT / 1.5f;
        if (fall < 0.5f) env->hover += TICK_DT;
    }
    hover = s_min(hover, env->cost_hover + env->ep_hover);
    fast = s_min(fast, env->cost_fast + env->ep_fast);
    env->ep_jerk -= jerk; env->ep_aim -= aim; env->ep_hover -= hover; env->ep_fast -= fast;
    env->r_tick -= jerk + aim + hover + fast;

    if (d.y <= 100.0f && d.y + dy > 100.0f) env->offset100 = d.x;
    if (d.y <= 67.0f && d.y + dy > 67.0f) env->speed67 = fall;
    if (d.y < 67.0f && d.y > 5.0f) env->lean = s_max(env->lean, acosf(s_clamp(sq_up(b->q).y, -1.0f, 1.0f)) * 57.29578f);
    if (b->stage < env->last_stage && b->stage > 0) {
        if (env->first_step == 0.0f) env->first_step = env->burn_time;
        env->last_step = env->burn_time;
    }
    env->last_stage = b->stage;
}

// Quality of a finished catch, 0..1: soft, frugal, centred, upright.
static float catch_quality(Env* env) {
    const Body* b = &env->b;
    SVec d = sv_sub(env_pin(env), sv(CATCH_X, env->t.y, 0));
    float tilt = acosf(s_clamp(sq_up(b->q).y, -1.0f, 1.0f));
    env->q_load = env->t.peak_load / (b->mass * S_G);
    env->q_centre = sqrtf(d.x * d.x + d.z * d.z);
    env->q_tilt = tilt * 57.29578f;
    return 0.35f * s_clamp((3.0f - env->q_load) / 2.0f, 0.0f, 1.0f)
         + 0.35f * s_clamp(b->prop / env->nominal.landing_prop / 0.5f, 0.0f, 1.0f)
         + 0.20f * s_clamp(1.0f - env->q_centre / 3.0f, 0.0f, 1.0f)
         + 0.10f * s_clamp(1.0f - tilt / 0.1f, 0.0f, 1.0f);
}

// Reward since the last call.
static float reward_collect(Env* env) {
    float phi = reward_phi(env), prog = env->rew_progress * (phi - env->phi), end = 0.0f;
    env->phi = phi;
    if (env->outcome == OUT_CAUGHT) {
        env->quality = catch_quality(env);
        end = env->rew_catch + env->rew_quality * env->quality;
    } else if (env->outcome == OUT_OVERLOAD) end = -env->cost_overload;
    else if (env->outcome != OUT_FLYING) end = -env->cost_fail;
    float r = s_clamp(prog + env->r_tick + end, -1.0f, 1.0f);     // the trainer cuts at +-1 as well
    env->r_tick = 0.0f;
    env->ep_progress += prog; env->ep_end += end; env->ep_return += r;
    return r;
}
