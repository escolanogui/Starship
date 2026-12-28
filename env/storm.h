// Weather: when lightning strikes and how the rain moves. Visual only, with its own random numbers.
#pragma once
#include "gl.h"

typedef struct {
    int on;
    unsigned int rng;
    float next, age, power, azimuth, seed;      // s to the next strike; the current strike
    float flash;                                // light in the scene, 0..1
    int struck;                                 // 1 on the frame a strike starts
    SVec rain;                                  // how far the rain has moved (m)
} Storm;

static float storm_r(Storm* s) { s->rng ^= s->rng << 13; s->rng ^= s->rng >> 17; s->rng ^= s->rng << 5; return (s->rng >> 8) * (1.0f / 16777216.0f); }
static void storm_start(Storm* s) { memset(s, 0, sizeof *s); s->on = 1; s->rng = 4242; s->next = 1.6f; s->age = 99; }

// look: camera direction, fov: horizontal field of view. Strikes land where the camera can see them.
static void storm_step(Storm* s, SVec look, float fov, SVec wind, float dt) {
    s->struck = 0; if (!s->on) { s->flash = 0; return; }
    s->next -= dt; s->age += dt;
    if (s->next <= 0) {
        s->next = 2.6f + 3.2f * storm_r(s); s->age = 0; s->struck = 1; s->power = 0.6f + 0.4f * storm_r(s); s->seed = storm_r(s) * 50.0f;
        float side = storm_r(s) - 0.5f; side += side > 0 ? 0.22f : -0.22f;      // beside the vehicle, not behind it
        s->azimuth = atan2f(look.z, look.x) + side * 0.62f * fov;
    }
    // One strike and one weaker return stroke, so it never flickers fast
    float a = s->age, f = a < 0.05f ? a / 0.05f : expf(-(a - 0.05f) * 5.5f); if (a > 0.42f) f += 0.45f * expf(-(a - 0.42f) * 5.0f);
    s->flash = s->power * (f > 1 ? 1 : f); if (s->flash < 0.004f) s->flash = 0;
    s->rain = sv_add(s->rain, sv_mul(sv(wind.x, -9.0f, wind.z), dt));
}
