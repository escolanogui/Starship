// 6-DOF vehicle dynamics. Pure C, no raylib, no allocation.
#pragma once
#include "tower.h"

#define NUM_ACT 8
#define ROLL_MAX 0.12f     // rad, differential gimbal
#define SEQ_TAU 0.4f      // s, smoothing of the sequencer command (EST)
#define SEQ_TRIP 0.35f    // smoothed command needed to act
#define SEQ_DWELL 0.75f   // s between engine steps (EST)
// Action layout, all in [-1, 1]. Same for policy and autopilot.
enum {
    ACT_THROTTLE = 0,   // throttle_min..1 of the lit engines
    ACT_GIMBAL_X = 1,   // tilt thrust toward body +X
    ACT_GIMBAL_Z = 2,   // tilt thrust toward body +Z
    ACT_ROLL = 3,       // differential gimbal
    ACT_ENGINES = 4,    // sequencer: held high = ignite, held low = next smaller group, middle = hold
    ACT_FIN_X = 5,      // booster: side force along body X. ship: fore/aft flap split (pitch)
    ACT_FIN_Z = 6,      // booster: side force along body Z. ship: left/right flap split (roll)
    ACT_FIN_ROLL = 7    // booster: fin roll. ship: diagonal flap split (yaw)
};

typedef struct {
    SVec pos;       // centre of mass, world
    SVec vel;
    SQuat q;
    SVec omega;     // body frame
    float prop;     // kg
    float spool;    // thrust fraction summed over engines (engines * throttle), lagged
    float gim[3];   // actual gimbal x, z, roll (rad)
    float fin[4];   // actual control-surface positions, -1..1
    int engines;    // engines in the lit group, a failed one included
    int live;       // engines actually producing thrust
    int stage;      // sequencer stage, index into Vehicle.group
    int burned;     // ignition used up; there is no relight
    int failed;     // failed engine index + 1, 0 = none
    float seq;      // smoothed sequencer command
    float dwell;    // s until the next engine step is allowed
    // derived
    float mass, com, ixx, iyy;
    float thrust;
    SVec force;     // non-gravity acceleration, world, m/s^2
} Body;

typedef struct { SVec mean, gust; } Wind;

typedef struct {
    int touched[2];
    int body_hit;   // struck the tower structure
    int ground_hit;
} Contact;

static inline void body_mass(const Vehicle* v, Body* b) {
    b->mass = v->dry_mass + b->prop;
    b->com = (v->dry_mass * v->com_dry + b->prop * v->com_prop) / b->mass;
    float r2 = v->radius * v->radius;
    b->ixx = b->mass * (v->length * v->length / 14.0f + r2 * 0.4f);
    b->iyy = b->mass * r2 * 0.75f;
}

static inline SVec body_point(const Body* b, SVec p) {  // body coords -> world
    p.y -= b->com;
    return sv_add(b->pos, sq_rot(b->q, p));
}
static inline SVec body_point_vel(const Body* b, SVec p) {
    p.y -= b->com;
    return sv_add(b->vel, sq_rot(b->q, sv_cross(b->omega, p)));
}

// One ignition, then groups only step down. The smoothing keeps a noisy command
// from switching engines at every decision.
static inline void engine_sequence(const Vehicle* v, Body* b, float cmd, float dt) {
    b->seq += (cmd - b->seq) * (1.0f - s_expneg(dt / SEQ_TAU));
    b->dwell = s_max(b->dwell - dt, 0.0f);
    int step = !b->burned ? b->seq > SEQ_TRIP : b->stage > 0 && b->dwell <= 0.0f && b->seq < -SEQ_TRIP;
    if (step) {
        b->stage = b->burned ? b->stage - 1 : v->top;
        b->burned = 1; b->seq = 0.0f; b->dwell = SEQ_DWELL;
    }
    if (b->prop <= 0.0f) b->stage = 0;
    b->engines = v->group[b->stage];
    b->live = b->engines;
    if (b->failed && b->engines) {
        b->live = 0;
        for (int i = 0; i < 13; i++) b->live += engine_lit(v->fin_y2 > 0.0f, b->engines, i, b->failed);
    }
}

