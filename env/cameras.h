// Cameras and the automatic shot director.
#pragma once
#include "fx.h"

enum { CAM_AUTO = 0, CAM_LAGOON, CAM_TOWER, CAM_DRONE, CAM_ONBOARD, CAM_CHASE, CAM_PAD, CAM_ARMS, NUM_CAMS };
static const char* CAM_NAME[] = {"AUTO", "LAGOON", "TOWER TOP", "DRONE", "ONBOARD", "CHASE", "PAD", "ARMS"};

typedef struct {
    int mode, shot; float t_shot;       // selected mode, active shot
    SVec eye, at, up; float fov, nearp; // radians
    SVec s_at; float s_fov, orbit, zoom, shake; int cut;
} Cam;

// Pick a shot from the state of the flight. h = catch pins above the rails.
static int cam_direct(const Cam* c, int task, float h, int engines, int phase, int done) {
    int want;
    if (done || phase == 2) want = CAM_DRONE;
    else if (task == TASK_BOOSTER) want = h > 1500 ? CAM_CHASE : h > 420 ? CAM_LAGOON : h > 170 ? CAM_ONBOARD : h > 70 ? CAM_DRONE : h > 16 ? CAM_LAGOON : h > 4.5f ? CAM_DRONE : CAM_ARMS;
    else want = h > 640 ? CAM_CHASE : h > 160 ? CAM_LAGOON : h > 14 ? CAM_PAD : h > 4.0f ? CAM_DRONE : CAM_ARMS;
    (void)engines;
    if (c->shot == CAM_AUTO) return want;
    return want != c->shot && c->t_shot > 2.2f ? want : c->shot;
}

typedef struct { SVec base, mid, nose, pin, vel, up, fx, fz; float len, h, thrust; int task, engines, phase, done, tall; float boom; } CamIn;     // boom: s since the vehicle blew up, < 0 = whole

