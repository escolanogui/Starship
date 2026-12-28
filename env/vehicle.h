// Vehicle and site constants. World frame: metres, Y up, tower axis at x=z=0,
// catch point on +X, Gulf toward +X. Body frame: +Y nose, origin at the engine
// plane, +-Z the catch-pin axis. Upright = identity quaternion.
// "EST" = no published value; estimate, see docs/catch_reference.md.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <string.h>

typedef struct { float x, y, z; } SVec;
typedef struct { float w, x, y, z; } SQuat;

static inline SVec sv(float x, float y, float z) { SVec v; v.x = x; v.y = y; v.z = z; return v; }
static inline SVec sv_add(SVec a, SVec b) { return sv(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline SVec sv_sub(SVec a, SVec b) { return sv(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline SVec sv_mul(SVec a, float s) { return sv(a.x * s, a.y * s, a.z * s); }
static inline float sv_dot(SVec a, SVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline SVec sv_cross(SVec a, SVec b) {
    return sv(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static inline float sv_len(SVec a) { return sqrtf(sv_dot(a, a)); }
static inline SVec sv_norm(SVec a) { float l = sv_len(a); return l > 1e-6f ? sv_mul(a, 1.0f / l) : sv(0, 1, 0); }
// Inlined everywhere: without fast-math, fminf, expf and friends are library calls.
static inline float s_min(float a, float b) { return a < b ? a : b; }
static inline float s_max(float a, float b) { return a > b ? a : b; }
static inline float s_expneg(float x) {     // exp(-x), 1e-6 up to x = 0.5 (air density, spool-up)
    x = s_min(s_max(x, 0.0f), 0.5f);
    return 1.0f - x * (1.0f - x * (0.5f - x * (0.16666667f - x * (0.04166667f - x * (0.00833333f - x * 0.00138889f)))));
}
static inline float s_sin(float x) { float y = x * x; return x * (1.0f - y * (0.16666667f - y * 0.00833333f)); }   // 1e-7 up to 0.3 rad
static inline float s_tanh(float x) {       // 1e-4
    float y = x * x;
    float r = x * (135135.0f + y * (17325.0f + y * (378.0f + y))) / (135135.0f + y * (62370.0f + y * (3150.0f + y * 28.0f)));
    return r > 1.0f ? 1.0f : r < -1.0f ? -1.0f : r;
}
static inline float s_clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float s_approach(float v, float target, float step) {
    return v < target ? s_min(v + step, target) : s_max(v - step, target);
}
static inline SVec sq_rot(SQuat q, SVec v) {
    SVec u = sv(q.x, q.y, q.z);
    SVec t = sv_mul(sv_cross(u, v), 2.0f);
    return sv_add(sv_add(v, sv_mul(t, q.w)), sv_cross(u, t));
}
static inline SVec sq_unrot(SQuat q, SVec v) { q.x = -q.x; q.y = -q.y; q.z = -q.z; return sq_rot(q, v); }
static inline SVec sq_up(SQuat q) {         // sq_rot(q, +Y)
    return sv(2.0f * (q.x * q.y - q.w * q.z), 1.0f - 2.0f * (q.x * q.x + q.z * q.z), 2.0f * (q.y * q.z + q.w * q.x));
}
static inline SQuat sq_axis(SVec a, float ang) {
    SQuat q; float s = sinf(ang * 0.5f);
    q.w = cosf(ang * 0.5f); q.x = a.x * s; q.y = a.y * s; q.z = a.z * s; return q;
}
static inline SQuat sq_mul(SQuat a, SQuat b) {
    SQuat q;
    q.w = a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z;
    q.x = a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y;
    q.y = a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x;
    q.z = a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w;
    return q;
}
static inline SQuat sq_norm(SQuat q) {
    float l = 1.0f / sqrtf(q.w*q.w + q.x*q.x + q.y*q.y + q.z*q.z);
    q.w *= l; q.x *= l; q.y *= l; q.z *= l; return q;
}

#define S_G 9.80665f
#define S_RHO0 1.225f
#define S_SCALE_H 8500.0f
#define S_PI 3.14159265f

enum { TASK_BOOSTER = 0, TASK_SHIP = 1, NUM_TASKS = 2 };

typedef struct {
    float length, radius;
    float dry_mass;       // kg
    float landing_prop;   // kg at episode start
    float com_dry;        // m above engine plane
    float com_prop;       // m above engine plane, residual propellant
    float thrust;         // N per engine, sea level
    float isp;            // s
    float throttle_min;
    float spool_tau;      // s
    float gimbal_max;     // rad
    float gimbal_rate;    // rad/s
    int group[5];         // engines lit for sequencer stage 0..4
    int top;              // stage reached at ignition
    float roll_arm;       // m, effective arm for differential gimbal
    float cd_axial, cd_side;
    float cop;            // m above engine plane, body-only side force
    float fin_y;          // m, grid fins (booster) / forward flaps (ship)
    float fin_y2;         // m, aft flaps (ship)
    float fin_area;       // m^2 per surface
    float pin_y, pin_z;   // catch hardpoints
} Vehicle;

static inline Vehicle vehicle_get(int task) {
    Vehicle v;
    memset(&v, 0, sizeof(v));
    v.radius = 4.5f;
    v.thrust = 2.452e6f;           // Raptor 3 sea level
    v.throttle_min = 0.30f;        // EST: Flight 16's ship settles on two engines
    v.spool_tau = 0.25f;           // EST
    v.gimbal_max = 15.0f * S_PI / 180.0f;   // EST
    v.gimbal_rate = 25.0f * S_PI / 180.0f;  // EST
    if (task == TASK_BOOSTER) {
        v.length = 72.3f;
        v.dry_mass = 275e3f;       // published for V2; V3 EST same
        v.landing_prop = 75e3f;    // EST
        v.com_dry = 27.0f;         // EST, engine-heavy
        v.com_prop = 9.0f;         // EST
        v.isp = 330.0f;
        v.group[1] = 2; v.group[2] = 3; v.group[3] = 5; v.group[4] = 13; v.top = 4;
        v.roll_arm = 1.6f;
        v.cd_axial = 1.15f; v.cd_side = 0.75f;   // EST
        v.cop = 33.0f;             // EST
        v.fin_y = 63.0f;           // EST from photos
        v.fin_area = 19.0f;        // EST, V3 fins are larger than V2
        v.pin_y = 61.5f; v.pin_z = 5.15f;        // EST
    } else {
        v.length = 52.1f;
        v.dry_mass = 145e3f;       // EST
        v.landing_prop = 28e3f;    // EST
        v.com_dry = 21.5f;         // EST
        v.com_prop = 22.0f;        // EST, header tank balances
        v.isp = 327.0f;
        v.group[1] = 1; v.group[2] = 2; v.group[3] = 3; v.top = 3;
        v.roll_arm = 0.6f;
        v.cd_axial = 0.9f; v.cd_side = 1.05f;    // EST
        v.cop = 22.5f;             // EST
        v.fin_y = 42.5f; v.fin_y2 = 6.0f;
        v.fin_area = 30.0f;        // EST
        v.pin_y = 37.5f; v.pin_z = 5.15f;        // EST: "below the forward flaps"
    }
    return v;
}

// Sea-level engines: 0..2 centre ring, 3..12 booster inner ring. Is engine i part of an n-engine group?
static inline int engine_in_group(int ship, int n, int i) {
    if (i >= (ship ? 3 : 13)) return 0;
    return n >= 13 ? 1 : n == 5 ? i < 3 || i == 3 || i == 8 : n == 2 ? i == 1 || i == 2 : n == 1 ? i == 0 : i < 3 && n >= 3;
}
// Same with one failed engine (failed = index + 1, 0 = none): an idle centre engine takes its place.
static inline int engine_lit(int ship, int n, int i, int failed) {
    if (i == failed - 1) return 0;
    if (engine_in_group(ship, n, i)) return 1;
    if (!failed || !n || !engine_in_group(ship, n, failed - 1)) return 0;
    for (int k = 0; k < 3; k++) if (k != failed - 1 && !engine_in_group(ship, n, k)) return i == k;
    return 0;
}
static inline void engine_pos(int i, float* x, float* z) {     // m from the axis
    float a = i < 3 ? 2.0f * S_PI * i / 3.0f + 0.52f : 2.0f * S_PI * (i - 3) / 10.0f, r = i < 3 ? 1.02f : 2.42f;
    *x = cosf(a) * r; *z = sinf(a) * r;
}

// --- Tower (scaled from public photos against the 146 m tower height)
#define TOWER_H 146.0f
#define TOWER_HALF 6.0f          // half width of the square section
#define CATCH_X 20.0f            // vehicle axis when caught
#define ARM_PIVOT_X 7.5f
#define ARM_PIVOT_Z 6.9f
#define ARM_LEN 24.0f            // EST, Pad 2 arms are shorter than Pad 1's
#define ARM_HALF_W 0.95f         // half width of the landing rail
#define ARM_OPEN 0.75f           // rad, waiting angle
#define ARM_CLOSED (-0.105f)     // rad, inner face touches a 9 m body
#define ARM_RATE 0.11f           // rad/s EST
#define ARM_LEAD 9.0f            // s before arrival that the arms start to close; clips B and C
#define ARM_Y 118.0f             // rail height while waiting