// Forces from the arms: pins on rails, arm faces against the hull. Adds to Fw (world) and M (body).
static void body_contact(const Vehicle* v, const Body* b, Tower* t, Contact* ct, SVec* Fw, SVec* M) {
    float w = b->mass * S_G, k = w / (2.0f * 0.25f), c = 1.3f * sqrtf(k * b->mass * 0.5f);
    float sum = 0.0f;
    // Hull station level with the arms; no hull contact when the arms are above or below it
    SVec base = body_point(b, sv(0, 0, 0)), axis = sq_up(b->q);
    float st = axis.y > 0.3f ? (t->y - 1.5f - base.y) / axis.y : -1.0f;
    int beside = st > 0.0f && st < v->length;
    for (int i = 0; i < 2; i++) {
        SVec pb = sv(0.0f, v->pin_y, i == 0 ? v->pin_z : -v->pin_z);
        SVec f = tower_pin_force(t, i, body_point(b, pb), body_point_vel(b, pb), k, c);
        ct->touched[i] = t->load[i] > 0.0f;
        if (ct->touched[i]) {
            *Fw = sv_add(*Fw, f);
            SVec r = pb; r.y -= b->com;
            *M = sv_add(*M, sv_cross(r, sq_unrot(b->q, f)));
            sum += t->load[i];
        }
        // Arm face against the hull
        if (!beside) continue;
        SVec ax_pt = sv_add(base, sv_mul(axis, st)), vp = body_point_vel(b, sv(0, st, 0));
        SVec d = arm_dir(t, i), rel = sv_sub(ax_pt, arm_pivot(t, i));
        float along = rel.x * d.x + rel.z * d.z;
        float s = i == 0 ? 1.0f : -1.0f;
        float gap = -s * (rel.x * -d.z + rel.z * d.x) - ARM_HALF_W;  // inner face to axis
        float pen = v->radius - gap;
        if (along > 0.0f && along < ARM_LEN && pen > 0.0f && gap > -2.0f) {
            float vn = s * (vp.x * -d.z + vp.z * d.x);
            float n = s_clamp(1.5e6f * pen + 6.0e5f * vn, 0.0f, 4.0e6f);
            SVec fh = sv(s * d.z * n, 0.0f, -s * d.x * n);
            *Fw = sv_add(*Fw, fh);
            *M = sv_add(*M, sv_cross(sv(0, st - b->com, 0), sq_unrot(b->q, fh)));
        }
    }
    if (sum > 0.0f) {   // friction at the pins and bumpers
        float d = sum * 9.0f;
        M->x -= d * b->omega.x; M->y -= d * 0.3f * b->omega.y; M->z -= d * b->omega.z;
    }
    if (sum > t->peak_load) t->peak_load = sum;
}