static void cam_update(Cam* c, const CamIn* in, float dt, float time) {
    int shot = c->mode == CAM_AUTO ? cam_direct(c, in->task, in->h, in->engines, in->phase, in->done) : c->mode;
    if (c->mode == CAM_AUTO) {      // the usual views assume a rocket near the tower
        if (in->boom >= 0) shot = CAM_DRONE; else if ((shot == CAM_ARMS || shot == CAM_DRONE) && hypotf(in->mid.x - 16, in->mid.z) > 110) shot = CAM_CHASE;
    }
    c->cut = shot != c->shot || (in->boom >= 0 && in->boom < dt * 0.5f);
    if (c->cut) { c->shot = shot; c->t_shot = 0; }
    c->t_shot += dt;
    SVec at = in->mid; float fov = 0.6f; c->up = sv(0, 1, 0); c->nearp = 1.0f;
    float near_t = s_clamp(1.0f - (in->h - 45.0f) / 110.0f, 0.0f, 1.0f); near_t = near_t * near_t * (3 - 2 * near_t);
    switch (shot) {
    case CAM_LAGOON: {      // long lens from the far shore, level with the water
        c->eye = sv(150, 3.2f, 1560); c->nearp = 40.0f;
        at = sv_add(sv_mul(in->mid, 1 - near_t), sv_mul(sv(22 + 0.4f * (in->mid.x - 22), 66 + 0.62f * fmaxf(in->h - 8.0f, 0), 0), near_t));
        float d = sv_len(sv_sub(in->mid, c->eye));
        fov = (1 - near_t) * fmaxf(150.0f / d, 0.055f) + near_t * 0.142f; break; }
    case CAM_TOWER:
        c->eye = sv(7.6f, 152.0f, 8.6f); at = in->h > 60 ? in->mid : sv(in->pin.x + 3, in->pin.y - 16, in->pin.z); fov = in->h > 200 ? 0.5f : 1.05f; c->nearp = 0.4f; break;
    case CAM_DRONE: {
        c->orbit += dt * 0.045f; float a = 0.95f + c->orbit, r = 215 + 95 * near_t;
        c->eye = sv(18 + cosf(a) * r, 128 + 22 * near_t + 14 * sinf(c->orbit), sinf(a) * r);
        float w = 0.78f * s_clamp((in->h - 5.0f) / 45.0f, 0, 1);
        at = sv_add(sv_mul(in->mid, w), sv_mul(sv(16, 72, 0), 1 - w)); fov = 0.64f + 0.26f * s_clamp((in->h - 10.0f) / 80.0f, 0, 1); break; }
    case CAM_ONBOARD: {
        float y = in->task == TASK_BOOSTER ? 58.0f : 34.0f, k = in->task == TASK_BOOSTER ? 1.0f : 1.0f;
        SVec o = sv_add(sv_mul(in->fx, 6.6f * k), sv_mul(in->fz, 3.2f));
        c->eye = sv_add(sv_add(in->base, sv_mul(in->up, y)), o);
        at = sv_add(sv_add(in->base, sv_mul(in->up, y - 30)), sv_mul(o, 0.62f)); c->up = in->fx; fov = 1.35f; c->nearp = 0.3f; break; }
    case CAM_CHASE: {
        float a = 0.7f + 0.03f * time, r = in->len * 1.75f;
        c->eye = sv_add(in->mid, sv(cosf(a) * r, in->task == TASK_SHIP ? -14.0f : 16.0f, sinf(a) * r)); if (c->eye.y < 4) c->eye.y = 4;
        fov = in->tall && in->task == TASK_SHIP ? 1.15f : 0.80f; break; }      // a vertical frame needs room for the belly flop
    case CAM_PAD:
        c->eye = sv(262, 3.0f, 196);     // outside the steam, where the press cameras stand
         at = in->h > 60 ? in->mid : sv(in->mid.x, in->mid.y - 14, in->mid.z);
        fov = s_clamp(118.0f / sv_len(sv_sub(in->mid, c->eye)), 0.12f, 0.95f); break;
    case CAM_ARMS:
        c->eye = sv(56, ARM_Y + 11, 34); at = sv(15, ARM_Y - 7, 0); fov = 0.80f; break;
    }
    if (in->boom >= 0 && shot != CAM_ONBOARD && shot != CAM_ARMS && shot != CAM_CHASE) { at = in->mid; if (shot == CAM_DRONE) { c->eye = sv_add(in->mid, sv(cosf(0.9f + c->orbit) * 330, 70, sinf(0.9f + c->orbit) * 330)); fov = 0.75f; } }
    if (c->cut || shot == CAM_ONBOARD || shot == CAM_CHASE) { c->s_at = at; c->s_fov = fov; }
    else {      // operator lag; tighter on long lenses
        float k = 1.0f - expf(-dt * (shot == CAM_LAGOON ? 5.0f : 3.5f));
        SVec lead = shot == CAM_LAGOON || shot == CAM_PAD ? sv_mul(in->vel, (1 - near_t) * 0.19f) : sv(0, 0, 0);
        c->s_at = sv_add(c->s_at, sv_mul(sv_sub(sv_add(at, lead), c->s_at), k)); c->s_fov += (fov - c->s_fov) * k * 0.6f;
    }
    c->at = c->s_at; c->fov = s_clamp(c->s_fov * (c->zoom > 0 ? c->zoom : 1.0f), 0.02f, 2.0f);
    if (in->boom >= 0 && in->boom < 2.5f) {     // blast wave
        float s = 0.012f * expf(-in->boom * 1.6f) * c->fov * sv_len(sv_sub(c->at, c->eye));
        c->at = sv_add(c->at, sv(s * sinf(time * 57.0f), s * sinf(time * 71.0f + 1.0f), s * sinf(time * 63.0f + 2.0f)));
    }
    // Engine vibration, only for the camera bolted to the vehicle
    if (shot != CAM_ONBOARD) return;
    float s = in->thrust / 2.4e6f * 0.0011f;
    float L = sv_len(sv_sub(c->at, c->eye));
    c->at = sv_add(c->at, sv(L * s * 0.3f * sinf(time * 47.0f), L * s * 0.3f * sinf(time * 61.0f + 1.0f), L * s * 0.3f * sinf(time * 53.0f + 2.0f)));
}
