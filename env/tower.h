// Scripted catch arms and pin-on-rail contact.
#pragma once
#include "vehicle.h"

typedef struct {
    float angle[2];     // [0] = +Z arm, [1] = -Z arm; positive opens outward
    float rate[2];
    SVec dir[2];        // horizontal direction of each arm, kept in step with angle
    float y;            // rail height
    float load[2];      // N on each rail, last substep
    float peak_load;
    int closing;
    int on[2];          // pin came onto this rail from above
} Tower;

static inline void tower_aim(Tower* t) {
    for (int i = 0; i < 2; i++) t->dir[i] = sv(cosf(t->angle[i]), 0.0f, (i == 0 ? 1.0f : -1.0f) * sinf(t->angle[i]));
}
static inline void tower_reset(Tower* t) {
    memset(t, 0, sizeof(*t));
    t->angle[0] = t->angle[1] = ARM_OPEN;
    t->y = ARM_Y;
    tower_aim(t);
}

static inline SVec arm_dir(const Tower* t, int i) {
    return t->dir[i];
}
static inline SVec arm_pivot(const Tower* t, int i) {
    return sv(ARM_PIVOT_X, t->y, i == 0 ? ARM_PIVOT_Z : -ARM_PIVOT_Z);
}

// The arms are timed to the vehicle: they start when it is about ARM_LEAD seconds from the rails,
// or within 30 m of them,
// so they come together while it is still sinking and it never has to wait for them.
// Each arm follows the hull's own offset where it passes the rails, as the real ones centre on it.
static inline void tower_step(Tower* t, SVec pin, SVec up, SVec vel, float dt) {
    float dx = pin.x - CATCH_X, h = pin.y - t->y;
    float eta = 2.0f * h / (s_max(-vel.y, 0.0f) + 1.0f);       // steady braking down to about 1 m/s
    if (!t->closing && (eta < ARM_LEAD || h < 30.0f) && h > -1.0f && h < 60.0f && fabsf(dx) < 25.0f && fabsf(pin.z) < 10.0f)
        t->closing = 1;
    if (t->closing && (h > 75.0f || fabsf(dx) > 32.0f || fabsf(pin.z) > 14.0f)) t->closing = 0;
    if (!t->closing && t->angle[0] == ARM_OPEN && t->angle[1] == ARM_OPEN && t->rate[0] == 0.0f && t->rate[1] == 0.0f) return;
    float down = s_clamp(h, 0.0f, 45.0f) / s_max(up.y, 0.5f);
    float x = pin.x - up.x * down, z = pin.z - up.z * down;     // hull axis at rail height
    float mouth = 0.35f * s_clamp((x - CATCH_X - 3.0f) / 9.0f, 0.0f, 1.0f);     // stay wide until it is inside
    for (int i = 0; i < 2; i++) {
        float target = ARM_OPEN;
        if (t->closing) {
            float s = i == 0 ? 1.0f : -1.0f;
            target = s_clamp(ARM_CLOSED + mouth + atan2f(s * z, s_max(x - ARM_PIVOT_X, 6.0f)), ARM_CLOSED - 0.35f, ARM_OPEN);
        }
        float want = s_clamp((target - t->angle[i]) * 2.5f, -ARM_RATE, ARM_RATE);
        t->rate[i] = s_approach(t->rate[i], want, 0.35f * dt);
        t->angle[i] += t->rate[i] * dt;
    }
    tower_aim(t);
}

#define PIN_LIP 0.20f   // a rail can still slide in under a pin this far below its top (EST)

// Is the rail across the pin's position, seen from above?
static inline int tower_rail_at(const Tower* t, int i, SVec pin) {
    SVec d = arm_dir(t, i), rel = sv_sub(pin, arm_pivot(t, i));
    float along = rel.x * d.x + rel.z * d.z, across = rel.x * -d.z + rel.z * d.x;
    return along >= 1.0f && along <= ARM_LEN && fabsf(across) <= ARM_HALF_W;
}

// Force on one pin (world), 0 if it is not on its rail. An arm that swings in below the pin misses it.
static inline SVec tower_pin_force(Tower* t, int i, SVec pin, SVec pin_vel, float k, float c) {
    float depth = t->y - pin.y;
    t->load[i] = 0.0f;
    if (depth > 2.0f || !tower_rail_at(t, i, pin)) { t->on[i] = 0; return sv(0, 0, 0); }
    if (depth <= PIN_LIP) t->on[i] = 1;
    if (!t->on[i] || depth <= 0.0f) return sv(0, 0, 0);
    float n = s_max(k * depth - c * pin_vel.y, 0.0f);
    t->load[i] = n;
    SVec f = sv(-pin_vel.x, 0.0f, -pin_vel.z);
    float sp = sqrtf(f.x * f.x + f.z * f.z);
    float mu = 0.35f * n / (sp + 0.15f);
    return sv(f.x * mu, n, f.z * mu);
}