static inline void body_substep(const Vehicle* v, Body* b, Tower* t, const float* act,
                                SVec wind, float dt, Contact* ct) {
    body_mass(v, b);
    const float* a = act;       // already within -1..1
    float im = 1.0f / b->mass;
    // Body axes in the world
    SQuat q = b->q;
    SVec X = sv(1.0f - 2.0f * (q.y * q.y + q.z * q.z), 2.0f * (q.x * q.y + q.w * q.z), 2.0f * (q.x * q.z - q.w * q.y));
    SVec Y = sq_up(q), Z = sv_cross(X, Y);

    // Engines
    engine_sequence(v, b, a[ACT_ENGINES], dt);
    float thr = v->throttle_min + (1.0f - v->throttle_min) * 0.5f * (a[ACT_THROTTLE] + 1.0f);
    float spool0 = b->spool;
    b->spool += (b->live * thr - b->spool) * (1.0f - s_expneg(dt / v->spool_tau));
    if (b->spool < 0.01f && !b->engines) b->spool = 0.0f;
    b->thrust = b->prop > 0.0f ? 0.5f * (spool0 + b->spool) * v->thrust : 0.0f;     // mean over the step
    b->prop = s_max(b->prop - b->thrust / (v->isp * S_G) * dt, 0.0f);
    float gx = a[ACT_GIMBAL_X], gz = a[ACT_GIMBAL_Z], gl = sqrtf(gx * gx + gz * gz);
    if (gl > 1.0f) { gx /= gl; gz /= gl; }
    b->gim[0] = s_approach(b->gim[0], gx * v->gimbal_max, v->gimbal_rate * dt);
    b->gim[1] = s_approach(b->gim[1], gz * v->gimbal_max, v->gimbal_rate * dt);
    b->gim[2] = s_approach(b->gim[2], a[ACT_ROLL] * ROLL_MAX, v->gimbal_rate * dt);

    SVec F = sv(0, 0, 0), M = sv(0, 0, 0);  // body frame
    if (b->thrust > 0.0f) {
        float sx = s_sin(b->gim[0]), sz = s_sin(b->gim[1]);
        SVec T = sv_mul(sv(sx, sqrtf(s_max(1.0f - sx * sx - sz * sz, 0.0f)), sz), b->thrust);
        F = sv_add(F, T);
        float ox = 0.0f, oz = 0.0f;     // a dead engine moves the centre of thrust
        if (b->failed && b->live) {
            for (int i = 0; i < 13; i++) {
                int d = engine_lit(v->fin_y2 > 0.0f, b->engines, i, b->failed) - engine_in_group(v->fin_y2 > 0.0f, b->engines, i);
                if (d) { float ex, ez; engine_pos(i, &ex, &ez); ox += d * ex / b->live; oz += d * ez / b->live; }
            }
        }
        M = sv_add(M, sv_cross(sv(ox, -b->com, oz), T));
        M.y += b->thrust * b->gim[2] * v->roll_arm;
    }

    // Aerodynamics
    float rho = S_RHO0 * s_expneg(b->pos.y / S_SCALE_H);
    SVec aw = sv_sub(b->vel, wind), air = sv(sv_dot(X, aw), sv_dot(Y, aw), sv_dot(Z, aw));
    float sp = sv_len(air), qs = 0.5f * rho * sp;   // qs * component = pressure
    float ax = S_PI * v->radius * v->radius * v->cd_axial;
    float al = 2.0f * v->radius * v->length * v->cd_side;
    // Exhaust shields the base from the oncoming flow in retropropulsion.
    float shield = air.y < 0.0f ? 1.0f / (1.0f + b->thrust / (s_max(qs * sp, 1.0f) * ax) * 0.5f) : 1.0f;
    SVec side = sv(-qs * air.x * al, 0.0f, -qs * air.z * al);
    F.y += -qs * air.y * ax * shield;
    F = sv_add(F, side);
    M = sv_add(M, sv_cross(sv(0, v->cop - b->com, 0), side));

    float fr = dt * 3.0f;   // full travel in ~0.7 s
    float qd = qs * sp;
    if (v->fin_y2 == 0.0f) {
        b->fin[0] = s_approach(b->fin[0], a[ACT_FIN_X], fr);
        b->fin[1] = s_approach(b->fin[1], a[ACT_FIN_Z], fr);
        b->fin[2] = s_approach(b->fin[2], a[ACT_FIN_ROLL], fr);
        // Three fins, 90/90/180: the opposed pair sits on the pin axis (Z), the
        // single one on -X. A fin steers across its own hinge, so the pair makes
        // X force and the single fin Z force; the single one also adds some roll.
        float s = v->fin_area * 0.9f;
        SVec f = sv(qd * s * 2.0f * 0.45f * b->fin[0] - qs * air.x * s * 2.0f, 0.0f,
                    qd * s * 1.0f * 0.45f * b->fin[1] - qs * air.z * s * 2.0f);
        F = sv_add(F, f);
        F.y += -qs * air.y * v->fin_area * 3.0f * 0.35f;
        M = sv_add(M, sv_cross(sv(0, v->fin_y - b->com, 0), f));
        M.y += qd * s * 0.30f * b->fin[2] * (v->radius + 2.5f);
    } else {
        // Four flaps. Command 0 = half extended; each flap is a drag plate that
        // is folded or spread. Index: 0 fwd +Z, 1 fwd -Z, 2 aft +Z, 3 aft -Z.
        for (int i = 0; i < 4; i++) {
            float fwd = i < 2 ? 1.0f : -1.0f, sd = (i & 1) ? -1.0f : 1.0f;
            float cmd = -a[ACT_FIN_X] * fwd + a[ACT_FIN_Z] * sd + a[ACT_FIN_ROLL] * fwd * sd;
            b->fin[i] = s_approach(b->fin[i], s_clamp(cmd, -1.0f, 1.0f), fr);
            float ext = 0.5f + 0.5f * b->fin[i];
            float area = v->fin_area * (i < 2 ? 0.62f : 1.0f) * (0.15f + 0.85f * ext) * 1.3f;
            SVec f = sv(-qs * air.x * area, 0.0f, -qs * air.z * area * 0.25f);
            f.z += qd * area * 0.12f * sd * ext * (air.x < 0.0f ? 1.0f : 0.0f);
            SVec r = sv(0.0f, (i < 2 ? v->fin_y : v->fin_y2) - b->com, sd * (v->radius + 2.0f));
            F = sv_add(F, f);
            M = sv_add(M, sv_cross(r, f));
        }
    }
    // Rotational damping from distributed side drag
    float damp = 0.5f * rho * (sp + 5.0f) * al * v->length * v->length / 14.0f;
    M.x -= damp * b->omega.x; M.z -= damp * b->omega.z;
    M.y -= damp * 0.02f * b->omega.y;

    SVec Fw = sv_add(sv_add(sv_mul(X, F.x), sv_mul(Y, F.y)), sv_mul(Z, F.z));

    // Everything below happens near the tower or the ground; skip it on the way down.
    // The hull axis is straight, so its lowest point is an end.
    SVec base = sv_sub(b->pos, sv_mul(Y, b->com));
    int low = base.y + s_min(Y.y * v->length, 0.0f) < TOWER_H + 5.0f;
    int near = low && fabsf(base.x) < 120.0f && fabsf(base.z) < 120.0f;
    int reach = near && base.y + s_min(Y.y * v->pin_y, 0.0f) < t->y;      // some of the hull is level with the arms
    if (reach) body_contact(v, b, t, ct, &Fw, &M);
    else { ct->touched[0] = ct->touched[1] = 0; t->on[0] = t->on[1] = 0; t->load[0] = t->load[1] = 0.0f; }
    b->force = sv_mul(Fw, im);

    // Integrate: position and attitude with the mean rate over the step
    SVec v0 = b->vel;
    b->vel = sv_add(v0, sv_mul(b->force, dt));
    b->vel.y -= S_G * dt;
    b->pos = sv_add(b->pos, sv_mul(sv_add(v0, b->vel), 0.5f * dt));
    SVec o = b->omega;
    float ix = dt / b->ixx, iy = dt / b->iyy, g = (b->ixx - b->iyy) * o.y;      // gyroscopic terms, ixx = izz
    o = sv(o.x + (M.x - g * o.z) * ix, o.y + M.y * iy, o.z + (M.z + g * o.x) * ix);
    float w2 = sv_dot(o, o);
    if (w2 > 9.0f) o = sv_mul(o, 3.0f / sqrtf(w2));
    SVec half = sv_mul(sv_add(b->omega, o), 0.25f * dt);     // half the mean turn over the step
    b->omega = o;
    SQuat dq; dq.w = 1.0f; dq.x = half.x; dq.y = half.y; dq.z = half.z;
    b->q = sq_norm(sq_mul(q, dq));

    if (!low) return;
    Y = sq_up(b->q);
    base = sv_sub(b->pos, sv_mul(Y, b->com));
    if (base.y < v->radius * 0.5f || base.y + Y.y * v->length < 0.0f) ct->ground_hit = 1;
    float hx = 0.5f * v->length * Y.x, hz = 0.5f * v->length * Y.z, rad = TOWER_HALF + v->radius;
    if (fabsf(base.x + hx) < rad + fabsf(hx) && fabsf(base.z + hz) < rad + fabsf(hz)) for (int i = 0; i <= 8; i++) {     // tower structure: sample the hull axis
        SVec p = sv_add(base, sv_mul(Y, v->length * i / 8.0f));
        if (p.y < TOWER_H && fabsf(p.x) < rad && fabsf(p.z) < rad)
            ct->body_hit = 1;
    }
}
