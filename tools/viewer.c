// Standalone viewer: the built-in autopilot, or a trained policy, flies booster and ship catches back to back.
//   viewer [--task 0|1] [--seed N] [--cam 0-7] [--time 0-2] [--hud 0-2] [--wind m/s]
//          [--policy FILE.bin trained policy, 256 hidden units and 1 layer, without exploration noise]
//          [--dr 0-1 realistic conditions] [--fail 1 every flight loses an engine]
//          [--weather clear|storm] [--brain 1 show the network at work] [--tag 1 mark the picture as a simulation]
//          [--fail-engine 1-13 --fail-at SECONDS after ignition] [--start SECONDS skip the beginning of a recording] [--log FILE.csv flight data]
//          [--shot FILE@SECONDS ...] [--record FILE.mp4 --length SECONDS] [--hold SECONDS] [--bench SECONDS]
#define _GNU_SOURCE
#include "puffercpu.c"
#include "../env/starship.h"
#include <time.h>

// Conditions chosen on the command line replace the random ones as each flight begins. They are inputs; the physics is the same.
static float set_wind = -1, set_fail_at = 0; static int set_fail = 0;
static void conditions(Env* e) {
    if (e->tick) return;
    if (set_wind >= 0) { float l = sv_len(e->wind.mean); e->wind.mean = l > 1e-3f ? sv_mul(e->wind.mean, set_wind / l) : sv(set_wind, 0, 0); }
    if (set_fail) { e->fail_engine = set_fail; e->fail_time = set_fail_at; }
}
static int cmpf(const void* a, const void* b) { float d = *(const float*)a - *(const float*)b; return d > 0 ? 1 : d < 0 ? -1 : 0; }
int main(int argc, char** argv) {
    static Env e; static float o[OBS_SIZE], a[NUM_ATNS], r, d; int fail = 0; int cam = 0, tod = 0, hud = 1, task = -1; float bench = 0, wind = 8; const char* shot[16]; float at[16]; int ns = 0;
    env_defaults(&e); e.agents[0].observations = o; e.agents[0].actions = a; e.agents[0].rewards = &r; e.agents[0].terminals = &d; e.ticks_per_step = 1; e.exam_frac = 1; e.dr = 0; e.scripted = 1; e.hold_steps = 420; unsigned seed = (unsigned)time(NULL); const char *pipe = NULL, *policy = NULL, *csv = NULL; float dur = 0, begin = 0; int storm = 0, brain = 0, tag = 0;
    for (int i = 1; i < argc; i++) {
#define ARG(n) (!strcmp(argv[i], n) && i + 1 < argc)
        if (ARG("--task")) task = atoi(argv[++i]); else if (ARG("--seed")) seed = atoi(argv[++i]); else if (ARG("--cam")) cam = atoi(argv[++i]); else if (ARG("--time")) tod = atoi(argv[++i]);
        else if (ARG("--hud")) hud = atoi(argv[++i]); else if (ARG("--wind")) set_wind = wind = atof(argv[++i]); else if (ARG("--dr")) e.dr = atof(argv[++i]); else if (ARG("--fail")) fail = atoi(argv[++i]); else if (ARG("--bench")) bench = atof(argv[++i]); else if (ARG("--hold")) e.hold_steps = atoi(argv[++i]) * 60;
        else if (ARG("--weather")) storm = argv[++i][0] == 's'; else if (ARG("--brain")) brain = atoi(argv[++i]); else if (ARG("--tag")) tag = atoi(argv[++i]); else if (ARG("--start")) begin = atof(argv[++i]); else if (ARG("--log")) csv = argv[++i];
        else if (ARG("--fail-engine")) set_fail = atoi(argv[++i]); else if (ARG("--fail-at")) set_fail_at = atof(argv[++i]);
        else if (ARG("--record")) pipe = argv[++i]; else if (ARG("--policy")) policy = argv[++i]; else if (ARG("--length")) dur = atof(argv[++i]);
        else if (ARG("--shot") && ns < 16) { char* s = argv[++i]; char* q = strrchr(s, '@'); if (q) { *q = 0; at[ns] = atof(q + 1); shot[ns++] = s; } }
        else { fprintf(stderr, "unknown option %s\n", argv[i]); return 1; }
    }
    e.wind_min = wind; if (fail) { e.fail_prob = 1; if (e.dr <= 0) e.dr = 1; } e.rng = seed * 2654435761u + 0x9E3779B9u; int offline = ns || pipe; int next = task < 0 ? 0 : task; e.forced_task = next; puf_reset(&e); conditions(&e);
    if (set_fail < 0 || set_fail > 13) { fprintf(stderr, "--fail-engine takes 1 to 13 (ship: 1 to 3)\n"); return 1; }
    if (offline || bench > 0) { const char* s = getenv("STARSHIP_SIZE"); int w = 1920, h = 1080; if (s) sscanf(s, "%dx%d", &w, &h); SetTraceLogLevel(LOG_WARNING); if (offline) SetConfigFlags(FLAG_WINDOW_HIDDEN); InitWindow(w, h, "Starship tower catch"); }
    e.client = make_client(); e.client->cam.mode = cam; e.client->hud = hud; if (tod) set_sun(e.client, tod); if (storm) set_sun(e.client, TIME_STORM); e.client->brain.show = brain; e.client->tag = tag;
    PufferNet* net = NULL; if (policy) { int act[] = ACT_SIZES; Weights* w = load_weights(policy); if (!w || w->size - 7 != 213256) { fprintf(stderr, "%s is not a 256x1 policy\n", policy); return 1; } net = make_puffernet(w, 1, OBS_SIZE, 256, 1, act, NUM_ATNS); e.scripted = 0;
        Brain* b = &e.client->brain; b->in = o; b->mem = net->mingru->state; b->value = net->decoder->output + NUM_ATNS; }
    static unsigned char mask[NUM_ATNS]; memset(mask, 1, sizeof mask);
    FILE* ff = NULL; if (pipe) { char cmd[512]; snprintf(cmd, sizeof cmd, "ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s %dx%d -r 60 -i - -c:v libx264 -preset medium -crf 18 -pix_fmt yuv420p '%s'", GetRenderWidth(), GetRenderHeight(), pipe); ff = popen(cmd, "w"); }
    FILE* lf = csv ? fopen(csv, "w") : NULL; if (lf) fprintf(lf, "t,task,x,y,z,vx,vy,vz,to_arms,thrust,engines,live,failed,outcome,wind,throttle,gimbal_x,gimbal_z,cam_x,cam_y,cam_z,strike,cut\n");
    float t = 0; int done = 0; static float ft[60000]; int nf = 0; double gs = 0; float gm = 0; double last = GetTime(), t0 = last;
    while (1) {
        if (net && e.tick_frames_left <= 0) forward_puffernet(net, o, a, mask, &d);
        puf_step(&e);
        if (d > 0) { if (task < 0) { next = !next; e.forced_task = next; puf_reset(&e); } }
        conditions(&e);
        int want = !ns && (!pipe || t > begin - 12.0f); for (int i = 0; i < ns; i++) if (t < at[i] && t > at[i] - 30.0f) want = 1;
        if (want) puf_render(&e);       // stills: only simulate until 30 s before the shot, so smoke has built up
        if (lf) { const Body* b = &e.b; const Client* c = e.client; fprintf(lf, "%.4f,%d,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.4f,%.9g,%d,%d,%d,%d,%.3f,%.9g,%.9g,%.9g,%.1f,%.1f,%.1f,%d,%d\n", t - begin, e.task, b->pos.x, b->pos.y, b->pos.z, b->vel.x, b->vel.y, b->vel.z, env_pin(&e).y - e.t.y,
            b->thrust, b->engines, b->live, b->failed, e.outcome, sv_len(sv_add(e.wind.mean, e.wind.gust)) * e.wind_scale, e.cmd[0], e.cmd[1], e.cmd[2], c->cam.eye.x, c->cam.eye.y, c->cam.eye.z, want && c->storm.struck, want && c->cam.cut); }
        t += 1.0f / 60;
        for (int i = 0; i < ns; i++) if (t >= at[i] && t - 1.0f / 60 < at[i]) { Image im = LoadImageFromScreen(); ExportImage(im, shot[i]); UnloadImage(im); if (++done == ns) { return 0; } }
        if (ff && t > begin) { Image im = LoadImageFromScreen(); fwrite(im.data, 1, im.width * im.height * 4, ff); UnloadImage(im); if (dur > 0 && t >= begin + dur) { pclose(ff); if (lf) fclose(lf); return 0; } }
        if (bench > 0) { gl_Finish(); double n = GetTime(); if (nf < 60000 && n - t0 > 1.0) { ft[nf++] = (float)(n - last) * 1e3f; gs += e.client->gpu_ms; gm = fmaxf(gm, e.client->gpu_ms); } last = n; if (n - t0 > bench + 1.0) break; }
    }
    qsort(ft, nf, sizeof(float), cmpf); double s = 0; for (int i = 0; i < nf; i++) s += ft[i];
    printf("%dx%d quality %d: %d frames, mean %.2f ms, p50 %.2f, p99 %.2f, gpu mean %.2f peak %.2f ms, cpu %.2f ms, %d draws, %d tris\n", GetRenderWidth(), GetRenderHeight(), e.client->quality, nf, s / nf, ft[nf / 2], ft[(int)(nf * .99f)], gs / nf, gm, e.client->cpu_ms, e.client->draws, e.client->tris);
    return 0;
}
