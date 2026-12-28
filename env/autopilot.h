// Scripted guidance. Reads the state, writes the same 8 actions a policy would.
#pragma once
#include "physics.h"

typedef struct {
    int phase;      // 0 coast, 1 burn, 2 on the rails
    int group;      // wanted sequencer stage, only steps down during the burn
    float t_burn;   // s since ignition
    float t_slow;   // s since the last engine step-down
} Autopilot;

static inline void autopilot_reset(Autopilot* ap) { memset(ap, 0, sizeof(*ap)); }

// Descent speed wanted at height h of the pins above the rails.
static inline float ref_speed(int task, float h, float* a) {
    float hs = task == TASK_BOOSTER ? 70.0f : 12.0f;    // gentle slide-in zone
    float as = task == TASK_BOOSTER ? 0.9f : 1.1f;     // booster: read off Flight 16-era drone footage
    float hm = task == TASK_BOOSTER ? 260.0f : 95.0f;  // small-group zone
    float am = task == TASK_BOOSTER ? 4.5f : 4.2f;
    float ah = task == TASK_BOOSTER ? 27.0f : 10.0f;
    float v2 = 0.8f;
    h = fmaxf(h, 0.0f);
    *a = as;
    v2 += 2.0f * as * fminf(h, hs);
    if (h > hs) { *a = am; v2 += 2.0f * am * (fminf(h, hm) - hs); }
    if (h > hm) { *a = ah; v2 += 2.0f * ah * (h - hm); }
    return sqrtf(v2);
}

static inline void autopilot(Autopilot* ap, int task, const Vehicle* v, const Body* b,
                             const Tower* t, const Contact* ct, float dt, float* act) {
    for (int i = 0; i < NUM_ACT; i++) act[i] = 0.0f;
    SVec pin = body_point(b, sv(0, v->pin_y, 0));
    float h = pin.y - t->y, vy = -b->vel.y;
    if (ct->touched[0] && ct->touched[1] && fabsf(b->vel.x) < 1.5f) ap->phase = 2;
    if (ap->phase == 2) { act[ACT_THROTTLE] = -1.0f; act[ACT_ENGINES] = b->stage > 0 ? -1.0f : 0.0f; return; }   // the arms hold it

    SVec up = sq_rot(b->q, sv(0, 1, 0));
    float a_ref, v_ref = ref_speed(task, h, &a_ref);
    float qd = 0.5f * S_RHO0 * expf(-b->pos.y / S_SCALE_H) * vy * vy;
    if (ap->phase == 0) {
        float lead = task == TASK_BOOSTER ? vy * 0.45f : vy * 2.4f;  // spool-up / flip
        float hh, tmp;
        hh = h - lead;
        if (vy >= ref_speed(task, hh, &tmp)) { ap->phase = 1; ap->group = task == TASK_BOOSTER ? 4 : 3; ap->t_burn = 0.0f; }
    }

    // Horizontal target: wait seaward of the arms, then slide in.
    float slide = task == TASK_BOOSTER ? 125.0f : 88.0f;
    float off = task == TASK_BOOSTER ? 34.0f : 20.0f;
    int sliding = ap->phase == 1 && h < slide;
    float tx = CATCH_X + (sliding ? 0.0f : off);
    float px = b->pos.x, pz = b->pos.z;
    if (sliding) { px = 0.5f * (px + pin.x); pz = 0.5f * (pz + pin.z); }
    SVec q_err;

    if (ap->phase == 0 && task == TASK_SHIP) {
        // Belly flop: nose toward the tower, belly down. Tilt the lift vector.
        float hx = tx + 215.0f;      // the flip carries it toward the tower
        float ax = s_clamp(0.10f * (hx - b->pos.x) - 0.55f * b->vel.x, -2.0f, 2.0f);
        float az = s_clamp(0.10f * (0.0f - b->pos.z) - 0.55f * b->vel.z, -2.0f, 2.0f);
        SQuat qd_ = sq_mul(sq_axis(sv(0, 0, 1), S_PI * 0.5f - ax / S_G), sq_axis(sv(0, 1, 0), -az / S_G));
        SQuat qi = b->q; qi.x = -qi.x; qi.y = -qi.y; qi.z = -qi.z;
        SQuat e = sq_mul(qi, qd_);
        float sg = e.w < 0.0f ? -2.0f : 2.0f;
        q_err = sv(e.x * sg, e.y * sg, e.z * sg);
        // Positive pitch about body Z needs more drag on the base than the nose.
        act[ACT_FIN_X] = s_clamp(3.0f * q_err.z - 3.5f * b->omega.z, -1.0f, 1.0f);
        act[ACT_FIN_ROLL] = s_clamp(4.0f * q_err.x - 6.0f * b->omega.x, -1.0f, 1.0f);
        act[ACT_FIN_Z] = s_clamp(1.5f * q_err.y - 2.0f * b->omega.y, -1.0f, 1.0f);
        return;
    }

    float al = 2.0f * v->radius * v->length * v->cd_side + (task == TASK_BOOSTER ? 35.0f : 60.0f);
    float T_now = b->thrust;
    float w = ap->phase == 0 ? 0.16f : (h > 260.0f ? 0.24f : 0.30f);
    float amax = ap->phase == 0 ? 6.0f : (h > 100.0f ? (task == TASK_SHIP ? 9.0f : 4.0f) : task == TASK_SHIP && h > 14.0f ? 4.5f : task == TASK_SHIP ? 2.4f : 1.8f);
    float dx = tx - px, dz = -pz;
    float ax = w * w * dx + 2.0f * w * (0.0f - b->vel.x);
    if (ap->phase == 1 && task == TASK_SHIP) {   // never close faster than it can brake
        float ab = h > 100.0f ? 2.6f : 1.0f;
        float vd = fminf(0.30f * fabsf(dx), sqrtf(2.0f * ab * fabsf(dx)));
        ax = 1.1f * w * 2.0f * ((dx > 0.0f ? vd : -vd) - b->vel.x);
    }
    float az = s_clamp(w * w * dz + 2.0f * w * (0.0f - b->vel.z), -amax, amax);
    if (sliding) {      // must stay well below the attitude loop's bandwidth
        // The booster comes in fast and leans back to brake, as in the footage
        float vmax = task == TASK_BOOSTER ? fmaxf(1.5f, sqrtf(2.0f * 1.05f * fabsf(dx))) : fmaxf(2.5f, sqrtf(2.0f * 1.6f * fabsf(dx)));
        ax = 0.60f * (s_clamp((task == TASK_BOOSTER ? 0.26f : 0.28f) * dx, -vmax, vmax) - b->vel.x);
        if (task == TASK_SHIP && b->vel.x * dx > 0.0f) {   // brake along the profile instead of trailing it
            float ff = 0.6f * fminf(0.28f * 0.28f * fabsf(dx), 1.6f);
            ax -= dx > 0.0f ? ff : -ff;
        }
        az = 0.60f * (s_clamp(0.20f * dz, -vmax, vmax) - b->vel.z);
    }
    // Arms closed around the hull: let them centre it, only damp the motion.
    int gripped = sliding && t->angle[0] < 0.12f && t->angle[1] < 0.12f && fabsf(pin.x - CATCH_X) < 4.5f;
    if (gripped) az = -0.25f * b->vel.z;
    ax = s_clamp(ax, -amax, amax);
    // Thrust pushes toward the tilt, body lift pushes away from it.
    float G = (T_now - qd * al) / b->mass;
    if (fabsf(G) < 7.0f) G = (ap->phase == 0 || G < -3.0f) ? -7.0f : 7.0f;
    float tmax = ap->phase == 0 ? 0.14f : (h > 100.0f ? (task == TASK_SHIP ? 0.42f : 0.20f) : task == TASK_SHIP && h > 14.0f ? 0.42f : 0.17f);
    SVec n = sv(s_clamp(ax / G, -tmax, tmax), 1.0f, s_clamp(az / G, -tmax, tmax));
        n = sv_norm(n);
    // Attitude error: shortest arc from vertical, no twist
    SQuat qd_; qd_.w = 1.0f + n.y; qd_.x = n.z; qd_.y = 0.0f; qd_.z = -n.x;
    qd_ = sq_norm(qd_);
    SQuat qi = b->q; qi.x = -qi.x; qi.y = -qi.y; qi.z = -qi.z;
    SQuat e = sq_mul(qi, qd_);
    float sg = e.w < 0.0f ? -2.0f : 2.0f;
    q_err = sv(e.x * sg, e.y * sg, e.z * sg);

    int flipping = task == TASK_SHIP && up.y < 0.90f;
    float wn = task == TASK_BOOSTER ? (sliding ? 1.45f : 1.15f) : (flipping ? 1.0f : 1.55f), z2 = 1.8f * wn;
    SVec al_cmd = sv(wn * wn * q_err.x - z2 * b->omega.x, 0.8f * q_err.y - 1.6f * b->omega.y,
                     wn * wn * q_err.z - z2 * b->omega.z);
    float Mx = al_cmd.x * b->ixx, My = al_cmd.y * b->iyy, Mz = al_cmd.z * b->ixx;

    if (ap->phase == 0) {
        float r = v->fin_y - b->com, fa = fmaxf(qd, 500.0f) * v->fin_area * 0.9f * 0.45f;
        act[ACT_FIN_X] = s_clamp(-Mz / (r * fa * 2.0f), -1.0f, 1.0f);
        act[ACT_FIN_Z] = s_clamp(Mx / (r * fa), -1.0f, 1.0f);
        act[ACT_FIN_ROLL] = s_clamp(My / (fa * 0.67f * 7.0f), -1.0f, 1.0f);
        return;
    }

    // Powered: vertical channel
    ap->t_burn += dt; ap->t_slow += dt;
    float cosv = fmaxf(up.y, 0.35f);
    // Keep sinking, at a pace that lets the arms get under the pins first
    if (sliding && t->closing && !(tower_rail_at(t, 0, body_point(b, sv(0, v->pin_y, v->pin_z)))
                  && tower_rail_at(t, 1, body_point(b, sv(0, v->pin_y, -v->pin_z))))) {
        float left = fmaxf(fmaxf(t->angle[0], t->angle[1]), 0.0f) / ARM_RATE + 0.5f;
        v_ref = fminf(v_ref, h > 0.4f ? 1.5f * (h - 0.4f) / left + 0.25f : -0.3f);
    }
    float a_cmd = a_ref * s_clamp(vy / fmaxf(v_ref, 1.0f), 0.0f, 1.5f) + (h > 45.0f ? 1.1f : 1.4f) * (vy - v_ref);
    float T_req = b->mass * fmaxf(S_G + a_cmd, 0.0f) / cosv;
    if (h > 100.0f) T_req -= 0.5f * qd * S_PI * v->radius * v->radius;
    if (flipping) T_req = 3.0f * v->thrust * 0.55f;
    // Step down once slow enough and the smaller group can hold the profile.
    static const float gate_b[5] = {0, 0, 22.0f, 75.0f, 120.0f}, gate_s[5] = {0, 0, 14.0f, 38.0f, 38.0f};
    if (ap->group > 1 && ap->t_slow > 1.0f && !flipping && ap->t_burn > 1.5f
        && vy < (task == TASK_BOOSTER ? gate_b : gate_s)[ap->group]) {
        float next = v->group[ap->group - 1] * v->thrust;
        float floor_now = v->group[ap->group] * v->thrust * v->throttle_min;
        if (T_req < next * 0.85f && (T_req < floor_now * 1.10f || h < 20.0f)
            && (ap->group > 2 || h < 1.2f)) {     // the last engine group is held until the pins arrive
            ap->group--; ap->t_slow = 0.0f; }
    }
    int N = b->live > 0 ? b->live : v->group[ap->group];
    float thr = T_req / (N * v->thrust);
    act[ACT_ENGINES] = !b->burned ? 1.0f : b->stage > ap->group ? -1.0f : 0.0f;
    act[ACT_THROTTLE] = s_clamp(2.0f * (thr - v->throttle_min) / (1.0f - v->throttle_min) - 1.0f, -1.0f, 1.0f);

    float cT = b->com * fmaxf(T_now, 0.3f * N * v->thrust);
    act[ACT_GIMBAL_X] = s_clamp(Mz / cT / v->gimbal_max, -1.0f, 1.0f);
    act[ACT_GIMBAL_Z] = s_clamp(-Mx / cT / v->gimbal_max, -1.0f, 1.0f);
    act[ACT_ROLL] = s_clamp(My / (fmaxf(T_now, 1e6f) * v->roll_arm * 0.12f), -1.0f, 1.0f);
    if (task == TASK_BOOSTER) {
        float fa = fmaxf(qd, 500.0f) * v->fin_area * 0.9f * 0.45f;
        act[ACT_FIN_X] = s_clamp(-0.3f * Mz / (36.0f * fa * 2.0f), -1.0f, 1.0f);
        act[ACT_FIN_Z] = s_clamp(0.3f * Mx / (36.0f * fa), -1.0f, 1.0f);
        act[ACT_FIN_ROLL] = s_clamp(0.5f * My / (fa * 0.67f * 7.0f), -1.0f, 1.0f);
    } else {
        // Flip: fold the aft flaps, spread the forward ones. Then stow.
        act[ACT_FIN_X] = flipping ? -1.0f : 0.0f;
    }
}
